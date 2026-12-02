#pragma once

#include "Figment.h"
#include "data/ChatLog.h"
#include "chat/MessagePoller.h"

namespace fig::chat
{
	class ChatSession;

	class ChatLogger
	{
	public:
		ChatLogger(fig::uuid assetId, fig::uuid parentId, ChatSession& session);
		~ChatLogger();

		bool Load();
		bool Save();
		const std::vector<fig::data::ChatMessage>& GetLogMessages() const noexcept;
		bool IsModified() const { return _bModified; }

	private:
		void OnMessage(const MessagePoller::Message& piece);
		void OnRemovedMessage(const MessagePoller::RemovedMessage& removed);
		fig::uuid GetLastMessageId();
		
		fig::uuid _assetId;
		fig::uuid _parentId;
		fig::data::ChatLog _log {};
		fig::observer_ptr<ChatSession> _pSession;
		uint32_t _pollerId {};
		bool _bModified {};
		fig::uuid _lastSavedMessageId {};
	};
}
