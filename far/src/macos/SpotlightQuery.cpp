/*
SpotlightQuery.cpp

macOS: the mdfind command line, see SpotlightQuery.hpp.
*/

#include "SpotlightQuery.hpp"

std::wstring MacShellQuote(const std::wstring &s)
{
	std::wstring out = L"'";
	for (wchar_t c : s) {
		if (c == L'\'') {
			out+= L"'\\''";
		} else {
			out+= c;
		}
	}
	out+= L'\'';
	return out;
}

std::wstring MacSpotlightQuote(const std::wstring &s)
{
	std::wstring out = L"\"";
	for (wchar_t c : s) {
		if (c == L'"' || c == L'\\') {
			out+= L'\\';
		}
		out+= c;
	}
	out+= L'"';
	return out;
}

std::wstring MacSpotlightCommand(MacSpotlightMode mode, const std::wstring &text_in,
	const std::wstring &tag, const std::wstring &folder)
{
	std::wstring text = text_in;
	while (!text.empty() && (text.back() == L' ' || text.back() == L'\t')) {
		text.pop_back();
	}
	while (!text.empty() && (text.front() == L' ' || text.front() == L'\t')) {
		text.erase(0, 1);
	}

	std::wstring cmd = L"mdfind";
	if (!folder.empty()) {
		cmd+= L" -onlyin " + MacShellQuote(folder);
	}
	if (mode == MAC_SPOTLIGHT_BY_TAG) {
		if (tag.empty()) {
			return std::wstring();
		}
		std::wstring query = L"kMDItemUserTags == " + MacSpotlightQuote(tag);
		if (!text.empty()) {
			query+= L" && kMDItemFSName == " + MacSpotlightQuote(L"*" + text + L"*") + L"cd";
		}
		cmd+= L" " + MacShellQuote(query);
	} else if (text.empty()) {
		return std::wstring();
	} else if (mode == MAC_SPOTLIGHT_BY_NAME) {
		cmd+= L" -name " + MacShellQuote(text);
	} else {
		cmd+= L" " + MacShellQuote(text);
	}
	return cmd + L" 2>/dev/null"; // mdfind logs its query parser to stderr
}
