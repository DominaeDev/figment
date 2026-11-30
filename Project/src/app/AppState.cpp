#include <pch.h>
#include "app/AppState.h"
#include "user/UserManager.h"
#include "text/MacroProvider.h"
#include "gui/MainFrame.h"
#include "gui/Window.h"
#include "gui/Events.h"
#include "gui/GUITypes.h"
#include "llm/LLMBackend.h"
#include "llm/LLMInstance.h"
#include "llm/LLMStatus.h"
#include "llm/ChatOrchestrator.h"
#include "app/Constants.h"
#include <SDL3/SDL.h>
#include <cassert>

#include "tts/TTSBackend.h"
#include "audio/AudioManager.h"
#include "io/PackageManager.h"

using namespace fig::gui;
using namespace fig::io;
using namespace fig::llm;
using namespace fig::tts;
using namespace fig::audio;

namespace fig
{
	Global::State* Global::__appState = nullptr;

	static void BackendSignalHandler(const LLMStatus& signal);

	static void CreateCursor(fig::cursor, SDL_SystemCursor);

	void Global::State::Init()
	{
		// Get user app path
		char* pPrefPath = SDL_GetPrefPath(Constants::Application::CompanyName.data(), Constants::Application::ApplicationName.data());
		if (pPrefPath == NULL)
			throw std::runtime_error("User path not found.");
		userAppPath = std::filesystem::u8path(fig::string_view { pPrefPath });
		SDL_free(pPrefPath);

		// Load application settings
		pAppSettings = std::make_unique<AppSettings>(userAppPath / fig::path { Constants::Paths::AppSettings });
		pAppSettings->Load();

		// Load cursors
		CreateCursor(SDL_SYSTEM_CURSOR_TEXT);
		CreateCursor(SDL_SYSTEM_CURSOR_EW_RESIZE);
		CreateCursor(SDL_SYSTEM_CURSOR_NS_RESIZE);
		CreateCursor(SDL_SYSTEM_CURSOR_POINTER);
		CreateCursor(SDL_SYSTEM_CURSOR_MOVE);

		// Load user profiles
		pUserManager = std::make_shared<fig::user::UserManager>();
		if (not pUserManager->LoadProfiles())
			pUserManager->CreateDefaultProfile();

		// Load macros
		pMacroProvider = std::make_unique<fig::text::MacroProvider>(fig::path { Constants::Paths::Macros });

		// Load color themes
		AppColors::Init();

		// Init Package manager
		pPackageManager = std::make_unique<PackageManager>();
		if (pPackageManager->Init() == FileError::NoError)
			pPackageManager->CheckInstalledPackages();
		else
			LogLn("Error reading packages.xml");

		// Init LLM
		pLLMBackend = std::make_shared<LLMBackend>();
		pLLMBackend->RegisterObserver(BackendSignalHandler);
		pChatOrchestrator = std::make_unique<ChatOrchestrator>();

		// Init Audio
		pAudioManager = std::make_unique<AudioManager>();
		pAudioManager->SetVolume(0.8f);

		// Init TTS
		pTTSBackend = std::make_unique<TTSBackend>();

		// Create main frame
		auto windowSize = GetSettings().GetPoint2D(AppSetting::Interface::WindowSize);
		pMainWindow = std::make_shared<Window>(Constants::Application::ApplicationName, 
			std::max(windowSize.x, Constants::GUI::WindowMinWidth), 
			std::max(windowSize.y, Constants::GUI::WindowMinHeight));
		pMainWindow->CreateFrame<MainFrame>();

		if constexpr (not Debugging)
		{
			if (GetSettings().GetBool(AppSetting::Interface::WindowMaximized))
				SDL_MaximizeWindow(pMainWindow->GetSDLWindow().get());
		}
	}

	void Global::State::Release()
	{
		pTTSBackend.reset();
		pAudioManager.reset();
		pChatOrchestrator.reset();
		if (pLLMBackend)
			pLLMBackend->Shutdown();
		pLLMBackend.reset();
		pLLMInstance.reset();

		pPackageManager.reset();
		pMainWindow.reset();
		pMacroProvider.reset();
		pUserManager.reset();

		if (pAppSettings)
			pAppSettings->Save();
		pAppSettings.reset();

		pSystemCursors.reset();
		userAppPath.~path();
	}

	void Global::State::CreateCursor(SDL_SystemCursor cursor)
	{
		if (not (bool)pSystemCursors)
			pSystemCursors = std::make_unique<std::map<fig::cursor, fig::sdl::Cursor>>();
		(*pSystemCursors)[(fig::cursor)cursor] = std::move(fig::sdl::Cursor(cursor));
	}

	Global::State* Global::CreateState()
	{
		if (__appState)
			return __appState;

		__appState = (Global::State*)SDL_calloc(1, sizeof(Global::State));

		try
		{
			__appState->Init();
		}
		catch (...)
		{
			ReleaseState();
			return nullptr;
		}

		return __appState;
	}

	void Global::ReleaseState()
	{
		if (__appState)
		{
			__appState->Release();
			SDL_free(__appState);
			__appState = nullptr;
		}
	}

	Window& Global::GetMainWindow()
	{
		assert(__appState && __appState->pMainWindow);
		return *__appState->pMainWindow.get();
	}

	LLMBackend& Global::GetLLMBackend()
	{
		assert(__appState);
		return *(__appState->pLLMBackend.get());
	}

	TTSBackend& Global::GetTTSBackend()
	{
		assert(__appState);
		return *(__appState->pTTSBackend.get());
	}

	AudioManager& Global::GetAudioManager()
	{
		assert(__appState);
		return *(__appState->pAudioManager.get());
	}

	PackageManager& Global::GetPackageManager()
	{
		assert(__appState);
		return *(__appState->pPackageManager.get());
	}

	std::weak_ptr<fig::llm::LLMInstance> Global::GetLLMInstance()
	{
		assert(__appState);
		return __appState->pLLMBackend ? __appState->pLLMBackend->GetInstance() : std::weak_ptr<fig::llm::LLMInstance> {};
	}

	bool Global::IsLLMInitialized() 
	{ 
		assert(__appState);
		return __appState->pLLMBackend and __appState->pLLMBackend.get()->IsInitialized();
	}

	bool Global::IsLLMInitializing() 
	{ 
		assert(__appState);
		return __appState->pLLMBackend and __appState->pLLMBackend.get()->IsInitializing();
	}

	bool Global::IsSignedIn() 
	{ 
		assert(__appState);
		return __appState->pUserManager.get()->IsSignedIn();
	}

	AppSettings& Global::GetSettings()
	{
		assert(__appState);
		return *(__appState->pAppSettings.get());
	}

	fig::user::UserManager& Global::GetUserManager()
	{
		assert(__appState);
		return *(__appState->pUserManager.get());
	}

	fig::io::UserContentManager& Global::GetUserContent()
	{
		assert(__appState);
		return GetUserManager().GetContent();
	}

	UserSettings& Global::GetUserSettings()
	{
		assert(__appState);
		return __appState->pUserManager.get()->GetSettings();
	}
	
	fig::llm::ChatOrchestrator& Global::GetChatOrchestrator()
	{
		assert(__appState);
		return *(__appState->pChatOrchestrator.get());
	}

	std::weak_ptr<fig::text::MacroProvider> Global::GetMacroProvider()
	{
		assert(__appState);
		return __appState->pMacroProvider;
	}

	void Global::SetCursor(fig::cursor cursor)
	{
		assert(__appState);
		SDL_Cursor* pCursor = nullptr;
		if (auto itFind = __appState->pSystemCursors->find(cursor); itFind != std::end(*__appState->pSystemCursors))
			pCursor = itFind->second.get();
		if (!(bool)pCursor)
			pCursor = SDL_GetDefaultCursor();

		SDL_Cursor* pCurrentCursor = SDL_GetCursor();
		if (pCurrentCursor != pCursor)
			SDL_SetCursor(pCursor);
	}

	const fig::path& Global::GetUserAppPath()
	{
		assert(__appState);
		return __appState->userAppPath;
	}

	static void BackendSignalHandler(const LLMStatus& status)
	{
		UserEvent eventType;
		switch (status.event)
		{
		case LLMStatusEvent::Nothing:						return;
		case LLMStatusEvent::ModelLoading:					eventType = UserEvent::LLMModelLoading; break;
		case LLMStatusEvent::ModelLoaded:					eventType = UserEvent::LLMModelLoaded; break;
		case LLMStatusEvent::ModelLoadFailure:				eventType = UserEvent::LLMModelLoadFailure; break;
		case LLMStatusEvent::ModelUnloaded:					eventType = UserEvent::LLMModelUnloaded; break;
		case LLMStatusEvent::ModelUnloadRequest:			eventType = UserEvent::LLMModelUnloadRequest; break;
		case LLMStatusEvent::ChatInitializing:				eventType = UserEvent::LLMChatInitializing; break;
		case LLMStatusEvent::ChatInitialized:				eventType = UserEvent::LLMChatInitialized; break;
		case LLMStatusEvent::ChatInitializationFailure:		eventType = UserEvent::LLMChatInitializationFailure; break;
		case LLMStatusEvent::ChatUnloaded:					eventType = UserEvent::LLMChatUnloaded; break;
		case LLMStatusEvent::GenerationStarted:				eventType = UserEvent::LLMGenerationStarted; break;
		case LLMStatusEvent::GenerationComplete:			eventType = UserEvent::LLMGenerationComplete; break;
		case LLMStatusEvent::CompletedMessage:				eventType = UserEvent::LLMCompletedMessage; break;
		case LLMStatusEvent::RebuildingKVCache:				eventType = UserEvent::LLMRebuildingKVCache; break;
		case LLMStatusEvent::ContextInitializing:			eventType = UserEvent::LLMContextInitializing; break;
		case LLMStatusEvent::ContextInitialized:			eventType = UserEvent::LLMContextInitialized; break;
		case LLMStatusEvent::ContextInitializationFailure:	eventType = UserEvent::LLMContextInitializationFailure; break;
		case LLMStatusEvent::ContextUnloaded:				eventType = UserEvent::LLMContextUnloaded; break;
		default:
			assert(false && "Missing signal handler");
			return;
		}

		PushEvent(UserEvent::LLMStatusUpdate, 0, (void*)(&status));
		PushEvent(eventType);
	}
}