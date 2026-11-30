#pragma once

#include "llm/LLMTypes.h"
#include "llm/Grammar.h"
#include "data/ModelSettings.h"

namespace fig::llm
{
	class LLMEmbedding;

	struct ModelCtxState
	{
		ModelCtxState() = delete;
		ModelCtxState(ContextPtr pCtx, int32_t ctx_size, int32_t max_sequences);
		~ModelCtxState();

		ContextPtr pCtx = nullptr;
		SamplerPtr pSampler = nullptr;
		SamplerPtr pActiveGrammar = nullptr;

		std::map<GrammarFlags, SamplerPtr> grammars {};
		std::mt19937 rng {};
		int32_t ctx_size {};
		int32_t max_sequences {};

		bool HasGrammar(GrammarFlags flags) const;
		SamplerPtr SetActiveGrammar(GrammarFlags flags);
	};

	struct ModelState
	{
		~ModelState();
	
		ModelPtr pModel = nullptr;
		VocabPtr pVocab = nullptr;
		std::unique_ptr<ModelCtxState> pCtxState {};
		fig::data::ModelSettings settings {};
		fig::string modelName {};

		LLMEmbedding* pEmbedding = nullptr;
	};
}