#include <pch.h>
#include "chat/ChatLogger.h"
#include "app/AppState.h"
#include "user/UserManager.h"
#include "io/AssetManager.h"
#include "io/Xml.h"
#include "chat/ChatSession.h"
#include "chat/MessagePoller.h"
#include "chat/ChatFormatter.h"
#include "util/StringUtils.h"

using namespace fig::io;
using namespace fig::data;

namespace fig::chat
{
	ChatLogger::ChatLogger(fig::uuid assetId, fig::uuid parentId, ChatSession& session) :
		_assetId { assetId },
		_parentId { parentId },
		_pSession { &session }
	{
		assert(non_empty(_assetId));

		// Hook up to message poller
		if (auto poller = session.GetPoller())
		{
			(*poller).UnregisterObserver(_pollerId);
			_pollerId = (*poller).RegisterObserver(std::bind_front(&ChatLogger::OnMessageEvent, this));
		}
		else
			_pollerId = static_cast<uint32_t>(-1);

		if (not Load())
		{
			// Init log
			_log.SetTitle(session.GetStaging().GetStoryTitle());
		}
	}

	ChatLogger::~ChatLogger()
	{
		if (auto poller = _pSession->GetPoller())
			(*poller).UnregisterObserver(_pollerId);
	}

	void ChatLogger::OnMessageEvent(const MessagePollerEvent& event)
	{
		if ((event.type == MessagePollerEvent::Type::NewMessage or event.type == MessagePollerEvent::Type::ModifiedMessage) 
			and event.msgPiece.endOfMessage) // Store completed messages
		{
			auto& piece = event.msgPiece;

			_log.AddMessage(ChatLogMessage {
				.responseId = event.msgId.responseId,
				.subMessageId = event.msgId.subMessageId,
				.speakerId = _pSession->GetCharacterIdOf(piece.role),
				.msgType = piece.msgType,
				.role = piece.role,
				.turn = piece.turn,
				.subTurn = piece.subMessageIndex,
				.timestamp = now(),
				.content = fig::string { ChatFormatter::Unwrap(event.content) },
			});
			_bModified = true;
		}
		else if (event.type == MessagePollerEvent::Type::EditedMessage)
		{
			_log.EditMessage(event.msgId, event.content);
			_bModified = true;
		}
		else if (event.type == MessagePollerEvent::Type::RemovedMessage)
		{
			_log.RemoveMessage({ event.msgId });
			_bModified = true;
		}
	}

	bool ChatLogger::Load()
	{
		if (not Global::IsSignedIn())
		{
			assert(false && "Not signed in");
			return false;
		}

		if (not Global::GetUserContent().LoadXmlAsset(_assetId, _log))
			return false;

		_lastSavedMessageId = GetLastMessageId();
		_bModified = false;
		return true;
	}

	bool ChatLogger::Save()
	{
		if (not Global::IsSignedIn())
		{
			assert(false && "Not signed in");
			return false;
		}
		if (_assetId.empty())
			return false;

		auto lastMessageId = GetLastMessageId();
		_bModified |= lastMessageId != _lastSavedMessageId;
		if (not _bModified)
			return false; // No change

		// Write
		_log.RefreshSearchIndex();
		if (not Global::GetUserContent().UpdateAsset(_assetId, _log))
			return false;

		_lastSavedMessageId = lastMessageId;
		_bModified = false;
		return true;
	}

	void ChatLogger::Clear()
	{
		_log.ClearMessages();
		_lastSavedMessageId = {};
		_bModified = true;
	}

	fig::uuid ChatLogger::GetLastMessageId()
	{
		if (auto& log = _log.GetMessages(); non_empty(log))
			return log.back().subMessageId;
		return {};
	}

}

