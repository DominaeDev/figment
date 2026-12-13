#pragma once

#include "llm/LLMTypes.h"
#include "llm/ModelState.h"
#include "llm/LLMEmbedding.h"
#include "llm/LLMStateVariables.h"
#include "llm/LLMStatus.h"
#include "llm/LLMContext.h"
#include "chat/ChatSession.h"

#include <thread>
#include <mutex>

namespace fig::llm
{
	class LLMStatusChannel;

	struct LLMChatArguments
	{
		std::weak_ptr<fig::chat::ChatSession> wpSession;
		std::vector<fig::chat::Message> history;
		fig::chat::ChatOptions options;
		int32_t narrationCooldownDuration = Constants::Chat::DefaultNarratorCooldown;
	};

	enum class LLMTaskFlag : int32_t
	{
		None = 0,
		HiddenMessage	= 1 << 0,
		ExtendMessage	= 1 << 1, // Elaborate
		AllowTTS		= 1 << 2,
		InsistDialogue	= 1 << 3,
		AllowNarration	= 1 << 4,
	};
	using LLMTaskFlags = EnumFlags<LLMTaskFlag>;

	class LLMBackend;

	class LLMInstance
	{
		friend class LLMBackend;
	public:
		LLMInstance(std::shared_ptr<ModelState> modelState, std::shared_ptr<ModelCtxState> ctxState);
		~LLMInstance();

		bool Initialize(LLMChatArguments args);
		void Shutdown();

		bool IsInitialized() const;
		bool IsReadyAndAvailable() const;
		bool IsGenerating() const;

		bool Continue(fig::uuid responseId, bool extend);
		bool Halt();

		// Tasks
		bool GreetUser();
		bool SendMessage(fig::string message);
		bool PushMessage(fig::chat::Role role, fig::chat::MessageType msgType, fig::string_view message, LLMTaskFlags flags = {}, int ttl = 0);
		bool Instigate(fig::chat::Role role, fig::chat::MessageType msgType, int messageCount = 0, bool bInsistDialogue = false, bool bAllowNarration = false);
		bool Instruct(fig::string message, bool bInstigate, bool bInsistDialogue = false);
		std::vector<fig::chat::Message> EraseMessages(int32_t count);
		std::vector<fig::chat::Message> EraseLastResponse();
		std::vector<fig::chat::Message> RollbackUserMessage();
		bool EditMessage(const fig::uuid& subMessageId, fig::string_view text);

		bool ResetChat(int seed = -1);
		bool Reseed(uint32_t seed = 0xFFFFFFFF);
		std::set<fig::chat::MessageId> GetActiveMessages() const;

		bool SetStateVariable(fig::string name, fig::string value, bool allowCreate = true);
		bool PollResponse(std::vector<fig::chat::MessagePiece>& pieces, std::vector<fig::chat::MessagePiece>& editedMessages, std::vector<fig::chat::MessageId>& removedMessages);

		void DumpContext() const;
#if _DEBUG
		bool GenerateEmbedding(fig::string text);
#endif

		std::weak_ptr<fig::chat::ChatSession> GetSession() const { return _pSession; }
		std::map<fig::string, fig::string> GetStateVariables();

	private:
		void ClearResponseQueue();
		bool PushNarration(const fig::string& message);
		bool PushUserMessage(const fig::string& message); // User-facing message
		
		std::vector<fig::chat::Message> DiscardBlocks(int numMessages = 1);
		void EraseAllMessages_NoLock();

	public:
		enum class GenerateFlag : int32_t
		{
			None = 0,
			Generate = 1 << 0,
			Continuation = 1 << 1,
			Instigation = 1 << 2,
			AllowNarrator = 1 << 3,
			InsistDialogue = 1 << 4,
		};
		using GenerateFlags = EnumFlags<GenerateFlag>;

	private:
		struct __PartialResult
		{
			fig::string piece;
			fig::string fullText;
		};

		enum class InternalError : int {
			NoError = 0,
			ContextFull,
			InvalidContextError,
			DecodeError,
			SamplerError,
			GrammarError,
			PersonaSwapError,
			UnknownError,
		};

		using __PartialResultCallback = std::function<void(__PartialResult)>;
		using __GenerationCompleteCallback = std::function<void(InternalError error, fig::string msg)>;

		struct PrepareArguments
		{
			fig::chat::Role responder = fig::chat::Role::Bot1;
			fig::uuid continuingResponseId;
			bool progressTime = true;
		};
		InternalError __PrepareGeneration(PrepareArguments args);

		struct GenerateArguments
		{
			fig::chat::Role role = fig::chat::Role::Undefined;
			fig::chat::MessageType msgType = fig::chat::MessageType::Undefined;
			GenerateFlags flags = GenerateFlags::None;
			fig::chat::ChatOptions::GroupChatMode groupChatMode {};
			int maxMessages = 0;
			fig::string prepend {};
			fig::uuid responseId {};
			fig::uuid subMessageId {};
			History history; // Used for embedding
			bool bForceDialogue { true };
		};
		void __Generate(std::stop_token& stop, GenerateArguments args, __GenerationCompleteCallback onComplete);
		void StartGeneration();
		bool SwapPersona(fig::chat::Role persona, bool immediate = true);

		void RefreshActiveResponses();
		bool RebuildKVCache();

		History GetHistory(size_t depth);
		SamplerPtr CompileGrammar(GrammarFlags flags);
		SamplerPtr SelectGrammar(GrammarFlags flags);
		void InitSamplers();

		// Tasks
		enum class LLMTaskType
		{
			Undefined = 0,
			SendMessage,
			PushMessage,
			PushInstruction,
			Instigate,
			Continue,
		};

		struct LLMTask
		{
			LLMTaskType type { LLMTaskType::Undefined };

			// Parameters
			fig::string input;
			fig::chat::Role role = fig::chat::Role::Undefined;
			fig::chat::MessageType msgType = fig::chat::MessageType::Undefined;
			fig::uuid responseId {};
			fig::uuid subMessageId {};

			LLMTaskFlags flags = LLMTaskFlags::None;
			int msgCount = 0;
			int ttl = 0;
		};
		bool EnqueueTask(LLMTask task);
		bool ClearTasksQueue();

		void __ProcessTaskQueue(std::stop_token stop, __GenerationCompleteCallback onComplete);
		bool __ExectuteNextTask(PrepareArguments& prepareArgs, GenerateArguments& generateArgs);
		bool __SendMessage(fig::string message, PrepareArguments& prepareArgs, GenerateArguments& generateArgs);
		bool __Instruct(fig::string instruction, LLMTaskFlags flags);
		bool __Instigate(fig::chat::Role role, fig::chat::MessageType msgType, int messageCount, bool bInsistDialogue, bool bAllowNarration, PrepareArguments& prepareArgs, GenerateArguments& generateArgs);
		bool __Continue(fig::uuid responseId, bool extend, PrepareArguments& prepareArgs, GenerateArguments& generateArgs);
		
		bool __PushMessage(fig::chat::Role role, fig::chat::MessageType msgType, fig::string_view message, LLMTaskFlags flags, int32_t ttl);
		bool __PushMessages(fig::chat::Role role, const std::vector<fig::chat::Message>& messages, LLMTaskFlags flags, int32_t ttl);

		void Panic(InternalError error, const fig::string& message);

		void SetReadyState(ReadyState readyState);

		fig::string GetIdentifierOf(fig::chat::Role role);
		fig::string GetNameOf(fig::chat::Role role);
		int32_t GetCurrentTurn() { return _turn_counter.load(); };
		int32_t IncrementTurnCounter();
		void ResetTurnCounter() { _turn_counter.store(0); }
		void SetSeed(uint32_t seed);

	private:
		std::atomic<ReadyState> _readyState { ReadyState::Uninitialized };

		mutable std::timed_mutex _stateMutex; // Guards state variables
		std::shared_ptr<ModelState> _modelState {};
		std::shared_ptr<ModelCtxState> _ctxState {};
		LLMContext _contextState;

		mutable std::mutex _resultMutex; // Guards output queue
		std::queue<fig::chat::MessagePiece> _resultQueue;
		std::queue<fig::chat::MessagePiece> _editedMessages;
		std::vector<fig::chat::MessageId> _removedMessages;
		std::set<fig::chat::MessageId> _activeResponseIds;

		std::unique_ptr<std::jthread> _workerThread;
		std::shared_ptr<LLMStatusChannel> _pStatus;

		// Tasks
		std::mutex _taskMutex; // Guards task queue
		std::queue<LLMTask> _tasks;

		// Session
		std::weak_ptr<fig::chat::ChatSession> _pSession {};
		fig::chat::ChatStaging _staging {};
		fig::chat::ChatOptions _options;
		std::atomic<int32_t> _turn_counter = 0;

		// State
		LLMStateVariables _stateVars;
		int32_t _narratorCooldownDuration = 0;
		int32_t _next_narrator_turn = 0;
	};
}