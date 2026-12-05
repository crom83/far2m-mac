// far2m entry points of a FAR3 plugin: each one converts far2m's arguments,
// calls the plugin's FAR3 export (renamed Far3_*), and converts the result back.
//
// Which entry points exist is decided per plugin at build time: far2m treats
// the presence of an export as a capability (e.g. ProcessKeyW, ConfigureV3W),
// so only exports backed by a FAR3 function are compiled in. far3_add_plugin()
// defines F3C_HAVE_<Far3Export> for each export listed in the plugin's .def.

#include "common.h"
#include <utils.h>
#include <stdlib.h>

// FAR3 declarations are now in as Far3_*; below, the plain names are far2m's.
#undef AnalyseW
#undef CloseAnalyseW
#undef ClosePanelW
#undef CompareW
#undef ConfigureW
#undef DeleteFilesW
#undef ExitFARW
#undef FreeFindDataW
#undef GetFilesW
#undef GetFindDataW
#undef GetGlobalInfoW
#undef GetOpenPanelInfoW
#undef GetPluginInfoW
#undef MakeDirectoryW
#undef OpenW
#undef ProcessDialogEventW
#undef ProcessEditorEventW
#undef ProcessEditorInputW
#undef ProcessPanelEventW
#undef ProcessHostFileW
#undef ProcessPanelInputW
#undef ProcessConsoleInputW
#undef ProcessSynchroEventW
#undef ProcessViewerEventW
#undef PutFilesW
#undef SetDirectoryW
#undef SetFindListW
#undef SetStartupInfoW
#undef GetContentFieldsW
#undef GetContentDataW
#undef FreeContentDataW

#define F3C_EXPORT extern "C" __attribute__((visibility("default")))

using namespace f3c;

F3C_TABLE(OPEN);
F3C_TABLE(OPM);
F3C_TABLE(OPIF);
F3C_TABLE(PF);
F3C_TABLE(SM);
F3C_TABLE(FE);

// ---- FAR3 declarations of whatever the plugin implements ---------------------
// (declared by plugin.hpp under the Far3_* names)

namespace {

std::mutex g_mtx;

struct FindDataBatch
{
	HANDLE hPanel;
	::PluginPanelItem *F3Items;
	size_t F3Count;
	std::vector<f2::PluginPanelItem> F2Items;
	StringPool Pool;
};
std::map<const f2::PluginPanelItem *, std::unique_ptr<FindDataBatch>> g_findData;

struct OpenPanelInfoStore
{
	f2::OpenPluginInfo Info{};
	std::vector<f2::InfoPanelLine> InfoLines;
	std::vector<f2::PanelMode> Modes;
	f2::KeyBarTitles KeyBar{};
	StringPool Pool;
};
std::map<HANDLE, std::unique_ptr<OpenPanelInfoStore>> g_openInfo;

// Temporary FAR3 copy of far2m items for GetFiles/PutFiles/DeleteFiles etc.
struct F3Items
{
	std::vector<::PluginPanelItem> Items;
	F3Items(const f2::PluginPanelItem *src, int n)
		: Items(n > 0 ? n : 0)
	{
		for (int i = 0; i < n; ++i) PanelItem2to3(src[i], Items[i]);
	}
	// FAR3 plugins clear PPIF_SELECTED to deselect processed items.
	void WriteBackFlags(f2::PluginPanelItem *dst) const
	{
		for (size_t i = 0; i < Items.size(); ++i)
			dst[i].Flags = PanelItemFlags3to2(Items[i].Flags);
	}
};

static DWORD KeyBarKey(WORD vk, DWORD cks, int &row)
{
	const bool c = cks & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED);
	const bool a = cks & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED);
	const bool s = cks & SHIFT_PRESSED;
	row = (!c && !a && !s) ? 0 : (c && !a && !s) ? 1 : (!c && a && !s) ? 2 : (!c && !a && s) ? 3
		: (c && !a && s) ? 4 : (!c && a && s) ? 5 : (c && a && !s) ? 6 : -1;
	return (vk >= VK_F1 && vk <= VK_F12) ? vk - VK_F1 : (DWORD)-1;
}

} // namespace

// ---- plugin identity ----------------------------------------------------------

#ifdef F3C_HAVE_GetGlobalInfoW
extern "C" void far3compat_WaitDetachedWorkers(unsigned ms);
// see far3compat_WaitDetachedWorkers
struct WorkersGuard
{
	~WorkersGuard() { far3compat_WaitDetachedWorkers(1000); }
};

F3C_EXPORT void WINAPI GetGlobalInfoW(f2::GlobalInfo *Info)
{
	::GlobalInfo gi{};
	gi.StructSize = sizeof(gi);
	Far3_GetGlobalInfoW(&gi);

	G().PluginGuid = gi.Guid;
	G().SysID = SysIDFromGuid(gi.Guid);

	Info->StructSize = sizeof(*Info);
	Info->MinFarVersion = f2::MAKEFARVERSION2(2, 9, 0, 0);
	Info->Version = f2::MAKEFARVERSION2(gi.Version.Major, gi.Version.Minor, gi.Version.Revision, gi.Version.Build);
	Info->SysID = G().SysID;
	Info->Title = gi.Title;
	Info->Description = gi.Description;
	Info->Author = gi.Author;
	Info->UseMenuGuids = 1;
}
#endif

F3C_EXPORT void WINAPI SetStartupInfoW(const f2::PluginStartupInfo *Info)
{
	auto &g = G();
	g.F2Info = *Info;
	g.F2FSF = *Info->FSF;
	g.F2Info.FSF = &g.F2FSF;
	if (Info->ModuleName) g.ModuleName = Info->ModuleName;
	// FAR3 tells plugins where to keep their files through %FARPROFILE%
	// (roaming) and %FARLOCALPROFILE% (local); far2m's are its config and
	// cache dirs (with -u, the profile's).
	if (!getenv("FARPROFILE")) {
		std::string d = InMyConfig();
		while (d.size() > 1 && d.back() == '/') d.pop_back();
		setenv("FARPROFILE", d.c_str(), 0);
	}
	if (!getenv("FARLOCALPROFILE")) {
		std::string d = InMyCache();
		while (d.size() > 1 && d.back() == '/') d.pop_back();
		setenv("FARLOCALPROFILE", d.c_str(), 0);
	}
	FillPSI(g.F3Info, g.F3FSF);
#ifdef F3C_HAVE_SetStartupInfoW
	Far3_SetStartupInfoW(&g.F3Info);
#endif
}

#ifdef F3C_HAVE_GetPluginInfoW
F3C_EXPORT void WINAPI GetPluginInfoW(f2::PluginInfo *Info)
{
	::PluginInfo pi{};
	pi.StructSize = sizeof(pi);
	Far3_GetPluginInfoW(&pi);

	Info->StructSize = sizeof(*Info);
	Info->Flags = (DWORD)MapFlags3to2(PF_tbl, pi.Flags);
	Info->DiskMenuStrings = pi.DiskMenu.Strings;
	Info->DiskMenuGuids = pi.DiskMenu.Guids;
	Info->DiskMenuStringsNumber = (int)pi.DiskMenu.Count;
	Info->PluginMenuStrings = pi.PluginMenu.Strings;
	Info->PluginMenuGuids = pi.PluginMenu.Guids;
	Info->PluginMenuStringsNumber = (int)pi.PluginMenu.Count;
	Info->PluginConfigStrings = pi.PluginConfig.Strings;
	Info->PluginConfigGuids = pi.PluginConfig.Guids;
	Info->PluginConfigStringsNumber = (int)pi.PluginConfig.Count;
	Info->CommandPrefix = pi.CommandPrefix;
	Info->SysID = G().SysID;
}
#endif

// ---- open / close ---------------------------------------------------------------

#ifdef F3C_HAVE_OpenW
F3C_EXPORT HANDLE WINAPI OpenPluginW(int OpenFrom, INT_PTR Item)
{
	WorkersGuard workers_guard;
	::OpenInfo oi{};
	oi.StructSize = sizeof(oi);
	oi.OpenFrom = (OPENFROM)MapEnum2to3(OPEN_tbl, OpenFrom, OpenFrom);

	::OpenCommandLineInfo cl{};
	::OpenDlgPluginData dlg{};
	::AnalyseInfo ai{};
	::OpenAnalyseInfo oai{};
	switch (OpenFrom) {
		case f2::OPEN_ANALYSE: {
			// after AnalyseW: the file and the handle AnalyseW returned
			auto *o2 = (const f2::OpenAnalyseInfo *)Item;
			if (!o2 || !o2->Info) return INVALID_HANDLE_VALUE;
			ai.StructSize = sizeof(ai);
			ai.FileName = o2->Info->FileName;
			ai.Buffer = const_cast<void *>(o2->Info->Buffer);
			ai.BufferSize = o2->Info->BufferSize;
			ai.OpMode = MapFlags2to3(OPM_tbl, o2->Info->OpMode);
			oai.StructSize = sizeof(oai);
			oai.Info = &ai;
			oai.Handle = o2->Handle;
			oi.Data = (intptr_t)&oai;
			break;
		}
		case f2::OPEN_COMMANDLINE:
			cl.StructSize = sizeof(cl);
			cl.CommandLine = (const wchar_t *)Item;
			oi.Data = (intptr_t)&cl;
			break;
		case f2::OPEN_DIALOG: {
			auto *pd = (const f2::OpenDlgPluginData *)Item;
			dlg.StructSize = sizeof(dlg);
			dlg.hDlg = pd ? pd->hDlg : nullptr;
			oi.Guid = pd ? &pd->ItemGuid : nullptr;
			oi.Data = (intptr_t)&dlg;
			break;
		}
		case f2::OPEN_SHORTCUT:
		case f2::OPEN_FROMMACRO:
		case f2::OPEN_LUAMACRO:
		case f2::OPEN_FINDLIST:
		case f2::OPEN_FILEPANEL:
			// TODO: OpenShortcutInfo / OpenMacroInfo conversion
			oi.Data = Item;
			break;
		default:
			// plugins/disk menu, editor, viewer: Item is the menu item's GUID
			oi.Guid = (const UUID *)Item;
			break;
	}

	HANDLE h = Far3_OpenW(&oi);
	if (!h) return INVALID_HANDLE_VALUE;
	// FAR3's PANEL_STOP is INVALID_HANDLE_VALUE, which older FAR3 plugins
	// return on failure. far2m understands PANEL_STOP only after Analyse and
	// would make a panel of it anywhere else; elsewhere it means no panel.
	if (h == PANEL_STOP)
		return OpenFrom == f2::OPEN_ANALYSE ? F2_PANEL_STOP : INVALID_HANDLE_VALUE;
	return h;
}
#endif

// FAR3: AnalyseW returns nullptr when the file is not the plugin's; far2m
// expects INVALID_HANDLE_VALUE then.
#ifdef F3C_HAVE_AnalyseW
F3C_EXPORT HANDLE WINAPI AnalyseW(const f2::AnalyseInfo *Info)
{
	WorkersGuard workers_guard;
	if (!Info) return INVALID_HANDLE_VALUE;
	::AnalyseInfo ai{};
	ai.StructSize = sizeof(ai);
	ai.FileName = Info->FileName;
	ai.Buffer = const_cast<void *>(Info->Buffer);
	ai.BufferSize = Info->BufferSize;
	ai.OpMode = MapFlags2to3(OPM_tbl, Info->OpMode);
	HANDLE h = Far3_AnalyseW(&ai);
	return h ? h : INVALID_HANDLE_VALUE;
}
#endif

#ifdef F3C_HAVE_CloseAnalyseW
F3C_EXPORT void WINAPI CloseAnalyseW(const f2::CloseAnalyseInfo *Info)
{
	if (!Info) return;
	::CloseAnalyseInfo ci{};
	ci.StructSize = sizeof(ci);
	ci.Handle = Info->Handle;
	Far3_CloseAnalyseW(&ci);
}
#endif

#ifdef F3C_HAVE_ClosePanelW
F3C_EXPORT void WINAPI ClosePluginW(HANDLE hPanel)
{
	::ClosePanelInfo ci{};
	ci.StructSize = sizeof(ci);
	ci.hPanel = hPanel;
	Far3_ClosePanelW(&ci);
	std::lock_guard<std::mutex> lk(g_mtx);
	g_openInfo.erase(hPanel);
}
#endif

#ifdef F3C_HAVE_ExitFARW
F3C_EXPORT void WINAPI ExitFARW(void)
{
	::ExitInfo ei{};
	ei.StructSize = sizeof(ei);
	Far3_ExitFARW(&ei);
}
#endif

#ifdef F3C_HAVE_ConfigureW
F3C_EXPORT int WINAPI ConfigureV3W(const f2::ConfigureInfo *Info)
{
	WorkersGuard workers_guard;
	::ConfigureInfo ci{};
	ci.StructSize = sizeof(ci);
	ci.Guid = Info ? Info->Guid : nullptr;
	return (int)Far3_ConfigureW(&ci);
}
#endif

// ---- panel contents ---------------------------------------------------------------

#ifdef F3C_HAVE_GetOpenPanelInfoW
F3C_EXPORT void WINAPI GetOpenPluginInfoW(HANDLE hPanel, f2::OpenPluginInfo *Info)
{
	::OpenPanelInfo oi{};
	oi.StructSize = sizeof(oi);
	oi.hPanel = hPanel;
	Far3_GetOpenPanelInfoW(&oi);

	std::lock_guard<std::mutex> lk(g_mtx);
	auto &st = g_openInfo[hPanel];
	st.reset(new OpenPanelInfoStore);
	auto &o = st->Info;
	o.StructSize = sizeof(o);
	o.Flags = (DWORD)MapFlags3to2(OPIF_tbl, oi.Flags);
	// FAR3 turned these three around: on unless the plugin disables them,
	// while far2m has them off unless the plugin asks (same bits, opposite sense)
	if (!(oi.Flags & ::OPIF_DISABLEFILTER))       o.Flags |= f2::OPIF_USEFILTER;
	if (!(oi.Flags & ::OPIF_DISABLESORTGROUPS))   o.Flags |= f2::OPIF_USESORTGROUPS;
	if (!(oi.Flags & ::OPIF_DISABLEHIGHLIGHTING)) o.Flags |= f2::OPIF_USEHIGHLIGHTING;
	o.HostFile = st->Pool.Add(oi.HostFile);
	// FAR3 closes a plugin panel on ".." when CurDir is empty or a lone
	// separator; far2m only when it is empty, so report the root as empty
	const bool rootDir = oi.CurDir && (oi.CurDir[0] == L'/' || oi.CurDir[0] == L'\\') && !oi.CurDir[1];
	o.CurDir = st->Pool.Add(rootDir ? L"" : oi.CurDir);
	o.Format = st->Pool.Add(oi.Format);
	o.PanelTitle = st->Pool.Add(oi.PanelTitle);
	o.DescrFiles = oi.DescrFiles;
	o.DescrFilesNumber = (int)oi.DescrFilesNumber;
	o.StartPanelMode = (int)oi.StartPanelMode;
	o.StartSortMode = (int)MapEnum3to2(SM_tbl, oi.StartSortMode, 0);
	o.StartSortOrder = (int)oi.StartSortOrder;
	o.ShortcutData = st->Pool.Add(oi.ShortcutData);

	for (size_t i = 0; i < oi.InfoLinesNumber; ++i) {
		f2::InfoPanelLine l{};
		l.Text = st->Pool.Add(oi.InfoLines[i].Text);
		l.Data = st->Pool.Add(oi.InfoLines[i].Data);
		l.Separator = (oi.InfoLines[i].Flags & IPLFLAGS_SEPARATOR) ? 1 : 0;
		st->InfoLines.push_back(l);
	}
	o.InfoLines = st->InfoLines.empty() ? nullptr : st->InfoLines.data();
	o.InfoLinesNumber = (int)st->InfoLines.size();

	for (size_t i = 0; i < oi.PanelModesNumber; ++i) {
		const auto &m = oi.PanelModesArray[i];
		f2::PanelMode pm{};
		pm.ColumnTypes = m.ColumnTypes;
		pm.ColumnWidths = m.ColumnWidths;
		pm.ColumnTitles = m.ColumnTitles;
		pm.StatusColumnTypes = m.StatusColumnTypes;
		pm.StatusColumnWidths = m.StatusColumnWidths;
		pm.FullScreen = (m.Flags & PMFLAGS_FULLSCREEN) ? 1 : 0;
		pm.DetailedStatus = (m.Flags & PMFLAGS_DETAILEDSTATUS) ? 1 : 0;
		pm.AlignExtensions = (m.Flags & PMFLAGS_ALIGNEXTENSIONS) ? 1 : 0;
		pm.CaseConversion = (m.Flags & PMFLAGS_CASECONVERSION) ? 1 : 0;
		st->Modes.push_back(pm);
	}
	o.PanelModesArray = st->Modes.empty() ? nullptr : st->Modes.data();
	o.PanelModesNumber = (int)st->Modes.size();

	if (oi.KeyBar) {
		wchar_t **rows[7] = {st->KeyBar.Titles, st->KeyBar.CtrlTitles, st->KeyBar.AltTitles,
			st->KeyBar.ShiftTitles, st->KeyBar.CtrlShiftTitles, st->KeyBar.AltShiftTitles,
			st->KeyBar.CtrlAltTitles};
		for (size_t i = 0; i < oi.KeyBar->CountLabels; ++i) {
			const auto &lb = oi.KeyBar->Labels[i];
			int row;
			DWORD idx = KeyBarKey(lb.Key.VirtualKeyCode, lb.Key.ControlKeyState, row);
			if (row >= 0 && idx < 12)
				rows[row][idx] = const_cast<wchar_t *>(st->Pool.Add(lb.Text ? lb.Text : L""));
		}
		o.KeyBar = &st->KeyBar;
	}

	*Info = o;
}
#endif

#ifdef F3C_HAVE_GetFindDataW
F3C_EXPORT int WINAPI GetFindDataW(HANDLE hPanel, f2::PluginPanelItem **pPanelItem, int *pItemsNumber,
	f2::OPERATION_MODES OpMode)
{
	::GetFindDataInfo fi{};
	fi.StructSize = sizeof(fi);
	fi.hPanel = hPanel;
	fi.OpMode = MapFlags2to3(OPM_tbl, OpMode);
	if (!Far3_GetFindDataW(&fi)) return FALSE;

	std::unique_ptr<FindDataBatch> b(new FindDataBatch);
	b->hPanel = hPanel;
	b->F3Items = fi.PanelItem;
	b->F3Count = fi.ItemsNumber;
	b->F2Items.resize(fi.ItemsNumber ? fi.ItemsNumber : 1);
	for (size_t i = 0; i < fi.ItemsNumber; ++i)
		PanelItem3to2(fi.PanelItem[i], b->F2Items[i]);

	*pPanelItem = b->F2Items.data();
	*pItemsNumber = (int)fi.ItemsNumber;
	std::lock_guard<std::mutex> lk(g_mtx);
	g_findData[b->F2Items.data()] = std::move(b);
	return TRUE;
}

F3C_EXPORT void WINAPI FreeFindDataW(HANDLE hPanel, f2::PluginPanelItem *PanelItem, int ItemsNumber)
{
	std::unique_ptr<FindDataBatch> b;
	{
		std::lock_guard<std::mutex> lk(g_mtx);
		auto it = g_findData.find(PanelItem);
		if (it == g_findData.end()) return;
		b = std::move(it->second);
		g_findData.erase(it);
	}
#ifdef F3C_HAVE_FreeFindDataW
	::FreeFindDataInfo ff{};
	ff.StructSize = sizeof(ff);
	ff.hPanel = hPanel;
	ff.PanelItem = b->F3Items;
	ff.ItemsNumber = b->F3Count;
	Far3_FreeFindDataW(&ff);
#endif
}
#endif

#ifdef F3C_HAVE_SetDirectoryW
F3C_EXPORT int WINAPI SetDirectoryW(HANDLE hPanel, const wchar_t *Dir, f2::OPERATION_MODES OpMode)
{
	WorkersGuard workers_guard;
	::SetDirectoryInfo si{};
	si.StructSize = sizeof(si);
	si.hPanel = hPanel;
	si.Dir = Dir;
	si.OpMode = MapFlags2to3(OPM_tbl, OpMode);
	return (int)Far3_SetDirectoryW(&si);
}
#endif

#ifdef F3C_HAVE_GetFilesW
F3C_EXPORT int WINAPI GetFilesW(HANDLE hPanel, f2::PluginPanelItem *PanelItem, int ItemsNumber, int Move,
	const wchar_t **DestPath, f2::OPERATION_MODES OpMode)
{
	WorkersGuard workers_guard;
	F3Items items(PanelItem, ItemsNumber);
	::GetFilesInfo gi{};
	gi.StructSize = sizeof(gi);
	gi.hPanel = hPanel;
	gi.PanelItem = items.Items.data();
	gi.ItemsNumber = items.Items.size();
	gi.Move = Move != 0;
	gi.DestPath = DestPath ? *DestPath : nullptr;
	gi.OpMode = MapFlags2to3(OPM_tbl, OpMode);
	int r = (int)Far3_GetFilesW(&gi);
	if (DestPath) *DestPath = gi.DestPath;
	items.WriteBackFlags(PanelItem);
	return r;
}
#endif

#ifdef F3C_HAVE_PutFilesW
F3C_EXPORT int WINAPI PutFilesW(HANDLE hPanel, f2::PluginPanelItem *PanelItem, int ItemsNumber, int Move,
	const wchar_t *SrcPath, f2::OPERATION_MODES OpMode)
{
	WorkersGuard workers_guard;
	F3Items items(PanelItem, ItemsNumber);
	::PutFilesInfo pi{};
	pi.StructSize = sizeof(pi);
	pi.hPanel = hPanel;
	pi.PanelItem = items.Items.data();
	pi.ItemsNumber = items.Items.size();
	pi.Move = Move != 0;
	pi.SrcPath = SrcPath;
	pi.OpMode = MapFlags2to3(OPM_tbl, OpMode);
	int r = (int)Far3_PutFilesW(&pi);
	items.WriteBackFlags(PanelItem);
	return r;
}
#endif

#ifdef F3C_HAVE_DeleteFilesW
F3C_EXPORT int WINAPI DeleteFilesW(HANDLE hPanel, f2::PluginPanelItem *PanelItem, int ItemsNumber,
	f2::OPERATION_MODES OpMode)
{
	WorkersGuard workers_guard;
	F3Items items(PanelItem, ItemsNumber);
	::DeleteFilesInfo di{};
	di.StructSize = sizeof(di);
	di.hPanel = hPanel;
	di.PanelItem = items.Items.data();
	di.ItemsNumber = items.Items.size();
	di.OpMode = MapFlags2to3(OPM_tbl, OpMode);
	return (int)Far3_DeleteFilesW(&di);
}
#endif

#ifdef F3C_HAVE_MakeDirectoryW
F3C_EXPORT int WINAPI MakeDirectoryW(HANDLE hPanel, const wchar_t **Name, f2::OPERATION_MODES OpMode)
{
	WorkersGuard workers_guard;
	::MakeDirectoryInfo mi{};
	mi.StructSize = sizeof(mi);
	mi.hPanel = hPanel;
	mi.Name = Name ? *Name : L"";
	mi.OpMode = MapFlags2to3(OPM_tbl, OpMode);
	int r = (int)Far3_MakeDirectoryW(&mi);
	if (Name) *Name = mi.Name;
	return r;
}
#endif

#ifdef F3C_HAVE_ProcessHostFileW
F3C_EXPORT int WINAPI ProcessHostFileW(HANDLE hPanel, f2::PluginPanelItem *PanelItem, int ItemsNumber,
	f2::OPERATION_MODES OpMode)
{
	WorkersGuard workers_guard;
	F3Items items(PanelItem, ItemsNumber);
	::ProcessHostFileInfo hi{};
	hi.StructSize = sizeof(hi);
	hi.hPanel = hPanel;
	hi.PanelItem = items.Items.data();
	hi.ItemsNumber = items.Items.size();
	hi.OpMode = MapFlags2to3(OPM_tbl, OpMode);
	int r = (int)Far3_ProcessHostFileW(&hi);
	items.WriteBackFlags(PanelItem);
	return r;
}
#endif

#ifdef F3C_HAVE_SetFindListW
F3C_EXPORT int WINAPI SetFindListW(HANDLE hPanel, const f2::PluginPanelItem *PanelItem, int ItemsNumber)
{
	F3Items items(PanelItem, ItemsNumber);
	::SetFindListInfo si{};
	si.StructSize = sizeof(si);
	si.hPanel = hPanel;
	si.PanelItem = items.Items.data();
	si.ItemsNumber = items.Items.size();
	return (int)Far3_SetFindListW(&si);
}
#endif

#ifdef F3C_HAVE_CompareW
F3C_EXPORT int WINAPI CompareW(HANDLE hPanel, const f2::PluginPanelItem *Item1, const f2::PluginPanelItem *Item2,
	unsigned int Mode)
{
	::PluginPanelItem a{}, b{};
	PanelItem2to3(*Item1, a);
	PanelItem2to3(*Item2, b);
	::CompareInfo ci{};
	ci.StructSize = sizeof(ci);
	ci.hPanel = hPanel;
	ci.Item1 = &a;
	ci.Item2 = &b;
	ci.Mode = (OPENPANELINFO_SORTMODES)MapEnum2to3(SM_tbl, Mode, Mode);
	return (int)Far3_CompareW(&ci);
}
#endif

// ---- input and events -----------------------------------------------------------------

#ifdef F3C_HAVE_ProcessPanelInputW
F3C_EXPORT int WINAPI ProcessKeyW(HANDLE hPanel, int Key, unsigned int ControlState)
{
	WorkersGuard workers_guard;
	// FAR3 has no "preprocess" pass: answer only the real one.
	if (Key & f2::PKF_PREPROCESS) return FALSE;

	::ProcessPanelInputInfo pi{};
	pi.StructSize = sizeof(pi);
	pi.hPanel = hPanel;
	auto &k = pi.Rec.Event.KeyEvent;
	pi.Rec.EventType = KEY_EVENT;
	k.bKeyDown = TRUE;
	k.wRepeatCount = 1;
	k.wVirtualKeyCode = (WORD)(Key & 0xffff);
	DWORD cks = 0;
	if (ControlState & f2::PKF_CONTROL) cks |= LEFT_CTRL_PRESSED;
	if (ControlState & f2::PKF_ALT) cks |= LEFT_ALT_PRESSED;
	if (ControlState & f2::PKF_SHIFT) cks |= SHIFT_PRESSED;
	k.dwControlKeyState = cks;
	return (int)Far3_ProcessPanelInputW(&pi);
}
#endif

#ifdef F3C_HAVE_ProcessPanelEventW
F3C_EXPORT int WINAPI ProcessEventW(HANDLE hPanel, int Event, void *Param)
{
	::ProcessPanelEventInfo pe{};
	pe.StructSize = sizeof(pe);
	pe.hPanel = hPanel;
	pe.Event = (intptr_t)MapEnum2to3(FE_tbl, Event, Event);
	pe.Param = Param;
	return (int)Far3_ProcessPanelEventW(&pe);
}
#endif

#ifdef F3C_HAVE_ProcessSynchroEventW
F3C_EXPORT int WINAPI ProcessSynchroEventW(int Event, void *Param)
{
	::ProcessSynchroEventInfo se{};
	se.StructSize = sizeof(se);
	se.Event = Event; // SE_COMMONSYNCHRO is 0 in both
	se.Param = Param;
	return (int)Far3_ProcessSynchroEventW(&se);
}
#endif
