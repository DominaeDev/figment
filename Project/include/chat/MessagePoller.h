#pragma once

#include "data/ChatMessage.h"

namespace fig::chat
{
	struct ChatMessageEvent
	{
		enum class Type
		{
			NewMessage,
			ModifiedMessage,
			RemovedMessage,
		} type;

		MessageId msgId;
		fig::string content;
		MessagePiece msgPiece;
	};

    using ChatMessageEventDelegate = std::function<void(const ChatMessageEvent&)>;

	class MessagePoller
	{
	public:
		using CallbackId = uint32_t;
		CallbackId RegisterObserver(ChatMessageEventDelegate fnDelegate);
		void UnregisterObserver(CallbackId id);

		void Update(float fElapsed);

	private:
		void Poll();
		void NotifyObservers(ChatMessageEvent&& event);

	private:
		float _fPollTimer = 0.0f;

		std::map<fig::uuid, fig::data::ChatMessage> _messages {};

		std::unordered_map<CallbackId, ChatMessageEventDelegate> _observers {};
		CallbackId _nextCallbackId = 1;
	};
}
