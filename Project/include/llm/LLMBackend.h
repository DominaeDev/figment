#pragma once

#include "llm/LLMTypes.h"
#include "llm/ModelState.h"
#include "llm/LLMStatus.h"
#include "data/ModelSettings.h"

#include <functional>
#include <thread>
#include <mutex>

namespace fig::llm
{
	using LoadModelCallback = std::function<void(bool)>;
	using LoadModelProgressCallback = std::function<void(int)>;
	using InitializeContextCallback = std::function<void(LLMInstancePtr)>;

	struct ModelState;
	class LLMInstance;
	class LLMEmbedding;

	using LLMObserverCallback = std::function<void(const LLMStatus&)>;
	using LLMObserverCallbackId = uint32_t;

	class LLMBackend
	{
	public:
		LLMBackend();
		~LLMBackend();

		bool LoadModel(const fig::data::ModelSettings& settings, LoadModelProgressCallback onProgress, LoadModelCallback onComplete);
		bool Shutdown();

		bool CreateChatInstance(InitializeContextCallback onComplete);
		bool ShutdownChatInstance();

		bool IsUnloaded() const { return _readyState.load() < ReadyState::LoadingModel; }
		bool IsInitialized() const { return _readyState.load() == ReadyState::Ready; }
		bool IsInitializing() const { return _readyState.load() == ReadyState::Initializing; }
		ReadyState GetReadyState() const { return _readyState.load(); }

		std::shared_ptr<LLMStatusChannel> GetStatusChannel() noexcept { return _pStatus; }
		
		LLMObserverCallbackId RegisterObserver(LLMObserverCallback fnCallback);
		void UnregisterObserver(LLMObserverCallbackId id);
		void Update(float fElapsed);

		fig::llm::LLMInstancePtr GetInstance() { return _pLLMInstance; }
		void CancelLoad();

	private:
		using __LoadModelCallback = std::function<void(std::shared_ptr<ModelState>)>;
		void __LoadModel(std::stop_token stop, fig::data::ModelSettings settings, __LoadModelCallback onComplete);
		using __InitializeContextCallback = std::function<void(bool)>;
		void __InitializeContext(std::stop_token stop, __InitializeContextCallback onComplete);

		static bool OnLoadModelProgress(float progress, void* user_data);

		void SetReadyState(ReadyState readyState);
		void PollStatus();

	private:
		std::atomic<ReadyState> _readyState { ReadyState::Uninitialized };

		std::mutex _stateMutex; // Guards model state
		std::unique_ptr<std::jthread> _workerThread;
		std::shared_ptr<ModelState> _modelState {};
		std::shared_ptr<ModelCtxState> _ctxState {};
		std::shared_ptr<LLMStatusChannel> _pStatus {};
		std::list<LLMStatus> _statusCache {};

		std::shared_ptr<LLMInstance> _pLLMInstance {};
		LoadModelProgressCallback _pLoadModelProgressCallback = nullptr;
		float _fPollingCounter = 0.0f;

		std::unordered_map<LLMObserverCallbackId, LLMObserverCallback> _observers {};
		LLMObserverCallbackId _nextId = 0;

		std::atomic<bool> _bAbortLoad {};
	public:
		std::atomic<int64_t> usedVRAM; // As reported from llama.cpp
		std::atomic<int64_t> usedRAM; // As reported from llama.cpp
	};
}
