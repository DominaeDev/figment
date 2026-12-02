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
			_pollerId = (*poller).RegisterObserver(std::bind_front(&ChatLogger::OnMessage, this), std::bind_front(&ChatLogger::OnRemovedMessage, this));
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

	void ChatLogger::OnMessage(const MessagePoller::Message& piece)
	{
		if (piece.complete)
		{
			_log.AddMessage(ChatMessage {
				.responseId = piece.responseId,
				.subMessageId = piece.subMessageId,
				.speakerId = _pSession->GetCharacterIdOf(piece.role),
				.role = piece.role,
				.turn = piece.turn,
				.subTurn = piece.subTurn,
				.timestamp = now(),
				.msgType = piece.msgType,
				.content = fig::string { ChatFormatter::Unwrap(piece.content) },
			});
			_bModified = true;
		}
	}

	void ChatLogger::OnRemovedMessage(const MessagePoller::RemovedMessage& removed)
	{
		_log.RemoveMessage(removed.subMessageId);
		_bModified = true;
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
		if (lastMessageId == _lastSavedMessageId)
			return false; // No change

		// Write
		if (not Global::GetUserContent().UpdateAsset(_assetId, _log))
			return false;

		_lastSavedMessageId = lastMessageId;
		_bModified = false;
		return true;
	}

	fig::uuid ChatLogger::GetLastMessageId()
	{
		if (auto& log = _log.GetMessages(); non_empty(log))
			return log.back().subMessageId;
		return {};
	}

	const std::vector<fig::data::ChatMessage>& ChatLogger::GetLogMessages() const noexcept
	{
		return _log.GetMessages();
	}

}

