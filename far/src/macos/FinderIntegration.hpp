#pragma once

/*
FinderIntegration.hpp

macOS: Finder <-> far2m, see FinderIntegration.cpp
*/

#ifdef __APPLE__

class Panel;

namespace FinderIntegration
{
	// Left button pressed on a file in Panel at console cell (x, y): remembers
	// the files far would drag (selection or the file under cursor, full paths),
	// so the GUI can start a native drag to Finder if the pointer leaves the window.
	void PublishDragSource(Panel *panel, int x, int y);

	// Cmd+C: puts the selected files (or the file under cursor) of a file system
	// panel on the macOS pasteboard as files, as Finder does; their names go there
	// as text too. False if there is nothing to put or no GUI.
	bool CopyFilesToPasteboard(Panel *panel);

	// Cmd+V (move=false) / Cmd+Option+V (move=true): if the pasteboard holds files,
	// copies or moves them into the active panel's folder (macos/drop.lua) and
	// returns true; false lets the key do what it did before (paste text).
	bool PasteFilesFromPasteboard(bool move);
}

#endif
