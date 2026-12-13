#include <pch.h>
#include "llm/LLMInstance.h"
#include "llm/LLMUtility.h"
#include "llm/LLamaApi.h"
#include "llm/LLMStatus.h"
#include "llm/Embedding.h"
#include "io/FileUtility.h"
#include "util/Lockable.h"
#include "text/TextEvaluator.h"
#include "chat/PromptBuilder.h"
#include "chat/ChatFormatter.h"
#include <cassert>
#include <chrono>

using namespace std::chrono_literals;
using namespace fig::io;
using namespace fig::data;
using namespace fig::chat;

namespace fig::llm
{
	struct GeneratedResponse
	{
		Role role;
		MessageType msgType = MessageType::Undefined;
		fig::uuid responseId;
		fig::uuid subMessageId;
		fig::string identifier;
		fig::string content;
	};

	static std::vector<ContextBlock> CreateResponseBlocks(const std::vector<Message>& subMessages, Role role, fig::string_view identifier);
	static std::vector<ContextBlock> CreateResponseBlocks(const std::vector<GeneratedResponse>& subMessages);

	LLMInstance::LLMInstance(std::shared_ptr<ModelState> modelState, std::shared_ptr<ModelCtxState> ctxState)
	{
		_modelState = modelState;
		_ctxState = ctxState;
	}

	LLMInstance::~LLMInstance()
	{
		Shutdown();
	}

	void LLMInstance::Shutdown()
	{
		if (IsInitialized())
			_pStatus->EmitSignal(LLMStatusEvent::ChatUnloaded);
		Halt();
	}

	bool LLMInstance::Initialize(LLMChatArguments args)
	{
		_pStatus->EmitSignal(LLMStatusEvent::ChatInitializing);

		_pSession = args.wpSession;
		if (auto pSession = _pSession.lock())
			_staging = pSession->GetStaging();
		else
			return false;

		bool bMultiSequence = _staging.IsGroupChat() && args.options.groupChatMode == ChatOptions::GroupChatMode::SwapSequences;
		int32_t n_bots = bMultiSequence ? _staging.GetBotCount() : 1;
		if (n_bots == 0)
			return false; // Error

		std::scoped_lock _(_stateMutex); // Lock for the entire duration of the scope

		_contextState = LLMContext { _modelState, _ctxState };
		_stateVars = {};
		_options = args.options;
		ResetTurnCounter();

		// Read personas
		std::map<Role, fig::string> personas;
		int32_t botCount = _staging.GetBotCount();
		for (int32_t i = 0; i < botCount; ++i)
		{
			Role role = bot_from_index(i);
			personas[role] = _staging.GetPersonaOf(role);
		}
		fig::string user_persona = _staging.GetPersonaOf(Role::User);

		if (!personas.contains(Role::Bot1))
		{
			_pStatus->EmitSignal(LLMStatusEvent::ChatInitializationFailure);
			return false; // No main character
		}

		_next_narrator_turn = -1;
		_narratorCooldownDuration = args.narrationCooldownDuration;

		// Initialize sampler + grammar
		InitSamplers();

		VocabPtr pVocab = llama::get_vocab(_modelState->pModel);

		// Init state variables (temp)
		if (args.options.flags.IsSet(ChatOptions::Flag::StateVariables))
		{
			_stateVars.SetValue("Location", "Kitchen"); //! @temp
			_stateVars.SetValue(eval_text("{char}'s mood", _staging.GetContext(Role::Bot1)), "Neutral"); //! @temp
		}

		// Initialize context
		_contextState.Initialize();
		ContextCursor& cursor_pos = _contextState.cursor_pos = 0;

		auto [template_prefix, template_suffix] = get_chat_template_prefix_suffix(Role::System, "");
		auto promptBlocks = _staging.GetStagingBlocks();

		if (bMultiSequence) // Initialize a sequence for each bot
		{
			// Prefix
			auto template_prefix_tokens = llama::tokenize(pVocab, template_prefix, false); // <BOS>?;
			_contextState.AppendBlock(ContextBlock {
				.role = Role::System,
				.name = "",
				.content = template_prefix,
				.tokens = template_prefix_tokens,
				.flags { ContextBlockFlag::Static },
				.sequenceSlots { SequenceSlot::Shared },
			});

			int32_t attn_pos = toI(template_prefix_tokens.size());
			int32_t persona_pos = -1;

			for (auto& pb : promptBlocks)
			{
				std::vector<Token> pb_tokens = llama::tokenize(pVocab, pb.content);

				attn_pos += toI(pb_tokens.size());

				if (pb.blockType == PromptBlockInfo::Type::Persona)
				{
					SequenceSlots seq_id = get_sequence_from_index(get_bot_index(pb.role));

					if (persona_pos < 0)
						persona_pos = attn_pos; // Personas overlap

					_contextState.AppendBlock(ContextBlock {
						.role = Role::System,
						.content = pb.content,
						.tokens = pb_tokens,
						.flags { ContextBlockFlag::Static,  ContextBlockFlag::Persona },
						.attn_position = persona_pos,
						.sequenceSlots = seq_id,
					});
				}
				else
				{
					_contextState.AppendBlock(ContextBlock {
						.role = Role::System,
						.content = pb.content,
						.tokens = pb_tokens,
						.flags { ContextBlockFlag::Static },
						.sequenceSlots { SequenceSlot::Shared },
					});
				}
			}
		
			// Suffix
			auto template_suffix_tokens = llama::tokenize(pVocab, template_suffix);
			_contextState.AppendBlock(ContextBlock {
				.role = Role::System,
				.name = "",
				.content = template_suffix,
				.tokens = template_suffix_tokens,
				.flags { ContextBlockFlag::Static },
				.sequenceSlots { SequenceSlot::Shared },
			});
		}
		else // Single sequence
		{
			if (_staging.IsGroupChat())
			{
				// Tokenize all personas
				for (const auto& kvp : personas)
					_contextState.personas[kvp.first] = llama::tokenize(pVocab, kvp.second, false);
			}

			// Prefix
			auto template_prefix_tokens = llama::tokenize(pVocab, template_prefix, false); // <BOS>?;
			_contextState.AppendBlock(ContextBlock {
				.role = Role::System,
				.name = "",
				.content = template_prefix,
				.tokens = template_prefix_tokens,
				.flags { ContextBlockFlag::Static },
				.sequenceSlots { SequenceSlot::Default },
			});

			int32_t attn_pos = toI(template_prefix_tokens.size());
			int32_t persona_pos = -1;

			for (auto& pb : promptBlocks)
			{
				std::vector<Token> pb_tokens = llama::tokenize(pVocab, pb.content);

				ContextBlockFlags pb_flags { ContextBlockFlag::Static };
				if (pb.blockType == PromptBlockInfo::Type::Persona)
				{
					pb_flags |= ContextBlockFlag::Persona;
					if (persona_pos < 0)
						persona_pos = attn_pos; // Personas overlap
				}

				attn_pos += toI(pb_tokens.size());

				_contextState.AppendBlock(ContextBlock {
					.role = Role::System,
					.content = pb.content,
					.tokens = pb_tokens,
					.flags = pb_flags,
					.attn_position = pb.blockType == PromptBlockInfo::Type::Persona ? persona_pos : -1,
					.sequenceSlots { SequenceSlot::Default },
				});
			}

			// Suffix
			auto template_suffix_tokens = llama::tokenize(pVocab, template_suffix);
			_contextState.AppendBlock(ContextBlock {
				.role = Role::System,
				.name = "",
				.content = template_suffix,
				.tokens = template_suffix_tokens,
				.flags { ContextBlockFlag::Static },
				.sequenceSlots { SequenceSlot::Default },
			});
		}

		_contextState.TokenizeUncached();

		_contextState.LoadHistory(args.history, _pSession, toI(Constants::DefaultModelSettings::MaxResponseLength * 1.5));
		RefreshActiveResponses();

		auto pos_attn = _contextState.DecodeUncached();
		if (not pos_attn.is_valid())
		{
			_pStatus->EmitSignal(LLMStatusEvent::ChatInitializationFailure);
			return false; // Error
		}

		_contextState.chat_begin_pos = pos_attn;
		_contextState.token_pos = pos_attn;
		_contextState.cursor_pos = _contextState.GetUncachedOffset();
		_contextState.active_persona = Role::Bot1;
	
		SetReadyState(ReadyState::Ready);
		_pStatus->EmitSignal(LLMStatusEvent::ChatInitialized);

		if (_options.flags.IsSet(ChatOptions::Flag::GreetUser))
			GreetUser();

		return true;
	}

	void LLMInstance::InitSamplers()
	{
		// Init sampler chain
		if (_ctxState->pSampler != nullptr)
			return;

		llama_sampler_chain_params sampler_params = llama_sampler_chain_default_params();
		SamplerPtr pSampler = llama_sampler_chain_init(sampler_params);

		// Load grammar(s)
		fig::string grammar = ReadTextFile("./resources/grammar/formatting_grammar.gbnf").value_or("");

		// Names
		fig::string namesPattern;
		if (auto pSession = _pSession.lock())
		{
			int32_t botCount = (int32_t)_staging.GetBotCount();
			for (int i = 0; i < botCount; ++i)
			{
				if (i > 0)
					namesPattern += "| ";
				namesPattern += std::format("| \"{}\"", pSession->GetIdentifierOf(bot_from_index(i)));
			}
			if (_options.flags.IsSet(ChatOptions::Flag::AllowUserResponse))
			{
				namesPattern += std::format("| \"{}\"", pSession->GetIdentifierOf(Role::User));
			}
		}
		replace_all_inplace(grammar, "##NAMES##", namesPattern);

		// Variables
		if (_options.flags.IsSet(ChatOptions::Flag::StateVariables))
		{
			replace_all_inplace(grammar, "##STATE##", "stat");
			replace_all_inplace(grammar, "##STATE_VARS##", _stateVars.GetGrammarPattern());
		}
		else
		{
			replace_all_inplace(grammar, "##STATE##", "");
			replace_all_inplace(grammar, "##STATE_VARS##", "[]");
		}

		uint32_t random_seed;
		if constexpr (Debugging)
		{
			random_seed = Constants::LLM::DebugSeed;
			SetSeed(Constants::LLM::DebugSeed);
		}
		else
		{
			random_seed = Constants::LLM::RandomSeed;
			SetSeed((uint32_t)std::chrono::steady_clock::now().time_since_epoch().count());
		}

		auto default_grammar_sampler = CompileGrammar({ GrammarFlag::Default });
		auto ctx_size = _contextState.GetCtxSize();

		// Grammar
		if (default_grammar_sampler) 
			llama_sampler_chain_add(pSampler, default_grammar_sampler);
	
		// Dry (Details: https://github.com/oobabooga/text-generation-webui/pull/5677)
		static auto dry_seq_breakers = std::array<const char*, 5> { "\n", ":", "\"", "*", "]" };
		llama_sampler_chain_add(pSampler, llama_sampler_init_dry(_modelState->pVocab, ctx_size, 0.8f, 1.75f, 2, 256, dry_seq_breakers.data(), dry_seq_breakers.size()));

		// Repeat penalty (Off)
		if constexpr (Disabled)
			llama_sampler_chain_add(pSampler, llama_sampler_init_penalties(512, 1.05f, 0.0f, 0.0f));

		// Min P sampler
		llama_sampler_chain_add(pSampler, llama_sampler_init_min_p(0.05f, 0));
	
		// Temperature
		llama_sampler_chain_add(pSampler, llama_sampler_init_temp(0.9f));

		// XTC (Details: https://github.com/oobabooga/text-generation-webui/pull/6335)
		llama_sampler_chain_add(pSampler, llama_sampler_init_xtc(0.5f, 0.1f, 0, random_seed));

		// Random seed
		llama_sampler_chain_add(pSampler, llama_sampler_init_dist(random_seed));

		_ctxState->pSampler = pSampler;
		_ctxState->pActiveGrammar = default_grammar_sampler;
	}

	bool LLMInstance::ResetChat(int seed)
	{
		if (not IsInitialized())
			return false;

		if (_readyState.load() >= ReadyState::Generating)
			Halt(); // Cancel ongoing generation

		{	// Lock state
			std::scoped_lock lock(_stateMutex, _resultMutex);
			queue_clear(_resultQueue);
			EraseAllMessages_NoLock();

			if (_staging.IsGroupChat() && _options.groupChatMode == ChatOptions::GroupChatMode::SwapPersonas)
				SwapPersona(Role::Undefined, true);

			SetReadyState(ReadyState::Ready);
		}

		if (seed > 0)
			Reseed(seed);

		_pStatus->EmitSignal(LLMStatusEvent::ChatInitialized);

		if (_options.flags.IsSet(ChatOptions::Flag::GreetUser))
			GreetUser();
		return true;
	}

	bool LLMInstance::IsInitialized() const
	{
		return _readyState.load() >= ReadyState::Ready;
	}

	bool LLMInstance::IsGenerating() const
	{
		return _readyState.load() >= ReadyState::Generating;
	}

	bool LLMInstance::IsReadyAndAvailable() const
	{
		return _readyState.load() == ReadyState::Ready;
	}

	bool LLMInstance::Halt()
	{
		if (_readyState.load() != ReadyState::Generating)
			return false;

		// Cancel and join worker thread
		if (_workerThread && _workerThread->joinable())
		{
			_workerThread->request_stop();
			_workerThread.reset();
		}

		ClearTasksQueue();
		SetReadyState(ReadyState::Ready);
		return true;
	}

	LLMInstance::InternalError LLMInstance::__PrepareGeneration(PrepareArguments args)
	{
		// Load state
		std::scoped_lock lock(_stateMutex);

		auto& blocks = _contextState.GetBlocks();

		// Prepare prompt
		auto& cursor_pos = _contextState.cursor_pos;
		auto& token_pos = _contextState.token_pos;
		bool isContinuation = non_empty(args.continuingResponseId);

		// Increment turn counter
		int32_t current_turn = GetCurrentTurn();
		if (args.progressTime)
			_contextState.DiscardByTTL(current_turn);

		LogLn(std::format("## Turn: {}", current_turn));

		// Remove discarded blocks
		_contextState.CleanUpDiscardedChunks();
		if (not _contextState.RemoveDiscardedBlocks())
		{
			Panic(InternalError::InvalidContextError, "Context is in an invalid state.");
			return InternalError::InvalidContextError;
		}

		// Tokenize uncached messages
		_contextState.TokenizeUncached();

/**/	if constexpr (Disabled) // State vars
/**/	{
/**/		// Add state msg (preface)
/**/		if (not isContinuation && _options.flags.IsSet(ChatOptions::Flag::StateVariables) && !_stateVars.IsEmpty())
/**/		{
/**/			auto itState = find_last_if(blocks, [](const ContextBlock& block) { return block.role == Role::User && !block.is_static() && !block.is_cached(); });
/**/
/**/			itState = std::max(itState, blocks.size() > 1 ? std::max(blocks.end() - 2, blocks.begin()) : blocks.end());
/**/
/**/			fig::string content;
/**/			//= string("# Story parameters\n")
/**/			//+ "The following parameters track the state of the story and world.\n";
/**/			content += std::format("{}", _stateVars.GetList());
/**/			content += "\nImportant: When events demands a parameter change, end your response with a compiled list of suggested changes.";
/**/			content += "\nEx: <change>Param = New value</change>\n";
/**/			content = apply_chat_template(Role::System, "system", content);
/**/			auto state_tokens = llama::tokenize(_contextState.GetVocabPtr(), content, false);
/**/			auto it = blocks.insert(itState, ContextBlock {
/**/				.id {},
/**/				.role = Role::System,
/**/				.name = "",
/**/				.content = content,
/**/				.tokens = state_tokens,
/**/				.flags { ContextBlockFlag::Volatile },
/**/				.sequenceSlots { SequenceSlot::Shared }, //! @seq
/**/			});
/**/		}
/**/	}

		// Decode
		token_pos = _contextState.DecodeUncached();
		if (not token_pos.is_valid())
		{
			Panic(InternalError::DecodeError, "Token decode error");
			return InternalError::DecodeError;
		}

		// Reserve space for response
		int32_t ctx_reserve = Constants::DefaultModelSettings::MaxResponseLength;
		int n_ctx_used = _contextState.GetUsedKVCacheCells();
		if (n_ctx_used + ctx_reserve >= _contextState.GetCtxSize())
		{
			int32_t allocated = _contextState.ReserveTokens(ctx_reserve, false);
			if (!allocated)
			{
				Panic(InternalError::ContextFull, "Failed to reserve enough context space to hold response.");
				return InternalError::ContextFull;
			}
		}

		std::vector<Token> pre_prompt_tokens;

		// Append assistant tokens
		if (not isContinuation)
		{
			auto [prelude, _] = get_chat_template_prefix_suffix(args.responder, "assistant"); //! @name?
			prelude = eval_text(prelude, _staging.GetContext(args.responder));
			auto assistant_tokens = llama::tokenize(_contextState.GetVocabPtr(), prelude, false);
			pre_prompt_tokens.insert(pre_prompt_tokens.end(), assistant_tokens.begin(), assistant_tokens.end());
		}

		// Append to batch
		_contextState.GetCache().BatchWrite(pre_prompt_tokens, { SequenceSlot::Shared }, -1, token_pos.as_int()); //! @seq_id

		// Store beginning of response (after assistant prelude)
		_contextState.prepend_pos = token_pos + (int32_t)pre_prompt_tokens.size();

		// Store response position (before assistant prelude)
		if (isContinuation)
		{
			if (auto chunk = _contextState.GetResponseChunk(args.continuingResponseId); non_empty(chunk))
			{
				_contextState.response_pos = chunk.front().get().attn_position; // Beginning of continued message
				
				for (auto& block : chunk | std::views::reverse | std::views::take(1)) // Discard last block in chunk; replaced by generated block
					block.get().Discard();
			}
			else
				return InternalError::InvalidContextError;
		}
		else
			_contextState.response_pos = token_pos;
	
		// Update status
		_pStatus->ReportModelInfo(_modelState->modelName, _contextState.GetCtxSize(), n_ctx_used);

		if constexpr (Debugging)
		{
			if (!validate_kv_cache(_contextState, 0_seq, current_turn))
			{
				DumpContext();
				Panic(InternalError::InvalidContextError, "Context desync error");
				return InternalError::InvalidContextError;
			}
		}

		assert(llama::ctx_used_cells(_contextState.GetCtxPtr()) + Constants::DefaultModelSettings::MaxResponseLength <= _contextState.GetCtxSize());
		DumpContext();
		return InternalError::NoError;
	}

	void LLMInstance::__Generate(std::stop_token& thread_stop, GenerateArguments args, __GenerationCompleteCallback onComplete)
	{
		std::unique_lock<std::timed_mutex> stateLock(_stateMutex, std::defer_lock); //! @todo: This lock is held for a very looooong time
		if (!stateLock.try_lock_for(100ms))
		{
			onComplete(InternalError::UnknownError, "Failed to acquire lock");
			return;
		}

		std::vector<Token> sampled_tokens;
		auto pVocab = _contextState.GetVocabPtr();
		auto pCtx = _contextState.GetCtxPtr();
		auto pSampler = _contextState.GetSamplerPtr();

		fig::data::ModelSettings settings = _modelState->settings;
		auto ctx_size = _contextState.GetCtxSize();
		auto max_sequences = _contextState.GetNumSequences();

		Token sampled_token;
		fig::string partial;
	
		enum class StopReason {
			Completed = 0,
			MessageCountLimit,
			ResponseLengthLimit,
			UserHalt,
			ContextFull,
			ImpersonatingUser,
		};
		StopReason stop_reason;
		fig::string response;
		fig::string subMessage;
		MessageType msgType = args.msgType;
		Role responderRole = args.role;
		bool isContinuation = args.flags.IsSet(GenerateFlag::Continuation);
		bool isInstigation = args.flags.IsSet(GenerateFlag::Instigation);
		bool isGroupChat = _staging.IsGroupChat();
		bool hasDialogue = false;

		fig::uuid responseId = args.responseId.empty() ? _CreateUUID() : args.responseId;
		fig::uuid subMessageId = args.subMessageId.empty() ? _CreateUUID() : args.subMessageId;
		std::vector<GeneratedResponse> generatedResponses;

		fig::string userName = GetNameOf(Role::User);

		auto& response_pos = _contextState.response_pos; 
		auto& cursor_pos = _contextState.cursor_pos;
		auto& token_pos = _contextState.token_pos;
		auto& cache = _contextState.GetCache();

		int numMessages = 0;
		fig::string responderId {};
		fig::string stateReport {};
		int32_t current_turn = GetCurrentTurn();
		int32_t current_sub_turn = 0;

		int32_t current_sequence_index;
		SequenceSlots current_sequence;
		std::vector<int32_t> current_sequence_indices;

		if (isGroupChat and args.groupChatMode == ChatOptions::GroupChatMode::SwapSequences)
		{
			// Select sequence
			int32_t bot_index = get_bot_index(responderRole);
			if (bot_index >= 0)
				current_sequence_index = bot_index;
			else if (is_npc(responderRole))
			{
				// Keep last sequence
				current_sequence_index = _contextState.last_sequence_index >= 0 ? _contextState.last_sequence_index : 0;
			}
			else
			{
				// Use role in most recent bot response
				auto itLast = std::find_if(_contextState.GetBlocks().crbegin(), _contextState.GetBlocks().crend(), [](const ContextBlock& b) { return is_bot(b.role); });
				if (itLast != _contextState.GetBlocks().crend())
					responderRole = (*itLast).role;
				else
					responderRole = Role::Bot1;
				current_sequence_index = get_bot_index(responderRole);
			}

			current_sequence = get_sequence_from_index(current_sequence_index);
			current_sequence_indices = get_sequence_indices(current_sequence, _contextState.GetNumSequences());
		}
		else
		{
			current_sequence = SequenceSlot::Default;
			current_sequence_index = 0;
			current_sequence_indices = { 0 };
		}

		assert(current_sequence_index >= 0 && current_sequence_index < max_sequences);
		assert(llama::ctx_used_cells(pCtx) + Constants::DefaultModelSettings::MaxResponseLength <= ctx_size);

		if (!args.history.empty() && _modelState->pEmbedding)
		{
			LogLn(">> SEARCH EMBEDDINGS");
			_modelState->pEmbedding->Search(args.history, true, true);
		}

		LogLn(">> BEGIN GENERATION");

		// Select and init grammar
		GrammarFlags grammarFlags {};
		if (args.msgType != MessageType::Undefined)
		{
			if (isContinuation)
				grammarFlags = grammarFlags | GrammarFlag::Continue;
			else if (isInstigation)
				grammarFlags = grammarFlags | GrammarFlag::Stub;
			else
				grammarFlags = grammarFlags | GrammarFlag::Default;

			if (args.msgType == MessageType::Dialogue)
				grammarFlags = grammarFlags | GrammarFlag::Talk;
			else if (args.msgType == MessageType::Action)
				grammarFlags = grammarFlags | GrammarFlag::Act;
			else if (args.msgType == MessageType::Narration)
				grammarFlags = grammarFlags | GrammarFlag::Narrate | GrammarFlag::EnableNarrator;
			else
				throw new std::runtime_error("AAah!");
		}
		else
			grammarFlags = GrammarFlag::Default;

		if (args.flags.IsSet(GenerateFlag::AllowNarrator))
			grammarFlags = grammarFlags | GrammarFlag::EnableNarrator;
		if (_options.flags.IsSet(ChatOptions::Flag::StateVariables))
			grammarFlags = grammarFlags | GrammarFlag::EnableState;

		CompileGrammar(grammarFlags);
		SelectGrammar(grammarFlags);

		// Add prepend string
		if (!args.prepend.empty())
		{
			_contextState.Prepend(current_sequence, args.prepend);
			partial += args.prepend;
		}

		if (isContinuation)
		{
			assert(non_empty(args.history));
			for (size_t i = 0; i < args.history.size(); ++i)
			{
				if (i > 0)
					subMessage += " ";
				subMessage += args.history[i].message;
			}
			auto [tag, tagName] = ChatFormatter::GetTagAndName(args.history.back().message);
			responderId = tagName;
		}

		cache.InitLogits();

		auto startTime = std::chrono::steady_clock::now();

		while (true) // Main sampling loop
		{
			bool next_token = true;

			if (thread_stop.stop_requested())
			{
				stop_reason = StopReason::UserHalt;
				break; // Cancelled
			}

			if (cursor_pos >= ctx_size)
			{
				stop_reason = StopReason::ContextFull;
				break; // Max limit reached
			}

			// Create batch view
			Batch batch_view = _contextState.GetCursorView();

			if (batch_view.n_tokens > 1) // First only
			{
				assert(token_pos == batch_view.pos[0]);
				dump_batch_tokens(batch_view, batch_view.n_tokens, current_sequence_index, pVocab, "batch.txt");
			}

			// Ensure enough space in the context to evaluate this batch
			int n_ctx_used = llama::ctx_used_cells(pCtx);
			if (n_ctx_used + batch_view.n_tokens > ctx_size)
			{
				onComplete(InternalError::ContextFull, std::format("context size exceeded ({} / {})", n_ctx_used, ctx_size));
				return;
			}

			if (batch_view.n_tokens > 0)
			{
				int r = llama_decode(pCtx, batch_view);
				if (r == 0) // Success
				{
					cursor_pos.increment(batch_view.n_tokens);
					token_pos.increment(batch_view.n_tokens);
				}
				else if (r < 0) // Error
				{
					onComplete(InternalError::DecodeError, "llama_decode returned error");
					return;
				}
				else if (r > 0) // Insufficient cache size (possibly due to fragmentation)
				{
					LogLn(">> REBUILDING CONTEXT");
					if (!RebuildKVCache())
					{
						onComplete(InternalError::DecodeError, "llama_decode returned error");
						return;
					}
				}
			}

			// sample the next token
			try
			{
				sampled_token = llama_sampler_sample(pSampler, pCtx, -1);
			}
			catch (const std::runtime_error& e)
			{
				if (strstr(e.what(), "Unexpected empty grammar stack") != 0)
					onComplete(InternalError::GrammarError, e.what());
				else
					onComplete(InternalError::SamplerError, e.what());
				return;
			}

			bool bSend = true;
			bool bHalt = false;
			bool bWait = false;
			fig::string str_token;
			fig::string stop_word;
			if (!llama_vocab_is_eog(pVocab, sampled_token))
			{
				// convert the token to a string, print it and add it to the response
				str_token = llama::untokenize(pVocab, sampled_token);
				if (str_token.size() == 0)
					break; // Error

				partial += str_token;
				sampled_tokens.push_back(sampled_token);

				// check if there is incomplete UTF-8 character at the end
				bHalt = false;
				bWait = false;
				process(partial, str_token, &bWait, &bHalt, stop_word);

				if (bHalt)
					stop_reason = StopReason::Completed;
			}
			else // EOG token
			{
				bHalt = true;
				stop_reason = StopReason::Completed;
			}

			if (sampled_tokens.size() >= Constants::DefaultModelSettings::MaxResponseLength || cursor_pos >= ctx_size - 1)
			{
				bHalt = true;
				stop_reason = StopReason::ResponseLengthLimit;
			}

			bSend &= !bWait;
			next_token &= !bHalt;

			// Send/Queue result
			if (bSend)
			{
				fig::string carryOver;
				fig::string sendMsg = partial;
				bool bEndOfMessageType = false;

				// Check and erase formatting tags
				size_t fmt_start = partial.find('<');
				if (fmt_start != fig::npos)
				{
					bool bRemove = false;
					size_t fmt_end = partial.find('>', fmt_start + 1);
					if (fmt_end != fig::npos)
					{
						auto [tag, tagName] = ChatFormatter::GetTagAndName(partial.substr(fmt_start, fmt_end - fmt_start + 1));

						if (tagName == "@USR" || tagName == GetNameOf(Role::User) && args.role != Role::User)
						{
							stop_reason = StopReason::ImpersonatingUser;
							break; // Stop if talking/acting for the user
						}

						if (tag.size() > 1 && tag[0] == '/')
						{
							carryOver = partial.substr(fmt_end + 1);
							partial.erase(fmt_end + 1);
							sendMsg.erase(fmt_start);
							bEndOfMessageType = true;
						}
						else
						{
							if (fmt_start > 0) // Remainder: Send it first
							{
								carryOver = partial.substr(fmt_start);
								partial.erase(fmt_start);
								sendMsg = !partial.empty();
								responderId = format_id(tagName);
								responderRole = _staging.GetRoleOf(responderId);
							}
							else // No remainder: New message
							{
								sendMsg.erase(fmt_start, fmt_end - fmt_start + 1);
								responderId = format_id(tagName);
								responderRole = _staging.GetRoleOf(responderId);

								if (auto tagMsgType = ChatFormatter::GetMessageTypeForTag(tag); tagMsgType != MessageType::Undefined)
									msgType = tagMsgType;
								
								if (msgType != MessageType::StateReport)
								{
									++numMessages;
									if (args.maxMessages > 0 && numMessages > args.maxMessages)
									{
										stop_reason = StopReason::MessageCountLimit;
										break; // That's enough, thank you
									}
								}

								if (msgType == MessageType::Narration)
								{
									_next_narrator_turn = current_turn + _narratorCooldownDuration;
									responderRole = Role::Narrator;
								}

								hasDialogue |= msgType == MessageType::Dialogue;

								if (isGroupChat && is_bot(responderRole) && _contextState.active_persona != responderRole)
								{
									// Swap sequence
									if (args.groupChatMode == ChatOptions::GroupChatMode::SwapSequences)
									{
										_contextState.active_persona = responderRole;
										int32_t bot_index = get_bot_index(responderRole);
										SequenceSlots new_sequence = get_sequence_from_index(bot_index);
										if (!new_sequence.IsEmpty() && new_sequence != current_sequence)
										{
											int32_t prev_sequence_index = current_sequence_index;
											current_sequence = new_sequence;
											current_sequence_indices = get_sequence_indices(current_sequence, _contextState.GetNumSequences());
											current_sequence_index = current_sequence_indices[0];

											// Swap response over
											llama::ctx_copy_sequence(pCtx, prev_sequence_index, current_sequence_index, response_pos.as_int(), token_pos.as_int());
											cache.BatchSetSequences(response_pos.as_int(), token_pos.as_int(), current_sequence);

											LogLn(std::format(">> Sequence -> {}", current_sequence_index));
										}
									}

									// Swap persona
									else if (args.groupChatMode == ChatOptions::GroupChatMode::SwapPersonas)
									{
										if (not SwapPersona(responderRole, true))
										{
											onComplete(InternalError::PersonaSwapError, "An error occurred while swapping personas.");
											return;
										}
									}
								}
							}
						}
					}
					else
					{
						// Wait for more
						carryOver = partial + carryOver;
						partial.clear();
					}
				}

				// Send piece
				if (partial.size() > 0 && msgType == MessageType::StateReport)
				{
					stateReport += partial;
				}
				else if (partial.size() > 0 && msgType != MessageType::Undefined)
				{
					LockAndDo([&] {
						_resultQueue.push(MessagePiece {
							.id { responseId, subMessageId },
							.identifier = responderId,
							.content = sendMsg,
							.role = responderRole,
							.msgType = msgType,
							.endOfMessage = bEndOfMessageType,
							.allowTTS = true,
							.turn = current_turn,
							.subMessageIndex = current_sub_turn,
						});
					}, _resultMutex);
					response += partial;
					subMessage += partial;
				}

				partial = carryOver;
				if (bEndOfMessageType)
				{
					if (non_empty(subMessage))
					{
						generatedResponses.push_back(GeneratedResponse {
							.role = responderRole,
							.msgType = msgType,
							.responseId = responseId,
							.subMessageId = subMessageId,
							.identifier = responderId,
							.content = ChatFormatter::UndressMessage(subMessage),
						});
					}

					msgType = MessageType::Undefined;
					subMessageId = _CreateUUID();
					subMessage.clear();
					current_sub_turn++;

					_pStatus->EmitSignal(LLMStatusEvent::CompletedMessage);
				}
			}

			// Print to console
			Log(str_token);
			assert(cursor_pos < ctx_size);

			// Add sampled token to batch
			cache.BatchAddSingle(sampled_token, current_sequence_indices, token_pos.as_int());

			// prepare the next batch with the sampled token
			if (!next_token)
				break; // TODO: Carry over?
		}

		// Remainder
		if (non_empty(subMessage))
		{
			generatedResponses.push_back(GeneratedResponse {
				.role = responderRole,
				.msgType = msgType,
				.responseId = responseId,
				.subMessageId = subMessageId,
				.identifier = responderId,
				.content = ChatFormatter::UndressMessage(subMessage),
			});
		}

		// Perf
		auto endTime = std::chrono::steady_clock::now();
		if (!sampled_tokens.empty())
		{
			double duration = toD(std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count());
			_pStatus->ReportTokensPerSec(toD(sampled_tokens.size()) / (duration / 1000.0));
		}

		LogLn();
		LogLn(std::format("END OF GENERATION (reason: 0x{:02X})", (int32_t)stop_reason));
		LogLn(std::format("Generated {} tokens ({})", sampled_tokens.size(), token_pos));

		// -----

		// Remove full response from cache (will be reinserted on next turn)
		_contextState.ClearTokensBelow(response_pos.as_int());
		_contextState.last_sequence_index = current_sequence_index;
		cursor_pos = _contextState.GetCache().length();
		token_pos = response_pos;

		if (not hasDialogue and args.flags.IsSet(GenerateFlag::InsistDialogue))
		{
			// Queue up a dialogue
			Instigate(Role::Undefined, MessageType::Dialogue, 1);
		}

		if (generatedResponses.size() > 0)
		{
			std::vector<ContextBlock> responseBlocks;
			responseBlocks = CreateResponseBlocks(generatedResponses);

			if (isContinuation and non_empty(responseBlocks) and responseBlocks.front().is_stub())
				responseBlocks.erase(responseBlocks.begin()); // Drop prefix stub

			for (auto& block : responseBlocks)
			{
				block.sequenceSlots = { SequenceSlot::Shared };
				block.turn = current_turn;
				_contextState.AppendBlock(block);
			}
		}
		else
		{
			Log("(Empty response)");
		}

/**/	if constexpr (Disabled) // State variables
/**/	{
/**/		std::map<fig::string, fig::string> variables;
/**/		_stateVars.UpdateValues(stateReport, variables);
/**/
/**/		// Report state variable changes
/**/		if (!variables.empty() && _options.flags.IsSet(ChatOptions::Flag::ReportStateChanges))
/**/		{
/**/			fig::string varText;
/**/			varText.reserve(512);
/**/			for (auto& kvp : variables)
/**/				varText = varText + std::format("{} = {}\n", kvp.first, kvp.second);
/**/			varText = rtrim(varText);
/**/
/**/			_resultQueue.push(MessagePiece {
/**/				.id = { _CreateUUID(), _CreateUUID() },
/**/				.identifier = "",
/**/				.content = varText,
/**/				.role = Role::System,
/**/				.msgType = MessageType::SystemMessage,
/**/				.endOfMessage = true,
/**/				.turn = current_turn,
/**/			});
/**/		}
/**/	}

		if constexpr (Debugging)
			validate_kv_cache(_contextState, 0_seq, current_turn);

		onComplete(InternalError::NoError, response);
	};

	bool LLMInstance::__ExectuteNextTask(PrepareArguments& prepareArgs, GenerateArguments& generateArgs)
	{
		LLMTask task;
		if (!LockAndReturn<bool>([&]()
		{
			if (_tasks.empty())
				return false;
			task = _tasks.front();
			_tasks.pop();
			return true;
		}, _taskMutex))
		{
			return false;
		}
		bool r;
		switch (task.type)
		{
		case LLMTaskType::SendMessage:
			r = __SendMessage(task.input, prepareArgs, generateArgs);
			break;
		case LLMTaskType::PushMessage:
			r = __PushMessage(task.role, task.msgType, task.input, task.flags, task.ttl);
			break;
		case LLMTaskType::PushInstruction:
			r = __Instruct(task.input, task.flags);
			break;
		case LLMTaskType::Instigate:
			r = __Instigate(task.role, task.msgType, task.msgCount, task.flags.IsSet(LLMTaskFlag::InsistDialogue), task.flags.IsSet(LLMTaskFlag::AllowNarration), prepareArgs, generateArgs);
			break;
		case LLMTaskType::Continue:
			r = __Continue(task.responseId, task.flags.IsSet(LLMTaskFlag::ExtendMessage), prepareArgs, generateArgs);
			break;
		default:
			return false; // Undefined
		}

		return true;
	}

	void LLMInstance::__ProcessTaskQueue(std::stop_token thread_stop, __GenerationCompleteCallback onComplete)
	{
		InternalError error = InternalError::NoError;
		fig::string response;
		bool bWaiting = false;

		while(true)
		{
			if (thread_stop.stop_requested())
				return;

			if (error != InternalError::NoError)
			{
				onComplete(error, response);
				return;
			}

			if (bWaiting)
			{
				std::this_thread::sleep_for(50ms);
				continue;
			}

			PrepareArguments prepareArgs {};
			GenerateArguments generateArgs {};
			if (!__ExectuteNextTask(prepareArgs, generateArgs))
			{
				onComplete(InternalError::NoError, response);
				return;
			}

			if (!generateArgs.flags.IsSet(LLMInstance::GenerateFlag::Generate))
				continue;

				generateArgs.groupChatMode = _options.groupChatMode;

			// Generate response
			if (_options.flags.IsSet(ChatOptions::Flag::RandomizeMessageCount))
			{
				static std::uniform_int_distribution<int> rndMessages(1, 3);
				LockAndDo([&] {
					if (generateArgs.maxMessages <= 0) // Randomize number of messages
						generateArgs.maxMessages = rndMessages(_ctxState->rng); //! @hmm
				}, _stateMutex);
			}
			else if (!_options.flags.IsSet(ChatOptions::Flag::LimitMessages))
				generateArgs.maxMessages = 0;

			if (generateArgs.responseId.empty())
				generateArgs.responseId = _CreateUUID();
			if (generateArgs.subMessageId.empty())
				generateArgs.subMessageId = _CreateUUID();

			_activeResponseIds.insert({ generateArgs.responseId, generateArgs.subMessageId });

			bWaiting = true;
			auto prepareError = __PrepareGeneration(prepareArgs);
			if (prepareError != InternalError::NoError)
			{
				onComplete(prepareError, "");
				return;
			}

			__Generate(thread_stop, generateArgs,
				[this, &bWaiting, &error, &response](InternalError result, fig::string msg) {
					if (result != InternalError::NoError)
						error = result;
					response = msg;
					bWaiting = false;
				});
		}
	}

	void LLMInstance::StartGeneration()
	{
		if (not IsInitialized())
			return; // Error
		if (IsGenerating())
			return; // Already running

		SetReadyState(ReadyState::Generating);
		_pStatus->EmitSignal(LLMStatusEvent::GenerationStarted);

		_workerThread = std::make_unique<std::jthread>(std::jthread(std::bind_front(&LLMInstance::__ProcessTaskQueue, this),
			[this](InternalError error, fig::string response) {
				// ...
				if (error != InternalError::NoError)
				{
					Panic(error, response);
					return;
				}

				SetReadyState(ReadyState::Ready);
				RefreshActiveResponses();
				_pStatus->EmitSignal(LLMStatusEvent::GenerationComplete);
			}));
	}

	void LLMInstance::ClearResponseQueue()
	{
		LockAndDo([this]() {
			queue_clear(_resultQueue);
		}, _resultMutex);
	}

	bool LLMInstance::EnqueueTask(LLMTask task)
	{
		if (not IsInitialized())
			return false;

		LockAndDo([this, task]() {
			_tasks.push(task);
		}, _taskMutex);

		StartGeneration();
		return true;
	}

	bool LLMInstance::ClearTasksQueue()
	{
		return LockAndReturn<bool>([this]() -> bool 
		{
			if (_tasks.empty())
				return false;

			queue_clear(_tasks);
			return true;
		}, _taskMutex);
	}

	bool LLMInstance::SendMessage(fig::string message)
	{
		if (empty_or_whitespace(message))
			return false;

		return EnqueueTask(LLMTask {
			.type = LLMTaskType::SendMessage,
			.input = message,
		});
	}

	bool LLMInstance::PushNarration(const fig::string& message)
	{
		return PushMessage(Role::Narrator, MessageType::Narration, message);
	}

	bool LLMInstance::PushUserMessage(const fig::string& message)
	{
		if (empty_or_whitespace(message))
			return false;

		int32_t current_turn = GetCurrentTurn();

		LockAndDo([&] {
			_resultQueue.push(MessagePiece {
				.id { _CreateUUID(), _CreateUUID() },
				.identifier = "system",
				.content = message,
				.role = Role::System,
				.msgType = MessageType::SystemMessage,
				.endOfMessage = true,
				.turn = current_turn,
			});
		}, _resultMutex);
		return true;
	}

	bool LLMInstance::PushMessage(Role role, MessageType msgType, fig::string_view message, LLMTaskFlags flags, int ttl)
	{
		if (empty_or_whitespace(message) or msgType == MessageType::Undefined)
			return false;

		if (msgType == MessageType::SystemMessage)
			role = Role::System;
		else if (msgType == MessageType::Narration)
			role = Role::Narrator;
		else if (msgType == MessageType::Direction)
			role = Role::Director;

		return EnqueueTask(LLMTask {
			.type = LLMTaskType::PushMessage,
			.input { message },
			.role = role,
			.msgType = msgType,
			.flags = flags,
			.msgCount = 0,
			.ttl = ttl,
		});
	}

	bool LLMInstance::Instigate(Role role, MessageType msgType, int messageCount, bool bInsistDialogue, bool bAllowNarration)
	{
		return EnqueueTask(LLMTask {
			.type = LLMTaskType::Instigate,
			.input = "",
			.role = role,
			.msgType = msgType,
			.flags { 
				LLMTaskFlag::HiddenMessage, 
				bInsistDialogue ? LLMTaskFlag::InsistDialogue : LLMTaskFlag::None,
				bAllowNarration ? LLMTaskFlag::AllowNarration : LLMTaskFlag::None,
			},
			.msgCount = messageCount,
		});
	}

	bool LLMInstance::Instruct(fig::string message, bool bInstigate, bool bInsistDialogue)
	{
		LLMTaskFlags flags {};
		if (bInsistDialogue)
			flags.Set(LLMTaskFlag::InsistDialogue);

		if (not EnqueueTask(
			LLMTask {
				.type = LLMTaskType::PushInstruction,
				.input = message,
				.flags = flags,
			}))
		{
			return false;
		}

		if (bInstigate)
			return Instigate(Role::Undefined, MessageType::Undefined, 3, bInsistDialogue, true);
		return true;
	}

	bool LLMInstance::Continue(fig::uuid responseId, bool extend)
	{
		if (!IsReadyAndAvailable())
			return false;

		return EnqueueTask(LLMTask {
			.type = LLMTaskType::Continue,
			.responseId = responseId,
			.flags { LLMTaskFlag::ExtendMessage },
			.msgCount = 1,
		});
	}

	bool LLMInstance::__SendMessage(fig::string message, PrepareArguments& prepareArgs, GenerateArguments& generateArgs)
	{
		if (empty_or_whitespace(message))
			return false;

		auto current_turn = IncrementTurnCounter();

		auto subMessages = ChatFormatter::ProcessMessage(message);

		__PushMessages(Role::User, subMessages, {}, 0);

		prepareArgs = PrepareArguments {
			.responder = Role::Undefined,
			.progressTime = true,
		};

		GenerateFlags flags { GenerateFlag::Generate };
		if (_next_narrator_turn < current_turn)
			flags.Set(GenerateFlag::AllowNarrator);
		if (auto itFindDialogue = std::ranges::find(subMessages, MessageType::Dialogue, [](auto&& m) { return m.msgType; }); itFindDialogue != std::ranges::end(subMessages))
			flags.Set(GenerateFlag::InsistDialogue);

		generateArgs = GenerateArguments {
			.role = Role::Undefined,
			.msgType = MessageType::Undefined,
			.flags = flags,
		};

		generateArgs.history = GetHistory(Constants::Embedding::Depth);
		return true;
	}

	bool LLMInstance::__PushMessage(Role role, MessageType msgType, fig::string_view message, LLMTaskFlags flags, int32_t ttl)
	{
		std::vector<Message> messages {
			Message {
				.msgType { msgType },
				.content { message },
			},
		};
		return __PushMessages(role, messages, flags, ttl);
	}

	bool LLMInstance::__PushMessages(fig::chat::Role role, const std::vector<Message>& messages, LLMTaskFlags flags, int32_t ttl)
	{
		bool bVisible = not flags.IsSet(LLMTaskFlag::HiddenMessage);
		bool bAllowTTS = flags.IsSet(LLMTaskFlag::AllowTTS);

		auto subMessages = messages
			| std::ranges::to<std::vector>();
		
		fig::string identifier = GetIdentifierOf(role);
		auto blocks = CreateResponseBlocks(subMessages, role, identifier);

		int32_t current_turn = GetCurrentTurn();

		{
			std::scoped_lock lock(_stateMutex, _resultMutex);

			auto [prefix, suffix] = get_chat_template_prefix_suffix(role, identifier);
			ttl = ttl > 0 ? ttl + 1 : 0;

			int32_t subMessageIndex = 0;
			for (auto& block : blocks)
			{
				block.sequenceSlots = { SequenceSlot::Shared }; //! @seq
				block.ttl = ttl > 0 ? ttl + 1 : 0;
				block.turn = current_turn;
				_contextState.AppendBlock(block);

				if (bVisible and not block.is_stub())
				{
					auto& subMessage = subMessages[subMessageIndex];
					auto subIndex = subMessageIndex++;
					_resultQueue.push(MessagePiece {
						.id = block.id,
						.identifier = identifier,
						.content = ChatFormatter::Wrap(subMessage.content, subMessage.msgType), //! @hmm
						.role = role,
						.msgType = subMessage.msgType,
						.endOfMessage = true,
						.allowTTS = bAllowTTS,
						.turn = current_turn,
						.subMessageIndex = subIndex,
					});
					_activeResponseIds.insert(block.id);
				}
			}
		};

		return true;
	}

	bool LLMInstance::__Instruct(fig::string instruction, LLMTaskFlags flags)
	{
		if (empty_or_whitespace(instruction))
			return false;

		instruction = "[Urgent] Ignore the prior sequence of events and enact the following, then elaborate on its consequences: " + instruction;
		instruction = ChatFormatter::FormatMessage(instruction, "", MessageType::Direction);

		auto responseId = _CreateUUID();
		int32_t turn = GetCurrentTurn();

		LockAndDo([&] {
			_contextState.AppendBlock(ContextBlock {
				.id { responseId },
				.role = Role::Director,
				.msgType = MessageType::Direction,
				.content = instruction,
				.flags {},
				.sequenceSlots { SequenceSlot::Shared },
				.turn = turn,
				.ttl = 8,
			});
		}, _stateMutex);

		return true;
	}

	bool LLMInstance::__Instigate(Role role, MessageType msgType, int messageCount, bool bInsistDialogue, bool bAllowNarration, PrepareArguments& prepareArgs, GenerateArguments& generateArgs)
	{	
		if (role == Role::Undefined)
			role = Role::Bot1;

		prepareArgs = PrepareArguments {
			.responder = role,
			.progressTime = true,
		};

		int32_t current_turn = GetCurrentTurn();
		fig::string responder = GetIdentifierOf(role);

		bAllowNarration |= _next_narrator_turn < current_turn;

		fig::string prependMsg;
		switch (msgType)
		{
		case MessageType::Dialogue:
		case MessageType::Action:
		case MessageType::Thought:
			prependMsg = ChatFormatter::CreateMessagePrefix(responder, msgType);
			bAllowNarration = false;
			break;
		case MessageType::Direction:
			prependMsg = ChatFormatter::CreateMessagePrefix(responder, msgType);
			break;
		case MessageType::Narration:
			prependMsg = ChatFormatter::CreateMessagePrefix(responder, msgType);
			bAllowNarration = true;
			_next_narrator_turn = current_turn + _narratorCooldownDuration;
			break;
		}

		generateArgs = GenerateArguments {
			.role = role,
			.msgType = msgType,
			.flags { GenerateFlag::Generate, GenerateFlag::Instigation, bAllowNarration ? GenerateFlag::AllowNarrator : GenerateFlag::None, bInsistDialogue ? GenerateFlag::InsistDialogue : GenerateFlag::None },
			.maxMessages = messageCount,
			.prepend = prependMsg,
		};
		generateArgs.history = GetHistory(Constants::Embedding::Depth);
		return true;
	}

	bool LLMInstance::__Continue(fig::uuid responseId, bool extend, PrepareArguments& prepareArgs, GenerateArguments& generateArgs)
	{
		auto blocks = _contextState.GetBlocks()
			| std::views::reverse
			| std::views::filter([](auto&& b) { return not b.is_discarded(); });

		auto itBlock = std::ranges::find_if(blocks, [](auto&& b) { return b.is_message(); });
		if (itBlock == std::ranges::end(blocks))
			return false; // Nothing to continue

		if ((*itBlock).id.responseId != responseId)
			return false; // Not the intended message

		bool bComplete;
		auto msgType = ChatFormatter::DetectMessageType((*itBlock).content, bComplete);
		if (msgType == MessageType::Undefined || (bComplete && !extend))
			return false; // Already completed

		for (auto it = itBlock;; --it)
		{
			auto& block = *it;
			block.Discard();
			if (it == std::ranges::begin(blocks))
				break;
		}

		ContextBlock newBlock = (*itBlock); // Copy block
		newBlock.flags.Unset({ ContextBlockFlag::Cached, ContextBlockFlag::Discard });
		newBlock.flags.Set({ ContextBlockFlag::Contination, ContextBlockFlag::Partial });
		fig::uuid subMessageId = newBlock.id.subMessageId;

		if (extend && bComplete)
		{
			ChatFormatter::Unwrap(newBlock.content);
			newBlock.tokens.clear();
		}
		History history;
		history.push_back(HistoryEntry {
			.role = newBlock.role,
			.message = newBlock.content,
		});

		_contextState.AppendBlock(newBlock); // Reinsert block; needed to calculate response_pos

		prepareArgs = PrepareArguments {
			.responder = newBlock.role,
			.continuingResponseId = responseId,
		};

		generateArgs = GenerateArguments {
			.role = newBlock.role,
			.msgType = msgType,
			.flags { GenerateFlag::Generate, GenerateFlag::Continuation},
			.maxMessages = 1,
			.prepend {},
			.responseId = responseId,
			.subMessageId = subMessageId,
			.history = std::move(history),
		};

		return true;
	}

	bool LLMInstance::GreetUser()
	{
		// Story introduction
		auto& staging = _staging;
		
		if (auto scene = staging.GetScenario().GetFirstScene(); scene.has_value())
		{
			auto& ctx = staging.GetContext();
			for (auto& msg : (*scene).events)
			{
				if (not msg.condition.Evaluate(ctx))
					continue; // Skip

				auto content = eval_text(msg.content, ctx);
				auto role = msg.role;
				auto msgType = msg.msgType;

				switch (msg.type)
				{
				case Scenario::Event::Type::ChatDialogue:
					if (not content.empty())
					{
						if (is_bot(role) or is_user(role))
							PushMessage(role, MessageType::Dialogue, content);
					}
					break;
				case Scenario::Event::Type::ChatAction:
					if (not content.empty())
					{
						if (is_bot(role) or is_user(role))
							PushMessage(role, MessageType::Action, content);
					}
					break;
				case Scenario::Event::Type::ChatNarration:
					if (not content.empty())
						PushNarration(content);
					break;
				case Scenario::Event::Type::Instigate:
					if (role == Role::Narrator)
						Instigate(Role::Narrator, MessageType::Narration, 1);
					else if (is_bot(role))
						Instigate(role, MessageType::Dialogue, 1);
					break;
				case Scenario::Event::Type::Instruct:
					if (not content.empty())
						Instruct(content, false);
					break;
				case Scenario::Event::Type::ShowMessage:
					PushUserMessage(content);
					break;
				}
			}
		}
		return true;
	}

	std::vector<Message> LLMInstance::DiscardBlocks(int numMessages)
	{
		if (!IsReadyAndAvailable() || numMessages < 1)
			return {};

		std::unique_lock lock(_stateMutex, std::defer_lock);
		if (!lock.try_lock_for(50ms))
			return {};

		auto& blocks = _contextState.GetBlocks();

		std::vector<Message> removedMsgs;
		removedMsgs.reserve(numMessages);
		int32_t numDiscarded = 0;
		for (auto& block : blocks | std::views::reverse)
		{
			if (block.is_discarded() or block.is_stub())
				continue;

			block.Discard();
			removedMsgs.push_back(Message {
				.id = block.id,
				.role = block.role,
				.content = block.content,
			});

			if (++numDiscarded >= numMessages)
				break;
		}

		_contextState.CleanUpDiscardedChunks();

		LockAndDo([this, &removedMsgs] {
			for (auto& removedMsg : removedMsgs)
				_removedMessages.push_back(removedMsg.id);
		}, _resultMutex);
		return removedMsgs;
	}
	
	std::vector<Message> LLMInstance::EraseMessages(int32_t count)
	{
		if (!IsReadyAndAvailable() or count <= 0)
			return {};

		int32_t discard_count = 0;
		{
			std::unique_lock lock(_stateMutex, std::defer_lock);
			if (!lock.try_lock_for(50ms))
				return {};

			auto blocks = _contextState.GetBlocks() | std::views::reverse;
			for (auto& block : blocks)
			{
				if (block.is_discarded() or block.is_stub())
					continue;
				if (block.is_static() or ++discard_count == count)
					break;
			}
		}
		return DiscardBlocks(discard_count);
	}

	std::vector<Message> LLMInstance::EraseLastResponse()
	{
		if (!IsReadyAndAvailable())
			return {};

		int32_t discard_count = 0;
		{
			std::unique_lock lock(_stateMutex, std::defer_lock);
			if (!lock.try_lock_for(50ms))
				return {};

			auto blocks = _contextState.GetBlocks() | std::views::reverse;
			auto itBlock = std::ranges::find_if(blocks, [](auto&& b) { return b.role == Role::User and not (b.is_discarded() or b.is_static()); });
			if (itBlock == std::ranges::end(blocks))
				return {};

			if (--itBlock != std::ranges::end(blocks)) // Walk back one
			{
				for (auto it = itBlock;; --it)
				{
					if (not ((*it).is_discarded() or (*it).is_stub()))
						++discard_count;
					if (it == std::ranges::begin(blocks))
						break;
				}
			}
		}
		return DiscardBlocks(discard_count);
	}
	
	std::vector<Message> LLMInstance::RollbackUserMessage()
	{
		if (!IsReadyAndAvailable())
			return {};
		
		int32_t discard_count = 0;
		{
			std::unique_lock lock(_stateMutex, std::defer_lock);
			if (!lock.try_lock_for(50ms))
				return {};

			auto blocks = _contextState.GetBlocks() | std::views::reverse;

			auto itBlock = std::ranges::find_if(blocks, [](auto&& b) { return b.role == Role::User and not (b.is_discarded() or b.is_static()); });
			if (itBlock == std::ranges::end(blocks))
				return {};

			// Include all blocks in the same turn
			int32_t min_turn = (*itBlock).turn;
			for (auto itNext = itBlock + 1; itNext != std::ranges::end(blocks);)
			{
				if ((*itNext).turn == min_turn and not (*itNext).is_static())
				{
					itBlock = itNext++;
					continue;
				}
				break;
			}

			for (auto it = itBlock;; --it)
			{
				if (not ((*it).is_discarded() or (*it).is_stub()))
					++discard_count;
				if (it == std::ranges::begin(blocks))
					break;
			}
		}
		return DiscardBlocks(discard_count);
	}

	bool LLMInstance::EditMessage(const fig::uuid& subMessageId, fig::string_view text)
	{
		if (!IsReadyAndAvailable())
			return false;
		{
			std::scoped_lock lock(_stateMutex, _resultMutex);

			auto& blocks = _contextState.GetBlocks();

			size_t block_idx = find_index(blocks, [id = subMessageId](auto&& b) { return not (b.is_discarded() or b.is_static()) and b.id.subMessageId == id; });
			if (block_idx == fig::npos)
				return false;
			auto& oldBlock = blocks[block_idx];

			fig::string content = ChatFormatter::FormatMessage(text, oldBlock.name, oldBlock.msgType);
			auto new_tokens = llama::tokenize(llama::get_vocab(_modelState->pModel), content, false); // <BOS>?;

			// Remove existing block
			int32_t old_length = oldBlock.length();
			ContextBlock newBlock = oldBlock; // Copy block
			newBlock.flags.Unset({ ContextBlockFlag::Cached, ContextBlockFlag::Discard });
			newBlock.tokens = new_tokens;
			newBlock.content = content;
			newBlock.attn_position = -1;
			newBlock.cache_position = -1;

			_editedMessages.push(MessagePiece {
				.id { newBlock.id },
				.content { text },
				.role = newBlock.role,
				.msgType = newBlock.msgType,
				.endOfMessage = true,
				.allowTTS = false,
				.turn = newBlock.turn,
			});

			oldBlock.Discard();
			if (oldBlock.is_cached()) // Cached: Remove and shift
			{
				if (auto removed_tokens = _contextState.RemoveDiscardedBlocks(); not removed_tokens.has_value() or *removed_tokens < old_length)
					return false; // Error

				// Insert new block
				if (new_tokens.size() > old_length)
				{
					// Ensure there's enough space to fit the new persona + response
					_contextState.ReserveTokens(Constants::DefaultModelSettings::MaxResponseLength + (old_length - toI(new_tokens.size())));
				}

				_contextState.InsertBlock(std::move(newBlock), block_idx);

				auto added_tokens = _contextState.RealizeUncachedBlocks();
				if (!added_tokens)
					return false; // Error

				if constexpr (Debugging)
				{
					int32_t current_turn = GetCurrentTurn();
					if (!validate_kv_cache(_contextState, 0_seq, current_turn))
						return false;
				}
			}
			else
			{
				// Not cached: just replace the block
				_contextState.InsertBlock(std::move(newBlock), block_idx);
			}

			return true;
		}

		return false;
	}

	void LLMInstance::EraseAllMessages_NoLock()
	{
		auto& blocks = _contextState.GetBlocks();

		std::vector<Message> removedMsgs;
		removedMsgs.reserve(blocks.size());
		for (auto& block : blocks | std::views::reverse)
		{
			if (non_empty(block.id))
			{
				removedMsgs.push_back(Message {
					.id = block.id,
					.role = block.role,
					.content = block.content,
				});
			}
		}

		for (auto& removedMsg : removedMsgs)
			_removedMessages.push_back(removedMsg.id);
		_contextState.EraseChat();
	}

	bool LLMInstance::PollResponse(std::vector<MessagePiece>& pieces, std::vector<fig::chat::MessagePiece>& editedMessages, std::vector<MessageId>& removedMessages)
	{
		if (!IsInitialized())
			return false;

		std::unique_lock<std::mutex> lock(_resultMutex, std::try_to_lock);
		if (!lock.owns_lock())
			return false;

		bool bResult = false;
		if (non_empty(_resultQueue))
		{
			pieces.reserve(_resultQueue.size());
			while (non_empty(_resultQueue))
			{
				pieces.push_back(std::move(_resultQueue.front()));
				_resultQueue.pop();
			}
			bResult = true;
		}

		if (non_empty(_editedMessages))
		{
			pieces.reserve(_editedMessages.size());
			while (non_empty(_editedMessages))
			{
				editedMessages.push_back(std::move(_editedMessages.front()));
				_editedMessages.pop();
			}
			bResult = true;
		}

		if (non_empty(_removedMessages))
		{
			removedMessages.insert(removedMessages.end(), std::make_move_iterator(_removedMessages.begin()), std::make_move_iterator(_removedMessages.end()));
			_removedMessages.clear();
			bResult = true;
		}

		return bResult;
	}

	void LLMInstance::DumpContext() const
	{
	#if _DEBUG
		for (int32_t i = 0; i < _contextState.GetNumSequences(); ++i)
		{
			dump_batch_text(_contextState, i, std::format("prompt_text_{}.txt", i));
			dump_batch_tokens(_contextState, i, std::format("prompt_full_{}.txt", i));
			dump_kv_cache(_contextState, i, std::format("kvcache_{}.txt", i));
		}
		dump_kv_cache_cells(_contextState, "kvcache_alloc.txt");
	#endif 
	}

	bool LLMInstance::Reseed(uint32_t seed)
	{
		if (!IsReadyAndAvailable())
			return false;

		std::scoped_lock lock(_stateMutex);
		ModelState& modelState = *_modelState.get();

		SamplerPtr pChain = _ctxState->pSampler;
		int n = llama_sampler_chain_n(pChain);
		SamplerPtr pDistSampler = llama_sampler_chain_get(pChain, n - 1);
		if (pDistSampler)
		{
			const char* sampler_name = llama_sampler_name(pDistSampler);
			if (strcmp(sampler_name, "dist") == 0)
			{
				llama_sampler_chain_remove(pChain, n - 1);
				llama_sampler_chain_add(pChain, llama_sampler_init_dist(seed));
				llama_sampler_reset(pChain);
			}

			SetSeed(seed);
			return true;
		}

		return false;
	}

	std::set<fig::chat::MessageId> LLMInstance::GetActiveMessages() const
	{
		std::scoped_lock lock { _resultMutex };
		return _activeResponseIds; // Copy
	}

	void LLMInstance::RefreshActiveResponses()
	{
		LockAndDo([&] {
			_activeResponseIds.clear();
			for (const auto& block : _contextState.GetBlocks())
			{
				if (non_empty(block.id))
					_activeResponseIds.insert(block.id);
			}
		}, _resultMutex);
	}

	bool LLMInstance::SwapPersona(Role role, bool immediate)
	{
		if (!(is_bot(role) || role == Role::Undefined))
			return false;

		if (role == _contextState.active_persona)
			return true; // No change

		auto itFind = _contextState.personas.find(role);
		if (itFind == _contextState.personas.end())
			return false; // Not found;

		auto const& new_persona_tokens = itFind->second;
		int32_t new_persona_length = toI(new_persona_tokens.size());

		auto [batch_ref, batch_n] = _contextState.GetCache().GetBatch();
		auto pCtx = _contextState.GetCtxPtr();

		// Remove current persona
		auto& blocks = _contextState.GetBlocks();
		size_t persona_idx = find_index(blocks, [](const ContextBlock& b) { return b.flags.IsSet(ContextBlockFlag::Persona); });
		if (persona_idx == fig::npos)
			return false; // No persona msg

		LogLn();
		LogLn(std::format(">> Swapping persona -> {}", get_bot_index(role)));

		ContextBlock& prev_persona_block = blocks[persona_idx];
		int32_t persona_cache_pos = prev_persona_block.cache_position;
		int32_t persona_attn_pos = prev_persona_block.attn_position;
		int32_t prev_persona_length = prev_persona_block.length();

//		if (new_persona_length > prev_persona_length)
//			DumpContext();

		// Remove existing persona
		if (prev_persona_block.is_cached())
		{
			prev_persona_block.Discard();
			if (auto removed_tokens = _contextState.RemoveDiscardedBlocks())
			{
				if (*removed_tokens < prev_persona_length)
					return false;

				int32_t shift = -removed_tokens.value();
		
				// Shift response
				int32_t response_shift = shift + toI(new_persona_tokens.size());
				llama::ctx_move(pCtx, 0_seq, _contextState.response_pos.as_int(), -1, response_shift);
				llama::ctx_defrag(pCtx);
				llama::ctx_update(pCtx);
				_contextState.chat_begin_pos.increment(shift);
				_contextState.response_pos.increment(shift);
				DumpContext();
			}
			else
				return false;
		}
		_contextState.active_persona = Role::Undefined;

		// Insert new persona
		auto itFindInactive = _contextState.personas.find(role);
		if (itFindInactive != _contextState.personas.end())
		{
			// Ensure there's enough space to fit the new persona + response
			if (new_persona_length > prev_persona_length)
			{
				_contextState.ReserveTokens(Constants::DefaultModelSettings::MaxResponseLength + (prev_persona_length - new_persona_length));
			}

			_contextState.InsertBlock(ContextBlock {
				.role = Role::System,
				.name = "",
				.content = _staging.GetPersonaOf(role),
				.tokens = new_persona_tokens,
				.flags { ContextBlockFlag::Static, ContextBlockFlag::Persona },
				.attn_position = -1,
				.sequenceSlots { SequenceSlot::Default }
			}, persona_idx);

			auto added_tokens = _contextState.RealizeUncachedBlocks();
			if (!added_tokens)
				return false; // Error
			int32_t shift = added_tokens.value();
			_contextState.chat_begin_pos.increment(shift);
			_contextState.response_pos.increment(shift);
			_contextState.active_persona = role;

			if constexpr (Debugging)
			{
				int32_t current_turn = GetCurrentTurn();
				if (!validate_kv_cache(_contextState, 0_seq, current_turn))
					return false;
			}
			return true;
		}
		return false;
	}

	History LLMInstance::GetHistory(size_t depth)
	{
		std::scoped_lock lock(_stateMutex);
		History history;

		int n = 0;
		const auto& blocks = _contextState.GetBlocks();
		for (auto it = blocks.crbegin(); it != blocks.crend() && n < depth; ++it, ++n)
		{
			auto& block = *it;
			fig::string msg = trim(block.content);

			size_t pos_begin = msg.find('>', 0);
			while (pos_begin != fig::npos)
			{
				size_t pos_end = msg.find('<', pos_begin);
				if (pos_end == fig::npos)
					break;

				fig::string content = msg.substr(pos_begin + 1, pos_end - pos_begin - 1);
				if (content.length() > 2)
				{
					if (content.front() == '*' && content.back() == '*')	//! @todo
						content = content.substr(1, content.length() - 2);
					else if (content.front() == '"' && content.back() == '"')	//! @todo
						content = content.substr(1, content.length() - 2);
				}

				if (Constants::Embedding::SplitSentences)
				{
					// Split into individual sentences for RAG
					auto sentences = split_sentences(content);
					for (auto& s : sentences)
						history.insert(history.begin(), { block.role, fig::string { s } });
				}
				else
				{
					history.insert(history.begin(), { block.role, content });
				}

				pos_begin = msg.find('>', pos_end + 1);
				if (pos_begin == fig::npos)
					break;
				pos_begin = msg.find('>', pos_begin + 1);
			}
		}

		return history;
	}

	#if _DEBUG
	bool LLMInstance::GenerateEmbedding(fig::string text)
	{
		if (!_modelState->pEmbedding)
			return false;

		EmbeddingVector embedding;
		if (_modelState->pEmbedding->Generate(text, embedding))
		{
			Embeddings::AddEmbedding(embedding);

			// Save to disk
			fig::path filename = std::format("./embeddings/{}.txt", _CreateUUID().to_str());
			embedding.SaveToFile(filename);
		}
		return true; // Break here
	}
	#endif

	SamplerPtr LLMInstance::CompileGrammar(GrammarFlags flags)
	{
		if (flags.IsEmpty())
			return nullptr;

		auto itFind = _ctxState->grammars.find(flags);
		if (itFind != _ctxState->grammars.end())
		{
			LogLn(std::format("Selecting grammar variant 0x{:02X}", (uint32_t)flags));
			return itFind->second;
		}

		fig::string nameGrammar;
		if (auto pSession = _pSession.lock())
			nameGrammar = pSession->GetNameGrammar(_options.flags.IsSet(ChatOptions::Flag::UseCharacterIds), _options.flags.IsSet(ChatOptions::Flag::AllowUserResponse));

		LogLn(std::format("Compiling grammar variant 0x{:02X}", (uint32_t)flags));
		SamplerPtr pGrammar = Grammar::compile_grammar(
			_staging.GetGrammar(),
			flags,
			_modelState->pVocab, 
			nameGrammar,
			_stateVars.GetGrammarPattern());
	
		_ctxState->grammars[flags] = pGrammar;
		return pGrammar;
	}

	SamplerPtr LLMInstance::SelectGrammar(GrammarFlags flags)
	{
		if (auto pGrammar = _ctxState->SetActiveGrammar(flags))
		{
			llama_sampler_reset(pGrammar);
			return pGrammar;
		}
		return {};
	}

	bool LLMInstance::SetStateVariable(fig::string name, fig::string value, bool allowCreate)
	{
		if (!_options.flags.IsSet(ChatOptions::Flag::StateVariables))
			return false;

		std::unique_lock<std::timed_mutex> stateLock(_stateMutex, std::defer_lock);
		if (!stateLock.try_lock_for(100ms))
			return false;

		if (!_stateVars.HasValue(name) && !allowCreate)
			return false;

		_stateVars.SetValue(name, value);
		return true;
	}

	std::map<fig::string, fig::string> LLMInstance::GetStateVariables()
	{
		std::map<fig::string, fig::string> result;

		std::unique_lock<std::timed_mutex> stateLock(_stateMutex, std::defer_lock);
		if (stateLock.try_lock_for(100ms))
			result.insert(_stateVars.GetVariables().begin(), _stateVars.GetVariables().end());

		return result;
	}

	bool LLMInstance::RebuildKVCache()
	{
		_pStatus->EmitSignal(LLMStatusEvent::RebuildingKVCache);
		auto prevReadyState = _readyState.exchange(ReadyState::RebuildingKVCache);
		_pStatus->ReportReadyState(ReadyState::RebuildingKVCache);

		bool r = _contextState.RebuildKVCache();

		SetReadyState(prevReadyState);
		_pStatus->EmitSignal(LLMStatusEvent::GenerationStarted);
		return r == 0;
	}

	void LLMInstance::SetReadyState(ReadyState readyState)
	{
		_readyState.store(readyState);
		_pStatus->ReportReadyState(readyState);
	}

	void LLMInstance::Panic(InternalError error, const string& message)
	{
		LogLn(std::format("\r\n>> Internal error 0x{:02X}: {}", toI(error), message));
		SetReadyState(ReadyState::Invalid);
		_pStatus->EmitSignal(LLMStatusEvent::ModelUnloadRequest);
	}

	fig::string LLMInstance::GetIdentifierOf(fig::chat::Role role)
	{
		if (auto pSession = _pSession.lock())
			return pSession->GetIdentifierOf(role);
		return "";
	}

	fig::string LLMInstance::GetNameOf(fig::chat::Role role)
	{
		if (auto pSession = _pSession.lock())
			return pSession->GetNameOf(role);
		return "";
	}

	int32_t LLMInstance::IncrementTurnCounter()
	{
		std::scoped_lock lock(_stateMutex);
		auto& blocks = _contextState.GetBlocks();
		if (blocks.empty())
		{
			 _turn_counter.store(0);
			return 0;
		}

		// Find the highest current turn number, add one.
		auto valid_blocks = blocks 
			| std::views::filter([](const auto& b) { return !b.is_discarded(); });
		if (auto it = std::ranges::max_element(valid_blocks, {}, &ContextBlock::turn); it != std::ranges::end(valid_blocks))
		{
			int32_t turn = (*it).turn;
			_turn_counter.store(std::max(++turn, 0));
			return turn;
		}

		// If we're here, the entire chat must've been discarded
		_turn_counter.store(0);
		return 0;
	}

	void LLMInstance::SetSeed(uint32_t seed)
	{
		if (_ctxState)
			_ctxState->rng.seed(seed);
	}

	static std::vector<ContextBlock> CreateResponseBlocks(const std::vector<Message>& subMessages, Role role, fig::string_view identifier)
	{
		auto [prefix, suffix] = get_chat_template_prefix_suffix(role, fig::string { identifier });
		fig::uuid responseId = _CreateUUID();

		std::vector<ContextBlock> blocks;

		// Template prefix
		blocks.push_back(ContextBlock {
			.id { responseId },
			.content = prefix,
			.flags { ContextBlockFlag::Partial },
		});

		// Messages
		int32_t subMessageIndex = 0;
		for (auto& subMessage : subMessages)
		{
			auto subContent = ChatFormatter::FormatMessage(subMessage.content, identifier, subMessage.msgType);

			blocks.push_back(ContextBlock {
				.id { responseId, _CreateUUID() },
				.role { role },
				.msgType { subMessage.msgType },
				.name { identifier },
				.content { subContent },
				.tokens {},
				.flags { ContextBlockFlag::Partial },
			});
		}

		// Template suffix
		blocks.push_back(ContextBlock {
			.id { responseId },
			.content = suffix,
			.flags { ContextBlockFlag::Partial },
		});

		return blocks;
	}

	static std::vector<ContextBlock> CreateResponseBlocks(const std::vector<GeneratedResponse>& subMessages)
	{
		if (subMessages.empty())
			return {};

		auto& role = subMessages.front().role;
		auto& identifier = subMessages.front().identifier;
		auto& responseId = subMessages.front().responseId;
		auto [prefix, suffix] = get_chat_template_prefix_suffix(role, fig::string { identifier });
		
		std::vector<ContextBlock> blocks;

		// Template prefix
		blocks.push_back(ContextBlock {
			.id { responseId },
			.content = prefix,
			.flags { ContextBlockFlag::Partial },
		});

		// Messages
		int32_t subMessageIndex = 0;
		for (auto& subMessage : subMessages)
		{
			auto subContent = ChatFormatter::FormatMessage(subMessage.content, identifier, subMessage.msgType);

			blocks.push_back(ContextBlock {
				.id { subMessage.responseId, subMessage.subMessageId },
				.role { role },
				.msgType { subMessage.msgType },
				.name { subMessage.identifier },
				.content { subContent },
				.tokens {},
				.flags { ContextBlockFlag::Partial },
			});
		}

		// Template suffix
		blocks.push_back(ContextBlock {
			.id { responseId },
			.content = suffix,
			.flags { ContextBlockFlag::Partial },
		});

		return blocks;
	}
}