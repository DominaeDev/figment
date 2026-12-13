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
		void Clear();
		constexpr const fig::data::ChatLog& GetLog() const noexcept { return _log; }
		bool IsModified() const { return _bModified; }

	private:
		void OnMessageEvent(const MessagePollerEvent& event);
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
