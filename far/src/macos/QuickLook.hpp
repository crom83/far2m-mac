#pragma once

/*
QuickLook.hpp

macOS Quick Look integration: shows Quick Look panel (via far2m_quicklook helper)
that follows current file of the active panel, like Finder does.
*/

#ifdef __APPLE__

#include <string>

namespace QuickLook
{
	bool IsActive();

	// Opens Quick Look with given file, or closes it if already open
	void Toggle(const std::string &path);

	// If Quick Look is open - switches it to given file (no-op if same file)
	void Follow(const std::string &path);

	void Close();
}

#endif
