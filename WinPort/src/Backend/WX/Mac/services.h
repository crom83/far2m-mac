#pragma once

// macOS Services menu: "Open in far2mac" for files and folders, in Finder's
// context menu (see NSServices in cmake/modules/MacOSXBundleInfo.plist.in).
// open_paths gets the selected paths on the main thread.
void MacRegisterServices(void (*open_paths)(const char *const *paths, int count));
