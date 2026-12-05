// far3compat: build FAR Manager 3 plugins for far2m (far2mac).
// Force-included (-include) into every source file of a Far3 plugin
// by far3_add_plugin() before anything else.
#pragma once

#include <windows.h>
#include <wchar.h>

// WinPort defines these as plain ints, FAR3 SDK as uintptr_t: let FAR3 win.
#undef CP_UTF16LE
#undef CP_UTF16BE

// Win32 bits that Far3 SDK headers expect and WinPort does not provide.
#ifndef COLORREF
typedef DWORD COLORREF;
#define COLORREF COLORREF
#endif

#ifdef __cplusplus
#include "far3compat_win32.h"

inline int lstrlenW(const wchar_t *s) { return s ? (int)wcslen(s) : 0; }
inline wchar_t *lstrcpynW(wchar_t *dst, const wchar_t *src, int n)
{
	if (n <= 0) return dst;
	int i = 0;
	for (; i < n - 1 && src[i]; ++i) dst[i] = src[i];
	dst[i] = 0;
	return dst;
}
#endif

// A Far3 plugin's exports have the same names as far2m's but other
// signatures. Rename the plugin's ones; the adapter (far3compat library)
// exports far2m's entry points and forwards to these.
#ifndef FAR3COMPAT_NO_RENAME
#define AnalyseW              Far3_AnalyseW
#define CloseAnalyseW         Far3_CloseAnalyseW
#define ClosePanelW           Far3_ClosePanelW
#define CompareW              Far3_CompareW
#define ConfigureW            Far3_ConfigureW
#define DeleteFilesW          Far3_DeleteFilesW
#define ExitFARW              Far3_ExitFARW
#define FreeFindDataW         Far3_FreeFindDataW
#define GetFilesW             Far3_GetFilesW
#define GetFindDataW          Far3_GetFindDataW
#define GetGlobalInfoW        Far3_GetGlobalInfoW
#define GetOpenPanelInfoW     Far3_GetOpenPanelInfoW
#define GetPluginInfoW        Far3_GetPluginInfoW
#define MakeDirectoryW        Far3_MakeDirectoryW
#define OpenW                 Far3_OpenW
#define ProcessDialogEventW   Far3_ProcessDialogEventW
#define ProcessEditorEventW   Far3_ProcessEditorEventW
#define ProcessEditorInputW   Far3_ProcessEditorInputW
#define ProcessPanelEventW    Far3_ProcessPanelEventW
#define ProcessHostFileW      Far3_ProcessHostFileW
#define ProcessPanelInputW    Far3_ProcessPanelInputW
#define ProcessConsoleInputW  Far3_ProcessConsoleInputW
#define ProcessSynchroEventW  Far3_ProcessSynchroEventW
#define ProcessViewerEventW   Far3_ProcessViewerEventW
#define PutFilesW             Far3_PutFilesW
#define SetDirectoryW         Far3_SetDirectoryW
#define SetFindListW          Far3_SetFindListW
#define SetStartupInfoW       Far3_SetStartupInfoW
#define GetContentFieldsW     Far3_GetContentFieldsW
#define GetContentDataW       Far3_GetContentDataW
#define FreeContentDataW      Far3_FreeContentDataW
#endif
