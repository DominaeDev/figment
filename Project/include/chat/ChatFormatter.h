#pragma once

#include "Figment.h"
#include "chat/ChatTypes.h"

namespace fig::chat
{
	class ChatFormatter
	{
	public:
		static fig::string Dialogue(fig::string_view text) noexcept;
		static fig::string Action(fig::string_view text) noexcept;
		static fig::string Thought(fig::string_view text) noexcept;
		static fig::string Director(fig::string_view text) noexcept;
		static fig::string Narration(fig::string_view text) noexcept;

		static fig::string Wrap(fig::string_view text, MessageType msgType) noexcept;
		static fig::string_view Unwrap(fig::string_view text) noexcept;
		static [[nodiscard]] fig::string Unwrap(fig::string_view text, MessageType msgType) noexcept;
		static bool UnwrapInplace(fig::string& text, MessageType msgType) noexcept;

		static std::pair<fig::string_view, fig::string_view> GetMessageTags(MessageType msgType) noexcept;
		static std::pair<fig::string, fig::string> GetTagAndName(fig::string_view text);

		static const std::array<fig::string, 5>& GetOpeningTags() noexcept;
		static const std::array<fig::string, 5>& GetClosingTags() noexcept;
		static fig::string_list GetFormattingTags() noexcept;
		static MessageType DetectMessageType(fig::string_view text) noexcept;
		static MessageType DetectMessageType(fig::string_view text, bool& out_bComplete) noexcept;
		static fig::string& UndressMessage(fig::string& text);
		static fig::string& CompleteMessage(fig::string& text);
		static MessageType GetMessageTypeForTag(fig::string_view tag);
		static void StripEndTag(fig::string& message) noexcept;

		static std::vector<Message> AnalyseMessage(fig::string_view message) noexcept;
		static std::vector<Message> AnalyseMessage(fig::string_view message, MessageType quotedMsgType, MessageType asteriskMsgType, MessageType defaultMsgType) noexcept;

		static fig::string FormatMessage(fig::string_view message, fig::string_view identifier, MessageType msgType) noexcept;
		static std::vector<Message> UnformatMessage(fig::string_view text) noexcept;
		static std::vector<Message> ProcessMessage(fig::string_view message) noexcept;
		static fig::string CreateMessagePrefix(fig::string_view identifier, MessageType msgType) noexcept;
	};
}