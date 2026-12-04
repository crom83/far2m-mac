#pragma once

/*
SpotlightQuery.hpp

macOS: the mdfind command line behind Finder tools > Find with Spotlight.
Plain strings, no far internals: tested in far/src/macos/tests.
*/

#include <string>

enum MacSpotlightMode
{
	MAC_SPOTLIGHT_BY_NAME,    // part of the file name, any case
	MAC_SPOTLIGHT_BY_CONTENT, // Spotlight's own search: names and contents
	MAC_SPOTLIGHT_BY_TAG,     // Finder tag tag, and text in the name if given
};

// "mdfind ... 2>/dev/null" for sh; folder empty: the whole Mac, else that folder and
// below. Empty if there is nothing to search for.
std::wstring MacSpotlightCommand(MacSpotlightMode mode, const std::wstring &text,
	const std::wstring &tag, const std::wstring &folder);

// Single-quoted for sh
std::wstring MacShellQuote(const std::wstring &s);

// A string value in a Spotlight query: "..." with \ and " escaped
std::wstring MacSpotlightQuote(const std::wstring &s);
