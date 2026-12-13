#pragma once

#include "gui/GUITypes.h"

namespace fig::gui
{
	enum class UserEvent : uint32_t
	{
		// UI, Navigation
		PushCursor,
		PopCursor,
		MenuOpened,
		MenuClosed,
		ScreenActivated,
		ScreenDeactivated,
		Scrolling,
		SidePanelResized,
		NavigateToHome,
		NavigateToStories,
		NavigateToWorlds,
		NavigateToChatList,
		NavigateToUserPersonas,
		NavigateBack,
		SelectEditorTab,
		StartChat,
		ResumeChat,
		ResumeLastChatWith,
		TabNavigationForward,
		TabNavigationBackward,

		// Assets
		ChangeAssetFolder,
		CreateCharacter,
		ImportCharacter,
		AddedCharacter,
		EditCharacter,
		DeletedCharacter,
		CreateStory,
		EditStory,
		CreateWorld,
		EditWorld,
		CreateUserPersona,
		EditUserPersona,
		EditCharacterStory,
		EditUserSettings,
		DuplicateAsset,

		// Chat
		EditMessage,

		// Debugging
		DebugCharacter,
		DebugChat,

		/* Broadcast events (passed to all screens, including inactive ones) */

		LLMStatusUpdate,
		LLMModelLoading,
		LLMModelLoadingProgress,
		LLMModelLoaded,
		LLMModelLoadFailure,
		LLMModelUnloaded,
		LLMModelUnloadRequest,
		LLMContextInitializing,
		LLMContextInitialized,
		LLMContextInitializationFailure,
		LLMContextUnloaded,
		LLMChatInitializing,
		LLMChatInitialized,
		LLMChatInitializationFailure,
		LLMChatUnloaded,
		LLMGenerationStarted,
		LLMGenerationComplete,
		LLMCompletedMessage,
		LLMRebuildingKVCache,
		UserSignedIn,
		UserSigningOut,
		UserSignedOut,
		ChangedScreen,
		LeaveScreen,
		StartTextInput,
		StopTextInput,
		ColorThemeChanged,
		UserSettingsChanged,
		ChatSessionEnded,
		
		TTSServerStarted,
		TTSServerLoadingModel,
		TTSServerGenerating,
		TTSServerError,
		TTSServerShutdown,

		Count,
	};
	
	void RegisterUserEvents();
	extern uint32_t UserEventBase;

	inline uint32_t SDLUserEvent(UserEvent e) { return UserEventBase + static_cast<uint32_t>(e); }
	inline bool IsUserEvent(fig::event& event, UserEvent e) { return event.type == SDLUserEvent(e); }
	inline bool IsUserEventWithData(fig::event& event, UserEvent e) { return event.type == SDLUserEvent(e) and event.user.data1 != 0; }
	inline bool IsUserEvent(fig::event& event) { return static_cast<uint32_t>(event.type) >= UserEventBase && static_cast<uint32_t>(event.type) < UserEventBase + static_cast<uint32_t>(UserEvent::Count); }

	inline constexpr bool IsInputEvent(fig::event& event) noexcept
	{
		switch (event.type)
		{
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP:
		case SDL_EVENT_MOUSE_MOTION:
		case SDL_EVENT_MOUSE_WHEEL:
		case SDL_EVENT_KEY_DOWN:
		case SDL_EVENT_KEY_UP:
		case SDL_EVENT_TEXT_EDITING:
		case SDL_EVENT_TEXT_INPUT:
		case SDL_EVENT_TEXT_EDITING_CANDIDATES:
			return true;
		}
		return false;
	}

	inline constexpr bool IsMouseEvent(fig::event& event) noexcept
	{
		switch (event.type)
		{
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP:
		case SDL_EVENT_MOUSE_MOTION:
		case SDL_EVENT_MOUSE_WHEEL:
			return true;
		}
		return false;
	}

	inline constexpr bool IsMouseEvent(fig::event& event, const fig::rect& rect) noexcept
	{
		switch (event.type)
		{
		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP:
			return is_inside(rect, toI(event.button.x), toI(event.button.y));
		case SDL_EVENT_MOUSE_MOTION:
			return is_inside(rect, toI(event.motion.x), toI(event.motion.y));
		case SDL_EVENT_MOUSE_WHEEL:
			return is_inside(rect, toI(event.wheel.x), toI(event.wheel.y));
		}
		return false;
	}

	template <typename T>
	inline constexpr const T& GetUserData(fig::event& event) { return *reinterpret_cast<T*>(event.user.data1); }
	template <typename T>
	inline constexpr const T& GetUserData1(fig::event& event) { return *reinterpret_cast<T*>(event.user.data1); }
	template <typename T>
	inline constexpr const T& GetUserData2(fig::event& event) { return *reinterpret_cast<T*>(event.user.data2); }
	template <typename T, typename U>
	inline constexpr std::pair<const T*, const U*> GetUserData(fig::event& event) { return std::pair { reinterpret_cast<T*>(event.user.data1), reinterpret_cast<T*>(event.user.data2) }; }

	inline constexpr bool HasUserData(fig::event& event) { return (bool)event.user.data1; }
	inline constexpr bool HasUserData1(fig::event& event) { return (bool)event.user.data1; }
	inline constexpr bool HasUserData2(fig::event& event) { return (bool)event.user.data2; }
	
	inline std::unique_ptr<fig::string> GetEventText(fig::event& event) noexcept { 
		auto text = std::unique_ptr<fig::string>(static_cast<fig::string*>(event.user.data1));
		event.user.data1 = nullptr;
		return std::move(text);
	}

	inline fig::uuid GetEventUUID(fig::event& event) noexcept 
	{ 
		if (auto id = GetEventText(event))
		{
			return fig::uuid { *id };
		}
		return {};
	}

	extern bool IsBroadcastEvent(fig::event& event);

	inline void PushEvent(UserEvent eventType, int32_t code = 0)
	{
		fig::event event {};
		event.type = SDLUserEvent(eventType);
		event.user.code = code;
		SDL_PushEvent(&event);
	}

	template <typename T>
	inline void PushEvent(UserEvent eventType, T* pData)
	{
		fig::event event {};
		event.type = SDLUserEvent(eventType);
		event.user.data1 = (void*)pData;
		SDL_PushEvent(&event);
	}

	template <typename T, typename U>
	inline void PushEvent(UserEvent eventType, T* pData1, U* pData2)
	{
		fig::event event {};
		event.type = SDLUserEvent(eventType);
		event.user.data1 = (void*)pData1;
		event.user.data2 = (void*)pData2;
		SDL_PushEvent(&event);
	}

	template <typename T>
	inline void PushEvent(UserEvent eventType, int32_t code, T* pData)
	{
		fig::event event {};
		event.type = SDLUserEvent(eventType);
		event.user.code = code;
		event.user.data1 = (void*)pData;
		SDL_PushEvent(&event);
	}

	template <typename T, typename U>
	inline void PushEvent(UserEvent eventType, int32_t code, T* pData1, U* pData2)
	{
		fig::event event {};
		event.type = SDLUserEvent(eventType);
		event.user.code = code;
		event.user.data1 = (void*)pData1;
		event.user.data2 = (void*)pData2;
		SDL_PushEvent(&event);
	}

	inline void PushEvent(UserEvent eventType, fig::string_view text)
	{
		fig::event event {};
		event.type = SDLUserEvent(eventType);
		event.user.data1 = new fig::string(text);
		SDL_PushEvent(&event);
	}

	inline void PushEvent(UserEvent eventType, int32_t code, fig::string_view text)
	{
		fig::event event {};
		event.type = SDLUserEvent(eventType);
		event.user.code = code;
		event.user.data1 = new fig::string(text);
		SDL_PushEvent(&event);
	}

	inline void PushEvent(UserEvent eventType, fig::uuid id)
	{
		fig::event event {};
		event.type = SDLUserEvent(eventType);
		event.user.data1 = new fig::string((fig::string)id);
		SDL_PushEvent(&event);
	}

	inline void PushEvent(UserEvent eventType, int32_t code, fig::uuid id)
	{
		fig::event event {};
		event.type = SDLUserEvent(eventType);
		event.user.code = code;
		event.user.data1 = new fig::string((fig::string)id);
		SDL_PushEvent(&event);
	}

	enum class EventResult
	{
		Pass,		// Not handled
		Continue,	// Handled, continue propagation
		Handled,	// Handled, stop propagation
	};

}
