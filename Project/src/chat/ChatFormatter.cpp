#include <pch.h>
#include "chat/ChatFormatter.h"

namespace fig::chat
{
	namespace Tags
	{
		namespace Open
		{
			constexpr fig::const_string Dialogue = "dialogue";
			constexpr fig::const_string Action = "emote";
			constexpr fig::const_string Thought = "thinking";
			constexpr fig::const_string Narration = "narration";
			constexpr fig::const_string Direction = "director";
		}

		namespace Close
		{
			constexpr fig::const_string Dialogue = "/dialogue";
			constexpr fig::const_string Action = "/emote";
			constexpr fig::const_string Thought = "/thinking";
			constexpr fig::const_string Narration = "/narration";
			constexpr fig::const_string Direction = "/director";
		}
		
		constexpr fig::const_string StateReport = "change";
	}

	namespace Symbols
	{
		namespace Open
		{
			constexpr fig::const_string Dialogue = "\"";
			constexpr fig::const_string Action = "*";
			constexpr fig::const_string Thought = "((";
			constexpr fig::const_string Narration = "[";
			constexpr fig::const_string Direction = "{{";
		}

		namespace Close
		{
			constexpr fig::const_string Dialogue = "\"";
			constexpr fig::const_string Action = "*";
			constexpr fig::const_string Thought = "))";
			constexpr fig::const_string Narration = "]";
			constexpr fig::const_string Direction = "}}";
		}
		
		constexpr fig::const_string StateReport = "change";
	}

	static std::array<fig::string, 5> const opening_tags {
		std::format("<{0}=\"", Tags::Open::Dialogue),
		std::format("<{0}=\"", Tags::Open::Action),
		std::format("<{0}=\"", Tags::Open::Thought),
		std::format("<{0}>",   Tags::Open::Narration),
		std::format("<{0}>",   Tags::Open::Direction),
	};

	static std::array<fig::string, 5> const closing_tags {
		std::format("<{0}>", Tags::Close::Dialogue),
		std::format("<{0}>", Tags::Close::Action),
		std::format("<{0}>", Tags::Close::Thought),
		std::format("<{0}>", Tags::Close::Narration),
		std::format("<{0}>", Tags::Close::Direction),
	};

	constexpr std::array<const fig::string_view, 5> opening_symbols {
		Symbols::Open::Dialogue,
		Symbols::Open::Action,
		Symbols::Open::Thought,
		Symbols::Open::Narration,
		Symbols::Open::Direction,
	};

	constexpr std::array<const fig::string_view, 5> closing_symbols {
		Symbols::Close::Dialogue,
		Symbols::Close::Action,
		Symbols::Close::Thought,
		Symbols::Close::Narration,
		Symbols::Close::Direction,
	};

	static constexpr std::array<MessageType, 5> tag_types = { MessageType::Dialogue, MessageType::Action, MessageType::Thought, MessageType::Narration, MessageType::Direction };

	const std::array<fig::string, 5>& ChatFormatter::GetOpeningTags() noexcept
	{
		return opening_tags;
	}

	const std::array<fig::string, 5>& ChatFormatter::GetClosingTags() noexcept
	{
		return closing_tags;
	}

	fig::string_list ChatFormatter::GetFormattingTags() noexcept
	{
		fig::string_list tags;
		tags.reserve(opening_tags.size() + closing_tags.size());
		tags.insert(tags.end(), opening_tags.begin(), opening_tags.end());
		tags.insert(tags.end(), closing_tags.begin(), closing_tags.end());
		return tags;
	}

	std::pair<fig::string_view, fig::string_view> ChatFormatter::GetMessageTags(MessageType msgType) noexcept
	{
		switch (msgType)
		{
		case MessageType::Dialogue:
			return std::pair { Tags::Open::Dialogue, Tags::Close::Dialogue };
		case MessageType::Action:
			return std::pair { Tags::Open::Action, Tags::Close::Action };
		case MessageType::Thought:
			return std::pair { Tags::Open::Thought, Tags::Close::Thought };
		case MessageType::Narration:
			return std::pair { Tags::Open::Narration, Tags::Close::Narration };
		case MessageType::Direction:
			return std::pair { Tags::Open::Direction, Tags::Close::Direction };
		default:
			return {};
		}
	}

	std::pair<fig::string, fig::string> ChatFormatter::GetTagAndName(fig::string_view text)
	{
		size_t pos_begin = text.find('<');
		if (pos_begin == fig::npos)
			return {};
		size_t pos_end = text.find('>', pos_begin);
		if (pos_end == fig::npos)
			pos_end = text.length();

		fig::string tag;
		size_t pos_equals = text.find('=', pos_begin + 1);
		if (pos_equals == fig::npos)
		{
			tag = trim(text.substr(pos_begin + 1, pos_end - pos_begin - 1));
			return std::pair { tag, fig::string {} };
		}

		tag = trim(text.substr(pos_begin + 1, pos_equals - pos_begin - 1));
		fig::string name = fig::string { trim(text.substr(pos_equals + 1, pos_end - pos_equals - 1)) };
		replace_all_inplace(name, "\"", "");
		return std::pair { tag, name };
	}

	MessageType ChatFormatter::DetectMessageType(fig::string_view text) noexcept
	{
		bool tmp;
		return DetectMessageType(text, tmp);
	}

	MessageType ChatFormatter::DetectMessageType(fig::string_view text, bool& out_bComplete) noexcept
	{
		auto patterns = std::vector<std::tuple<fig::string, MessageType>> {
			{ std::format("<{0}", Tags::Open::Dialogue),	MessageType::Dialogue },
			{ std::format("<{0}", Tags::Open::Action),		MessageType::Action },
			{ std::format("<{0}", Tags::Open::Thought),		MessageType::Thought },
			{ std::format("<{0}", Tags::Open::Narration),	MessageType::Narration },
			{ std::format("<{0}", Tags::Open::Direction),	MessageType::Direction },
		};

		size_t last_pos = fig::npos;
		MessageType msgType = MessageType::Undefined;
		for (int i = 0; i < patterns.size(); ++i)
		{
			size_t pos = text.rfind(std::get<0>(patterns[i]), fig::npos);
			if (pos != fig::npos && (last_pos == fig::npos || pos > last_pos))
			{
				last_pos = pos;
				msgType = std::get<1>(patterns[i]);
			}
		}

		out_bComplete = false;
		for (auto& tag : closing_tags)
		{
			size_t pos_end = text.rfind(tag, fig::npos);
			if (pos_end != fig::npos && pos_end > last_pos)
			{
				out_bComplete = true;
				break;
			}
		}

		return msgType;
	}

	fig::string& ChatFormatter::CompleteMessage(fig::string& text)
	{
		bool bComplete;
		auto msgType = DetectMessageType(text, bComplete);
		if (bComplete)
			return text;

		switch (msgType)
		{
		case MessageType::Undefined:
			text = std::format("<{1}=\"{{character}}\">{0}<{2}>", text, Tags::Open::Dialogue, Tags::Close::Dialogue);
			break;
		case MessageType::Dialogue:
			text.append(std::format("{1}<{0}>", Tags::Close::Dialogue, Symbols::Close::Dialogue));
			break;
		case MessageType::Action:
			text.append(std::format("{1}<{0}>", Tags::Close::Action, Symbols::Close::Action));
			break;
		case MessageType::Thought:
			text.append(std::format("{1}<{0}>", Tags::Close::Thought, Symbols::Close::Thought));
			break;
		case MessageType::Narration:
			text.append(std::format("{1}<{0}>", Tags::Close::Narration, Symbols::Close::Narration));
			break;
		case MessageType::Direction:
			text.append(std::format("{1}<{0}>", Tags::Close::Direction, Symbols::Close::Direction));
			break;
		case MessageType::SystemMessage:
		default:
			break;
		}
		return text;
	}

	MessageType ChatFormatter::GetMessageTypeForTag(fig::string_view tag)
	{
		if (tag == Tags::Open::Dialogue)
			return MessageType::Dialogue;
		else if (tag == Tags::Open::Action)
			return MessageType::Action;
		else if (tag == Tags::Open::Thought)
			return MessageType::Thought;
		else if (tag == Tags::Open::Narration)
			return MessageType::Narration;
		else if (tag == Tags::Open::Direction)
			return MessageType::Direction;
		else if (tag == Tags::StateReport)
			return MessageType::StateReport;
		return MessageType::Undefined;
	}

	void ChatFormatter::StripEndTag(fig::string& message) noexcept
	{
		size_t pos_end = message.rfind("</", fig::npos);
		if (pos_end != fig::npos)
			message = message.substr(0, pos_end);
		
		for (size_t i = 0; i < closing_symbols.size(); ++i)
		{
			if (message.ends_with(closing_symbols[i]))
				message = message.substr(0, message.size() - closing_symbols[i].size());
		}
	}

	fig::string ChatFormatter::FormatMessage(fig::string_view message, fig::string_view identifier, MessageType msgType) noexcept
	{
		switch (msgType)
		{
		case MessageType::Dialogue:
			return std::format("<{2}=\"{0}\">{1}<{3}>", identifier, Dialogue(message), Tags::Open::Dialogue, Tags::Close::Dialogue);
			break;
		case MessageType::Action:
			return std::format("<{2}=\"{0}\">{1}<{3}>", identifier, Action(message), Tags::Open::Action, Tags::Close::Action);
			break;
		case MessageType::Thought:
			return std::format("<{2}=\"{0}\">{1}<{3}>", identifier, Thought(message), Tags::Open::Thought, Tags::Close::Thought);
			break;
		case MessageType::Narration:
			return std::format("<{1}>{0}<{2}>", Narration(message), Tags::Open::Narration, Tags::Close::Narration);
			break;
		case MessageType::Direction:
			return std::format("<{1}>{0}<{2}>", Director(message), Tags::Open::Direction, Tags::Close::Direction);
		}
		return {};
	}

	fig::string ChatFormatter::Dialogue(fig::string_view text) noexcept
	{
		return std::format("{1}{0}{2}", text, Symbols::Open::Dialogue, Symbols::Close::Dialogue);
	}

	fig::string ChatFormatter::Action(fig::string_view text) noexcept
	{
		return std::format("{1}{0}{2}", text, Symbols::Open::Action, Symbols::Close::Action);
	}

	fig::string ChatFormatter::Thought(fig::string_view text) noexcept
	{
		return std::format("{1}{0}{2}", text, Symbols::Open::Thought, Symbols::Close::Thought);
	}

	fig::string ChatFormatter::Director(fig::string_view text) noexcept
	{
		return std::format("{1}{0}{2}", text, Symbols::Open::Direction, Symbols::Close::Direction);
	}

	fig::string ChatFormatter::Narration(fig::string_view text) noexcept
	{
		return std::format("{1}{0}{2}", text, Symbols::Open::Narration, Symbols::Close::Narration);
	}

	fig::string ChatFormatter::Wrap(fig::string_view text, MessageType msgType) noexcept
	{
		switch (msgType)
		{
		case MessageType::Dialogue:
			return Dialogue(text);
		case MessageType::Action:
			return Action(text);
		case MessageType::Thought:
			return Thought(text);
		case MessageType::Narration:
			return Narration(text);
		case MessageType::Direction:
			return Director(text);
		default:
			return fig::string { text };
		}
	}

	fig::string_view ChatFormatter::Unwrap(fig::string_view text) noexcept
	{
		for (size_t i = 0; i < opening_symbols.size(); ++i)
		{
			if (text.starts_with(opening_symbols[i]) and text.ends_with(closing_symbols[i]))
				return text.substr(opening_symbols[i].size(), text.size() - (opening_symbols[i].size() + closing_symbols[i].size()));
		}
		return text;
	}

	fig::string ChatFormatter::Unwrap(fig::string_view text, MessageType msgType) noexcept
	{
		fig::string prefix, suffix;
		switch (msgType)
		{
		case MessageType::Dialogue:		prefix = Symbols::Open::Dialogue;	suffix = Symbols::Close::Dialogue; break;
		case MessageType::Action:		prefix = Symbols::Open::Action;		suffix = Symbols::Close::Action; break;
		case MessageType::Narration:	prefix = Symbols::Open::Narration;	suffix = Symbols::Close::Narration; break;
		case MessageType::Direction:	prefix = Symbols::Open::Direction;	suffix = Symbols::Close::Direction; break;
		case MessageType::Thought:		prefix = Symbols::Open::Thought;	suffix = Symbols::Close::Thought; break;
		default:
			return fig::string { text };
		}
		fig::string result { text };
		if (non_empty(prefix) and result.starts_with(prefix))
			result = result.substr(prefix.size());
		if (non_empty(suffix) and result.ends_with(prefix))
			result = result.substr(0, result.size() - suffix.size());
		return result;
	}

	bool ChatFormatter::UnwrapInplace(fig::string& text, MessageType msgType) noexcept
	{
		fig::string prefix, suffix;
		switch (msgType)
		{
		case MessageType::Dialogue:		prefix = Symbols::Open::Dialogue;	suffix = Symbols::Close::Dialogue; break;
		case MessageType::Action:		prefix = Symbols::Open::Action;		suffix = Symbols::Close::Action; break;
		case MessageType::Narration:	prefix = Symbols::Open::Narration;	suffix = Symbols::Close::Narration; break;
		case MessageType::Direction:	prefix = Symbols::Open::Direction;	suffix = Symbols::Close::Direction; break;
		case MessageType::Thought:		prefix = Symbols::Open::Thought;	suffix = Symbols::Close::Thought; break;
		default:
			return false;
		}

		bool bChanged = false;
		if (non_empty(prefix) and text.starts_with(prefix))
		{
			text = text.substr(prefix.size());
			bChanged = true;
		}
		if (non_empty(suffix) and text.ends_with(suffix))
		{
			text = text.substr(0, text.size() - suffix.size());
			bChanged = true;
		}
		return bChanged;
	}

	struct Span
	{
		MessageType msgType {};
		size_t start;
		size_t end; // exclusive
		size_t length() const { return end - start; }
	};

	static size_t find_next(fig::string_view text, fig::string_view substring, size_t start = 0)
	{
		char ch = substring[0];
		for (size_t pos = start; pos <= text.size() - substring.size(); ++pos)
		{
			if (text[pos] == ch)
			{
				bool match = true;
				for (size_t n = 1; n < substring.size(); ++n)
				{
					if (text[pos + n] != substring[n])
					{
						match = false;
						break;
					}
				}
				if (match)
					return pos;
			}
		}
		return fig::npos;
	}

	static bool in_span(size_t pos, const std::vector<Span>& spans)
	{
		if (pos == fig::npos)
			return false;

		for (auto const& s : spans)
		{
			if (pos >= s.start && pos < s.end)
				return true;
		}
		return false;
	}

	static void mark_spans(fig::string_view s, MessageType msgType, fig::string_view open, fig::string_view close, std::vector<Span>& spans)
	{
		if (open.size() > s.size())
			return;

		size_t pos_open = find_next(s, open);
		while (pos_open != fig::npos)
		{
			if (in_span(pos_open, spans))
			{
				pos_open = find_next(s, open, pos_open + 1);
				continue;
			}

			size_t pos_close = find_next(s, close, pos_open + open.size());
			if (in_span(pos_open, spans))
			{
				pos_close = find_next(s, close, pos_close + 1);
				continue;
			}

			if (pos_close == fig::npos)
				return;

			spans.push_back(Span { msgType, pos_open, pos_close + close.size() });
			pos_open = find_next(s, open, pos_close + close.size());
		}
	}

	static void fill_gaps(fig::string_view s, MessageType msgType, std::vector<Span>& spans)
	{
		auto CheckAndAdd = [msgType, &spans](size_t pos, size_t len) {
			if (len != 0)
				spans.push_back(Span { msgType, pos, pos + len });
			return true;
		};

		// Sort spans
		std::sort(spans.begin(), spans.end(), [](Span a, Span b) {
			return a.start < b.start;
		});

		size_t length = s.length();

		if (spans.size() == 0)
		{
			CheckAndAdd(0, length);
			return;
		}

		size_t n = spans.size() - 1;
		CheckAndAdd(spans[spans.size() - 1].end, length - spans[spans.size() - 1].end); // Tail
		CheckAndAdd(0, spans[0].start); // Head

		for (size_t i = 0; i < n; ++i)
		{
			auto& first = spans[i];
			auto& second = spans[i + 1];
			if (first.end < second.start)
				CheckAndAdd(first.end, second.start - first.end);
		}

		// Sort again
		std::sort(spans.begin(), spans.end(), [](Span a, Span b) {
			return a.start < b.start;
		});
	}

	static void trim_spans(const fig::string s, std::vector<Span>& spans)
	{
		for (auto& span : spans)
		{
			for (size_t pos = span.end - 1; pos > span.start; --pos)
			{
				if (std::isspace((unsigned char)s[pos]))
					span.end = pos;
				else
					break;
			}

			for (size_t pos = span.start; pos < span.end; ++pos)
			{
				span.start = pos;
				if (!std::isspace((unsigned char)s[pos]))
					break;
			}
		}
	}

	std::pair<fig::string, std::vector<ChatFormatter::MessagePiece>> ChatFormatter::ProcessMessage(fig::string_view message, fig::string_view identifier) noexcept
	{
		size_t pos = 0;
		size_t length = message.size();

		fig::string sMessage { trim(message) };
		/*for (size_t i = 0; i < opening_symbols.size(); ++i)
		{
			if (sMessage.starts_with(opening_symbols[i]) and not sMessage.ends_with(closing_symbols[i].back()))
			{
				sMessage += closing_symbols[i];
				break;
			}
		}*/

		std::vector<Span> spans;
		spans.reserve(64);

		mark_spans(sMessage, MessageType::Narration, Symbols::Open::Narration, Symbols::Close::Narration, spans);
		mark_spans(sMessage, MessageType::Thought, Symbols::Open::Thought, Symbols::Close::Thought, spans);
		mark_spans(sMessage, MessageType::Direction, Symbols::Open::Direction, Symbols::Close::Direction, spans);
		mark_spans(sMessage, MessageType::Action, "***", "***", spans);
		mark_spans(sMessage, MessageType::Action, "**", "**", spans);
		mark_spans(sMessage, MessageType::Action, Symbols::Open::Action, Symbols::Close::Action, spans);
		mark_spans(sMessage, MessageType::Dialogue, Symbols::Open::Dialogue, Symbols::Close::Dialogue, spans);

		fill_gaps(sMessage, MessageType::Dialogue, spans);
		trim_spans(sMessage, spans);

		std::vector<MessagePiece> subMessages;
		fig::string result;
		result.reserve(256);
		for (auto& span : spans)
		{
			fig::string text = sMessage.substr(span.start, span.end - span.start);
			text = Unwrap(trim(text));

			if (empty_or_whitespace(text))
				continue;

			if (span.msgType == MessageType::Dialogue) // Minor processing for correctness
			{
				fig::wstring uniText = from_utf8(text);
				if (!std::iswpunct(uniText.front()) && !std::iswupper(uniText.front()))
					uniText[0] = std::toupper(uniText[0]); // Uppercase first letter
				if (!std::iswpunct(uniText.back()))
					uniText.append(L"."); // Require punctuation
				text = to_utf8(uniText);
			}

			if (result.length() > 0)
				result.append(" ");

			result.append(ChatFormatter::FormatMessage(text, identifier, span.msgType));

			subMessages.push_back(MessagePiece {
				span.msgType,
				text,
			});
		}

		return std::pair { 
			std::move(result),		// processed message
			std::move(subMessages)	// pieces
		};
	}

	std::vector<ChatFormatter::MessagePiece> ChatFormatter::ProcessMessage(fig::string_view message) noexcept
	{
		size_t pos = 0;
		size_t length = message.size();

		fig::string sMessage { trim(message) };
		/*for (size_t i = 0; i < opening_symbols.size(); ++i)
		{
			if (sMessage.starts_with(opening_symbols[i]) and not sMessage.ends_with(closing_symbols[i].back()))
			{
				sMessage += closing_symbols[i];
				break;
			}
		}*/

		std::vector<Span> spans;
		spans.reserve(64);

		mark_spans(sMessage, MessageType::Narration, Symbols::Open::Narration, Symbols::Close::Narration, spans);
		mark_spans(sMessage, MessageType::Thought, Symbols::Open::Thought, Symbols::Close::Thought, spans);
		mark_spans(sMessage, MessageType::Direction, Symbols::Open::Direction, Symbols::Close::Direction, spans);
		mark_spans(sMessage, MessageType::Action, "***", "***", spans);
		mark_spans(sMessage, MessageType::Action, "**", "**", spans);
		mark_spans(sMessage, MessageType::Action, Symbols::Open::Action, Symbols::Close::Action, spans);
		mark_spans(sMessage, MessageType::Dialogue, Symbols::Open::Dialogue, Symbols::Close::Dialogue, spans);

		fill_gaps(sMessage, MessageType::Dialogue, spans);
		trim_spans(sMessage, spans);

		std::vector<MessagePiece> subMessages;
		for (auto& span : spans)
		{
			fig::string text = sMessage.substr(span.start, span.end - span.start);
			text = Unwrap(trim(text));

			if (empty_or_whitespace(text))
				continue;

			if (span.msgType == MessageType::Dialogue) // Minor processing for correctness
			{
				fig::wstring uniText = from_utf8(text);
				if (!std::iswpunct(uniText.front()) && !std::iswupper(uniText.front()))
					uniText[0] = std::toupper(uniText[0]); // Uppercase first letter
				if (!std::iswpunct(uniText.back()))
					uniText.append(L"."); // Require punctuation
				text = to_utf8(uniText);
			}

			subMessages.push_back(MessagePiece {
				span.msgType,
				text,
			});
		}

		return subMessages;
	}

	static fig::string GetSignature(fig::string_view message) noexcept
	{
		std::vector<Span> spans;
		mark_spans(message, MessageType::Action, "***", "***", spans);
		mark_spans(message, MessageType::Action, "**", "**", spans);
		mark_spans(message, MessageType::Action, Symbols::Open::Action, Symbols::Close::Action, spans);
		mark_spans(message, MessageType::Dialogue, Symbols::Open::Dialogue, Symbols::Close::Dialogue, spans);
		fill_gaps(message, MessageType::Narration, spans);
		std::ranges::sort(spans, {}, &Span::start);

		fig::string signature;
		for (const Span& span : spans)
		{
			if (message.find_first_not_of(" \t\r\n", span.start) >= span.end)
				continue;

			char marker = 'N';
			if (span.msgType == MessageType::Dialogue)
				marker = 'D';
			else if (span.msgType == MessageType::Action)
				marker = 'A';

			if (signature.find(marker) == fig::string::npos)
				signature += marker;
			if (signature.size() == 3)
				break;
		}
		return signature;
	}

	std::vector<ChatFormatter::MessagePiece> ChatFormatter::AnalyseMessage(fig::string_view message) noexcept
	{
		// Attempt to disambiguate dialogue, actions, and narration
		auto signature = GetSignature(message);

		MessageType asteriskMsgType = MessageType::Action;
		MessageType defaultMsgType = MessageType::Narration;

		if (signature.size() < 3)
		{
			if (signature == "N") // Plain text: Assume dialogue
			{
				defaultMsgType = MessageType::Dialogue;
			}
			else if (signature == "A") // Asterisks: Assume narration
			{
				asteriskMsgType = MessageType::Narration;
			}
			else if (signature == "AD") // Asterisks -> Quotes: Assume narration, dialogue
			{
				asteriskMsgType = MessageType::Narration;
			}
			else if (signature == "AN") // Asterisks -> Plain: Assume narration, dialogue
			{
				asteriskMsgType = MessageType::Narration;
				defaultMsgType = MessageType::Dialogue;
			}
			else if (signature == "NA") // Plain -> Asterisks : Assume dialogue, action
			{
				asteriskMsgType = MessageType::Action;
				defaultMsgType = MessageType::Dialogue;
			}
			else if (signature == "ND") // Plain -> Quotes : Assume narration, dialogue
			{
				defaultMsgType = MessageType::Narration;
			}
		}

		return AnalyseMessage(message, MessageType::Dialogue, asteriskMsgType, defaultMsgType);
	}

	std::vector<ChatFormatter::MessagePiece> ChatFormatter::AnalyseMessage(fig::string_view message, MessageType quotedMsgType, MessageType asteriskMsgType, MessageType defaultMsgType) noexcept
	{
		std::vector<MessagePiece> subMessages;
		auto paragraphs = split_paragraphs(message);

		for (auto& paragraph : paragraphs)
		{
			fig::string sMessage { paragraph };
			char first = sMessage[0];
			char last = 0;
			if (first == '"' || first == '*')
				last = first;
			if (last != 0)
			{
				size_t pos_last = sMessage.find(last, 1);
				if (pos_last == fig::npos)
					sMessage += last;
			}

			std::vector<Span> spans;
			spans.reserve(64);

			mark_spans(sMessage, asteriskMsgType, "***", "***", spans);
			mark_spans(sMessage, asteriskMsgType, "**", "**", spans);
			mark_spans(sMessage, asteriskMsgType, Symbols::Open::Action, Symbols::Close::Action, spans);
 			mark_spans(sMessage, quotedMsgType, Symbols::Open::Dialogue, Symbols::Close::Dialogue, spans);
			fill_gaps(sMessage, defaultMsgType, spans);
			trim_spans(sMessage, spans);

			for (auto& span : spans)
			{
				fig::string text = sMessage.substr(span.start, span.end - span.start);
				text = Unwrap(trim(text));
				if (empty_or_whitespace(text))
					continue;

				subMessages.push_back(MessagePiece {
					span.msgType,
					text,
				});
			}
		}

		// Combine submessages of same type
		size_t index_write = 0;
		for (size_t index_read = 1; index_read < subMessages.size(); index_read++)
		{
			if (subMessages[index_write].msgType == subMessages[index_read].msgType)
			{
				subMessages[index_write].content += "\n\n";
				subMessages[index_write].content += subMessages[index_read].content;
			}
			else
			{
				index_write++;
				if (index_write != index_read)
					subMessages[index_write] = std::move(subMessages[index_read]);
			}
		}
		if (not subMessages.empty())
			subMessages.erase(subMessages.begin() + index_write + 1, subMessages.end());
		return subMessages;
	}

	fig::string ChatFormatter::CreateMessagePrefix(fig::string_view identifier, MessageType msgType) noexcept
	{
		if (msgType == MessageType::Dialogue)
			return std::format("<{0}=\"{1}\">", Tags::Open::Dialogue, identifier);
		else if (msgType == MessageType::Action)
			return std::format("<{0}=\"{1}\">", Tags::Open::Action, identifier);
		else if (msgType == MessageType::Thought)
			return std::format("<{0}=\"{1}\">", Tags::Open::Thought, identifier);
		else if (msgType == MessageType::Narration)
			return std::format("<{0}>", Tags::Open::Narration);
		else if (msgType == MessageType::Direction)
			return std::format("<{0}>", Tags::Open::Direction);
		return "";
	}

	static size_t PartialClosingLength(fig::string_view text, fig::string_view closing)
	{
		size_t length = std::min(text.size(), closing.size() - 1);
		for (; length > 0; --length)
		{
			if (text.ends_with(closing.substr(0, length)))
				return length;
		}
		return 0;
	}

	static size_t ParseSubMessage(fig::string_view text, size_t position, ChatFormatter::MessagePiece& message)
	{
		fig::string_view remaining = text.substr(position);
		for (size_t tagIndex = 0; tagIndex < tag_types.size(); ++tagIndex)
		{
			fig::string_view opening = opening_tags[tagIndex];
			if (!remaining.starts_with(opening))
				continue;

			remaining.remove_prefix(opening.size());
			if (opening.ends_with('"'))
			{
				size_t identifierEnd = remaining.find("\">");
				if (identifierEnd == fig::string_view::npos)
					return fig::string_view::npos;

				remaining.remove_prefix(identifierEnd + 2);
			}

			fig::string_view closing = closing_tags[tagIndex];
			size_t closePosition = remaining.find(closing);
			size_t contentLength = closePosition;
			size_t consumed = closePosition + closing.size();
			if (closePosition == fig::string_view::npos)
			{
				contentLength = remaining.size() - PartialClosingLength(remaining, closing);
				consumed = remaining.size();
			}

			message.msgType = tag_types[tagIndex];
			message.content = ChatFormatter::Unwrap(remaining.substr(0, contentLength));
			return text.size() - remaining.size() + consumed;
		}
		return fig::string_view::npos;
	}

	std::vector<ChatFormatter::MessagePiece> ChatFormatter::UnformatMessage(fig::string_view text) noexcept
	{
		std::vector<MessagePiece> messages;
		size_t position = text.find('<');
		while (position != fig::string_view::npos)
		{
			MessagePiece message;
			if (size_t end = ParseSubMessage(text, position, message); end != fig::string_view::npos)
			{
				message.content = Unwrap(message.content);
				messages.push_back(std::move(message));
				position = text.find('<', end);
			}
			else
				position = text.find('<', position + 1);
		}
		return messages;
	}

	fig::string& ChatFormatter::UndressMessage(fig::string& text)
	{
		if (text.empty())
			return text;

		size_t position = text.find('<');
		if (position != fig::string_view::npos)
		{
			MessagePiece message;
			if (size_t end = ParseSubMessage(text, position, message); end != fig::string_view::npos)
			{
				text = Unwrap(message.content, message.msgType);
				return text;
			}
		}
		return text;
	}
}