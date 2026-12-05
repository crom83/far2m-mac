// FAR3 PluginStartupInfo / FarStandardFunctions implemented on top of far2m's.

#include "common.h"
#include <far3compat_format.h>
#include <sys/stat.h>
#include <set>
#include <atomic>
#include <chrono>
#include <thread>

namespace f3c {

F3C_TABLE(FMSG);
F3C_TABLE(FMENU);
F3C_TABLE(MIF);
F3C_TABLE(ACTL);
F3C_TABLE(FHELP);
F3C_TABLE(FIB);
F3C_TABLE(VF);
F3C_TABLE(EF);
F3C_TABLE(PPIF);
F3C_TABLE(FFFS);
F3C_TABLE(PN);
F3C_TABLE(XLAT);
F3C_TABLE(FRS);

State &G()
{
	static State s;
	return s;
}

DWORD SysIDFromGuid(const UUID &g)
{
	// FNV-1a over the GUID bytes; far2m only needs a stable unique number.
	const unsigned char *p = reinterpret_cast<const unsigned char *>(&g);
	DWORD h = 2166136261u;
	for (size_t i = 0; i < sizeof(g); ++i) { h ^= p[i]; h *= 16777619u; }
	return h ? h : 1;
}

const wchar_t *StringPool::Add(const wchar_t *s)
{
	if (!s) return nullptr;
	size_t n = wcslen(s) + 1;
	items.emplace_back(new wchar_t[n]);
	wmemcpy(items.back().get(), s, n);
	return items.back().get();
}

void Unsupported(const char *what, long long code)
{
	static std::mutex mtx;
	static std::set<std::pair<std::string, long long>> seen;
	std::lock_guard<std::mutex> lk(mtx);
	if (seen.insert({what, code}).second)
		fprintf(stderr, "far3compat: unsupported %s %lld\n", what, code);
}

// ---- panel items ------------------------------------------------------------------

unsigned long long PanelItemFlags2to3(DWORD f) { return MapFlags2to3(PPIF_tbl, f); }
DWORD PanelItemFlags3to2(unsigned long long f) { return (DWORD)MapFlags3to2(PPIF_tbl, f); }

void PanelItem2to3(const f2::PluginPanelItem &s, ::PluginPanelItem &d)
{
	d = ::PluginPanelItem{};
	d.CreationTime = s.FindData.ftCreationTime;
	d.LastAccessTime = s.FindData.ftLastAccessTime;
	d.LastWriteTime = s.FindData.ftLastWriteTime;
	d.ChangeTime = s.FindData.ftLastWriteTime;
	d.FileSize = s.FindData.nFileSize;
	d.AllocationSize = s.FindData.nPhysicalSize;
	d.FileName = s.FindData.lpwszFileName;
	d.Description = s.Description;
	d.Owner = s.Owner;
	d.CustomColumnData = s.CustomColumnData;
	d.CustomColumnNumber = s.CustomColumnNumber > 0 ? s.CustomColumnNumber : 0;
	d.Flags = PanelItemFlags2to3(s.Flags);
	d.UserData.Data = (void *)s.UserData;
	d.FileAttributes = s.FindData.dwFileAttributes;
	d.NumberOfLinks = s.NumberOfLinks;
	d.CRC32 = s.CRC32;
}

void PanelItem3to2(const ::PluginPanelItem &s, f2::PluginPanelItem &d)
{
	d = f2::PluginPanelItem{};
	d.FindData.ftCreationTime = s.CreationTime;
	d.FindData.ftLastAccessTime = s.LastAccessTime;
	d.FindData.ftLastWriteTime = s.LastWriteTime;
	d.FindData.nFileSize = s.FileSize;
	d.FindData.nPhysicalSize = s.AllocationSize;
	d.FindData.dwFileAttributes = (DWORD)s.FileAttributes;
	// FAR3 has no unix mode: derive one so far2m shows sane permissions.
	DWORD mode = (s.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? (S_IFDIR | 0755) : (S_IFREG | 0644);
	if (s.FileAttributes & FILE_ATTRIBUTE_READONLY) mode &= ~0222;
	d.FindData.dwUnixMode = mode;
	d.FindData.lpwszFileName = s.FileName;
	d.UserData = (DWORD_PTR)s.UserData.Data;
	d.Flags = PanelItemFlags3to2(s.Flags);
	d.NumberOfLinks = (DWORD)s.NumberOfLinks;
	d.Description = s.Description;
	d.Owner = s.Owner;
	d.CustomColumnData = s.CustomColumnData;
	d.CustomColumnNumber = (int)s.CustomColumnNumber;
	d.CRC32 = (DWORD)s.CRC32;
}

// ---- keys ------------------------------------------------------------------------------

int InputRecordToF2Key(const INPUT_RECORD &rec)
{
	auto fn = G().F2FSF.FarInputRecordToKey;
	return fn ? (int)fn(&rec) : 0;
}

int FarKeyToF2Key(const ::FarKey &k)
{
	if (!k.VirtualKeyCode) return 0;
	INPUT_RECORD rec{};
	rec.EventType = KEY_EVENT;
	rec.Event.KeyEvent.bKeyDown = TRUE;
	rec.Event.KeyEvent.wRepeatCount = 1;
	rec.Event.KeyEvent.wVirtualKeyCode = k.VirtualKeyCode;
	rec.Event.KeyEvent.dwControlKeyState = k.ControlKeyState;
	if ((k.VirtualKeyCode >= '0' && k.VirtualKeyCode <= '9') || (k.VirtualKeyCode >= 'A' && k.VirtualKeyCode <= 'Z'))
		rec.Event.KeyEvent.uChar.UnicodeChar = k.VirtualKeyCode;
	return InputRecordToF2Key(rec);
}

// far2m menu break keys: VK | (PKF_* << 16)
static int FarKeyToBreakKey(const ::FarKey &k)
{
	int f = 0;
	if (k.ControlKeyState & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) f |= f2::PKF_CONTROL;
	if (k.ControlKeyState & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) f |= f2::PKF_ALT;
	if (k.ControlKeyState & SHIFT_PRESSED) f |= f2::PKF_SHIFT;
	return (int)k.VirtualKeyCode | (f << 16);
}

// ---- PluginStartupInfo functions ------------------------------------------------------

static INT_PTR ModNum() { return G().F2Info.ModuleNumber; }

static const wchar_t *WINAPI GetMsg(const UUID *, intptr_t MsgId)
{
	return G().F2Info.GetMsg(ModNum(), (f2::FarLangMsgID)MsgId);
}

static intptr_t WINAPI Message(const UUID *, const UUID *Id, FARMESSAGEFLAGS Flags, const wchar_t *HelpTopic,
	const wchar_t *const *Items, size_t ItemsNumber, intptr_t ButtonsNumber)
{
	// FMSG_MB_* is a 4-bit field with equal values in both SDKs: copy it as is.
	const unsigned long long mb = 0x000F0000ull;
	DWORD f = (DWORD)MapFlags3to2(FMSG_tbl, Flags & ~mb) | (DWORD)(Flags & mb);
	return G().F2Info.MessageV3(ModNum(), Id, f, HelpTopic, Items, (int)ItemsNumber, (int)ButtonsNumber);
}

static intptr_t WINAPI Menu(const UUID *, const UUID *Id, intptr_t X, intptr_t Y, intptr_t MaxHeight,
	FARMENUFLAGS Flags, const wchar_t *Title, const wchar_t *Bottom, const wchar_t *HelpTopic,
	const ::FarKey *BreakKeys, intptr_t *BreakCode, const ::FarMenuItem *Item, size_t ItemsNumber)
{
	std::vector<f2::FarMenuItemEx> items(ItemsNumber);
	for (size_t i = 0; i < ItemsNumber; ++i) {
		items[i].Flags = (DWORD)MapFlags3to2(MIF_tbl, Item[i].Flags) | (DWORD)(Item[i].Flags & 0xffff);
		items[i].Text = Item[i].Text;
		items[i].AccelKey = FarKeyToF2Key(Item[i].AccelKey);
		items[i].UserData = Item[i].UserData;
	}
	std::vector<int> bk;
	if (BreakKeys) {
		for (const ::FarKey *k = BreakKeys; k->VirtualKeyCode; ++k) bk.push_back(FarKeyToBreakKey(*k));
		bk.push_back(0);
	}
	int bc = -1;
	DWORD f = (DWORD)MapFlags3to2(FMENU_tbl, Flags) | f2::FMENU_USEEXT;
	int r = G().F2Info.MenuV2(ModNum(), Id, (int)X, (int)Y, (int)MaxHeight, f, Title, Bottom, HelpTopic,
		bk.empty() ? nullptr : bk.data(), &bc, (const f2::FarMenuItem *)items.data(), (int)ItemsNumber,
		nullptr, nullptr);
	if (BreakCode) *BreakCode = bc;
	return r;
}

static intptr_t WINAPI AdvControl(const UUID *, enum ADVANCED_CONTROL_COMMANDS Command, intptr_t Param1, void *Param2)
{
	auto &fi = G().F2Info;
	const int cmd = (int)MapEnum3to2(ACTL_tbl, Command, -1);
	switch (Command) {
		case ACTL_GETFARMANAGERVERSION:
			if (Param2) {
				auto *v = (::VersionInfo *)Param2;
				v->Major = 3; v->Minor = 0; v->Revision = 0; v->Build = FARMANAGERVERSION_BUILD;
				v->Stage = VS_RELEASE;
			}
			return TRUE;
		case ACTL_SYNCHRO:
			return fi.AdvControl(ModNum(), cmd, Param2, nullptr);
		case ACTL_GETFARRECT:
		case ACTL_GETCURSORPOS:
		case ACTL_SETCURSORPOS:
			return fi.AdvControl(ModNum(), cmd, Param2, nullptr);
		case ACTL_SETPROGRESSSTATE:
		case ACTL_SETPROGRESSVALUE:
		case ACTL_PROGRESSNOTIFY:
			// far2m ignores these as well (taskbar progress is a Windows feature)
			return TRUE;
		case ACTL_REDRAWALL:
		case ACTL_COMMIT:
		case ACTL_QUIT:
		case ACTL_GETWINDOWCOUNT:
		case ACTL_SETCURRENTWINDOW:
		case ACTL_GETFARHWND:
			return fi.AdvControl(ModNum(), cmd, (void *)Param1, Param2);
		case ACTL_WAITKEY: {
			int key = 0;
			if (Param2) {
				const auto *ir = (const INPUT_RECORD *)Param2;
				key = InputRecordToF2Key(*ir);
			}
			return fi.AdvControl(ModNum(), cmd, (void *)(intptr_t)key, nullptr);
		}
		case ACTL_GETWINDOWTYPE: {
			auto *wt = (::WindowType *)Param2;
			f2::WindowType t{};
			t.StructSize = sizeof(t);
			intptr_t r = fi.AdvControl(ModNum(), cmd, nullptr, &t);
			if (r && wt) wt->Type = (WINDOWINFO_TYPE)t.Type;
			return r;
		}
		case ACTL_GETWINDOWINFO: {
			auto *w3 = (::WindowInfo *)Param2;
			if (!w3) return FALSE;
			f2::WindowInfo w2{};
			w2.Pos = (int)w3->Pos;
			w2.TypeName = w3->TypeName;
			w2.TypeNameSize = (int)w3->TypeNameSize;
			w2.Name = w3->Name;
			w2.NameSize = (int)w3->NameSize;
			intptr_t r = fi.AdvControl(ModNum(), cmd, &w2, nullptr);
			w3->Id = w2.Id;
			w3->Pos = w2.Pos;
			w3->Type = (WINDOWINFO_TYPE)w2.Type;
			w3->TypeNameSize = w2.TypeNameSize;
			w3->NameSize = w2.NameSize;
			w3->Flags = (w2.Modified ? WIF_MODIFIED : 0) | (w2.Current ? WIF_CURRENT : 0);
			return r;
		}
		default:
			Unsupported("AdvControl", Command);
			return 0;
	}
}

static intptr_t WINAPI RegExpControl(HANDLE hHandle, enum FAR_REGEXP_CONTROL_COMMANDS Command, intptr_t Param1, void *Param2)
{
	auto rx = G().F2Info.RegExpControl;
	switch (Command) {
		case RECTL_CREATE:
			return rx(hHandle, f2::RECTL_CREATE, (LONG_PTR)Param2);
		case RECTL_FREE:
			return rx(hHandle, f2::RECTL_FREE, 0);
		case RECTL_COMPILE:
			return rx(hHandle, f2::RECTL_COMPILE, (LONG_PTR)Param2);
		case RECTL_OPTIMIZE:
			return rx(hHandle, f2::RECTL_OPTIMIZE, 0);
		case RECTL_BRACKETSCOUNT:
			return rx(hHandle, f2::RECTL_BRACKETSCOUNT, 0);
		case RECTL_MATCHEX:
		case RECTL_SEARCHEX: {
			auto *s3 = (::RegExpSearch *)Param2;
			if (!s3) return FALSE;
			std::vector<f2::RegExpMatch> m(s3->Count > 0 ? s3->Count : 0);
			f2::RegExpSearch s2{};
			s2.Text = s3->Text;
			s2.Position = (int)s3->Position;
			s2.Length = (int)s3->Length;
			s2.Match = m.empty() ? nullptr : m.data();
			s2.Count = (int)s3->Count;
			s2.Reserved = s3->Reserved;
			int r = rx(hHandle, Command == RECTL_MATCHEX ? f2::RECTL_MATCHEX : f2::RECTL_SEARCHEX, (LONG_PTR)&s2);
			s3->Count = s2.Count;
			for (size_t i = 0; i < m.size() && (intptr_t)i < s2.Count; ++i) {
				s3->Match[i].start = m[i].start;
				s3->Match[i].end = m[i].end;
			}
			return r;
		}
		case RECTL_NAMEDGROUPINDEX:
			return rx(hHandle, f2::RECTL_NAMEDGROUPINDEX, (LONG_PTR)Param2);
		default:
			Unsupported("RegExpControl", Command);
			return 0;
	}
}

static intptr_t WINAPI InputBox(const UUID *, const UUID *Id, const wchar_t *Title, const wchar_t *SubTitle,
	const wchar_t *HistoryName, const wchar_t *SrcText, wchar_t *DestText, size_t DestSize,
	const wchar_t *HelpTopic, INPUTBOXFLAGS Flags)
{
	return G().F2Info.InputBoxV3(ModNum(), Id, Title, SubTitle, HistoryName, SrcText, DestText,
		(int)DestSize, HelpTopic, (DWORD)MapFlags3to2(FIB_tbl, Flags));
}

static BOOL WINAPI ShowHelp(const wchar_t *ModuleName, const wchar_t *Topic, FARHELPFLAGS Flags)
{
	return G().F2Info.ShowHelp(ModuleName, Topic, (DWORD)MapFlags3to2(FHELP_tbl, Flags));
}

static intptr_t WINAPI Viewer(const wchar_t *FileName, const wchar_t *Title, intptr_t X1, intptr_t Y1,
	intptr_t X2, intptr_t Y2, VIEWER_FLAGS Flags, uintptr_t CodePage)
{
	return G().F2Info.Viewer(FileName, Title, (int)X1, (int)Y1, (int)X2, (int)Y2,
		(DWORD)MapFlags3to2(VF_tbl, Flags), (UINT)CodePage);
}

static intptr_t WINAPI Editor(const wchar_t *FileName, const wchar_t *Title, intptr_t X1, intptr_t Y1,
	intptr_t X2, intptr_t Y2, EDITOR_FLAGS Flags, intptr_t StartLine, intptr_t StartChar, uintptr_t CodePage)
{
	return G().F2Info.Editor(FileName, Title, (int)X1, (int)Y1, (int)X2, (int)Y2,
		(DWORD)MapFlags3to2(EF_tbl, Flags), (int)StartLine, (int)StartChar, (UINT)CodePage);
}

static void WINAPI Text(intptr_t X, intptr_t Y, const ::FarColor *Color, const wchar_t *Str)
{
	// TODO: FarColor -> far2m 64-bit color; plain text for now
	(void)Color;
	G().F2Info.Text((int)X, (int)Y, 0, Str);
}

static HANDLE WINAPI SaveScreen(intptr_t X1, intptr_t Y1, intptr_t X2, intptr_t Y2)
{
	return G().F2Info.SaveScreen((int)X1, (int)Y1, (int)X2, (int)Y2);
}
static void WINAPI RestoreScreen(HANDLE h) { G().F2Info.RestoreScreen(h); }
static void WINAPI FreeScreen(HANDLE h) { G().F2Info.FreeScreen(h); }

// Dir lists: converted copies; the allocation header remembers the far2m list.
struct DirList
{
	f2::PluginPanelItem *F2Items = nullptr;  // for GetPluginDirList
	f2::FAR_FIND_DATA *F2Find = nullptr;     // for GetDirList
	int F2Count = 0;
	std::vector<::PluginPanelItem> Items;
	StringPool Pool;
};
static std::mutex g_dirMtx;
static std::map<const ::PluginPanelItem *, std::unique_ptr<DirList>> g_dirLists;

static intptr_t WINAPI GetDirList(const wchar_t *Dir, ::PluginPanelItem **pItems, size_t *pCount)
{
	std::unique_ptr<DirList> dl(new DirList);
	if (!G().F2Info.GetDirList(Dir, &dl->F2Find, &dl->F2Count)) return FALSE;
	dl->Items.resize(dl->F2Count ? dl->F2Count : 1);
	for (int i = 0; i < dl->F2Count; ++i) {
		f2::PluginPanelItem tmp{};
		tmp.FindData = dl->F2Find[i];
		PanelItem2to3(tmp, dl->Items[i]);
	}
	*pItems = dl->Items.data();
	*pCount = dl->F2Count;
	std::lock_guard<std::mutex> lk(g_dirMtx);
	g_dirLists[dl->Items.data()] = std::move(dl);
	return TRUE;
}

static intptr_t WINAPI GetPluginDirList(const UUID *, HANDLE hPanel, const wchar_t *Dir,
	::PluginPanelItem **pItems, size_t *pCount)
{
	std::unique_ptr<DirList> dl(new DirList);
	if (!G().F2Info.GetPluginDirList(ModNum(), hPanel, Dir, &dl->F2Items, &dl->F2Count)) return FALSE;
	dl->Items.resize(dl->F2Count ? dl->F2Count : 1);
	for (int i = 0; i < dl->F2Count; ++i) PanelItem2to3(dl->F2Items[i], dl->Items[i]);
	*pItems = dl->Items.data();
	*pCount = dl->F2Count;
	std::lock_guard<std::mutex> lk(g_dirMtx);
	g_dirLists[dl->Items.data()] = std::move(dl);
	return TRUE;
}

static void FreeAnyDirList(::PluginPanelItem *Items)
{
	std::unique_ptr<DirList> dl;
	{
		std::lock_guard<std::mutex> lk(g_dirMtx);
		auto it = g_dirLists.find(Items);
		if (it == g_dirLists.end()) return;
		dl = std::move(it->second);
		g_dirLists.erase(it);
	}
	if (dl->F2Find) G().F2Info.FreeDirList(dl->F2Find, dl->F2Count);
	if (dl->F2Items) G().F2Info.FreePluginDirList(dl->F2Items, dl->F2Count);
}
static void WINAPI FreeDirList(::PluginPanelItem *Items, size_t) { FreeAnyDirList(Items); }
static void WINAPI FreePluginDirList(HANDLE, ::PluginPanelItem *Items, size_t) { FreeAnyDirList(Items); }

static intptr_t WINAPI EditorControl(intptr_t, enum EDITOR_CONTROL_COMMANDS Command, intptr_t, void *)
{
	Unsupported("EditorControl", Command);
	return 0;
}
static intptr_t WINAPI ViewerControl(intptr_t, enum VIEWER_CONTROL_COMMANDS Command, intptr_t, void *)
{
	Unsupported("ViewerControl", Command);
	return 0;
}
static intptr_t WINAPI PluginsControl(HANDLE, enum FAR_PLUGINS_CONTROL_COMMANDS Command, intptr_t, void *)
{
	Unsupported("PluginsControl", Command);
	return 0;
}
static intptr_t WINAPI FileFilterControl(HANDLE, enum FAR_FILE_FILTER_CONTROL_COMMANDS Command, intptr_t, void *)
{
	Unsupported("FileFilterControl", Command);
	return 0;
}
static intptr_t WINAPI MacroControl(const UUID *, enum FAR_MACRO_CONTROL_COMMANDS Command, intptr_t, void *)
{
	Unsupported("MacroControl", Command);
	return 0;
}
static BOOL WINAPI ColorDialog(const UUID *, COLORDIALOGFLAGS, ::FarColor *)
{
	Unsupported("ColorDialog");
	return FALSE;
}

// ---- FarStandardFunctions -----------------------------------------------------------

static f2::FarStandardFunctions &F2() { return G().F2FSF; }

static int __cdecl Sprintf(wchar_t *Buffer, const wchar_t *Format, ...)
{
	va_list ap;
	va_start(ap, Format);
	// Windows FAR plugins write %s for wide strings
	int r = far3compat_fmt::PosixVswprintf(Buffer, 0x7fffffff / sizeof(wchar_t), far3compat_fmt::MsvcFormatToPosix(Format).c_str(), ap);
	va_end(ap);
	return r;
}

static int __cdecl Snprintf(wchar_t *Buffer, size_t Sizebuf, const wchar_t *Format, ...)
{
	va_list ap;
	va_start(ap, Format);
	int r = far3compat_fmt::PosixVswprintf(Buffer, Sizebuf, far3compat_fmt::MsvcFormatToPosix(Format).c_str(), ap);
	va_end(ap);
	return r;
}

struct SortCtx { int (WINAPI *cmp)(const void *, const void *, void *); void *user; };
static int WINAPI QsortThunk(const void *a, const void *b, void *ctx)
{
	auto *c = (SortCtx *)ctx;
	return c->cmp(a, b, c->user);
}
static void WINAPI Qsort(void *base, size_t n, size_t w, int (WINAPI *cmp)(const void *, const void *, void *), void *user)
{
	SortCtx c{cmp, user};
	F2().qsortex(base, n, w, QsortThunk, &c);
}
static thread_local SortCtx *t_bsearch;
static int __cdecl BsearchThunk(const void *a, const void *b) { return t_bsearch->cmp(a, b, t_bsearch->user); }
static void *WINAPI Bsearch(const void *key, const void *base, size_t n, size_t w,
	int (WINAPI *cmp)(const void *, const void *, void *), void *user)
{
	SortCtx c{cmp, user};
	SortCtx *prev = t_bsearch;
	t_bsearch = &c;
	void *r = F2().bsearch(key, base, n, w, BsearchThunk);
	t_bsearch = prev;
	return r;
}

static void WINAPI LUpperBuf(wchar_t *b, intptr_t n) { F2().LUpperBuf(b, (int)n); }
static void WINAPI LLowerBuf(wchar_t *b, intptr_t n) { F2().LLowerBuf(b, (int)n); }
static int WINAPI LStrnicmp(const wchar_t *a, const wchar_t *b, intptr_t n) { return F2().LStrnicmp(a, b, (int)n); }
static wchar_t *WINAPI TruncStr(wchar_t *s, intptr_t n) { return F2().TruncStr(s, (int)n); }
static wchar_t *WINAPI TruncPathStr(wchar_t *s, intptr_t n) { return F2().TruncPathStr(s, (int)n); }
static size_t WINAPI GetPathRoot(const wchar_t *p, wchar_t *r, size_t n) { return (size_t)F2().GetPathRoot(p, r, (int)n); }

static BOOL WINAPI CopyToClipboard(enum FARCLIPBOARD_TYPE, const wchar_t *Data) { return F2().CopyToClipboard(Data); }
static size_t WINAPI PasteFromClipboard(enum FARCLIPBOARD_TYPE, wchar_t *Data, size_t Size)
{
	wchar_t *s = F2().PasteFromClipboard();
	if (!s) return 0;
	size_t need = wcslen(s) + 1;
	if (Data && Size) {
		size_t n = need < Size ? need : Size;
		wmemcpy(Data, s, n);
		Data[n - 1] = 0;
	}
	F2().DeleteBuffer(s);
	return need;
}

static size_t WINAPI InputRecordToName(const INPUT_RECORD *Rec, wchar_t *KeyText, size_t Size)
{
	int key = InputRecordToF2Key(*Rec);
	return key ? (size_t)F2().FarKeyToName(key, KeyText, Size) : 0;
}

static wchar_t *WINAPI XLat(wchar_t *Line, intptr_t Start, intptr_t End, XLAT_FLAGS Flags)
{
	return F2().XLat(Line, (int)Start, (int)End, (DWORD)MapFlags3to2(XLAT_tbl, Flags));
}
static size_t WINAPI GetFileOwner(const wchar_t *c, const wchar_t *n, wchar_t *o, size_t s)
{
	return (size_t)F2().GetFileOwner(c, n, o, (int)s);
}
static size_t WINAPI GetNumberOfLinks(const wchar_t *n) { return (size_t)F2().GetNumberOfLinks(n); }

struct RecCtx { ::FRSUSERFUNC fn; void *param; };
static int WINAPI RecThunk(const f2::FAR_FIND_DATA *fd, const wchar_t *full, void *p)
{
	auto *c = (RecCtx *)p;
	f2::PluginPanelItem tmp{};
	tmp.FindData = *fd;
	::PluginPanelItem it;
	PanelItem2to3(tmp, it);
	return c->fn(&it, full, c->param);
}
static void WINAPI RecursiveSearch(const wchar_t *Dir, const wchar_t *Mask, ::FRSUSERFUNC Func, FRSMODE Flags, void *Param)
{
	RecCtx c{Func, Param};
	F2().FarRecursiveSearch(Dir, Mask, RecThunk, (DWORD)MapFlags3to2(FRS_tbl, Flags), &c);
}
static size_t WINAPI MkTemp(wchar_t *d, size_t n, const wchar_t *p) { return (size_t)F2().MkTemp(d, (DWORD)n, p); }
static size_t WINAPI ProcessName(const wchar_t *p1, wchar_t *p2, size_t n, PROCESSNAME_FLAGS f)
{
	return (size_t)F2().ProcessName(p1, p2, (DWORD)n, (DWORD)MapFlags3to2(PN_tbl, f));
}
static BOOL WINAPI MkLink(const wchar_t *Src, const wchar_t *Dest, enum LINK_TYPE Type, MKLINK_FLAGS)
{
	DWORD f = Type == LINK_HARDLINK ? f2::FLINK_HARDLINK : f2::FLINK_SYMLINK;
	return F2().MkLink(Src, Dest, f);
}
static size_t WINAPI ConvertPath(enum CONVERTPATHMODES Mode, const wchar_t *Src, wchar_t *Dest, size_t n)
{
	return (size_t)F2().ConvertPath((f2::CONVERTPATHMODES)Mode, Src, Dest, (int)n);
}
static size_t WINAPI GetReparsePointInfo(const wchar_t *s, wchar_t *d, size_t n)
{
	return (size_t)F2().GetReparsePointInfo(s, d, (int)n);
}
static size_t WINAPI GetCurrentDirectory(size_t n, wchar_t *b) { return (size_t)F2().GetCurrentDirectory((DWORD)n, b); }
static size_t WINAPI FormatFileSize(unsigned long long Size, intptr_t Width, FARFORMATFILESIZEFLAGS Flags, wchar_t *Dest, size_t n)
{
	DWORD f = (DWORD)MapFlags3to2(FFFS_tbl, Flags & ~FFFS_MINSIZEINDEX_MASK) | (DWORD)(Flags & FFFS_MINSIZEINDEX_MASK);
	return F2().FormatFileSize(Size, (int)Width, f, Dest, n);
}
static unsigned long long WINAPI FarClock()
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned long long)ts.tv_sec * 1000000ull + ts.tv_nsec / 1000;
}
static int WINAPI CompareStrings(const wchar_t *a, size_t na, const wchar_t *b, size_t nb)
{
	size_t n = na < nb ? na : nb;
	int r = wmemcmp(a, b, n);
	return r ? r : (na < nb ? -1 : na > nb ? 1 : 0);
}
static uintptr_t WINAPI DetectCodePage(::DetectCodePageInfo *Info)
{
	return (uintptr_t)F2().DetectCodePage((f2::DetectCodePageInfo *)Info);
}

static void FillFSF(::FarStandardFunctions &f)
{
	auto &s = F2();
	f = ::FarStandardFunctions{};
	f.StructSize = sizeof(f);
	f.atoi = s.atoi;
	f.atoi64 = s.atoi64;
	f.itoa = s.itoa;
	f.itoa64 = s.itoa64;
	f.sprintf = Sprintf;
	f.sscanf = s.sscanf;
	f.qsort = Qsort;
	f.bsearch = Bsearch;
	f.snprintf = Snprintf;
	f.LIsLower = s.LIsLower;
	f.LIsUpper = s.LIsUpper;
	f.LIsAlpha = s.LIsAlpha;
	f.LIsAlphanum = s.LIsAlphanum;
	f.LUpper = s.LUpper;
	f.LLower = s.LLower;
	f.LUpperBuf = LUpperBuf;
	f.LLowerBuf = LLowerBuf;
	f.LStrupr = s.LStrupr;
	f.LStrlwr = s.LStrlwr;
	f.LStricmp = s.LStricmp;
	f.LStrnicmp = LStrnicmp;
	f.Unquote = s.Unquote;
	f.LTrim = s.LTrim;
	f.RTrim = s.RTrim;
	f.Trim = s.Trim;
	f.TruncStr = TruncStr;
	f.TruncPathStr = TruncPathStr;
	f.QuoteSpaceOnly = s.QuoteSpaceOnly;
	f.PointToName = s.PointToName;
	f.GetPathRoot = GetPathRoot;
	f.AddEndSlash = s.AddEndSlash;
	f.CopyToClipboard = CopyToClipboard;
	f.PasteFromClipboard = PasteFromClipboard;
	f.FarInputRecordToName = InputRecordToName;
	f.FarNameToInputRecord = s.FarNameToInputRecord;
	f.XLat = XLat;
	f.GetFileOwner = GetFileOwner;
	f.GetNumberOfLinks = GetNumberOfLinks;
	f.FarRecursiveSearch = RecursiveSearch;
	f.MkTemp = MkTemp;
	f.ProcessName = ProcessName;
	f.MkLink = MkLink;
	f.ConvertPath = ConvertPath;
	f.GetReparsePointInfo = GetReparsePointInfo;
	f.GetCurrentDirectory = GetCurrentDirectory;
	f.FormatFileSize = FormatFileSize;
	f.FarClock = FarClock;
	f.CompareStrings = CompareStrings;
	f.DetectCodePage = DetectCodePage;
}

void FillPSI(::PluginStartupInfo &p, ::FarStandardFunctions &fsf)
{
	FillFSF(fsf);
	p = ::PluginStartupInfo{};
	p.StructSize = sizeof(p);
	p.ModuleName = G().ModuleName.c_str();
	p.Menu = Menu;
	p.Message = Message;
	p.GetMsg = GetMsg;
	p.PanelControl = PanelControl;
	p.SaveScreen = SaveScreen;
	p.RestoreScreen = RestoreScreen;
	p.GetDirList = GetDirList;
	p.GetPluginDirList = GetPluginDirList;
	p.FreeDirList = FreeDirList;
	p.FreePluginDirList = FreePluginDirList;
	p.Viewer = Viewer;
	p.Editor = Editor;
	p.Text = Text;
	p.EditorControl = EditorControl;
	p.FSF = &fsf;
	p.ShowHelp = ShowHelp;
	p.AdvControl = AdvControl;
	p.InputBox = InputBox;
	p.ColorDialog = ColorDialog;
	p.DialogInit = DialogInit;
	p.DialogRun = DialogRun;
	p.DialogFree = DialogFree;
	p.SendDlgMessage = SendDlgMessage;
	p.DefDlgProc = DefDlgProc;
	p.ViewerControl = ViewerControl;
	p.PluginsControl = PluginsControl;
	p.FileFilterControl = FileFilterControl;
	p.RegExpControl = RegExpControl;
	p.MacroControl = MacroControl;
	p.SettingsControl = SettingsControl;
	p.FreeScreen = FreeScreen;
}

} // namespace f3c

// Runs the calls other threads of the plugin wait to have run on far2m's
// main thread (Message, AdvControl... from a worker). A no-op off the main
// thread. far3compat_win32.h calls it while plugin code on the main thread
// waits, as FAR3 on Windows has no such wait to deadlock on.
extern "C" __attribute__((visibility("default"))) void far3compat_DispatchMainThreadCalls()
{
	auto fn = f3c::G().F2FSF.DispatchInterThreadCalls;
	if (fn)
		fn();
}

// Worker threads whose handle the plugin closed while they ran: the plugin
// told them to stop and went on (farflipper's progress thread). The export
// wrappers wait for them before returning to far2m, so their last progress
// box is not drawn over the panels after the operation.
static std::atomic<int> s_detached_workers{0};

extern "C" __attribute__((visibility("default"))) void far3compat_WorkerDetached(int delta)
{
	s_detached_workers+= delta;
}

extern "C" __attribute__((visibility("default"))) void far3compat_WaitDetachedWorkers(unsigned ms)
{
	const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
	while (s_detached_workers > 0 && std::chrono::steady_clock::now() < until) {
		far3compat_DispatchMainThreadCalls();
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	far3compat_DispatchMainThreadCalls();
}
