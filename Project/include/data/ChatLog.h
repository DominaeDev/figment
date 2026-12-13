#pragma once

#include "Figment.h"
#include "chat/ChatTypes.h"
#include "data/ChatLogMessage.h"
#include "util/SearchIndex.h"

namespace fig::data
{
	class ChatLog : public XmlData<"ChatLog", 0>
	{
	public:
		void SetTitle(const fig::string& title);
		const fig::string& GetTitle() const noexcept { return _title; }

		void AddMessage(ChatLogMessage&& message) noexcept;
		void AddMessage(const ChatLogMessage& message) noexcept;
		size_t RemoveMessage(const fig::chat::MessageId& msgId) noexcept;
		bool EditMessage(const fig::chat::MessageId& msgId, fig::string_view text) noexcept;
		void ClearMessages() noexcept;

		const std::vector<ChatLogMessage>& GetMessages() const noexcept { return _messages; }
		const SearchIndex& GetSearchIndex() const noexcept { return _searchIndex; }
		void AddSearchTerm(const fig::string& term) noexcept;
		void RefreshSearchIndex();
	
		bool OnLoadFromXml(XmlReaderElement node) override;

	private:
		fig::string _title;
		std::vector<ChatLogMessage> _messages;
		SearchIndex _searchIndex;

	public:
		static auto XmlFields() noexcept
		{
			return Fields(
				Element { "Title",		&ChatLog::_title },
				Element { "Message",	&ChatLog::_messages }
					.Collection("Messages"),
				Element { "SearchIndex", &ChatLog::_searchIndex,
					[](auto& value) -> fig::string { return value.Serialize(); },
					[](auto& value) -> SearchIndex { SearchIndex s; s.Deserialize(value); return s; }
				}
			);

			static_assert(IsXmlSerializable<ChatLog>);
		}
	};
}
