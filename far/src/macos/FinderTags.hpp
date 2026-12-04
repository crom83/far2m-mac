#pragma once

/*
FinderTags.hpp

macOS: Finder tags (the colored labels), read for the file panel marks and
set from far's Finder menu. Stored in the extended attribute
com.apple.metadata:_kMDItemUserTags: a binary plist array of "Name\nN"
strings, N the color: 0 none, 1 gray, 2 green, 3 purple, 4 blue,
5 yellow, 6 red, 7 orange.
*/

#ifdef __APPLE__
#include <stdint.h>
#include <string>
#include <vector>

enum { MAC_TAG_COLORS = 8 };

struct MacFinderTagsInfo
{
	uint8_t first_color = 0; // color of the first tag that has one
	uint8_t count = 0;       // number of tags, up to 255
};

// Fast for files without tags (one getxattr). Thread-safe.
MacFinderTagsInfo MacFinderTagsRead(const char *path);

// Bit (1 << color) for each color among the file's tags
unsigned MacFinderTagColors(const char *path);

// The names Finder's tag catalog gives the colors ("Red", "Красный"), index 1..7;
// a few file operations, so call it once per menu, not per file
std::vector<std::wstring> MacFinderTagColorNames();

// Adds (add=true) or removes the tag of that color on each file; names from
// MacFinderTagColorNames
void MacFinderTagSet(const std::vector<std::string> &files, int color, bool add,
	const std::vector<std::wstring> &names);

// Removes all tags
void MacFinderTagsClear(const std::vector<std::string> &files);

// A tag color as Finder shows it, in far's truecolor order 0xBBGGRR
uint32_t MacFinderTagRGB(int color);
#endif
