#include <pch.h>
#include <codecvt>
#include <cwctype>
#include <sstream>
#include <ios.hpp>
#include "gui/TextBase.h"

namespace fig
{
	void ltrim_inplace(fig::string& s)
	{
		s.erase(s.begin(), std::find_if(s.begin(), s.end(), [](unsigned char ch) {
			return !std::isspace(ch);
		}));
	}

	fig::string ltrim(const fig::string& in)
	{
		fig::string s(in);
		s.erase(s.begin(), std::find_if(s.begin(), s.end(), [](unsigned char ch) {
			return !std::isspace(ch);
		}));
		return s;
	}

	void rtrim_inplace(fig::string& s)
	{
		s.erase(std::find_if(s.rbegin(), s.rend(), [](unsigned char ch) {
			return !std::isspace(ch);
		}).base(), s.end());
	}

	fig::string rtrim(const fig::string& in)
	{
		fig::string s(in);
		s.erase(std::find_if(s.rbegin(), s.rend(), [](unsigned char ch) {
			return !std::isspace(ch);
		}).base(), s.end());
		return s;
	}

	fig::string trim(fig::string&& in)
	{
		fig::string s(std::move(in));
		trim_inplace(s);
		return s;
	}

	fig::string_view rtrim(fig::string_view text)
	{
		constexpr fig::string_view whitespace = " \t\n\r\f\v\b";
		auto end = text.find_last_not_of(whitespace);
		if (end == fig::string_view::npos)
			return {};
		return text.substr(0, end + 1);
	}

	fig::string_view ltrim(fig::string_view text)
	{
		constexpr fig::string_view whitespace = " \t\n\r\f\v\b";
		auto start = text.find_first_not_of(whitespace);
		if (start == fig::string_view::npos)
			return {};
		return text.substr(start);
	}

	fig::string_view trim(fig::string_view text)
	{
		constexpr fig::string_view whitespace = " \t\n\r\f\v\b";
		auto start = text.find_first_not_of(whitespace);
		if (start == fig::string_view::npos)
			return {};
		auto end = text.find_last_not_of(whitespace);
		return text.substr(start, end - start + 1);
	}

	void ltrim_inplace(wstring& s)
	{
		s.erase(s.begin(), std::find_if(s.begin(), s.end(), [](wint_t ch) {
			return !std::iswspace(ch); 
		}));
	}

	wstring ltrim(const wstring& in)
	{
		wstring s(in);
		s.erase(s.begin(), std::find_if(s.begin(), s.end(), [](wint_t ch) {
			return !std::iswspace(ch); 
		}));
		return s;
	}

	void rtrim_inplace(wstring& s)
	{
		s.erase(std::find_if(s.rbegin(), s.rend(), [](wint_t ch) {
			return !std::iswspace(ch);
		}).base(), s.end());
	}

	wstring rtrim(const wstring& in)
	{
		wstring s(in);
		s.erase(std::find_if(s.rbegin(), s.rend(), [](wint_t ch) {
			return !std::iswspace(ch);
		}).base(), s.end());
		return s;
	}

	wstring trim(wstring&& in)
	{
		wstring s(std::move(in));
		trim_inplace(s);
		return s;
	}

	fig::string_view truncate(fig::string_view text, size_t length)
	{
		if (text.length() <= length)
			return text;
		return text.substr(0, length);
	}

	fig::string truncate(const fig::string& text, size_t length)
	{
		if (text.length() <= length)
			return text;
		return text.substr(0, length);
	}

	bool empty_or_whitespace(fig::string_view s) noexcept
	{
		static constexpr const_string ws { " \t\r\n\v\f" };
		return s.size() == 0 || s.find_first_not_of(ws.data(), 0, ws.length()) == fig::npos;
	}

	bool empty_or_whitespace(const wstring& s) noexcept
	{
		static constexpr std::wstring_view ws { L" \t\r\n\v\f" };
		return s.size() == 0 || s.find_first_not_of(ws.data(), 0, ws.length()) == fig::npos;
	}

	bool is_whitespace(char ch) noexcept
	{
		return std::isspace(static_cast<unsigned char>(ch));
	}

	bool is_punctuation(char ch) noexcept
	{
		return std::ispunct(static_cast<unsigned char>(ch));
	}

	bool is_whitespace(char32_t codepoint) noexcept
	{
		if (codepoint == ' ' or (codepoint >= '\t' and codepoint <= '\r'))
			return true;
		if (codepoint == 0x85 or codepoint == 0xA0 or codepoint == 0x1680 or codepoint == 0x3000)
			return true;
		return (codepoint >= 0x2000 and codepoint <= 0x200A) or codepoint == 0x2028 or codepoint == 0x2029 or codepoint == 0x202F or codepoint == 0x205F;
	}

	bool is_punctuation(char32_t codepoint) noexcept
	{
		if (codepoint < 0x80)
			return (codepoint >= '!' and codepoint <= '/') or (codepoint >= ':' and codepoint <= '@') or (codepoint >= '[' and codepoint <= '`') or (codepoint >= '{' and codepoint <= '~');
		if (codepoint == 0xA1 or codepoint == 0xA7 or codepoint == 0xAB or codepoint == 0xB6 or codepoint == 0xB7 or codepoint == 0xBB or codepoint == 0xBF)
			return true;
		return (codepoint >= 0x2010 and codepoint <= 0x2027) or (codepoint >= 0x2030 and codepoint <= 0x205E) or (codepoint >= 0x3001 and codepoint <= 0x3003);
	}

	fig::string lcase(const fig::string& str)
	{
		wstring s = from_utf8(str);
		std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return std::towlower(c); });
		return to_utf8(s);
	}

	fig::string ucase(const fig::string& str)
	{
		wstring s = from_utf8(str);
		std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return std::towupper(c); });
		return to_utf8(s);
	}

	fig::string lcase(string_view str)
	{
		wstring s = from_utf8(str);
		std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return std::towlower(c); });
		return to_utf8(s);
	}

	fig::string ucase(string_view str)
	{
		wstring s = from_utf8(str);
		std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return std::towupper(c); });
		return to_utf8(s);
	}

	fig::string& lcase_inplace(fig::string& str)
	{
		wstring s = from_utf8(str);
		std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return std::towlower(c); });
		str = to_utf8(s);
		return str;
	}

	fig::string& ucase_inplace(fig::string& str)
	{
		wstring s = from_utf8(str);
		std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return std::towupper(c); });
		str = to_utf8(s);
		return str;
	}

	wstring lcase(const wstring& str)
	{
		wstring s = str;
		std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return std::towlower(c); });
		return s;
	}

	wstring ucase(const wstring& str)
	{
		wstring s = str;
		std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return std::towupper(c); });
		return s;
	}

	wstring& lcase_inplace(wstring& str)
	{
		for (size_t i = 0; i < str.length(); ++i)
			str[i] = static_cast<wchar_t>(std::towlower(static_cast<wint_t>(str[i])));
		return str;
	}

	wstring& ucase_inplace(wstring& str)
	{
		for (size_t i = 0; i < str.length(); ++i)
			str[i] = static_cast<wchar_t>(std::towupper(static_cast<wint_t>(str[i])));
		return str;
	}

	int compare(const fig::string& a, const fig::string& b, bool ignore_case)
	{
		wstring wa = from_utf8(a);
		wstring wb = from_utf8(b);

		if (ignore_case)
		{
			wa = lcase(wa);
			wb = lcase(wb);
		}
		if (wa < wb)
			return -1;
		if (wa > wb)
			return 1;
		return 0;
	}

	bool equals(const fig::string& a, const fig::string& b, bool ignore_case)
	{
		if (!ignore_case)
			return a == b;
		return compare(a, b, true) == 0;
	}

	bool equals(const string_view& a, const string_view& b, bool ignore_case)
	{
		if (a.size() != b.size())
			return false;

		return std::ranges::equal(a, b, [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); });
	}

	bool begins_with(const fig::string& str, const fig::string& prefix, bool ignore_case)
	{
		wstring wstr = from_utf8(str);
		wstring wprefix = from_utf8(prefix);

		if (wstr.size() < wprefix.size())
			return false;
		const wstring begin_piece = wstr.substr(0, wprefix.length());

		if (ignore_case)
			return std::equal(begin_piece.begin(), begin_piece.end(), wprefix.begin(), wprefix.end(), [](wchar_t a, wchar_t b) {return std::towlower(a) == std::towlower(b); });
		else
			return begin_piece == wprefix;
	}

	bool ends_with(const fig::string& str, const fig::string& suffix, bool ignore_case)
	{
		wstring wstr = from_utf8(str);
		wstring wsuffix = from_utf8(suffix);

		if (wstr.size() < wsuffix.size())
			return false;

		const wstring end_piece = wstr.substr(wstr.length() - wsuffix.length());

		if (ignore_case)
			return std::equal(end_piece.begin(), end_piece.end(), suffix.begin(), suffix.end(), [](wchar_t a, wchar_t b) {return std::towlower(a) == std::towlower(b); });
		else
			return end_piece == wsuffix;
	}

	fig::string replace(const fig::string& str, const fig::string& find, const fig::string& replace)
	{
		auto&& pos = str.find(find);
		if (pos != fig::npos)
		{
			fig::string copy = str;
			copy.replace(pos, find.length(), replace);
			return copy;
		}
		return str;
	}

	fig::string replace_all(const fig::string& str, const fig::string& find, const fig::string& replace)
	{
		auto&& pos = str.find(find);
		if (pos != fig::npos)
		{
			fig::string copy = str;
			while (pos != fig::npos)
			{
				copy.replace(pos, find.length(), replace);
				pos = copy.find(find, pos + replace.length());
			}
			return copy;
		}
		return str;
	}

	fig::string& replace_inplace(fig::string& str, const fig::string& find, const fig::string& replace)
	{
		auto&& pos = str.find(find);
		if (pos != fig::npos)
			str.replace(pos, find.length(), replace);
		return str;
	}

	fig::string& replace_all_inplace(fig::string& str, const fig::string& find, const fig::string& replace)
	{
		auto&& pos = str.find(find);
		while (pos != fig::npos)
		{
			str.replace(pos, find.length(), replace);
			pos = str.find(find, pos + replace.length());
		}
		return str;
	}

	std::vector<fig::string> split(fig::string s, char delimiter, bool removeEmpty)
	{
		std::vector<fig::string> sections;
		size_t pos = 0;
		while ((pos = s.find(delimiter)) != fig::npos)
		{
			fig::string token = s.substr(0, pos);
			if (!removeEmpty || !empty_or_whitespace(token))
				sections.push_back(token);
			s.erase(0, pos + 1);
		}
		if (!removeEmpty || !empty_or_whitespace(s))
			sections.push_back(s); // Remainder

		std::transform(sections.begin(), sections.end(), sections.begin(), [](fig::string str) {
			return trim(str);
		});

		return sections;
	}

	std::vector<fig::string> split(const fig::string& input, const std::unordered_set<char>& delimiters, bool removeEmpty)
	{
		std::vector<fig::string> result;
		fig::string token;

		for (char ch : input)
		{
			if (delimiters.find(ch) != delimiters.end())
			{
				if (!token.empty())
				{
					result.push_back(token);
					token.clear();
				}
			}
			else
				token += ch;
		}

		if (!removeEmpty || !token.empty())
			result.push_back(token);

		return result;
	}

	std::vector<fig::string_view> split_sentences(fig::string_view text, bool removeEmpty)
	{
		std::vector<fig::string_view> sentences;
		size_t pos_start = 0;

		// Exception detection
		auto is_decimal = [](fig::string_view text, size_t position) -> bool {
			bool before = position > 0 and std::isdigit(static_cast<unsigned char>(text[position - 1]));
			bool after = position + 1 < text.size() and std::isdigit(static_cast<unsigned char>(text[position + 1]));
			return before and after;
		};

		auto is_abbriviation = [](fig::string_view word) -> bool {
			static const std::unordered_set<fig::string> abbreviations =
			{
				"mr", "mrs", "ms", "dr", "prof", "sr", "jr", "st",
				"vs", "etc", "e.g", "i.e", "a.m", "p.m", "u.s", "u.k",
				"approx", "no", "vol", "fig", "cf", "al", "gen", "rev",
				"capt", "col", "cmdr", "corp", "inc", "ltd", "co",
			};

			return abbreviations.contains(lcase(fig::string { word }));
		};

		auto is_ellipsis = [](fig::string_view text, size_t position, size_t& out_length) -> bool {
			if (position + 3 <= text.size()
				and static_cast<unsigned char>(text[position]) == 0xE2
				and static_cast<unsigned char>(text[position + 1]) == 0x80
				and static_cast<unsigned char>(text[position + 2]) == 0xA6)
			{
				out_length = 3;
				return true;
			}

			size_t dotEnd = position;

			while (dotEnd < text.size() and text[dotEnd] == '.')
				++dotEnd;

			if (dotEnd - position >= 3)
			{
				out_length = dotEnd - position;
				return true;
			}
			return false;
		};

		auto is_acronym_fragment = [](fig::string_view word) -> bool {
			size_t runLength = 0;

			for (char character : word)
			{
				if (character == '.')
				{
					runLength = 0;
					continue;
				}

				if (not std::isalpha(static_cast<unsigned char>(character)))
					return false;

				++runLength;

				if (runLength > 1)
					return false;
			}

			return not word.empty();
		};

		auto preceding_word = [](fig::string_view text, size_t position) -> fig::string_view {
			const char* pText = text.data();
			const char* pWord = pText + position;

			while (pWord > pText)
			{
				const char* pPrevious = pWord;
				char32_t codepoint = SDL_StepBackUTF8(pText, &pPrevious);
				if (codepoint != '.' and (is_whitespace(codepoint) or is_punctuation(codepoint)))
					break;
				pWord = pPrevious;
			}

			return text.substr(pWord - pText, position - (pWord - pText));
		};

		const char* pText = text.data();
		const char* pCursor = pText;
		size_t remaining = text.size();
		while (remaining)
		{
			size_t position = pCursor - pText;
			char32_t character = SDL_StepUTF8(&pCursor, &remaining);

			if (character == '.')
			{
				// Check for non-breaking periods
				fig::string_view word = preceding_word(text, position);
				if (is_decimal(text, position) or is_abbriviation(word) or is_acronym_fragment(word))
					continue;

				// Check for ellipsis
				size_t ellipsis_len;
				if (is_ellipsis(text, position, ellipsis_len))
				{
					position += ellipsis_len - 1;
					continue;
				}
			}

			if (character == '.' or character == '!' or character == '?')
			{
				size_t pos_end = position + 1;

				while (pos_end < text.size() and (text[pos_end] == '.' or text[pos_end] == '!' or text[pos_end] == '?'))
					++pos_end;

				while (pos_end < text.size() and (text[pos_end] == '"' or text[pos_end] == '\'' or text[pos_end] == ')'))
					++pos_end;

				bool reachedEnd = pos_end >= text.size();
				bool followedByWhitespace = not reachedEnd and fig::is_whitespace(text[pos_end]);

				if (reachedEnd or followedByWhitespace)
				{
					fig::string_view sentence = text.substr(pos_start, pos_end - pos_start);
					size_t contentStart = sentence.find_first_not_of(" \t\r\n");

					if (contentStart != fig::string_view::npos)
						sentences.push_back(trim(sentence.substr(contentStart)));

					pos_start = pos_end;
					position = pos_end - 1;
				}
			}
		}

		if (pos_start < text.size())
		{
			fig::string_view remainder = text.substr(pos_start);
			size_t contentStart = remainder.find_first_not_of(" \t\r\n");

			if (contentStart != fig::string_view::npos)
				sentences.push_back(remainder.substr(contentStart));
		}

		if (removeEmpty)
			std::erase_if(sentences, [](auto&& s) { return s.empty(); });

		return sentences;
	}

	std::vector<fig::string_view> split_paragraphs(fig::string_view text)
	{
		std::vector<fig::string_view> paragraphs;
		size_t pos_start = 0;
		size_t pos_end = 0;
		size_t pos_curr = 0;
		int32_t numEmpty = 0;

		while (pos_curr < text.size())
		{
			size_t pos_line_start = pos_curr;
			size_t pos_line_end = text.find('\n', pos_line_start);
			if (pos_line_end == fig::string_view::npos)
				pos_line_end = text.size();

			pos_curr = pos_line_end + 1;

			if (empty_or_whitespace(text.substr(pos_line_start, pos_line_end - pos_line_start)))
			{
				numEmpty++;
				continue;
			}

			if (pos_end > pos_start && numEmpty >= 1)
			{
				paragraphs.push_back(trim(text.substr(pos_start, pos_end - pos_start)));
				pos_start = pos_line_start;
			}

			pos_end = pos_line_end;
			numEmpty = 0;
		}

		if (pos_end > pos_start)
			paragraphs.push_back(trim(text.substr(pos_start, pos_end - pos_start)));
		return paragraphs;
	}

	static std::map<wchar_t, fig::wstring_view> SpecialChars = {
		std::pair { L'\u0060', L"'" },		// [00] Grave accent
		std::pair { L'\u00B4', L"'" },		// [01] Acute accent
		std::pair { L'\u2018', L"'" },		// [02] Left single quotation mark
		std::pair { L'\u2019', L"'" },		// [03] Right single quotation mark
		std::pair { L'\u201A', L"," },		// [04] Single low-9 quotation mark
		std::pair { L'\u201B', L"'" },		// [05] Single high-reversed-9 quotation mark
		std::pair { L'\u2032', L"'" },		// [06] Prime
		std::pair { L'\u2035', L"'" },		// [07] Reversed prime
		std::pair { L'\u201C', L"\"" },		// [08] Left double quotation mark
		std::pair { L'\u201D', L"\"" },		// [09] Right double quotation mark
		std::pair { L'\u201E', L"\"" },		// [10] Double low-0 quotation mark
		std::pair { L'\u201F', L"\"" },		// [11] Double high-reversed-9 quotation mark
		std::pair { L'\u2033', L"\"" },		// [12] Double prime
		std::pair { L'\u2034', L"'\"" },	// [13] Triple prime
		std::pair { L'\u2057', L"\"\"" },	// [14] Quadruple prime
		std::pair { L'\u2036', L"\"" },		// [15] Reversed double prime
		std::pair { L'\u2037', L"\"'" },	// [16] Reversed triple prime
		std::pair { L'\u2024', L"." },		// [17] One dot leader
		std::pair { L'\u2025', L".." },		// [18] Two dot leader
		std::pair { L'\u2026', L"..." },	// [19] Horizontal ellipsis
		std::pair { L'\u203C', L"!!" },		// [20] Double exclamation mark
		std::pair { L'\u2047', L"??" },		// [21] Double question mark
		std::pair { L'\u2048', L"?!" },		// [22] Question exclamation mark
		std::pair { L'\u2049', L"!?" },		// [23] Exclamation question mark
		std::pair { L'\u2010', L"-" },		// [24] Hyphen
		std::pair { L'\u2027', L"-" },		// [25] Hyphenation point
		std::pair { L'\u2043', L"-" },		// [26] Hyphen bullet
		std::pair { L'\u2028', L"\n" },		// [27] Line separator
		std::pair { L'\u2029', L"\n\n" },	// [28] Paragraph separator
		std::pair { L'\u2039', L"<" },		// [29] Single left-pointing angle quotation mark
		std::pair { L'\u203A', L">" },		// [30] Single right-pointing angle quotation mark
		std::pair { L'\u204F', L";" },		// [31] Reversed semicolon
		std::pair { L'\u2055', L"*" },		// [32] Flower punctuation mark
		std::pair { L'\u204E', L"*" },		// [33] Low asterisk
		std::pair { L'\u20F0', L"*" },		// [34] Combining asterisk above
		std::pair { L'\u2217', L"*" },		// [35] Asterisk operator
		std::pair { L'\u2731', L"*" },		// [36] Heavy asterisk
		std::pair { L'\u273B', L"*" },		// [37] Teardrop-spoked asterisk
		std::pair { L'\u273C', L"*" },		// [38] Open center teardrop-spoked asterisk
		std::pair { L'\u273D', L"*" },		// [39] Heavy teardrop-spoked asterisk
		std::pair { L'\uFE61', L"*" },		// [40] Small asterisk
		std::pair { L'\uFF0A', L"*" },		// [41] Fullwidth asterisk
		std::pair { L'\u2240', L"/" },		// [42] Fraction slash
		std::pair { L'\u275B', L"'" },		// [43] Heavy single turned comma quotation mark ornament
		std::pair { L'\u275C', L"'" },		// [44] Heavy single comma quotation mark ornament
		std::pair { L'\u275D', L"\"" },		// [45] Heavy double turned comma quotation mark ornament
		std::pair { L'\u275E', L"\"" },		// [46] Heavy double comma quotation mark ornament
		std::pair { L'\uFF02', L"\"" },		// [47] Fullwidth quotation mark
		std::pair { L'\uFF07', L"'" },		// [48] Fullwidth apostrophe
		std::pair { L'\u2053', L"~" },		// [49] Swung dash
	};

	fig::string& normalize_characters(fig::string& text)
	{
		fig::wstring wtext = from_utf8(text);
		for (int32_t pos = toI(wtext.size()) - 1; pos >= 0; --pos)
		{
			auto ch = wtext[pos];
			if (auto itFind = SpecialChars.find(ch); itFind != std::cend(SpecialChars))
			{
				auto itWhere = wtext.begin() + pos;
				wtext.erase(itWhere);
				wtext.insert_range(itWhere, itFind->second);
			}
		}
		text = to_utf8(wtext);
		return text;
	}

	fig::string& normalize_newlines(fig::string& text)
	{
		size_t cursor_write = 0;

		for (size_t cursor_read = 0; cursor_read < text.size(); ++cursor_read)
		{
			if (text[cursor_read] == '\r')
			{
				// Skip CR and optional following LF
				if (cursor_read + 1 < text.size() && text[cursor_read + 1] == '\n')
					++cursor_read;
				text[cursor_write++] = '\n';
			}
			else
				text[cursor_write++] = text[cursor_read];
		}

		text.resize(cursor_write);
		return text;
	}

	fig::string normalize_newlines(fig::string&& text)
	{
		return normalize_newlines(text); // rvo
	}

	wstring& normalize_newlines(wstring& text)
	{
		size_t cursor_write = 0;

		for (size_t cursor_read = 0; cursor_read < text.size(); ++cursor_read)
		{
			if (text[cursor_read] == L'\r')
			{
				// Skip CR and optional following LF
				if (cursor_read + 1 < text.size() && text[cursor_read + 1] == L'\n')
					++cursor_read;
				text[cursor_write++] = L'\n';
			}
			else
				text[cursor_write++] = text[cursor_read];
		}

		text.resize(cursor_write);
		return text;
	}

	wstring normalize_newlines(wstring&& text)
	{
		return normalize_newlines(text); // rvo
	}

	wstring from_utf8(const fig::string& str)
	{
		std::wstring_convert<std::codecvt_utf8<wchar_t>> converter;
		return converter.from_bytes(str);
	}

	fig::string to_utf8(const wstring& str)
	{
		std::wstring_convert<std::codecvt_utf8<wchar_t>> converter;
		return converter.to_bytes(str);
	}

	wstring from_utf8(string_view str)
	{
		std::wstring_convert<std::codecvt_utf8<wchar_t>> converter;
		return converter.from_bytes(str.data(), str.data() + str.size());
	}

	fig::string to_utf8(wstring_view str)
	{
		std::wstring_convert<std::codecvt_utf8<wchar_t>> converter;
		return converter.to_bytes(str.data(), str.data() + str.size());
	}

	wstring from_utf8(const char* str)
	{
		size_t len = std::strlen(str);
		return from_utf8(fig::string_view { str, len });
	}

	fig::string to_utf8(const wchar_t* str)
	{
		size_t len = std::wcslen(str);
		return to_utf8(fig::wstring_view { str, len });
	}

	size_t validate_utf8(const fig::string& text) noexcept
	{
		size_t len = text.size();
		if (len == 0) return 0;

		// Check the last few bytes to see if a multi-byte character is cut off
		for (size_t i = 1; i <= 4 && i <= len; ++i)
		{
			unsigned char c = text[len - i];
			// Check for start of a multi-byte sequence from the end
			if ((c & 0xE0) == 0xC0)
			{
				// 2-byte character start: 110xxxxx
				// Needs at least 2 bytes
				if (i < 2) return len - i;
			}
			else if ((c & 0xF0) == 0xE0)
			{
				// 3-byte character start: 1110xxxx
				// Needs at least 3 bytes
				if (i < 3) return len - i;
			}
			else if ((c & 0xF8) == 0xF0)
			{
				// 4-byte character start: 11110xxx
				// Needs at least 4 bytes
				if (i < 4) return len - i;
			}
		}

		// If no cut-off multi-byte character is found, return full length
		return len;
	}
	
	bool find_in(const fig::string_view substr, const fig::string_view text, bool case_insensitive, bool whole_words)
	{
		std::wstring substrUtf8 = from_utf8(fig::string(substr));
		std::wstring textUtf8 = from_utf8(fig::string(text));
		return find_in(substrUtf8, textUtf8, case_insensitive, whole_words);
	}

	bool find_in(const std::wstring_view substr, const std::wstring_view text, bool case_insensitive, bool whole_words)
	{
		if (substr.empty() or text.size() < substr.size())
			return false;

		const auto char_equal = [&](wchar_t a, wchar_t b) -> bool
		{
			if (case_insensitive)
				return std::towlower(a) == std::towlower(b);
			return a == b;
		};

		const auto is_word_char = [](wchar_t c) -> bool
		{
			return std::iswalnum(c) || c == L'_' || c == '\'';
		};

		auto it = text.cbegin();

		while (it != text.cend())
		{
			auto found = std::ranges::search(std::ranges::subrange(it, text.cend()), substr, char_equal);

			if (found.empty())
				return false;

			if (!whole_words)
				return true;

			const std::size_t pos = static_cast<std::size_t>(found.begin() - text.cbegin());
			const std::size_t len = substr.size();

			const bool left_ok = (pos == 0) || !is_word_char(text[pos - 1]);
			const bool right_ok = (pos + len >= text.size()) || !is_word_char(text[pos + len]);

			if (left_ok and right_ok)
				return true;

			it = found.begin() + 1;
		}

		return false;
	}

	fig::string encode_csv(fig::string_span values)
	{
		auto encode_value = [](const fig::string& value) {
			if (not (value.contains(',') or value.contains('"')))
				return value;

			// Quote value, escape quotes
			fig::string quoted;
			quoted.reserve(value.size() + 2);
			quoted += '"';
			for (const char c : value)
			{
				if (c == '"')
					quoted += "\"\"";
				else
					quoted += c;
			}
			quoted += '"';
			return quoted;
		};

		fig::string result;
		for (const auto& field : values)
		{
			if (!result.empty())
				result += ", ";
			result += trim(encode_value(field));
		}
		return result;
	}

	fig::string_list decode_csv(fig::string_view csv)
	{
		fig::string_list fields;
		fig::string current;
		bool in_quotes = false;

		for (size_t i = 0; i < csv.size(); ++i)
		{
			const char ch = csv[i];

			if (in_quotes)
			{
				if (ch == '"' && i + 1 < csv.size() && csv[i + 1] == '"')
				{
					// Unescape
					current += '"';
					++i;
				}
				else if (ch == '"')
					in_quotes = false;
				else
					current += ch;
			}
			else
			{
				if (ch == '"') 
					in_quotes = true;
				else if (ch == ',')
				{
					if (not current.empty())
						fields.emplace_back(trim(std::move(current)));
					current.clear();
				}
				else 
					current += ch;
			}
		}

		if (not current.empty())
			fields.emplace_back(trim(std::move(current)));
		return fields;
	}

	fig::wstring strip_diacritics(fig::wstring&& input)
	{
		static const std::unordered_map<wchar_t, wchar_t> diacritic_map {
			// a
			{ L'\u00E0', L'a' }, { L'\u00E1', L'a' }, { L'\u00E2', L'a' }, { L'\u00E3', L'a' },
			{ L'\u00E4', L'a' }, { L'\u00E5', L'a' }, { L'\u0101', L'a' }, { L'\u0103', L'a' },
			{ L'\u0105', L'a' }, { L'\u01CE', L'a' }, { L'\u01DF', L'a' }, { L'\u01E1', L'a' },
			{ L'\u01FB', L'a' }, { L'\u0201', L'a' }, { L'\u0203', L'a' }, { L'\u0227', L'a' },
			{ L'\u00E6', L'a' },
			// c
			{ L'\u00E7', L'c' }, { L'\u0107', L'c' }, { L'\u0109', L'c' }, { L'\u010D', L'c' },
			{ L'\u010B', L'c' },
			// d
			{ L'\u010F', L'd' }, { L'\u0111', L'd' },
			// e
			{ L'\u00E8', L'e' }, { L'\u00E9', L'e' }, { L'\u00EA', L'e' }, { L'\u00EB', L'e' },
			{ L'\u0113', L'e' }, { L'\u0115', L'e' }, { L'\u0117', L'e' }, { L'\u0119', L'e' },
			{ L'\u011B', L'e' }, { L'\u0205', L'e' }, { L'\u0207', L'e' }, { L'\u0229', L'e' },
			// g
			{ L'\u011D', L'g' }, { L'\u011F', L'g' }, { L'\u0121', L'g' }, { L'\u0123', L'g' },
			{ L'\u01E7', L'g' }, { L'\u01F5', L'g' },
			// h
			{ L'\u0125', L'h' }, { L'\u0127', L'h' },
			// i
			{ L'\u00EC', L'i' }, { L'\u00ED', L'i' }, { L'\u00EE', L'i' }, { L'\u00EF', L'i' },
			{ L'\u0129', L'i' }, { L'\u012B', L'i' }, { L'\u012D', L'i' }, { L'\u012F', L'i' },
			{ L'\u0131', L'i' }, { L'\u01D0', L'i' }, { L'\u0209', L'i' }, { L'\u020B', L'i' },
			// j
			{ L'\u0135', L'j' },
			// k
			{ L'\u0137', L'k' }, { L'\u01E9', L'k' },
			// l
			{ L'\u013A', L'l' }, { L'\u013C', L'l' }, { L'\u013E', L'l' }, { L'\u0140', L'l' },
			{ L'\u0142', L'l' },
			// n
			{ L'\u00F1', L'n' }, { L'\u0144', L'n' }, { L'\u0146', L'n' }, { L'\u0148', L'n' },
			{ L'\u0149', L'n' }, { L'\u01F9', L'n' },
			// o
			{ L'\u00F2', L'o' }, { L'\u00F3', L'o' }, { L'\u00F4', L'o' }, { L'\u00F5', L'o' },
			{ L'\u00F6', L'o' }, { L'\u00F8', L'o' }, { L'\u014D', L'o' }, { L'\u014F', L'o' },
			{ L'\u0151', L'o' }, { L'\u01D2', L'o' }, { L'\u01EB', L'o' }, { L'\u01ED', L'o' },
			{ L'\u020D', L'o' }, { L'\u020F', L'o' }, { L'\u022B', L'o' }, { L'\u022D', L'o' },
			{ L'\u022F', L'o' }, { L'\u0231', L'o' },
			// r
			{ L'\u0155', L'r' }, { L'\u0157', L'r' }, { L'\u0159', L'r' }, { L'\u0211', L'r' },
			{ L'\u0213', L'r' },
			// s
			{ L'\u015B', L's' }, { L'\u015D', L's' }, { L'\u015F', L's' }, { L'\u0161', L's' },
			{ L'\u0219', L's' }, { L'\u00DF', L's' }, // eszett -> 's' (lossy but conventional)
			// t
			{ L'\u0163', L't' }, { L'\u0165', L't' }, { L'\u0167', L't' }, { L'\u021B', L't' },
			// u
			{ L'\u00F9', L'u' }, { L'\u00FA', L'u' }, { L'\u00FB', L'u' }, { L'\u00FC', L'u' },
			{ L'\u0169', L'u' }, { L'\u016B', L'u' }, { L'\u016D', L'u' }, { L'\u016F', L'u' },
			{ L'\u0171', L'u' }, { L'\u0173', L'u' }, { L'\u01D4', L'u' }, { L'\u01D6', L'u' },
			{ L'\u01D8', L'u' }, { L'\u01DA', L'u' }, { L'\u01DC', L'u' }, { L'\u0215', L'u' },
			{ L'\u0217', L'u' },
			// w
			{ L'\u0175', L'w' },
			// y
			{ L'\u00FD', L'y' }, { L'\u00FF', L'y' }, { L'\u0177', L'y' }, { L'\u0233', L'y' },
			// z
			{ L'\u017A', L'z' }, { L'\u017C', L'z' }, { L'\u017E', L'z' },
		};

		std::ranges::transform(input, input.begin(),
			[](auto& ch) -> wchar_t {
				if (const auto it = diacritic_map.find(ch); it != diacritic_map.end())
					return it->second;
				return ch;
			});

		return input;
	}

	fig::string strip_diacritics(fig::string&& input)
	{
		static const std::unordered_map<uint32_t, char> diacritic_map {
			// a
			{ 0x00E0, 'a' }, { 0x00E1, 'a' }, { 0x00E2, 'a' }, { 0x00E3, 'a' },
			{ 0x00E4, 'a' }, { 0x00E5, 'a' }, { 0x0101, 'a' }, { 0x0103, 'a' },
			{ 0x0105, 'a' }, { 0x01CE, 'a' }, { 0x01DF, 'a' }, { 0x01E1, 'a' },
			{ 0x01FB, 'a' }, { 0x0201, 'a' }, { 0x0203, 'a' }, { 0x0227, 'a' },
			{ 0x00E6, 'a' },
			// c
			{ 0x00E7, 'c' }, { 0x0107, 'c' }, { 0x0109, 'c' }, { 0x010D, 'c' },
			{ 0x010B, 'c' },
			// d
			{ 0x010F, 'd' }, { 0x0111, 'd' },
			// e
			{ 0x00E8, 'e' }, { 0x00E9, 'e' }, { 0x00EA, 'e' }, { 0x00EB, 'e' },
			{ 0x0113, 'e' }, { 0x0115, 'e' }, { 0x0117, 'e' }, { 0x0119, 'e' },
			{ 0x011B, 'e' }, { 0x0205, 'e' }, { 0x0207, 'e' }, { 0x0229, 'e' },
			// g
			{ 0x011D, 'g' }, { 0x011F, 'g' }, { 0x0121, 'g' }, { 0x0123, 'g' },
			{ 0x01E7, 'g' }, { 0x01F5, 'g' },
			// h
			{ 0x0125, 'h' }, { 0x0127, 'h' },
			// i
			{ 0x00EC, 'i' }, { 0x00ED, 'i' }, { 0x00EE, 'i' }, { 0x00EF, 'i' },
			{ 0x0129, 'i' }, { 0x012B, 'i' }, { 0x012D, 'i' }, { 0x012F, 'i' },
			{ 0x0131, 'i' }, { 0x01D0, 'i' }, { 0x0209, 'i' }, { 0x020B, 'i' },
			// j
			{ 0x0135, 'j' },
			// k
			{ 0x0137, 'k' }, { 0x01E9, 'k' },
			// l
			{ 0x013A, 'l' }, { 0x013C, 'l' }, { 0x013E, 'l' }, { 0x0140, 'l' },
			{ 0x0142, 'l' },
			// n
			{ 0x00F1, 'n' }, { 0x0144, 'n' }, { 0x0146, 'n' }, { 0x0148, 'n' },
			{ 0x0149, 'n' }, { 0x01F9, 'n' },
			// o
			{ 0x00F2, 'o' }, { 0x00F3, 'o' }, { 0x00F4, 'o' }, { 0x00F5, 'o' },
			{ 0x00F6, 'o' }, { 0x00F8, 'o' }, { 0x014D, 'o' }, { 0x014F, 'o' },
			{ 0x0151, 'o' }, { 0x01D2, 'o' }, { 0x01EB, 'o' }, { 0x01ED, 'o' },
			{ 0x020D, 'o' }, { 0x020F, 'o' }, { 0x022B, 'o' }, { 0x022D, 'o' },
			{ 0x022F, 'o' }, { 0x0231, 'o' },
			// r
			{ 0x0155, 'r' }, { 0x0157, 'r' }, { 0x0159, 'r' }, { 0x0211, 'r' },
			{ 0x0213, 'r' },
			// s
			{ 0x015B, 's' }, { 0x015D, 's' }, { 0x015F, 's' }, { 0x0161, 's' },
			{ 0x0219, 's' }, { 0x00DF, 's' }, // eszett -> 's' (lossy but conventional)
			// t
			{ 0x0163, 't' }, { 0x0165, 't' }, { 0x0167, 't' }, { 0x021B, 't' },
			// u
			{ 0x00F9, 'u' }, { 0x00FA, 'u' }, { 0x00FB, 'u' }, { 0x00FC, 'u' },
			{ 0x0169, 'u' }, { 0x016B, 'u' }, { 0x016D, 'u' }, { 0x016F, 'u' },
			{ 0x0171, 'u' }, { 0x0173, 'u' }, { 0x01D4, 'u' }, { 0x01D6, 'u' },
			{ 0x01D8, 'u' }, { 0x01DA, 'u' }, { 0x01DC, 'u' }, { 0x0215, 'u' },
			{ 0x0217, 'u' },
			// w
			{ 0x0175, 'w' },
			// y
			{ 0x00FD, 'y' }, { 0x00FF, 'y' }, { 0x0177, 'y' }, { 0x0233, 'y' },
			// z
			{ 0x017A, 'z' }, { 0x017C, 'z' }, { 0x017E, 'z' },
		};

		fig::string output;
		output.reserve(input.size());

		for (size_t i = 0; i < input.size(); )
		{
			unsigned char c = input[i];
			uint32_t codepoint;
			int bytes;

			// Decode utf-8 codepoint
			if (c < 0x80)
			{
				codepoint = c;
				bytes = 1;
			}
			else if (c < 0xE0)
			{
				codepoint = c & 0x1F;
				bytes = 2;
			}
			else if (c < 0xF0)
			{
				codepoint = c & 0x0F;
				bytes = 3;
			}
			else
			{
				codepoint = c & 0x07;
				bytes = 4;
			}

			// Read remainder of codepoint
			for (int b = 1; b < bytes && (i + b) < input.size(); ++b)
				codepoint = (codepoint << 6) | (input[i + b] & 0x3F);

			if (const auto it = diacritic_map.find(codepoint); it != diacritic_map.end())
				output += it->second;
			else
				output.append(input, i, bytes);

			i += bytes;
		}

		return output;
	}

	fig::string bool_to_string(bool value)
	{
		return value ? "true" : "false";
	}

	fig::string int_to_string(int32_t value)
	{
		char buf[16];
		auto [parse_end, parse_err] = std::to_chars(buf, buf + sizeof(buf), value);
		return fig::string(buf, parse_end);
	}

	fig::string float_to_string(float value)
	{
		char buf[32];
		auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), value,
			std::chars_format::general, 8);
		fig::string s(buf, ptr);
		if (s.find_first_of(".eEnNiI") == fig::string::npos)
			s += ".0";
		return s;
	}

	fig::string fixed_to_string(fig::fixed value)
	{
		std::ostringstream os;
		os << std::format("{:g}", value);
		return fig::string { os.str() };
	}

	bool string_to_bool(const fig::string_view& s, bool default_value)
	{
		return string_to_bool(s).value_or(default_value);
	}

	int32_t string_to_int(const fig::string_view& s, int32_t default_value)
	{
		int32_t value {};
		auto [ptr, err] = std::from_chars(s.data(), s.data() + s.size(), value);
		if (err != std::errc {} or ptr != s.data() + s.size())
			return default_value;
		return value;
	}

	int32_t string_to_int_base(const fig::string_view& s, int32_t default_value, int32_t base)
	{
		int32_t value {};
		auto [ptr, err] = std::from_chars(s.data(), s.data() + s.size(), value, base);
		if (err != std::errc {} or ptr != s.data() + s.size())
			return default_value;
		return value;
	}

	float string_to_float(const fig::string_view& s, float default_value)
	{
		float value {};
		auto [ptr, err] = std::from_chars(s.data(), s.data() + s.size(), value);
		if (err != std::errc {} or ptr != s.data() + s.size())
			return default_value;
		return value;
	}

	fig::fixed string_to_fixed(const fig::string_view& s, fig::fixed default_value)
	{
		std::istringstream is { fig::string { s } };
		fig::fixed value;
		is >> std::setprecision(3) >> value;
		if (!is.fail())
			return value;
		return 0_fp;
	}

	std::optional<bool> string_to_bool(const fig::string_view& s)
	{
		if (s.empty())
			return std::nullopt;

		if (auto i = string_to_int(s); i.has_value() && i != 0)
			return true;
		
		static const char* true_values[] { "true", "True", "TRUE", "yes", "Yes", "YES", 0 };
		static const char* false_values[] { "false", "False", "FALSE", "no", "No", "NO", 0 };

		for (int i = 0; true_values[i]; ++i)
		{
			if (s == true_values[i])
				return true;
		}
		for (int i = 0; false_values[i]; ++i)
		{
			if (s == false_values[i])
				return false;
		}
		return std::nullopt;
	}

	std::optional<int32_t> string_to_int(const fig::string_view& s)
	{
		int32_t value {};
		auto [ptr, err] = std::from_chars(s.data(), s.data() + s.size(), value);
		if (err != std::errc {} or ptr != s.data() + s.size())
			return std::nullopt;
		return value;
	}

	std::optional<int32_t> string_to_int_base(const fig::string_view& s, int32_t base)
	{
		int32_t value {};
		auto [ptr, err] = std::from_chars(s.data(), s.data() + s.size(), value, base);
		if (err != std::errc {} or ptr != s.data() + s.size())
			return std::nullopt;
		return value;
	}

	std::optional<float> string_to_float(const fig::string_view& s)
	{
		float value {};
		auto [ptr, err] = std::from_chars(s.data(), s.data() + s.size(), value);
		if (err != std::errc {} or ptr != s.data() + s.size())
			return std::nullopt;
		return value;
	}

	std::optional<fig::fixed> string_to_fixed(const fig::string_view& s)
	{
		std::istringstream is { fig::string { s } };
		fig::fixed value;
		is >> std::setprecision(3) >> value;
		if (!is.fail())
			return value;
		return std::nullopt;
	}

	fig::string unindent(const fig::string& s)
	{
		fig::string value { s };
		unindent_inplace(value);
		return value;
	}

	void unindent_inplace(fig::string& s)
	{
		size_t read = 0;
		size_t write = 0;
		size_t length = s.size();
		bool bLineStart = true;
		while (read < length)
		{
			char currentChar = s[read];
			if (bLineStart and (currentChar == ' ' or currentChar == '\t'))
			{
				++read;
				continue;
			}
			bLineStart = currentChar == '\n';
			s[write] = currentChar;
			++write;
			++read;
		}
		s.resize(write);
	}

	fig::string unescape(const fig::string& s) noexcept
	{
		fig::string value { s };
		unescape_inplace(value);
		return value;
	}

	void unescape_inplace(fig::string& s) noexcept
	{
		static const std::array<std::pair<char, char>, 5> escape_sequences {
			std::pair { 'n', '\n' },
			std::pair { 'r', '\r' },
			std::pair { 't', '\t' },
			std::pair { '\\', '\\' },
			std::pair { '_', ' ' },
		};

		size_t read = 0;
		size_t write = 0;
		size_t length = s.size();

		while (read < length)
		{
			char currentChar = s[read];
			if (currentChar == '\\' and read + 1 < length)
			{
				char nextChar = s[read + 1];
				
				bool replaced = false;
				for (auto& seq : escape_sequences)
				{
					if (nextChar == seq.first)
					{
						s[write] = seq.second;
						++write;
						read += 2;
						replaced = true;
						break;
					}
				}
				if (replaced)
					continue;
			}
			s[write] = currentChar;
			++write;
			++read;
		}
		s.resize(write);
	}

	fig::string escape(const fig::string& s) noexcept
	{
		fig::string value { s };
		escape_inplace(value);
		return value;
	}

	void escape_inplace(fig::string& s) noexcept
	{
		static const std::array<std::pair<char, char>, 4> escape_sequences {
			std::pair { '\n', 'n' },
			std::pair { '\r', 'r' },
			std::pair { '\t', 't' },
			std::pair { '\\', '\\' },
		};

		size_t length = s.size();

		// Count additional characters
		size_t added = 0;
		for (size_t i = 0; i < length; ++i)
		{
			for (auto& seq : escape_sequences)
			{
				if (s[i] == seq.first)
				{
					++added;
					break;
				}
			}
		}

		if (added == 0)
			return; // No escapes

		size_t newLength = s.size() + added;
		size_t read = length;
		size_t write = newLength;
		s.resize(newLength);

		while (read > 0)
		{
			--read;
			char ch = s[read];
			bool replaced = false;
			for (auto& seq : escape_sequences)
			{
				if (ch == seq.first)
				{
					s[--write] = seq.second;
					s[--write] = '\\';
					replaced = true;
					break;
				}
			}
			if (not replaced)
				s[--write] = ch;
		}
	}

	void escape_json_inplace(fig::string& s) noexcept
	{
		static const std::array<std::pair<char, char>, 8> escape_sequences {
			std::pair { '\n', 'n' },
			std::pair { '\r', 'r' },
			std::pair { '\t', 't' },
			std::pair { '\b', 'b' },
			std::pair { '\f', 'f' },
			std::pair { '\\', '\\' },
			std::pair { '/', '/' },
			std::pair { '\"', '\"' },
		};

		size_t length = s.size();

		// Count additional characters
		size_t added = 0;
		for (size_t i = 0; i < length; ++i)
		{
			for (auto& seq : escape_sequences)
			{
				if (s[i] == seq.first)
				{
					++added;
					break;
				}
			}
		}

		if (added == 0)
			return; // No escapes

		size_t newLength = s.size() + added;
		size_t read = length;
		size_t write = newLength;
		s.resize(newLength);

		while (read > 0)
		{
			--read;
			char ch = s[read];
			bool replaced = false;
			for (auto& seq : escape_sequences)
			{
				if (ch == seq.first)
				{
					s[--write] = seq.second;
					s[--write] = '\\';
					replaced = true;
					break;
				}
			}
			if (not replaced)
				s[--write] = ch;
		}
	}

	static constexpr bool is_emoji(char32_t codepoint)
	{
		return (codepoint >= 0x1F300 and codepoint <= 0x1FAFF)
			or (codepoint >= 0x2600 and codepoint <= 0x27BF)
			or (codepoint >= 0x2B00 and codepoint <= 0x2BFF)
			or (codepoint >= 0x1F1E6 and codepoint <= 0x1F1FF)
			or codepoint == 0x200D
			or codepoint == 0xFE0F;
	}

	static std::pair<char32_t, size_t> decode_utf8_codepoint(fig::string_view text, size_t position)
	{
		unsigned char lead = static_cast<unsigned char>(text[position]);

		std::size_t seqLen = 1uz;
		char32_t cp = lead;
		if ((lead & 0xE0) == 0xC0)
		{
			seqLen = 2;
			cp = lead & 0x1F;
		}
		else if ((lead & 0xF0) == 0xE0)
		{
			seqLen = 3;
			cp = lead & 0x0F;
		}
		else if ((lead & 0xF8) == 0xF0)
		{
			seqLen = 4;
			cp = lead & 0x07;
		}
		if (position + seqLen > text.size()) // Not utf-8?
		{
			seqLen = 1;
			cp = lead;
		}

		for (std::size_t next = 1; next < seqLen; ++next)
		{
			unsigned char continuationByte = static_cast<unsigned char>(text[position + next]);
			cp = (cp << 6) | (continuationByte & 0x3F);
		}
		return std::make_pair(cp, seqLen);
	}

	fig::string strip_emoji(fig::string_view text, fig::string_view replacement)
	{
		fig::string result;
		result.reserve(text.size());
		size_t index = 0;

		while (index < text.size())
		{
			auto [codepoint, len] = decode_utf8_codepoint(text, index);
			if (is_emoji(codepoint))
				result.append(replacement);
			else
				result.append(text.substr(index, len));
			index += len;
		}
		return result;
	}

	fig::string truncate_utf8(fig::string_view text, size_t maxBytes)
	{
		const char* pData = text.data();
		size_t remaining = text.size();
		size_t count = 0uz;

		while (remaining > 0uz and count < maxBytes)
		{
			const char* pBefore = pData;
			if (SDL_StepUTF8(&pData, &remaining) == SDL_INVALID_UNICODE_CODEPOINT)
				break;

			size_t len = static_cast<size_t>(pData - pBefore);
			if (count + len > maxBytes)
				break;
			count += len;
		}

		return fig::string(text.substr(0, count));
	}

	void strip_emoji(fig::string& text)
	{
		std::size_t index = 0;
		while (index < text.size())
		{
			auto [codepoint, len] = decode_utf8_codepoint(text, index);
			if (is_emoji(codepoint))
				text.erase(index, len);
			else
				index += len;
		}
	}

	fig::string& replace_all(fig::string& text, fig::string_view from, fig::string_view to)
	{
		if (from.empty())
			return text;

		size_t position = text.find(from);
		while (position != fig::string::npos)
		{
			text.replace(position, from.size(), to);
			position = text.find(from, position + to.size());
		}
		return text;
	}

	static char32_t ToUpperCodepoint(char32_t codepoint)
	{
		if (codepoint >= 'a' && codepoint <= 'z')
			return codepoint - 32;
		if (codepoint >= 0xE0 && codepoint <= 0xFE && codepoint != 0xF7)
			return codepoint - 32;
		if (codepoint >= 0x3B1 && codepoint <= 0x3C9 && codepoint != 0x3C2)
			return codepoint - 32;
		if (codepoint >= 0x430 && codepoint <= 0x44F)
			return codepoint - 32;
		if (codepoint >= 0x450 && codepoint <= 0x45F)
			return codepoint - 80;
		return codepoint;
	}

	char32_t ToLowerCodepoint(char32_t codepoint)
	{
		if (codepoint >= 'A' && codepoint <= 'Z')
			return codepoint + 32;
		if (codepoint >= 0xC0 && codepoint <= 0xDE && codepoint != 0xD7)
			return codepoint + 32;
		if (codepoint >= 0x391 && codepoint <= 0x3A9 && codepoint != 0x3A2)
			return codepoint + 32;
		if (codepoint >= 0x410 && codepoint <= 0x42F)
			return codepoint + 32;
		if (codepoint >= 0x400 && codepoint <= 0x40F)
			return codepoint + 80;
		return codepoint;
	}

	fig::string get_upper_character(fig::string_view text, size_t offset)
	{
		if (text.empty() or offset >= text.size())
			return {};

		const char* pCursor = text.data() + offset;
		size_t remaining = text.size() - offset;
		char32_t codepoint = SDL_StepUTF8(&pCursor, &remaining);
		if (codepoint == 0 || codepoint == SDL_INVALID_UNICODE_CODEPOINT)
			return {};

		if (auto upper = ToUpperCodepoint(codepoint); upper != codepoint)
		{
			char buffer[4];
			char* pEnd = SDL_UCS4ToUTF8(upper, buffer);
			return fig::string(buffer, pEnd - buffer);
		}
		return {};
	}

	fig::string get_lower_character(fig::string_view text, size_t offset)
	{
		if (text.empty() or offset >= text.size())
			return {};

		const char* pCursor = text.data() + offset;
		size_t remaining = text.size() - offset;
		char32_t codepoint = SDL_StepUTF8(&pCursor, &remaining);
		if (codepoint == 0 || codepoint == SDL_INVALID_UNICODE_CODEPOINT)
			return {};

		if (auto lower = ToLowerCodepoint(codepoint); lower != codepoint)
		{
			char buffer[4];
			char* pEnd = SDL_UCS4ToUTF8(lower, buffer);
			return fig::string(buffer, pEnd - buffer);
		}
		return {};
	}
}