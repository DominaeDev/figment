#include <pch.h>
#include "chat/MessagePoller.h"
#include "chat/ChatFormatter.h"
#include "llm/LLMInstance.h"
#include "app/AppState.h"

using namespace fig::llm;
using namespace fig::data;

namespace fig::chat
{
	static constexpr float kPollInterval = 0.1f;

	void MessagePoller::Update(float fElapsed)
	{
		// Poll LLM for new messages
		_fPollTimer += fElapsed;
		if (_fPollTimer >= kPollInterval)
		{
			_fPollTimer = 0.0f;
			Poll();
		}
	}

	void MessagePoller::Poll()
	{
		if (auto pLLM = Global::GetLLMInstance().lock())
		{
			std::vector<MessagePiece> pieces;
			std::vector<fig::chat::MessageId> removedMessages;

			if (pLLM->PollResponse(pieces, removedMessages))
			{
				for (auto& msgId : removedMessages)
				{
					if (msgId.empty())
						continue; // Not a message

					NotifyObservers(MessagePollerEvent {
						.type = MessagePollerEvent::Type::RemovedMessage,
						.msgId = msgId,
					});
				}

				for (auto& piece : pieces)
				{
					if (piece.id.responseId.empty())
						continue; // Not a message

					ChatFormatter::UnwrapInplace(piece.content, piece.msgType);

					if (auto itMsg = _messages.find(piece.id.subMessageId); itMsg != _messages.end())
					{
						// Append piece
						auto& entry = itMsg->second;

						entry.role = piece.role;
						entry.msgType = piece.msgType;
						entry.turn = piece.turn;
						entry.subTurn = piece.subMessageIndex;
						entry.content += piece.content;

						NotifyObservers(MessagePollerEvent {
							.type = MessagePollerEvent::Type::ModifiedMessage,
							.msgId = piece.id,
							.content = entry.content,
							.msgPiece = piece,
						});

					}
					else if (piece.endOfMessage 
						or not empty_or_whitespace(piece.content)) // Ignore (new) empty messages
					{
						// New message
						auto& entry = _messages[piece.id.subMessageId] = fig::chat::Message {
							.id = piece.id,
							.msgType = piece.msgType,
							.role = piece.role,
							.content = piece.content,
							.turn = piece.turn,
							.subTurn = piece.subMessageIndex,
						};

						NotifyObservers(MessagePollerEvent {
							.type = MessagePollerEvent::Type::NewMessage,
							.msgId = piece.id,
							.content = entry.content,
							.msgPiece = piece,
						});
					}
				}
			}

			for (auto& id : removedMessages)
				_messages.erase(id.subMessageId);
		}
	}

	void MessagePoller::NotifyObservers(MessagePollerEvent&& event)
	{
		for (auto& observer : _observers)
		{
			if (auto& fnDelegate = observer.second)
				fnDelegate(event);
		}
	}

	MessagePoller::CallbackId MessagePoller::RegisterObserver(MessagePollerDelegate fnDelegate)
	{
		_observers.emplace(_nextCallbackId, std::move(fnDelegate));
		return _nextCallbackId++;
	}

	void MessagePoller::UnregisterObserver(CallbackId id)
	{
		_observers.erase(id);
	}

}