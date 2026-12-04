#pragma once

/*
Volumes.hpp

macOS: eject a volume from the location menu the way Finder does,
without helper scripts.
*/

#ifdef __APPLE__
#include <string>

// path: the volume's mountpoint, UTF-8. force=false: Finder's Eject (unmounts all
// volumes of the disk, then ejects it; network shares and disk images too).
// force=true: unmounts even with files open, then ejects.
// On failure returns false with error set to macOS's own message, and busy set
// if the volume is in use (then a forced eject would do).
bool MacEjectVolume(const char *path, bool force, std::string &error, bool &busy);
#endif
