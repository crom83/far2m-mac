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
}

#endif
