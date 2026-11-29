#pragma once

#include <memory>
#include "app/AppSettings.h"
#include "user/UserSettings.h"

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Cursor;
enum SDL_SystemCursor : int;
struct TTF_TextEngine;

namespace fig::gui
{
	class Window;
}

namespace fig::user
{
	class UserManager;
}

namespace fig::io
{
	class UserContentManager;
	class PackageManager;
}

namespace fig::llm
{
	class LLMBackend;
	class LLMInstance;
	class ChatOrchestrator;
}

namespace fig::tts
{
	class TTSBackend;
}

namespace fig::text
{
	class MacroProvider;
}

namespace fig::audio
{
	class AudioManager;
}

namespace fig
{
	class Global
	{
	public:
		struct State
		{
		private:
			friend Global;
			std::shared_ptr<fig::gui::Window> pMainWindow;
			std::shared_ptr<fig::llm::LLMBackend> pLLMBackend;
			std::shared_ptr<fig::llm::LLMInstance> pLLMInstance;
			std::shared_ptr<fig::user::UserManager> pUserManager;
			std::unique_ptr<fig::io::AppSettings> pAppSettings;
			std::unique_ptr<fig::io::PackageManager> pPackageManager;
			std::shared_ptr<fig::text::MacroProvider> pMacroProvider;
			std::unique_ptr<std::map<fig::cursor, fig::sdl::Cursor>> pSystemCursors;
			std::unique_ptr<fig::tts::TTSBackend> pTTSBackend;
			std::unique_ptr<fig::audio::AudioManager> pAudioManager;
			std::unique_ptr<fig::llm::ChatOrchestrator> pChatOrchestrator;
			fig::path userAppPath;

			void Init();
			void Release();
			void CreateCursor(SDL_SystemCursor sdl_cursor);
		};

		static State* CreateState();
		static void ReleaseState();

		static fig::gui::Window& GetMainWindow();
		static fig::llm::LLMBackend& GetLLMBackend();
		static fig::io::AppSettings& GetSettings();
		static fig::tts::TTSBackend& GetTTSBackend();
		static fig::audio::AudioManager& GetAudioManager();
		static fig::io::PackageManager& GetPackageManager();
		
		static fig::user::UserManager& GetUserManager();
		static fig::io::UserSettings& GetUserSettings();
		static fig::io::UserContentManager& GetUserContent();
		static std::weak_ptr<fig::text::MacroProvider> GetMacroProvider();
		static fig::llm::ChatOrchestrator& GetChatOrchestrator();

		static std::shared_ptr<fig::llm::LLMInstance> GetLLMInstance();
		static void SetLLMInstance(std::shared_ptr<fig::llm::LLMInstance> pLLMInstance);
		static bool IsLLMInitializing();
		static bool IsLLMInitialized();
		static bool IsSignedIn();

		static void SetCursor(fig::cursor cursor);
		static const fig::path& GetUserAppPath();

	private:
		static State* __appState;
	};

	using AppState = Global::State;
}