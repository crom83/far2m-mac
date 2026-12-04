#pragma once

/*
FinderActions.hpp

macOS: things Finder does for files, called from far's Finder menu
(Files menu > Finder tools).
*/

#ifdef __APPLE__
#include <string>
#include <vector>

// Opens a Finder window with the files selected; no files: opens folder.
void MacRevealInFinder(const std::vector<std::string> &files, const std::string &folder);

// macOS AirDrop window to send the files (no files: folder).
void MacAirDrop(const std::vector<std::string> &files, const std::string &folder);

// A new Terminal.app window in folder
void MacOpenInTerminal(const std::string &folder);

// Finder's Get Info window for each file; no files: for folder.
// Goes through Finder's AppleScript, so macOS may ask for Automation permission.
void MacFinderGetInfo(const std::vector<std::string> &files, const std::string &folder);
#endif
