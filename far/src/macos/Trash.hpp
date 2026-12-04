#pragma once

/*
Trash.hpp

macOS: move a file or folder to the Trash the way Finder does it
(Put Back works, no helper process per file).
*/

#ifdef __APPLE__
#include <string>

// path: absolute, UTF-8. On failure returns false with error set to macOS's
// own message ("... couldn't be moved to the Trash because ...").
bool MacMoveToTrash(const char *path, std::string &error);
#endif
