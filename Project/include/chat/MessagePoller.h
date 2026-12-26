#pragma once

#include "data/ChatLogMessage.h"

namespace fig::chat
{
	struct MessagePollerEvent
	{
		enum class Type
		{
			NewMessage,
			ModifiedMessage,
			EditedMessage,
			RemovedMessage,
			PostUpdate,
		} type;

		MessageId msgId;
		fig::string content;
		MessagePiece msgPiece;
	};

    using MessagePollerDelegate = std::function<void(const MessagePollerEvent&)>;

	class MessagePoller
	{
	public:
		using CallbackId = uint32_t;
		CallbackId RegisterObserver(MessagePollerDelegate fnDelegate);
		void UnregisterObserver(CallbackId id);

		void Update(float fElapsed);

	private:
		void Poll();
		void NotifyObservers(MessagePollerEvent&& event);

	private:
		float _fPollTimer = 0.0f;

		std::map<fig::uuid, fig::chat::Message> _messages {};
		std::unordered_map<CallbackId, MessagePollerDelegate> _observers {};
		CallbackId _nextCallbackId = 1;
	};
}
