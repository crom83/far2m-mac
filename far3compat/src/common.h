// far3compat internals: both SDKs in one translation unit.
//   far2m SDK  -> namespace f2   (what far2m calls and provides)
//   FAR3 SDK   -> global names   (what the plugin was written against)
// The plugin's own FAR3 exports are renamed to Far3_* by far3compat.h.
#pragma once

#include <windows.h>
#include <wchar.h>
#include <stdint.h>
#include <string.h>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <mutex>

namespace f2 {
#include <farplug-wide.h>
#include <farkeys.h>
}

// far2m macros that FAR3 SDK defines differently: keep far2m values under
// F2_* names, then drop them so plugin.hpp can define its own.
static const HANDLE F2_PANEL_ACTIVE  = PANEL_ACTIVE;
static const HANDLE F2_PANEL_PASSIVE = PANEL_PASSIVE;
static const HANDLE F2_PANEL_NONE    = PANEL_NONE;
static const HANDLE F2_PANEL_STOP    = PANEL_STOP;
#undef FAR_INLINE_CONSTANT
#undef FARMANAGERVERSION
#undef FARMANAGERVERSION_MAJOR
#undef FARMANAGERVERSION_MINOR
#undef MAKEFARVERSION
#undef PANEL_ACTIVE
#undef PANEL_NONE
#undef PANEL_PASSIVE
#undef PANEL_STOP
#undef CURRENT_EDITOR
#undef EEREDRAW_ALL

#include <far3compat.h>
#include <plugin.hpp>

#include "constmap.inc"

namespace f3c {

// ---- name-based constant mapping -------------------------------------------

struct ConstPair { unsigned long long f3, f2; };

#define F3C_PAIR(n) { (unsigned long long)(::n), (unsigned long long)(f2::n) },
#define F3C_TABLE(fam) static const ConstPair fam##_tbl[] = { F3C_FAMILY_##fam(F3C_PAIR) }

// Enumerations: exact value lookup. Unknown values map to `def`.
template <size_t N>
inline long long MapEnum3to2(const ConstPair (&t)[N], long long v, long long def = -1)
{
	for (const auto &p : t) if ((long long)p.f3 == v) return (long long)p.f2;
	return def;
}
template <size_t N>
inline long long MapEnum2to3(const ConstPair (&t)[N], long long v, long long def = -1)
{
	for (const auto &p : t) if ((long long)p.f2 == v) return (long long)p.f3;
	return def;
}

// Bit flags: each named flag set in the input sets its counterpart.
template <size_t N>
inline unsigned long long MapFlags3to2(const ConstPair (&t)[N], unsigned long long v)
{
	unsigned long long r = 0;
	for (const auto &p : t) if (p.f3 && (v & p.f3) == p.f3) r |= p.f2;
	return r;
}
template <size_t N>
inline unsigned long long MapFlags2to3(const ConstPair (&t)[N], unsigned long long v)
{
	unsigned long long r = 0;
	for (const auto &p : t) if (p.f2 && (v & p.f2) == p.f2) r |= p.f3;
	return r;
}

// ---- global state -----------------------------------------------------------

struct State
{
	f2::PluginStartupInfo F2Info{};
	f2::FarStandardFunctions F2FSF{};
	::PluginStartupInfo F3Info{};
	::FarStandardFunctions F3FSF{};
	UUID PluginGuid{};
	DWORD SysID = 0;
	std::wstring ModuleName;
};
State &G();

// ---- helpers ----------------------------------------------------------------

DWORD SysIDFromGuid(const UUID &g);

// Strings that must outlive the call that produced them.
struct StringPool
{
	std::vector<std::unique_ptr<wchar_t[]>> items;
	const wchar_t *Add(const wchar_t *s);
	void Clear() { items.clear(); }
};

void Unsupported(const char *what, long long code = -1);

// conversions shared between files
void FillPSI(::PluginStartupInfo &psi, ::FarStandardFunctions &fsf);
void PanelItem2to3(const f2::PluginPanelItem &src, ::PluginPanelItem &dst);
void PanelItem3to2(const ::PluginPanelItem &src, f2::PluginPanelItem &dst);
unsigned long long PanelItemFlags2to3(DWORD f);
DWORD PanelItemFlags3to2(unsigned long long f);
int FarKeyToF2Key(const ::FarKey &k);
bool F2KeyToInputRecord(int key, INPUT_RECORD &rec);
int InputRecordToF2Key(const INPUT_RECORD &rec);

// owned by the respective .cpp files
intptr_t WINAPI PanelControl(HANDLE hPanel, enum FILE_CONTROL_COMMANDS Command, intptr_t Param1, void *Param2);
intptr_t WINAPI SettingsControl(HANDLE hHandle, enum FAR_SETTINGS_CONTROL_COMMANDS Command, intptr_t Param1, void *Param2);
HANDLE WINAPI DialogInit(const UUID *PluginId, const UUID *Id, intptr_t X1, intptr_t Y1, intptr_t X2, intptr_t Y2,
	const wchar_t *HelpTopic, const struct FarDialogItem *Item, size_t ItemsNumber, intptr_t Reserved,
	FARDIALOGFLAGS Flags, FARWINDOWPROC DlgProc, void *Param);
intptr_t WINAPI DialogRun(HANDLE hDlg);
void WINAPI DialogFree(HANDLE hDlg);
intptr_t WINAPI SendDlgMessage(HANDLE hDlg, intptr_t Msg, intptr_t Param1, void *Param2);
intptr_t WINAPI DefDlgProc(HANDLE hDlg, intptr_t Msg, intptr_t Param1, void *Param2);

} // namespace f3c
