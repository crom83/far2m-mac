/*
OpenPath.cpp

macOS: open a folder or file that Finder/Dock handed to far2m.app
(drag onto the Dock icon, "Open With", `open -a far2m.app <path>`).

The GUI backend receives the path on the main (Cocoa) thread and queues a
CALLBACK_EVENT into the console input; when far dequeues it, on far's own
thread, the backend looks this function up and calls it. It only posts a
macro, so the panel changes at a safe point whatever is on screen:
a folder opens in the active panel, a file opens its folder with the cursor
on it.
*/

#ifdef __APPLE__

#include "headers.hpp"

#include "ctrlobj.hpp"
#include "macro.hpp"

#include <WideMB.h>
#include <sys/stat.h>

// Lua long-bracket string literal that cannot be terminated by the content
static std::wstring LuaLongString(const std::wstring &s)
{
	std::wstring eq;
	while (s.find(L"]" + eq + L"]") != std::wstring::npos) {
		eq+= L'=';
	}
	return L"[" + eq + L"[" + s + L"]" + eq + L"]";
}

extern "C" __attribute__ ((visibility("default"))) void Far2mMacOpenPath(const char *path)
{
	if (!CtrlObject || !path || !*path) {
		return;
	}

	struct stat st{};
	if (stat(path, &st) != 0) {
		return;
	}

	std::wstring dir = MB2Wide(path), name;
	while (dir.size() > 1 && dir.back() == L'/') {
		dir.pop_back();
	}
	if (!S_ISDIR(st.st_mode)) {
		const size_t slash = dir.rfind(L'/');
		if (slash == std::wstring::npos) {
			return;
		}
		name = dir.substr(slash + 1);
		dir.resize(slash ? slash : 1);
	}

	std::wstring seq = L"Panel.SetPath(0, " + LuaLongString(dir);
	if (!name.empty()) {
		seq+= L", " + LuaLongString(name);
	}
	seq+= L")";

	CtrlObject->Macro.PostNewMacro(seq.c_str(), 0);
}

#endif
