/*
FinderIntegration.cpp

macOS: paths that Finder hands to far2mac.app.

Far2mMacOpenPath: a folder or file opened with far2mac.app
(drag onto the Dock icon, "Open With", `open -a far2mac.app <path>`).
Far2mMacDropFiles: files dragged from Finder onto the far2m window.
Far2mMacGetDragFiles: files dragged from a far2m panel out of the window.
CopyFilesToPasteboard / PasteFilesFromPasteboard: Cmd+C / Cmd+V of files.

The GUI backend receives the path on the main (Cocoa) thread and queues a
CALLBACK_EVENT into the console input; when far dequeues it, on far's own
thread, the backend looks this function up and calls it. It only posts a
macro, so the panel changes at a safe point whatever is on screen:
a folder opens in the active panel, a file opens its folder with the cursor
on it.
*/

#ifdef __APPLE__

#include "headers.hpp"

#include "FinderIntegration.hpp"
#include "FinderActions.hpp"
#include "FinderTags.hpp"
#include "SpotlightQuery.hpp"
#include "filepanels.hpp"
#include "dialog.hpp"
#include "DialogBuilder.hpp"
#include "plugins.hpp"
#include "vmenu.hpp"
#include "lang.hpp"
#include "interf.hpp"
#include "ctrlobj.hpp"
#include "macro.hpp"
#include "panel.hpp"
#include "pathmix.hpp"
#include "message.hpp"
#include "strmix.hpp"

#include <WideMB.h>
#include <sys/stat.h>
#include <mutex>
#include <string>
#include <vector>
#include <dlfcn.h>
#include <string.h>
#include <stdlib.h>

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

// Files dropped on the console cell (column, row): the dialog and the copying
// live in Lua, luafar/lua_share/macos/drop.lua
extern "C" __attribute__ ((visibility("default"))) void Far2mMacDropFiles(const char *const *paths, int count, int column, int row)
{
	if (!CtrlObject || !paths || count <= 0) {
		return;
	}

	std::wstring seq = L"require(\"macos.drop\").Drop({";
	for (int i = 0; i < count; ++i) {
		if (paths[i] && *paths[i]) {
			seq+= LuaLongString(MB2Wide(paths[i]));
			seq+= L",";
		}
	}
	seq+= L"}, " + std::to_wstring(column) + L", " + std::to_wstring(row) + L")";

	CtrlObject->Macro.PostNewMacro(seq.c_str(), 0);
}

// Drag source published by far's thread on a left press, read by the GUI thread
static std::mutex s_drag_mutex;
static int s_drag_x = -1, s_drag_y = -1;
static std::string s_drag_files; // '\0'-separated

// Full paths of the files Panel would act on: selection or the file under cursor
static std::vector<std::string> PanelFiles(Panel *panel)
{
	std::vector<std::string> files;
	if (panel && panel->GetMode() == NORMAL_PANEL) {
		FARString dir, name;
		panel->GetCurDir(dir);
		std::string prefix = dir.GetMB();
		if (prefix.empty() || prefix.back() != '/') {
			prefix+= '/';
		}
		DWORD attr = 0;
		panel->GetSelNameCompat(nullptr, attr);
		while (panel->GetSelNameCompat(&name, attr)) {
			if (!TestParentFolderName(name)) {
				files.emplace_back(prefix + name.GetMB());
			}
		}
	}
	return files;
}

void FinderIntegration::PublishDragSource(Panel *panel, int x, int y)
{
	std::string files;
	for (const auto &f : PanelFiles(panel)) {
		files+= f;
		files+= '\0';
	}

	std::lock_guard<std::mutex> lock(s_drag_mutex);
	s_drag_x = files.empty() ? -1 : x;
	s_drag_y = files.empty() ? -1 : y;
	s_drag_files.swap(files);
}

// Functions of the GUI backend (WinPort/src/Backend/WX/Mac/filepasteboard.mm),
// absent with the TTY backend
typedef bool (*PasteboardSetFiles_t)(const char *files, const char *text);
typedef char *(*PasteboardGetFiles_t)();

bool FinderIntegration::CopyFilesToPasteboard(Panel *panel, const wchar_t *text)
{
	static auto set_files = (PasteboardSetFiles_t)dlsym(RTLD_DEFAULT, "Far2mMacPasteboardSetFiles");
	if (!set_files) {
		return false;
	}
	const auto files = PanelFiles(panel);
	if (files.empty()) {
		return false;
	}
	std::string list;
	for (const auto &f : files) {
		list+= f;
		list+= '\0';
	}
	return set_files(list.c_str(), text ? Wide2MB(text).c_str() : "");
}

bool FinderIntegration::PasteFilesFromPasteboard(bool move)
{
	static auto get_files = (PasteboardGetFiles_t)dlsym(RTLD_DEFAULT, "Far2mMacPasteboardGetFiles");
	if (!get_files || !CtrlObject) {
		return false;
	}
	char *files = get_files();
	if (!files) {
		return false;
	}
	std::wstring seq = L"require(\"macos.drop\").Paste({";
	for (const char *f = files; *f; f+= strlen(f) + 1) {
		seq+= LuaLongString(MB2Wide(f));
		seq+= L",";
	}
	free(files);
	seq+= move ? L"}, \"move\")" : L"}, \"copy\")";
	CtrlObject->Macro.PostNewMacro(seq.c_str(), 0);
	return true;
}

// GUI thread: files published for a press at cell (x, y), as a malloc'ed
// '\0'-separated list ending with an empty string; nullptr if none.
extern "C" __attribute__ ((visibility("default"))) char *Far2mMacGetDragFiles(int x, int y)
{
	std::lock_guard<std::mutex> lock(s_drag_mutex);
	if (s_drag_files.empty() || x != s_drag_x || y != s_drag_y) {
		return nullptr;
	}
	char *out = (char *)malloc(s_drag_files.size() + 1);
	if (out) {
		memcpy(out, s_drag_files.data(), s_drag_files.size());
		out[s_drag_files.size()] = 0;
	}
	return out;
}

#endif

// Finder tools > Tags: the seven colors in Finder's order, checked when all the files
// have the tag, "-" when some do; Enter adds it to all, or removes it if all have it
static bool ShowTagsMenu(const std::vector<std::string> &files)
{
	static const int order[] = {6, 7, 5, 2, 4, 3, 1}; // red, orange, yellow, green, blue, purple, gray
	const auto names = MacFinderTagColorNames();
	int have[MAC_TAG_COLORS] = {};
	for (const auto &file : files) {
		const unsigned colors = MacFinderTagColors(file.c_str());
		for (int c = 1; c < MAC_TAG_COLORS; ++c) {
			if (colors & (1u << c)) {
				++have[c];
			}
		}
	}

	VMenu menu(Msg::FinderTagsTitle, nullptr, 0, ScrY - 4);
	menu.SetFlags(VMENU_WRAPMODE);
	menu.SetHelp(L"FinderMenu");
	menu.SetPosition(-1, -1, 0, 0);
	for (int color : order) {
		MenuItemEx item;
		item.Clear();
		item.strName = L"\x25CF ";
		item.strName+= names[color].c_str();
		if (have[color] && have[color] == (int)files.size()) {
			item.SetCheck(TRUE);
		} else if (have[color]) {
			item.SetCheck(L'-');
		}
		menu.AddItem(&item);
	}
	MenuItemEx separator;
	separator.Clear();
	separator.Flags = LIF_SEPARATOR;
	menu.AddItem(&separator);
	MenuItemEx remove_all;
	remove_all.Clear();
	remove_all.strName = Msg::FinderTagsRemoveAll;
	menu.AddItem(&remove_all);

	menu.Process();
	const int choice = menu.Modal::GetExitCode();
	if (choice < 0) {
		return false;
	}
	if (choice < (int)ARRAYSIZE(order)) {
		const int color = order[choice];
		MacFinderTagSet(files, color, have[color] != (int)files.size(), names);
	} else {
		MacFinderTagsClear(files);
	}
	return true;
}

// Finder tools > Find with Spotlight: mdfind's results in a temporary panel
// (TmpPanel's "tmp: <command")
static void SpotlightSearch(const FARString &folder)
{
	static FARString s_text;
	static int s_mode = MAC_SPOTLIGHT_BY_NAME, s_tag = 0, s_here = TRUE;
	static const int order[] = {6, 7, 5, 2, 4, 3, 1}; // tag colors in Finder's order
	const auto names = MacFinderTagColorNames();

	DialogBuilder Builder(Msg::SpotlightTitle, L"FinderMenu");
	Builder.AddText(Msg::SpotlightText);
	Builder.AddEditField(&s_text, 46, L"SpotlightSearch");
	FarLangMsg modes[] = {Msg::SpotlightByName, Msg::SpotlightByContent, Msg::SpotlightByTag};
	Builder.AddRadioButtons(&s_mode, 3, modes);
	DialogBuilderListItem tags[ARRAYSIZE(order)];
	for (size_t i = 0; i < ARRAYSIZE(order); ++i) {
		tags[i] = {Msg::SpotlightByTag, (int)i}; // texts set below: names come from Finder
	}
	auto TagBox = Builder.AddComboBox(&s_tag, 30, tags, ARRAYSIZE(order), DIF_DROPDOWNLIST | DIF_LISTWRAPMODE);
	TagBox->Indent(4);
	for (size_t i = 0; i < ARRAYSIZE(order); ++i) {
		TagBox->ListItems->Items[i].Text = names[order[i]].c_str();
	}
	// "Only in folder ~/Documents/Insta360": which folder, so a file one level up is not
	// a surprise
	auto HereBox = Builder.AddCheckbox(Msg::SpotlightHere, &s_here);
	FARString here_folder = folder;
	TruncPathStr(here_folder, 40);
	HereBox->strData = FARString(Msg::SpotlightHere) + L" " + here_folder;
	HereBox->X2 = HereBox->X1 + (int)HereBox->strData.GetLength() + 4;
	Builder.AddOKCancel();
	if (!Builder.ShowDialog()) {
		return;
	}

	const int color = order[(s_tag >= 0 && s_tag < (int)ARRAYSIZE(order)) ? s_tag : 0];
	const std::wstring mdfind = MacSpotlightCommand((MacSpotlightMode)s_mode, s_text.CPtr(),
		names[color], s_here ? std::wstring(folder.CPtr()) : std::wstring());
	if (mdfind.empty()) {
		return;
	}
	// Run here, not as TmpPanel's "tmp: <command": that one shows the console for a
	// moment. The found paths go to a list file, which TmpPanel opens without running
	// anything.
	std::string found;
	{
		Message(0, 0, Msg::SpotlightTitle, Msg::SpotlightSearching);
		FILE *p = popen(Wide2MB(mdfind.c_str()).c_str(), "r");
		if (p) {
			char buf[4096];
			size_t n;
			while ((n = fread(buf, 1, sizeof(buf), p)) > 0) {
				found.append(buf, n);
			}
			pclose(p);
		}
	}
	if (found.find_first_not_of("\n") == std::string::npos) {
		Message(0, 1, Msg::SpotlightTitle, Msg::SpotlightNothing, Msg::Ok);
		return;
	}
	const char *tmpdir = getenv("TMPDIR");
	std::string list = tmpdir && *tmpdir ? tmpdir : "/tmp";
	if (list.back() != '/') {
		list+= '/';
	}
	list+= "far2mac-spotlight-" + std::to_string(getpid()) + ".list";
	FILE *f = fopen(list.c_str(), "w");
	if (!f) {
		return;
	}
	fwrite(found.data(), 1, found.size(), f);
	fclose(f);
	const std::wstring cmd = L"tmp:+replace \"" + MB2Wide(list.c_str()) + L"\""; // TmpPanel unquotes "..."
	CtrlObject->Plugins.ProcessCommandLine(cmd.c_str());
}

// Files menu > Finder tools: a menu of Finder actions for the selected files
// (or the file under cursor; on ".." the panel's folder)
void FinderIntegration::ShowFinderMenu(Panel *panel)
{
	if (!panel || panel->GetMode() != NORMAL_PANEL) {
		return;
	}
	enum { FINDER_REVEAL, FINDER_GET_INFO, FINDER_TAGS, FINDER_AIRDROP, FINDER_TERMINAL, FINDER_SPOTLIGHT };
	MenuDataEx items[] = {
		{Msg::FinderMenuReveal,   LIF_SELECTED, 0},
		{Msg::FinderMenuGetInfo,  0,            0},
		{Msg::FinderMenuTags,     0,            0},
		{Msg::FinderMenuAirDrop,  0,            0},
		{Msg::FinderMenuTerminal, 0,            0},
		{Msg::FinderMenuSpotlight, 0,           0},
	};
	VMenu menu(Msg::FinderMenuTitle, items, ARRAYSIZE(items), ScrY - 4);
	menu.SetFlags(VMENU_WRAPMODE);
	menu.SetHelp(L"FinderMenu");
	menu.SetPosition(-1, -1, 0, 0);
	menu.Process();
	const int choice = menu.Modal::GetExitCode();
	if (choice < 0) {
		return;
	}

	FARString dir;
	panel->GetCurDir(dir);
	const auto files = PanelFiles(panel);
	if (choice == FINDER_REVEAL) {
		MacRevealInFinder(files, dir.GetMB());
	} else if (choice == FINDER_GET_INFO) {
		MacFinderGetInfo(files, dir.GetMB());
	} else if (choice == FINDER_TAGS) {
		const auto &targets = files.empty() ? std::vector<std::string>{dir.GetMB()} : files;
		if (ShowTagsMenu(targets)) {
			panel->Update(UPDATE_KEEP_SELECTION);
			panel->Redraw();
			Panel *another = CtrlObject->Cp()->GetAnotherPanel(panel);
			if (another && another->GetMode() == NORMAL_PANEL) {
				another->Update(UPDATE_KEEP_SELECTION);
				another->Redraw();
			}
		}
	} else if (choice == FINDER_SPOTLIGHT) {
		SpotlightSearch(dir);
	} else if (choice == FINDER_TERMINAL) {
		// The folder under the cursor, else the panel's folder
		std::string folder = dir.GetMB();
		FARString cur;
		struct stat st{};
		if (panel->GetCurName(cur) && !TestParentFolderName(cur)) {
			std::string path = folder;
			if (path.empty() || path.back() != '/') {
				path+= '/';
			}
			path+= cur.GetMB();
			if (stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
				folder = path;
			}
		}
		MacOpenInTerminal(folder);
	} else if (choice == FINDER_AIRDROP) {
		MacAirDrop(files, dir.GetMB());
	}
}
