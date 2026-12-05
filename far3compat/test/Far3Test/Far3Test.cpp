// Far3Test: a FAR Manager 3 plugin that exercises the far3compat adapter.
//
// Written against the FAR3 SDK only, as any FAR3 plugin is. It offers:
// - a panel (disk menu / plugins menu) over a small in-memory file tree:
//   folders, F7 make folder, F8 delete, F5 copy out to a real folder (files
//   get text content), copy in from a real folder (names and sizes), F3 shows
//   the current item through FCTL_GETCURRENTPANELITEM;
// - a self-test (plugins menu) that calls the PluginStartupInfo services and
//   FarStandardFunctions and reports each result as OK or FAIL;
// - a configuration dialog built with DlgBuilder, kept with SettingsControl.

#include <plugin.hpp>
#include <DlgBuilder.hpp>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <memory>
#include <string>
#include <vector>

// {2E1D6F0A-7B43-4C8E-9A51-3F0D2C6B8E71}
static const UUID MainGuid = {0x2e1d6f0a, 0x7b43, 0x4c8e, {0x9a, 0x51, 0x3f, 0x0d, 0x2c, 0x6b, 0x8e, 0x71}};
// {5A0C9B3E-1F2D-4E6A-8B7C-0D1E2F3A4B5C}
static const UUID MenuGuid = {0x5a0c9b3e, 0x1f2d, 0x4e6a, {0x8b, 0x7c, 0x0d, 0x1e, 0x2f, 0x3a, 0x4b, 0x5c}};
// {6B1DAC4F-2031-4F7B-9C8D-1E2F3A4B5C6D}
static const UUID DiskGuid = {0x6b1dac4f, 0x2031, 0x4f7b, {0x9c, 0x8d, 0x1e, 0x2f, 0x3a, 0x4b, 0x5c, 0x6d}};
// {7C2EBD50-3142-4081-AD9E-2F3A4B5C6D7E}
static const UUID ConfigGuid = {0x7c2ebd50, 0x3142, 0x4081, {0xad, 0x9e, 0x2f, 0x3a, 0x4b, 0x5c, 0x6d, 0x7e}};
// {8D3FCE61-4253-4192-BEAF-3A4B5C6D7E8F}
static const UUID DialogGuid = {0x8d3fce61, 0x4253, 0x4192, {0xbe, 0xaf, 0x3a, 0x4b, 0x5c, 0x6d, 0x7e, 0x8f}};

enum Msg
{
	MTitle,
	MOpenPanel,
	MSelfTest,
	MOk,
	MCancel,
	MConfigTitle,
	MConfigShowDots,
	MConfigGreeting,
	MSelfTestTitle,
	MInputTitle,
	MInputPrompt,
	MNewFolder,
};

static PluginStartupInfo PSI;
static FarStandardFunctions FSF;

static const wchar_t *GetMsg(Msg id) { return PSI.GetMsg(&MainGuid, id); }

////////////////////////////////////////////////////////////////////////////
// Settings

struct Config
{
	bool show_dots = true;
	std::wstring greeting = L"Hello from a FAR3 plugin";
} g_cfg;

class Settings
{
	HANDLE _h = INVALID_HANDLE_VALUE;
public:
	Settings()
	{
		FarSettingsCreate fsc = {sizeof(fsc), MainGuid, INVALID_HANDLE_VALUE};
		if (PSI.SettingsControl(INVALID_HANDLE_VALUE, SCTL_CREATE, PSL_ROAMING, &fsc))
			_h = fsc.Handle;
	}
	~Settings()
	{
		if (_h != INVALID_HANDLE_VALUE)
			PSI.SettingsControl(_h, SCTL_FREE, 0, nullptr);
	}
	bool Ok() const { return _h != INVALID_HANDLE_VALUE; }

	bool Set(const wchar_t *name, unsigned long long v)
	{
		FarSettingsItem item = {sizeof(item), 0, name, FST_QWORD};
		item.Number = v;
		return Ok() && PSI.SettingsControl(_h, SCTL_SET, 0, &item);
	}
	bool Set(const wchar_t *name, const wchar_t *v)
	{
		FarSettingsItem item = {sizeof(item), 0, name, FST_STRING};
		item.String = v;
		return Ok() && PSI.SettingsControl(_h, SCTL_SET, 0, &item);
	}
	bool Get(const wchar_t *name, unsigned long long &v)
	{
		FarSettingsItem item = {sizeof(item), 0, name, FST_QWORD};
		if (!Ok() || !PSI.SettingsControl(_h, SCTL_GET, 0, &item))
			return false;
		v = item.Number;
		return true;
	}
	bool Get(const wchar_t *name, std::wstring &v)
	{
		FarSettingsItem item = {sizeof(item), 0, name, FST_STRING};
		if (!Ok() || !PSI.SettingsControl(_h, SCTL_GET, 0, &item))
			return false;
		v = item.String ? item.String : L"";
		return true;
	}
};

static void LoadConfig()
{
	Settings s;
	unsigned long long v;
	if (s.Get(L"ShowDots", v))
		g_cfg.show_dots = v != 0;
	s.Get(L"Greeting", g_cfg.greeting);
}

static void SaveConfig()
{
	Settings s;
	s.Set(L"ShowDots", g_cfg.show_dots ? 1 : 0);
	s.Set(L"Greeting", g_cfg.greeting.c_str());
}

////////////////////////////////////////////////////////////////////////////
// In-memory file tree

struct Node
{
	std::wstring name;
	bool dir = false;
	unsigned long long size = 0;
	std::vector<std::unique_ptr<Node>> kids;

	Node *Add(const std::wstring &n, bool d, unsigned long long sz = 0)
	{
		for (auto &k : kids)
			if (k->name == n)
				return k.get();
		kids.emplace_back(new Node{n, d, sz, {}});
		return kids.back().get();
	}
	bool Remove(const std::wstring &n)
	{
		for (auto it = kids.begin(); it != kids.end(); ++it) {
			if ((*it)->name == n) {
				kids.erase(it);
				return true;
			}
		}
		return false;
	}
	Node *Find(const std::wstring &n)
	{
		for (auto &k : kids)
			if (k->name == n)
				return k.get();
		return nullptr;
	}
};

static Node g_root{L"", true, 0, {}};

static void InitTree()
{
	if (!g_root.kids.empty())
		return;
	Node *a = g_root.Add(L"alpha", true);
	a->Add(L"one.txt", false, 123);
	a->Add(L"two.txt", false, 45678);
	a->Add(L"nested", true)->Add(L"deep.txt", false, 9);
	g_root.Add(L"beta", true)->Add(L"big.bin", false, 5ull * 1024 * 1024 * 1024);
	g_root.Add(L"readme.txt", false, 321);
	g_root.Add(L"Юникод файл.txt", false, 64);
}

struct Panel
{
	std::vector<Node *> path{&g_root};
	std::wstring cur_dir, title;

	Node *Cur() { return path.back(); }
	void UpdateStrings()
	{
		cur_dir.clear();
		for (size_t i = 1; i < path.size(); ++i) {
			cur_dir+= L'/';
			cur_dir+= path[i]->name;
		}
		// empty at the root: ".." there closes the panel
		title = std::wstring(GetMsg(MTitle)) + L": " + (cur_dir.empty() ? L"/" : cur_dir);
	}
};

static std::string ToUTF8(const std::wstring &w)
{
	std::string out;
	for (wchar_t c : w) {
		unsigned int u = (unsigned int)c;
		if (u < 0x80) {
			out+= (char)u;
		} else if (u < 0x800) {
			out+= (char)(0xC0 | (u >> 6));
			out+= (char)(0x80 | (u & 0x3F));
		} else if (u < 0x10000) {
			out+= (char)(0xE0 | (u >> 12));
			out+= (char)(0x80 | ((u >> 6) & 0x3F));
			out+= (char)(0x80 | (u & 0x3F));
		} else {
			out+= (char)(0xF0 | (u >> 18));
			out+= (char)(0x80 | ((u >> 12) & 0x3F));
			out+= (char)(0x80 | ((u >> 6) & 0x3F));
			out+= (char)(0x80 | (u & 0x3F));
		}
	}
	return out;
}

////////////////////////////////////////////////////////////////////////////
// Self-test

struct Report
{
	std::vector<std::wstring> lines;
	int failed = 0;

	void Check(const wchar_t *what, bool ok, const std::wstring &detail = std::wstring())
	{
		std::wstring l = ok ? L"OK    " : L"FAIL  ";
		l+= what;
		if (!detail.empty()) {
			l+= L": ";
			l+= detail;
		}
		lines.push_back(l);
		if (!ok)
			++failed;
	}
};

static void SelfTest()
{
	Report r;

	// AdvControl
	VersionInfo ver = {};
	const bool ver_ok = PSI.AdvControl(&MainGuid, ACTL_GETFARMANAGERVERSION, 0, &ver) != 0;
	wchar_t buf[512];
	FSF.sprintf(buf, L"%u.%u build %u", (unsigned)ver.Major, (unsigned)ver.Minor, (unsigned)ver.Build);
	r.Check(L"AdvControl(ACTL_GETFARMANAGERVERSION)", ver_ok && ver.Major == 3, buf);

	// FSF
	FSF.sprintf(buf, L"%d-%ls", 42, L"x");
	r.Check(L"FSF.sprintf", wcscmp(buf, L"42-x") == 0, buf);

	FSF.FormatFileSize(5ull * 1024 * 1024, 10, FFFS_FLOATSIZE | FFFS_SHOWBYTESINDEX, buf, ARRAYSIZE(buf));
	r.Check(L"FSF.FormatFileSize", buf[0] != 0, buf);

	const bool match = FSF.ProcessName(L"*.txt", const_cast<wchar_t *>(L"readme.txt"), 0, PN_CMPNAME) != 0;
	const bool nomatch = FSF.ProcessName(L"*.bin", const_cast<wchar_t *>(L"readme.txt"), 0, PN_CMPNAME) == 0;
	r.Check(L"FSF.ProcessName(PN_CMPNAME)", match && nomatch);

	buf[0] = 0;
	const size_t tmp_len = FSF.MkTemp(buf, ARRAYSIZE(buf), L"F3T");
	r.Check(L"FSF.MkTemp", tmp_len != 0 && buf[0] != 0, buf);

	wchar_t up[] = L"abcЖ";
	FSF.LUpperBuf(up, 4);
	r.Check(L"FSF.LUpperBuf", wcscmp(up, L"ABCЖ") == 0, up);

	r.Check(L"FSF.LStricmp", FSF.LStricmp(L"Hello", L"hELLO") == 0);

	// Settings
	{
		Settings s;
		unsigned long long n = 0;
		std::wstring str;
		const bool set = s.Ok() && s.Set(L"SelfTestNumber", 0x1234567890ull) && s.Set(L"SelfTestString", L"строка");
		const bool get = s.Get(L"SelfTestNumber", n) && s.Get(L"SelfTestString", str);
		r.Check(L"SettingsControl SET/GET", set && get && n == 0x1234567890ull && str == L"строка");
	}

	// PanelControl
	PanelInfo pi = {sizeof(pi)};
	const bool pi_ok = PSI.PanelControl(PANEL_ACTIVE, FCTL_GETPANELINFO, 0, &pi) != 0;
	FSF.sprintf(buf, L"%u items, current %u", (unsigned)pi.ItemsNumber, (unsigned)pi.CurrentItem);
	r.Check(L"PanelControl(FCTL_GETPANELINFO)", pi_ok, buf);

	const intptr_t dir_size = PSI.PanelControl(PANEL_ACTIVE, FCTL_GETPANELDIRECTORY, 0, nullptr);
	std::wstring dir_name;
	if (dir_size > 0) {
		std::vector<char> mem(dir_size);
		auto *fpd = reinterpret_cast<FarPanelDirectory *>(mem.data());
		fpd->StructSize = sizeof(FarPanelDirectory);
		if (PSI.PanelControl(PANEL_ACTIVE, FCTL_GETPANELDIRECTORY, dir_size, fpd) && fpd->Name)
			dir_name = fpd->Name;
	}
	r.Check(L"PanelControl(FCTL_GETPANELDIRECTORY)", !dir_name.empty(), dir_name);

	// Interactive ones
	wchar_t input[256] = {};
	const bool in_ok = PSI.InputBox(&MainGuid, &DialogGuid, GetMsg(MInputTitle), GetMsg(MInputPrompt),
		L"Far3TestHistory", g_cfg.greeting.c_str(), input, ARRAYSIZE(input), nullptr, FIB_NONE) != 0;
	r.Check(L"InputBox", in_ok, input);

	FarMenuItem items[3] = {};
	items[0].Text = L"First";
	items[1].Text = L"Second";
	items[1].Flags = MIF_SELECTED;
	items[2].Text = L"Third";
	const intptr_t sel = PSI.Menu(&MainGuid, &DialogGuid, -1, -1, 0, FMENU_WRAPMODE, L"Menu test",
		L"Enter = choose", nullptr, nullptr, nullptr, items, ARRAYSIZE(items));
	// any choice is fine: the report says which one far gave back, check it
	if (sel >= 0 && sel < (intptr_t)ARRAYSIZE(items))
		FSF.sprintf(buf, L"item %d \"%ls\" - is it the one you chose?", (int)sel + 1, items[sel].Text);
	else
		FSF.sprintf(buf, L"cancelled (%d)", (int)sel);
	r.Check(L"Menu", sel >= -1 && sel < (intptr_t)ARRAYSIZE(items), buf);

	const wchar_t *msg[] = {L"Message test", L"Press any button"};
	const intptr_t btn = PSI.Message(&MainGuid, &DialogGuid, FMSG_MB_YESNOCANCEL, nullptr, msg, ARRAYSIZE(msg), 0);
	static const wchar_t *buttons[] = {L"Yes", L"No", L"Cancel"};
	if (btn >= 0 && btn < 3)
		FSF.sprintf(buf, L"\"%ls\" - is it the one you pressed?", buttons[btn]);
	else
		FSF.sprintf(buf, L"Esc (%d)", (int)btn);
	r.Check(L"Message(FMSG_MB_YESNOCANCEL)", btn >= -1 && btn < 3, buf);

	// The report
	std::vector<const wchar_t *> out;
	std::wstring title = GetMsg(MSelfTestTitle);
	FSF.sprintf(buf, L" (%d failed)", r.failed);
	title+= buf;
	out.push_back(title.c_str());
	for (const auto &l : r.lines)
		out.push_back(l.c_str());
	PSI.Message(&MainGuid, &DialogGuid, FMSG_LEFTALIGN | FMSG_MB_OK | (r.failed ? FMSG_WARNING : 0),
		nullptr, out.data(), out.size(), 0);
}

////////////////////////////////////////////////////////////////////////////
// Exports

void WINAPI GetGlobalInfoW(GlobalInfo *Info)
{
	Info->StructSize = sizeof(GlobalInfo);
	Info->MinFarVersion = FARMANAGERVERSION;
	Info->Version = MAKEFARVERSION(1, 0, 0, 1, VS_RELEASE);
	Info->Guid = MainGuid;
	Info->Title = L"Far3Test";
	Info->Description = L"Tests the far3compat adapter";
	Info->Author = L"far2mac";
}

void WINAPI SetStartupInfoW(const PluginStartupInfo *Info)
{
	PSI = *Info;
	FSF = *Info->FSF;
	PSI.FSF = &FSF;
	InitTree();
	LoadConfig();
}

void WINAPI GetPluginInfoW(PluginInfo *Info)
{
	static const wchar_t *menu[1];
	menu[0] = GetMsg(MTitle);

	Info->StructSize = sizeof(PluginInfo);
	Info->Flags = 0;
	Info->DiskMenu.Guids = &DiskGuid;
	Info->DiskMenu.Strings = menu;
	Info->DiskMenu.Count = 1;
	Info->PluginMenu.Guids = &MenuGuid;
	Info->PluginMenu.Strings = menu;
	Info->PluginMenu.Count = 1;
	Info->PluginConfig.Guids = &ConfigGuid;
	Info->PluginConfig.Strings = menu;
	Info->PluginConfig.Count = 1;
	Info->CommandPrefix = L"far3test";
}

HANDLE WINAPI OpenW(const OpenInfo *Info)
{
	if (Info->OpenFrom == OPEN_PLUGINSMENU) {
		FarMenuItem items[2] = {};
		items[0].Text = GetMsg(MOpenPanel);
		items[1].Text = GetMsg(MSelfTest);
		const intptr_t sel = PSI.Menu(&MainGuid, &MenuGuid, -1, -1, 0, FMENU_WRAPMODE, GetMsg(MTitle),
			nullptr, nullptr, nullptr, nullptr, items, ARRAYSIZE(items));
		if (sel == 1)
			SelfTest();
		if (sel != 0)
			return nullptr;
	}

	auto *p = new Panel;
	p->UpdateStrings();
	return p;
}

void WINAPI ClosePanelW(const ClosePanelInfo *Info)
{
	delete static_cast<Panel *>(Info->hPanel);
}

intptr_t WINAPI ConfigureW(const ConfigureInfo *)
{
	wchar_t greeting[256];
	wcsncpy(greeting, g_cfg.greeting.c_str(), ARRAYSIZE(greeting) - 1);
	greeting[ARRAYSIZE(greeting) - 1] = 0;
	bool show_dots = g_cfg.show_dots;

	PluginDialogBuilder b(PSI, MainGuid, ConfigGuid, MConfigTitle, nullptr);
	b.AddCheckbox(MConfigShowDots, &show_dots);
	b.AddText(MConfigGreeting);
	b.AddEditField(greeting, ARRAYSIZE(greeting), 40);
	b.AddOKCancel(MOk, MCancel);
	if (!b.ShowDialog())
		return FALSE;

	g_cfg.show_dots = show_dots;
	g_cfg.greeting = greeting;
	SaveConfig();
	return TRUE;
}

void WINAPI GetOpenPanelInfoW(OpenPanelInfo *Info)
{
	auto *p = static_cast<Panel *>(Info->hPanel);
	p->UpdateStrings();
	Info->StructSize = sizeof(OpenPanelInfo);
	Info->Flags = OPIF_SHOWPRESERVECASE | (g_cfg.show_dots ? OPIF_ADDDOTS : 0);
	Info->CurDir = p->cur_dir.c_str();
	Info->Format = L"far3test";
	Info->PanelTitle = p->title.c_str();
}

intptr_t WINAPI GetFindDataW(GetFindDataInfo *Info)
{
	auto *p = static_cast<Panel *>(Info->hPanel);
	auto &kids = p->Cur()->kids;
	auto *items = new PluginPanelItem[kids.size() ? kids.size() : 1]();
	for (size_t i = 0; i < kids.size(); ++i) {
		items[i].FileName = kids[i]->name.c_str();
		items[i].FileSize = kids[i]->size;
		items[i].FileAttributes = kids[i]->dir ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_ARCHIVE;
		items[i].Description = kids[i]->dir ? L"folder" : L"file";
	}
	Info->PanelItem = items;
	Info->ItemsNumber = kids.size();
	return TRUE;
}

void WINAPI FreeFindDataW(const FreeFindDataInfo *Info)
{
	delete[] Info->PanelItem;
}

intptr_t WINAPI SetDirectoryW(const SetDirectoryInfo *Info)
{
	auto *p = static_cast<Panel *>(Info->hPanel);
	const std::wstring dir = Info->Dir;
	if (dir == L"..") {
		if (p->path.size() > 1) {
			p->path.pop_back();
			return TRUE;
		}
		return FALSE; // let far close the panel
	}
	if (dir == L"/" || dir.empty()) {
		p->path.resize(1);
		return TRUE;
	}
	Node *n = p->Cur()->Find(dir);
	if (!n || !n->dir)
		return FALSE;
	p->path.push_back(n);
	return TRUE;
}

intptr_t WINAPI MakeDirectoryW(MakeDirectoryInfo *Info)
{
	auto *p = static_cast<Panel *>(Info->hPanel);
	static wchar_t name[256];
	wcsncpy(name, Info->Name ? Info->Name : L"", ARRAYSIZE(name) - 1);
	if (!(Info->OpMode & OPM_SILENT)) {
		if (!PSI.InputBox(&MainGuid, &DialogGuid, GetMsg(MNewFolder), GetMsg(MNewFolder), L"Far3TestNewDir",
				name, name, ARRAYSIZE(name), nullptr, FIB_NONE))
			return -1;
	}
	if (!name[0])
		return FALSE;
	p->Cur()->Add(name, true);
	Info->Name = name;
	return TRUE;
}

intptr_t WINAPI DeleteFilesW(const DeleteFilesInfo *Info)
{
	auto *p = static_cast<Panel *>(Info->hPanel);
	for (size_t i = 0; i < Info->ItemsNumber; ++i)
		p->Cur()->Remove(Info->PanelItem[i].FileName);
	return TRUE;
}

intptr_t WINAPI GetFilesW(GetFilesInfo *Info)
{
	for (size_t i = 0; i < Info->ItemsNumber; ++i) {
		const PluginPanelItem &it = Info->PanelItem[i];
		if (it.FileAttributes & FILE_ATTRIBUTE_DIRECTORY)
			continue;
		std::wstring path = Info->DestPath;
		if (!path.empty() && path.back() != L'/')
			path+= L'/';
		path+= it.FileName;
		FILE *f = fopen(ToUTF8(path).c_str(), "w");
		if (!f)
			return FALSE;
		fprintf(f, "Far3Test file '%s', panel size %llu\n", ToUTF8(it.FileName).c_str(), it.FileSize);
		fclose(f);
	}
	return TRUE;
}

intptr_t WINAPI PutFilesW(const PutFilesInfo *Info)
{
	auto *p = static_cast<Panel *>(Info->hPanel);
	for (size_t i = 0; i < Info->ItemsNumber; ++i) {
		const PluginPanelItem &it = Info->PanelItem[i];
		p->Cur()->Add(it.FileName, (it.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, it.FileSize);
	}
	return TRUE;
}

intptr_t WINAPI ProcessPanelInputW(const ProcessPanelInputInfo *Info)
{
	const INPUT_RECORD &rec = Info->Rec;
	if (rec.EventType != KEY_EVENT || !rec.Event.KeyEvent.bKeyDown || rec.Event.KeyEvent.wVirtualKeyCode != VK_F3)
		return FALSE;
	const DWORD mods = rec.Event.KeyEvent.dwControlKeyState
		& (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED | LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED | SHIFT_PRESSED);
	if (mods)
		return FALSE;

	const intptr_t size = PSI.PanelControl(Info->hPanel, FCTL_GETCURRENTPANELITEM, 0, nullptr);
	std::vector<char> mem(size > 0 ? size : 0);
	FarGetPluginPanelItem gpi = {sizeof(gpi), mem.size(), reinterpret_cast<PluginPanelItem *>(mem.data())};
	wchar_t line[512];
	if (size > 0 && PSI.PanelControl(Info->hPanel, FCTL_GETCURRENTPANELITEM, 0, &gpi) && gpi.Item->FileName) {
		wchar_t sz[64];
		FSF.FormatFileSize(gpi.Item->FileSize, 0, FFFS_FLOATSIZE | FFFS_SHOWBYTESINDEX, sz, ARRAYSIZE(sz));
		FSF.sprintf(line, L"%ls - %ls", gpi.Item->FileName, sz);
	} else {
		FSF.sprintf(line, L"FCTL_GETCURRENTPANELITEM failed (%d)", (int)size);
	}
	const wchar_t *msg[] = {GetMsg(MTitle), g_cfg.greeting.c_str(), line};
	PSI.Message(&MainGuid, &DialogGuid, FMSG_MB_OK, nullptr, msg, ARRAYSIZE(msg), 0);
	return TRUE;
}

void WINAPI ExitFARW(const ExitInfo *)
{
}
