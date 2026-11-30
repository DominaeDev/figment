#include <pch.h>
#include "llm/LLMBackend.h"
#include "llm/LLMInstance.h"
#include "llm/LLMEmbedding.h"
#include "llm/LLMStatus.h"
#include "llm/LLMUtility.h"
#include "app/AppState.h"

#include "util/Lockable.h"
#include "io/FileUtility.h"

using namespace fig::data;

namespace fig::llm
{
	using __LlamaLogCallback = std::function<void(ggml_log_level level, const char* text, void* user_data)>;
	static void OnLlamaLog(ggml_log_level level, const char* text, void* user_data)
	{
		LLMBackend* pThis = static_cast<LLMBackend*>(user_data);

		fig::string log(text);
		size_t pos_eq = log.find('=');
		bool bGPU = log.find("CUDA") != fig::npos;
		bool bCPU = log.find("CPU") != fig::npos;

		if (pos_eq != fig::npos && log.find("buffer size") != fig::npos)
		{
			fig::string value = trim(log.substr(pos_eq + 1));
			double mul = 1024.0 * 1024.0; // MiB
			if (ends_with(value, "GiB"))
				mul *= 1024.0;
			try
			{
				int64_t iValue = toI64(std::stod(value) * mul);
				if (bGPU)
					pThis->usedVRAM.fetch_add(iValue);
				else if (bCPU)
					pThis->usedRAM.fetch_add(iValue);
			}
			catch (...)
			{
				// Do nothing
			}
		}

		Log(text);
	}

	bool LLMBackend::OnLoadModelProgress(float progress, void* user_data)
	{
		if (auto pThis = static_cast<LLMBackend*>(user_data))
		{
			if (pThis->_bAbortLoad.load())
				return false; // Abort

			if (pThis->_pLoadModelProgressCallback)
				pThis->_pLoadModelProgressCallback(static_cast<int>(progress * 100.0f));
		}
		return true;
	}

	LLMBackend::LLMBackend()
	{
		_pStatus = std::make_shared<LLMStatusChannel>();

		// only print errors
		llama_log_set([](enum ggml_log_level level, const char* text, void* /* user_data */) {
			if (level >= GGML_LOG_LEVEL_ERROR)
			{
				fprintf(stderr, "%s", text);
			}
		}, nullptr);

		// load dynamic backends
		ggml_backend_load_all();
	}

	LLMBackend::~LLMBackend()
	{
		Shutdown();
	}

	bool LLMBackend::LoadModel(const ModelSettings& settings, LoadModelProgressCallback onProgress, LoadModelCallback onComplete)
	{
		auto readyState = _readyState.load();
		if (readyState > ReadyState::Uninitialized)
			return false; // Already loaded or in the process of loading

		SetReadyState(ReadyState::LoadingModel);
		_pLoadModelProgressCallback = onProgress;

		_pStatus->EmitSignal(LLMStatusEvent::ModelLoading);

		_workerThread = std::make_unique<std::jthread>(std::bind_front(&LLMBackend::__LoadModel, this),
			settings,
			[this, onComplete](std::shared_ptr<ModelState> result) {
				if (result and result->pModel) // Success
				{
					LockAndDo([this, &result]() {
						_modelState = result;
					}, _stateMutex);

					SetReadyState(ReadyState::ModelLoaded);
					onComplete(true);

					_pStatus->ReportMemory(usedRAM.load(), usedVRAM.load(), false);
					_pStatus->EmitSignal(LLMStatusEvent::ModelLoaded);
					LogLn("Loaded model OK");
				}
				else // Failure
				{
					LockAndDo([this]() {
						_modelState.reset();
					}, _stateMutex);

					SetReadyState(ReadyState::LoadError);
					onComplete(false);

					_pStatus->ReportMemory(0, 0, false);
					_pStatus->EmitSignal(LLMStatusEvent::ModelLoadFailure);
					LogLn("Failed to load model");
				}
			});

		return true;
	}

	bool LLMBackend::CreateChatInstance(InitializeContextCallback onComplete)
	{
		auto readyState = _readyState.load();
		if (readyState != ReadyState::ModelLoaded)
			return false; // Already loaded or in the process of loading

		SetReadyState(ReadyState::Initializing);

		_pStatus->EmitSignal(LLMStatusEvent::ContextInitializing);

		_workerThread = std::make_unique<std::jthread>(std::bind_front(&LLMBackend::__InitializeContext, this),
			[this, onComplete](bool bSuccess) {
				if (bSuccess) // Success
				{
					SetReadyState(ReadyState::Ready);
					onComplete(_pLLMInstance);

					_pStatus->ReportMemory(usedRAM.load(), usedVRAM.load(), false);
					_pStatus->EmitSignal(LLMStatusEvent::ContextInitialized);
					LogLn("Loaded model OK");
				}
				else // Failure
				{
					SetReadyState(ReadyState::LoadError);
					onComplete({});

					_pStatus->ReportMemory(0, 0, false);
					_pStatus->EmitSignal(LLMStatusEvent::ContextInitializationFailure);
					LogLn("Failed to load model");
				}
			});

		return true;
	}

	bool LLMBackend::ShutdownChatInstance()
	{
		std::scoped_lock lock(_stateMutex);
		if (_modelState and _modelState->pCtxState)
		{
			if (_pLLMInstance)
			{
				_pLLMInstance->Shutdown();
				_pLLMInstance.reset();
			}

			_modelState->pCtxState.reset();
			SetReadyState(ReadyState::ModelLoaded);
			_pStatus->EmitSignal(LLMStatusEvent::ContextUnloaded);
			return true;
		}
		return false;
	}

	bool LLMBackend::Shutdown()
	{
		CancelLoad(); // Cancel load in progress

		// Stop all instances
		if (_pLLMInstance)
		{
			_pLLMInstance->Shutdown();
			_pLLMInstance.reset();
		}

		LockAndDo([this]() {
			// Clear and release state
			_modelState.reset();
		}, _stateMutex);

		SetReadyState(ReadyState::Uninitialized);
		_pStatus->EmitSignal(LLMStatusEvent::ModelUnloaded);

		llama_backend_free();
		return true;
	}

	void LLMBackend::SetReadyState(ReadyState readyState)
	{
		_readyState.store(readyState);
		_pStatus->ReportReadyState(readyState);
	}

	void LLMBackend::__LoadModel(std::stop_token stop, fig::data::ModelSettings settings, __LoadModelCallback onComplete)
	{
		usedVRAM.store(0);
		usedRAM.store(0);

		llama_backend_init();

		llama_log_set(OnLlamaLog, (void*)this);

		// initialize the model
		llama_model_params model_params = llama_model_default_params();
		model_params.n_gpu_layers = settings.model.gpuLayers;
		model_params.use_mmap = settings.model.bUseMmap;
		model_params.use_mlock = settings.model.bUseMlock;
		model_params.progress_callback = (llama_progress_callback)&OnLoadModelProgress;
		model_params.progress_callback_user_data = (void*)this;
		_bAbortLoad.store(false);

		auto state = std::make_shared<ModelState>();
		state->pModel = llama_model_load_from_file(settings.model.filename.u8string().c_str(), model_params);
		if (!state->pModel)
		{
			fprintf(stderr, "%s: error: unable to load model\n", __func__);
			onComplete({});
			return;
		}

		if (stop.stop_requested())
		{
			onComplete({});
			return;
		}

		state->pVocab = llama_model_get_vocab(state->pModel);
		state->modelName = settings.model.filename.u8string();
		state->settings = settings;
		auto_detect_template(state->pModel);

		// Initialize embedder
		if (not settings.embeddingModel.filename.empty())
		{
			state->pEmbedding = new LLMEmbedding {};
			if (state->pEmbedding->LoadModel(settings.embeddingModel.filename.u8string()))
				LogLn("Loaded embedding model");
			else
			{
				delete state->pEmbedding;
				state->pEmbedding = nullptr;
			}
		}

		if (stop.stop_requested())
		{
			onComplete({});
			return;
		}

		onComplete(state);
	}

	void LLMBackend::__InitializeContext(std::stop_token stop, __InitializeContextCallback onComplete)
	{
		std::scoped_lock lock(_stateMutex);

		auto& modelState = _modelState;
		auto& settings = modelState->settings;

		if (stop.stop_requested())
		{
			onComplete(false);
			return;
		}

		// initialize the context
		llama_context_params ctx_params = llama_context_default_params();
		int32_t n_ctx = std::min(llama_model_n_ctx_train(modelState->pModel), static_cast<int32_t>(settings.model.contextSize));
		int32_t n_seq_max = settings.model.maxSequences;
		ctx_params.n_ctx = n_ctx;
		ctx_params.n_seq_max = n_seq_max;
		ctx_params.n_batch = n_ctx;
		ctx_params.n_ubatch = settings.model.microBatchSize;

		auto& pCtxState = modelState->pCtxState = std::make_unique<ModelCtxState>();

		pCtxState->pCtx = llama_init_from_model(modelState->pModel, ctx_params);
		pCtxState->ctx_size = llama_n_ctx(pCtxState->pCtx);
		pCtxState->max_sequences = n_seq_max;

		if (stop.stop_requested())
		{
			modelState->pCtxState.reset();
			return;
		}

		if (pCtxState->pCtx)
		{
			_pLLMInstance = std::make_shared<LLMInstance>(_modelState);
			_pLLMInstance->_pStatus = _pStatus;
			onComplete(true);
		}
		else
		{
			_pLLMInstance.reset();
			fprintf(stderr, "%s: error: failed to create the llama_context\n", __func__);
			onComplete(false);
		}
	}

	void LLMBackend::Update(float fElapsed)
	{
		// Poll llm status
		_fPollingCounter += fElapsed;
		if (_fPollingCounter > 0.1f)
			PollStatus();
	}

	void LLMBackend::CancelLoad()
	{
		if (_workerThread)
		{
			_bAbortLoad.store(true);
			_workerThread->request_stop();
			_workerThread.reset();
		}
	}

	LLMObserverCallbackId LLMBackend::RegisterObserver(LLMObserverCallback fnCallback)
	{
		_observers.emplace(_nextId, std::move(fnCallback));
		return _nextId++;
	}

	void LLMBackend::UnregisterObserver(LLMObserverCallbackId id)
	{
		_observers.erase(id);
	}

	void LLMBackend::PollStatus()
	{
		if (!_pStatus)
			return;

		_statusCache.clear();

		while (true)
		{
			if (auto try_status = _pStatus->PollStatus(); try_status.has_value() && try_status.value().event != LLMStatusEvent::Nothing)
			{
				auto& status = _statusCache.emplace_front(try_status.value());
				for (auto& kvp : _observers)
					kvp.second(status);
				continue;
			}
			break;
		}
	}
}