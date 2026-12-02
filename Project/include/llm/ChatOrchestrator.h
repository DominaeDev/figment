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
		Busy,
		Failed,
	};

	class ChatOrchestrator
	{
	public:
		ChatError StartNewCharacterChat(fig::uuid characterId);
		ChatError ResumeChat(fig::uuid chatLogId);
		bool LeaveChat();

		ChatError InitializeBackend();

		bool HasActiveSession() const noexcept { return (bool)_pActiveSession; }
		std::shared_ptr<fig::chat::ChatSession> GetActiveSession() noexcept { return _pActiveSession; }
		fig::optional_cref<fig::chat::ChatStaging> GetActiveStaging() const noexcept;
		std::pair<fig::uuid, fig::uuid> GetActiveChatIds() const { return { _chatInstanceId, _chatLogId }; }
		bool IsBusy() const noexcept { return _pendingAction.type != PendingAction::Type::None; }
		void Cancel();

		fig::gui::EventResult ProcessEvent(fig::event& event);

		void ExecutePendingAction();

		bool IsActiveSessionParticipant(const fig::uuid& characterId) const;

	private:
		ChatError CreateSession(fig::uuid chatInstanceId, fig::uuid chatLogId, const fig::chat::ChatStaging& staging);
		ChatError InitializeChat();
		bool ShutdownBackend();

	private:
		std::shared_ptr<fig::chat::ChatSession> _pActiveSession;
		fig::uuid _chatInstanceId {};
		fig::uuid _chatLogId {};

		std::atomic<bool> _bIsBusy {};

		struct PendingAction
		{
			enum class Type
			{
				None = 0,
				InitializeChat,
			} type {};

			fig::uuid assetId {};
		} _pendingAction {};
	};
}