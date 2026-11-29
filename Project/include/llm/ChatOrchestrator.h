#pragma once

#include "Figment.h"

namespace fig::chat
{
	class ChatSession;
	class ChatStaging;
}

namespace fig::llm
{
	enum class ChatError
	{
		NoError = 0,
		NotFound,
		Pending,
		InvalidState,
		Failed,
	};

	class ChatOrchestrator
	{
	public:
		ChatError StartNewCharacterChat(fig::uuid characterId);
		ChatError ResumeChat(fig::uuid chatLogId);
		bool LeaveChat();

		bool HasActiveSession() const noexcept { return (bool)_pActiveSession; }
		std::shared_ptr<fig::chat::ChatSession> GetActiveSession() noexcept { return _pActiveSession; }
		fig::optional_cref<fig::chat::ChatStaging> GetActiveStage() const noexcept;

		fig::gui::EventResult ProcessEvent(fig::event& event);


	private:
		ChatError InitSession(fig::uuid chatInstanceId, fig::uuid chatLogId, const fig::chat::ChatStaging& staging);
		bool InitializeBackend();
		bool ShutdownBackend();

	private:
		std::shared_ptr<fig::chat::ChatSession> _pActiveSession;
		fig::uuid _chatInstanceId {};
		fig::uuid _chatLogId {};

		struct PendingAction
		{
			enum class Type
			{
				None = 0,
				StartChat,
				ResumeChat,
			} type {};

			fig::uuid assetId {};
		} _pendingAction {};
	};
}