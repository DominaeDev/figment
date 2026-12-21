#include <pch.h>
#include "data/ChatLog.h"

using namespace fig::chat;

namespace fig::data
{
	void ChatLog::SetTitle(const fig::string& title)
	{
		_title = title;
	}

	void ChatLog::AddMessage(ChatLogMessage&& message) noexcept
	{
		if (not empty_or_whitespace(message.content))
			_messages.emplace_back(std::move(message));
	}

	void ChatLog::AddMessage(const ChatLogMessage& message) noexcept
	{
		if (not empty_or_whitespace(message.content))
			_messages.push_back(message);
	}

	size_t ChatLog::RemoveMessage(const MessageId& msgId) noexcept
	{
		return std::erase_if(_messages, [responseId = msgId.responseId, subMessageId = msgId.subMessageId](auto&& m) { 
			return m.subMessageId == subMessageId or m.responseId == responseId;
		});
	}

	bool ChatLog::EditMessage(const MessageId& msgId, fig::string_view text) noexcept
	{
		if (auto itFind = std::ranges::find_if(_messages, [responseId = msgId.responseId, subMessageId = msgId.subMessageId](auto&& m) {
			return m.subMessageId == subMessageId or m.responseId == responseId;
			}); itFind != std::ranges::end(_messages))
		{
			(*itFind).content = text;
			return true;
		}
		return false;
	}

	void ChatLog::ClearMessages() noexcept
	{
		_searchIndex.Clear();
		_messages.clear();
	}

	void ChatLog::RefreshSearchIndex()
	{
		_searchIndex.Clear();
		for (auto& message : _messages | std::views::reverse | std::views::take(300))
			_searchIndex.AddTerm(message.content);
	}

	void ChatLog::AddSearchTerm(const fig::string& term) noexcept
	{
		_searchIndex.AddTerm(term);
	}

	bool ChatLog::OnLoadFromXml(XmlReaderElement node)
	{
		for (auto& message : _messages)
		{
			if (message.role == Role::Undefined)
			{
				switch (message.msgType)
				{
				case MessageType::Narration:
					message.role = Role::Narrator;
					break;
				case MessageType::Direction:
					message.role = Role::Director;
					break;
				case MessageType::SystemMessage:
					message.role = Role::System;
					break;
				}
			}
		}

		return true;
	}
}