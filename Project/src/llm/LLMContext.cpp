#include <pch.h>
#include "llm/LLMContext.h"
#include "llm/LlamaApi.h"
#include "llm/LLMUtility.h"
#include "llm/ModelState.h"
#include "chat/ChatSession.h"
#include "chat/ChatFormatter.h"
#include "text/TextEvaluator.h"
#include <cassert>
#include <algorithm>

using namespace fig::chat;

namespace fig::llm
{
	LLMContext::LLMContext(std::shared_ptr<const ModelState> pModelState, std::shared_ptr<const ModelCtxState> pCtxState)
	{
		_pModel = pModelState;
		_pCtxState = pCtxState;
		_cache = std::make_shared<ContextCache>(_pCtxState->ctx_size, _pCtxState->max_sequences);
		_pCtx = _pCtxState->pCtx;
		_pVocab = pModelState->pVocab;
		_num_sequences = _pCtxState->max_sequences;
		_fKeepRatio = pModelState->settings.model.contextWindowKeepRatio;
	}

	SamplerPtr LLMContext::GetSamplerPtr() const
	{
		return _pCtxState->pSampler;
	}

	int32_t LLMContext::GetUsedKVCacheCells() const
	{
		return llama::ctx_used_cells(_pCtx);
	}

	int32_t LLMContext::GetCtxSize() const
	{
		return _pCtxState->ctx_size;
	}

	int32_t LLMContext::ReserveTokens(int32_t ctx_reserve, bool bForce)
	{
		int32_t ctx_size = GetCtxSize();
		int32_t n_ctx_used = GetUsedKVCacheCells();
		if (n_ctx_used + ctx_reserve >= ctx_size || bForce)
		{
			int32_t allocated = AllocateKVCache(ctx_reserve);
			LogLn(std::format(">> REALLOCATING CONTEXT: Allocated {} tokens.", allocated));
			return allocated;
		}
		return 0;
	}

	void LLMContext::Initialize()
	{
		llama::ctx_clear(_pCtx);
		_blocks.clear();
		_cache->Clear();
	}

	void LLMContext::TokenizeUncached()
	{
		// Tokenize uncached messages
		for (auto& block : _blocks)
		{
			if (block.is_static() or block.is_cached() or block.is_discarded() or non_empty(block.tokens))
				continue;

			fig::string content = block.content;

			if (not block.is_partial())
			{
				if (block.is_continuation()) // Continue response
					content = apply_chat_template_prefix(block.role, content, block.name); //! name?
				else if (block.role != Role::System)
				{
					ChatFormatter::CompleteMessage(content);
					content = apply_chat_template(block.role, block.name, content);
				}
			}

			block.tokens = llama::tokenize(_pVocab, content, false); //! @tokenize

			block.attn_position = -1;
			block.cache_position = -1;
		}
	}

	ContextCursor LLMContext::DecodeUncached()
	{
		if (_blocks.empty())
		{
			cursor_pos = 0;
			token_pos = 0;
			return ContextCursor(0);
		}

		auto& cache = GetCache();
		int32_t last_position = -1;
		int32_t attn_position = 0;

		// Reserve space
		int32_t total_reserve = 0;
		for (auto const& block : _blocks)
		{
			if (not block.is_cached())
				total_reserve += block.length();
		}
		ReserveTokens(total_reserve, false);

		// Decode
		for (auto it = _blocks.begin(); it != _blocks.end(); ++it)
		{
			auto& block = *it;
			if (block.is_cached())
			{
				attn_position = std::max(attn_position, block.attn_position + block.length());
				continue;
			}

			assert(last_position <= attn_position);
			assert(block.length() > 0);

			if (block.attn_position < 0)
				block.attn_position = attn_position;
			last_position = block.attn_position;

			// Write block to cache
			auto [batch_pos, _] = cache.BatchWrite(block.tokens, block.sequenceSlots, -1, block.attn_position);
			block.cache_position = batch_pos;

			if (block.is_continuation())
				cache.InitLogits(); // Enable logits for last token

			// ... and decode it.
			Batch batch_view = cache.GetView(block.cache_position, block.length());
			if (llama::ctx_decode(_pCtx, batch_view) != llama::DecodeError::NoError)
				return ContextCursor::Invalid; // Error

			block.flags.Set(ContextBlockFlag::Cached);
			block.flags.Unset(ContextBlockFlag::Contination);
			cursor_pos = block.cache_position + block.length();
			attn_position = std::max(attn_position, block.attn_position + block.length());
		}
		return ContextCursor { attn_position };
	}

	std::optional<int32_t> LLMContext::DecodeSingleUncached(ContextBlock& block)
	{
		assert(block.length() > 0);
		if (block.attn_position == -1)
			return std::nullopt;

		// Write block to cache
		auto [cache_pos, length] = GetCache().BatchWrite(block.tokens, block.sequenceSlots, block.cache_position, block.attn_position);
		block.cache_position = cache_pos;

		// ... and decode it.
		Batch batch_view = GetCache().GetView(block.cache_position, block.length());
		if (llama::ctx_decode(_pCtx, batch_view) != llama::DecodeError::NoError)
			return std::nullopt; // Error

		block.flags.Set(ContextBlockFlag::Cached);
		return length; // Shift
	}

	std::expected<int32_t, LLMError> LLMContext::RealizeUncachedBlocks()
	{
		int32_t tokens_added = 0;
#if _DEBUG
		int32_t n_used_before = llama::ctx_used_cells(_pCtx);
#endif

		auto& cache = GetCache();

		int32_t total_shift = 0;
		size_t index = 0;
		for (auto itBlock = _blocks.begin(); itBlock != _blocks.end(); ++itBlock, ++index)
		{
			auto& block = *itBlock;
			if (block.is_cached() or block.tokens.empty())
				continue;

//			assert(block.length() > 0); //! @hmm
			if (block.attn_position == -1)
			{
				// Find positions
				int32_t attn_position = 0;
				int32_t cache_position = 0;

				for (auto it = _blocks.begin(); it < itBlock; ++it)
				{
					auto& block = *it;
					if (block.is_cached())
					{
						attn_position = std::max(attn_position, block.attn_position + block.length());
						cache_position = std::max(cache_position, block.cache_position + block.length());
					}
				}

				block.attn_position = attn_position;
				block.cache_position = cache_position;
			}

			int32_t shift = block.length();
			int32_t block_cache_pos = block.cache_position;
			int32_t block_attn_pos = block.attn_position;
			tokens_added += shift;
			total_shift += shift;

			// Shift down subsequent blocks
			if (shift != 0)
			{
				assert(shift > 0);
				for (int32_t shift_idx = toI(_blocks.size()) - 1; shift_idx >= index + 1; --shift_idx)
				{
					auto& shift_block = _blocks[shift_idx];
					if (!shift_block.is_cached())
						continue;

					if (shift_block.attn_position >= block_attn_pos)
					{
						llama::ctx_move(_pCtx, shift_block, shift);
						cache.ShiftBlock(shift_block, shift);
					}

					if (shift_block.cache_position >= block_cache_pos)
						cache.MoveBlock(shift_block, shift);
				}
				llama::ctx_update(_pCtx);
			}

			// Add to cache (after shift)
			if (not DecodeSingleUncached(block))
				return std::unexpected(LLMError::InvalidState); // Error
		}

		if (tokens_added == 0)
			return 0;

		LogLn(std::format("Insert {} tokens.", tokens_added));

#if _DEBUG
		int32_t n_used_after = llama::ctx_used_cells(_pCtx);
		assert(n_used_after == n_used_before + tokens_added);
#endif

		llama::ctx_defrag(_pCtx);

		cursor_pos.increment(total_shift);
		token_pos.increment(total_shift);
		return tokens_added;
	}

	bool LLMContext::RebuildKVCache()
	{
		int r;
		if constexpr (Disabled)
		{
			// Clear everything
			llama::ctx_clear(_pCtx);
			auto batch_view = _cache->GetView(0, _cache->length());
			r = llama_decode(_pCtx, batch_view);
		}
		else
		{
			// Clear only non-static blocks
			int32_t blocks_pos = chat_begin_pos.as_int();
			llama::ctx_remove(_pCtx, blocks_pos);

			auto batch_view = _cache->GetView(blocks_pos, _cache->length() - blocks_pos);
			r = llama_decode(_pCtx, batch_view);
		}

		cursor_pos = _cache->length();
		token_pos = chat_begin_pos;
		return r == 0;
	}

	std::expected<int32_t, LLMError> LLMContext::RemoveDiscardedBlocks()
	{
		if (std::count_if(_blocks.begin(), _blocks.end(), [](const ContextBlock& block) { return block.is_discarded(); }) == 0)
			return 0;

		int32_t tokens_removed = 0;
#if _DEBUG
		int32_t n_used_before = llama::ctx_used_cells(_pCtx);
#endif

		auto& cache = GetCache();

		llama::ctx_update(_pCtx);

		int32_t total_shift = 0;
		for (int32_t i = toI(_blocks.size()) - 1; i >= 0; --i)
		{
			size_t block_idx = toUZ(i);
			auto& block = _blocks[block_idx];
			if (not block.is_discarded())
				continue;

			if (not block.is_cached())
			{
				// Not cached. Just remove block.
				erase_at(_blocks, block_idx);
				continue;
			}

			// Remove from cache
			int32_t block_cache_pos = block.cache_position;
			int32_t block_attn_pos = block.attn_position;
			int32_t block_len = toI(block.length());
			if (not llama::ctx_remove(_pCtx, block))
				return std::unexpected(LLMError::InvalidState); // Error

			// Remove from mirrored cache
			int32_t removed = cache.RemoveBlock(block);
			int32_t shift = -removed;
			tokens_removed += removed;
			total_shift += shift;
			erase_at(_blocks, block_idx);

			if (shift != 0)
			{
				assert(shift < 0); // hmm

				// Shift up subsequent blocks
				for (size_t shift_idx = i; shift_idx < _blocks.size(); ++shift_idx)
				{
					auto& shift_block = _blocks[shift_idx];
					if (!shift_block.is_cached())
						continue;

					// Shift attention
					if (shift_block.attn_position > block_attn_pos)
					{
						if constexpr (Debugging)
						{
							// Validate token positions
							assert(shift_block.attn_position >= 0);
							auto [batch_ref, _] = GetCache().GetBatch();
							auto& batch = batch_ref.get();
							for (size_t tok = 0; tok < shift_block.tokens.size(); ++tok)
								assert(shift_block.tokens[tok] == batch.token[shift_block.cache_position + tok]);
						}
						llama::ctx_move(_pCtx, shift_block, shift);
						cache.ShiftBlock(shift_block, shift);
					}

					// Shift cache pos
					if (shift_block.cache_position > block_cache_pos)
						cache.MoveBlock(shift_block, shift);
				}
				llama::ctx_update(_pCtx);
			}
		}

		if (tokens_removed == 0)
			return 0;

		LogLn(std::format("Removed {} tokens.", tokens_removed));

		llama::ctx_defrag(_pCtx);
		llama::ctx_update(_pCtx); //! @todo: Crashes here (during realloc, I think)

#if _DEBUG
		int32_t n_used_after = llama::ctx_used_cells(_pCtx);
		assert(n_used_after == n_used_before - tokens_removed);
#endif

		cache.ClearTokensFromIndex(cache.length() + total_shift);
		cursor_pos.increment(total_shift);
		token_pos.increment(total_shift);

		return tokens_removed;
	}

	bool LLMContext::DiscardBlock(const ContextBlock& block)
	{
		auto itFind = std::find(_blocks.begin(), _blocks.end(), block);
		if (itFind != _blocks.end())
		{
			itFind->Discard();
			return true;
		}
		return false;
	}

	void LLMContext::CleanUpDiscardedChunks()
	{
		// Remove whole chunk if all sub-message blocks are marked for discard
		auto responseChunks = _blocks
			| std::views::filter([](auto&& b) { return not b.is_static() and non_empty(b.id.responseId); })
			| std::views::chunk_by([](auto&& a, auto&& b) { return a.id.responseId == b.id.responseId; });

		for (auto chunk : responseChunks)
		{
			if (auto itFind = std::ranges::find_if(chunk, [](auto&& b) { return not (b.is_stub() or b.is_discarded()) or b.is_continuation(); }); itFind == std::ranges::end(chunk))
			{
				for (auto& block : chunk)
					block.Discard();
			}
		}
	}

	void LLMContext::ClearTokensBelow(int32_t pos)
	{
		llama::ctx_remove(_pCtx, pos);

		for (auto& block : _blocks)
		{
			if (not block.is_cached())
				continue;

			if (block.attn_position >= pos)
			{
				block.flags.Unset(ContextBlockFlag::Cached);
				block.attn_position = -1;
				block.cache_position = -1;
			}
		}
		auto cache_pos = GetUncachedOffset();
		_cache->ClearTokensFromIndex(cache_pos.as_int());
	}

	int32_t LLMContext::AllocateKVCache(int32_t min_reserve)
	{
		// Allocate and shift context window
		int n_ctx_used = llama::ctx_used_cells(_pCtx);
		int32_t ctx_size = llama::ctx_size(_pCtx);

		int32_t ctx_chat_max = ctx_size - GetChatBeginOffset().as_int(); // Exclude system prompt
		int32_t free_tokens = std::max(min_reserve, toI(ctx_chat_max * (1.0f - _fKeepRatio)));

		auto itFirst = std::find_if(_blocks.begin(), _blocks.end(), [](auto& block) { return !block.is_static(); });
		assert(itFirst != _blocks.end());

		auto allocBlocks = std::span { itFirst, _blocks.end() };
		auto responseChunks = allocBlocks | std::views::chunk_by([](auto&& a, auto&& b) { return a.id.responseId == b.id.responseId; });

		int32_t total = 0;
		for (auto chunk : responseChunks)
		{
			if (total >= free_tokens)
				break;

			auto& firstBlock = *std::ranges::begin(chunk);
			if (not firstBlock.is_cached() or firstBlock.is_discarded()) // If one is cached, they all are
				continue;

			for (auto& block : chunk)
			{
				total += block.length();
				block.Discard();
			}
		}

		if (auto removed = RemoveDiscardedBlocks())
		{
			assert(removed == total);
			return total;
		}
		return 0;
	}

	void LLMContext::DiscardByTTL(int32_t current_turn)
	{
		int32_t offset = 0;
		for (auto& block : _blocks)
		{
			if (!block.is_temporary())
				continue;

			if (block.turn + block.ttl < current_turn)
				block.Discard();
		}

		CleanUpDiscardedChunks();
	}

	ContextCursor LLMContext::GetBlockAppendOffset() const
	{
		return ContextCursor { GetCache().length() };
	}

	ContextCursor LLMContext::GetUncachedOffset() const
	{
		int32_t pos = 0;
		for (auto& block : _blocks)
		{
			if (block.is_cached())
				pos = std::max(pos, block.cache_position + block.length());
		}
		return ContextCursor { pos };
	}

	ContextCursor LLMContext::GetChatBeginOffset() const
	{
		auto itFind = std::find_if(_blocks.crbegin(), _blocks.crend(), [](const ContextBlock& block) { return not block.flags.IsSet(ContextBlockFlag::Static); });
		if (itFind != _blocks.crend())
			return ContextCursor { itFind->cache_position };
		return ContextCursor { GetCache().length() };
	}

	std::vector<ContextBlock>::const_iterator LLMContext::GetLastCachedBlock() const
	{
		auto itFind = std::find_if(_blocks.crbegin(), _blocks.crend(), [](const ContextBlock& block) { return block.flags.IsSet(ContextBlockFlag::Cached); });
		if (itFind != _blocks.crend())
			return flip_iterator<ContextBlock>(_blocks, itFind);
		return _blocks.cend();
	}

	void LLMContext::EraseChat()
	{
		if (_blocks.empty())
		{
			cursor_pos = 0;
			chat_begin_pos = 0;
			token_pos = 0;
			return;
		}

		auto itFirst = std::find_if(_blocks.begin(), _blocks.end(), [](const ContextBlock& block) {
			return !block.flags.IsSet(ContextBlockFlag::Static)
				and block.flags.IsSet(ContextBlockFlag::Cached);
		});
		if (itFirst == _blocks.end())
		{
			ContextCursor block_pos { _cache->length() };
			cursor_pos = block_pos;
			chat_begin_pos = _blocks.back().attn_position + _blocks.back().length();
			token_pos = chat_begin_pos;
		}
		else
		{
			for (auto it = itFirst; it != _blocks.end(); ++it)
				it->Discard();
			auto discarded = RemoveDiscardedBlocks();
			cursor_pos = GetUncachedOffset();
			chat_begin_pos = GetChatBeginOffset();
			token_pos = chat_begin_pos;
		}
	}

	void LLMContext::AppendBlock(const ContextBlock& block)
	{
		_blocks.push_back(block);
	}

	void LLMContext::AppendBlock(ContextBlock&& block)
	{
		_blocks.emplace_back(std::move(block));
	}

	ContextBlock& LLMContext::InsertBlock(ContextBlock&& block, size_t index)
	{
		if (index < _blocks.size())
		{
			auto it = _blocks.begin();
			std::advance(it, index);
			_blocks.insert(it, std::move(block));
			return _blocks[index];
		}
		else
		{
			AppendBlock(std::move(block));
			return _blocks.back();
		}
	}

	fig::optional_cref<ContextBlock> LLMContext::ReplaceBlock(MessageId messageId, ContextBlock&& newBlock)
	{
		size_t block_idx = find_index(_blocks, [id = messageId](auto&& b) { return not (b.is_discarded() or b.is_static()) and b.id == id; });
		if (block_idx == fig::npos)
			return fig::nullref; // Not found

		newBlock.id = messageId;
		newBlock.flags.Unset({ ContextBlockFlag::Cached, ContextBlockFlag::Discard });
		newBlock.attn_position = -1;
		newBlock.cache_position = -1;

		// Tokenize
		if (newBlock.tokens.empty())
		{
			if (newBlock.content.empty())
				return fig::nullref; // No content

			newBlock.tokens = llama::tokenize(llama::get_vocab(_pModel->pModel), newBlock.content, false); // <BOS>?;
		}

		// Remove existing block
		auto& oldBlock = _blocks[block_idx];
		int32_t oldLength = oldBlock.length();
		oldBlock.Discard();
		if (oldBlock.is_cached()) // Cached: Remove and shift
		{
			if (auto removed_tokens = RemoveDiscardedBlocks(); not removed_tokens.has_value() or *removed_tokens < oldLength)
				return fig::nullref; // Error

			if (newBlock.tokens.size() > oldLength)
			{
				// Ensure there's enough space to fit the new persona + response
				ReserveTokens(Constants::DefaultModelSettings::MaxResponseLength + (oldLength - toI(newBlock.tokens.size())));
			}

			// Insert new block
			auto& block = InsertBlock(std::move(newBlock), block_idx);

			if (auto added_tokens = RealizeUncachedBlocks())
				return fig::make_optional_cref(block);
			return fig::nullref; // Error
		}
		else
		{
			// Not cached: just replace the block
			InsertBlock(std::move(newBlock), block_idx);
			return fig::nullref;
		}
	}

	void LLMContext::DumpContext()
	{
#if _DEBUG
		for (int32_t i = 0; i < _num_sequences; ++i)
		{
			dump_batch_text(*this, i, std::format("prompt_text_{}.txt", i));
			dump_batch_tokens(*this, i, std::format("prompt_full_{}.txt", i));
			dump_kv_cache(*this, i, std::format("kvcache_{}.txt", i));
		}
		dump_kv_cache_cells(*this, "kvcache_alloc.txt");
#endif
	}

	void LLMContext::RebuildBatch()
	{
		auto& cache = GetCache();
		cache.Clear();

		for (auto& block : _blocks)
		{
			if (block.is_cached())
				cache.BatchWrite(block.tokens, block.sequenceSlots, block.cache_position, block.attn_position);
		}
	}

	int32_t LLMContext::Prepend(SequenceSlots seq_id, fig::string text)
	{
		auto& cache = GetCache();

		auto prepend_tokens = llama::tokenize(_pVocab, text, false);

		// Append to batch
		auto [_, len] = cache.BatchWrite(prepend_tokens, seq_id, -1, prepend_pos.as_int());
		prepend_pos.increment(len);

		DumpContext();
		return toI(prepend_tokens.size());
	}

	std::vector<std::reference_wrapper<ContextBlock>> LLMContext::GetResponseChunk(const fig::uuid& responseId) noexcept
	{
		return _blocks
			| std::views::filter([id = responseId](auto&& b) { return b.id.responseId == id; })
			| std::views::transform([](auto&& b) { return std::ref(b); })
			| std::ranges::to<std::vector>();
	}

	Batch LLMContext::GetCursorView() const
	{
		auto& cache = GetCache();
		return cache.GetView(cursor_pos.as_int(), cache.length() - cursor_pos.as_int());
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

	void LLMContext::LoadHistory(const std::vector<fig::chat::Message>& history, std::weak_ptr<fig::chat::ChatSession> wpSession, int32_t reserved)
	{
		int32_t remaining_tokens = GetCtxSize() - reserved;
		for (auto& block : _blocks)
			remaining_tokens -= block.length();

		if (auto pSession = wpSession.lock())
		{
			auto& staging = pSession->GetStaging();

			std::vector<ContextBlock> blocks;
			for (auto chunk : history
				| std::views::filter([](auto&& m) { return not empty_or_whitespace(m.content); })
				| std::views::chunk_by([](auto&& a, auto&& b) { return a.id.responseId == b.id.responseId; }) 
				| std::views::reverse)
			{	
				if (remaining_tokens <= 0)
					break;

				auto& first = chunk.front();
				fig::string identifier = pSession->GetIdentifierOf(first.role);
				fig::uuid responseId = first.id.responseId;
				auto [prefix, suffix] = get_chat_template_prefix_suffix(first.role, identifier);

				std::vector<ContextBlock> chunkBlocks;

				// Template suffix (reverse order)
				chunkBlocks.push_back(ContextBlock {
					.id { responseId },
					.content = suffix,
					.tokens = llama::tokenize(_pVocab, suffix),
					.flags { ContextBlockFlag::Partial },
					.sequenceSlots { SequenceSlot::Shared }, //! @seq
					.turn = first.turn,
				});

				for (auto& message : chunk)
				{
					// Messages
					int32_t subMessageIndex = 0;
					auto subContent = ChatFormatter::FormatMessage(message.content, identifier, message.msgType);

					chunkBlocks.push_back(ContextBlock {
						.id { responseId, message.id.subMessageId },
						.role { message.role },
						.msgType { message.msgType },
						.name { identifier },
						.content { subContent },
						.tokens = llama::tokenize(_pVocab, subContent),
						.flags { ContextBlockFlag::Partial },
						.sequenceSlots { SequenceSlot::Shared }, //! @seq
						.turn = first.turn,
					});
				}

				// Template prefix
				chunkBlocks.push_back(ContextBlock {
					.id { responseId },
					.content = prefix,
					.tokens = llama::tokenize(_pVocab, prefix),
					.flags { ContextBlockFlag::Partial },
					.sequenceSlots { SequenceSlot::Shared }, //! @seq
					.turn = first.turn,
				});

				size_t numTokens = 0uz;
				for (auto& block : chunkBlocks)
					numTokens += block.tokens.size();

				remaining_tokens -= toI(numTokens);
				if (remaining_tokens >= 0)
					blocks.append_range(chunkBlocks);
			}

			for (auto& block : blocks | std::views::reverse)
			{				
				AppendBlock(std::move(block));
			}
		}
	}

}