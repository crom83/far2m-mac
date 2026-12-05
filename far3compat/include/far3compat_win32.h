// far3compat: Win32 bits that FAR3 plugins use and WinPort lacks.
// Included by far3compat.h (C++ only).
//
// Sync objects and threads are far3compat's own handles: CloseHandle and
// WaitForSingleObject recognise them and pass anything else to WinPort.
#pragma once

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#ifdef __APPLE__
#include <malloc/malloc.h>
#endif
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <set>
#include <thread>

typedef unsigned char UINT8;
typedef unsigned char byte;

#ifndef WAIT_OBJECT_0
#define WAIT_OBJECT_0 0
#endif
#ifndef WAIT_TIMEOUT
#define WAIT_TIMEOUT 258
#endif
#ifndef WAIT_FAILED
#define WAIT_FAILED ((DWORD)0xFFFFFFFF)
#endif
#ifndef INFINITE
#define INFINITE 0xFFFFFFFF
#endif

// ---- process heap: malloc, HEAP_ZERO_MEMORY honoured, also on growth

#ifndef HEAP_ZERO_MEMORY
#define HEAP_ZERO_MEMORY 0x00000008
#endif

inline HANDLE GetProcessHeap() { return (HANDLE)1; }
inline void *HeapAlloc(HANDLE, DWORD flags, size_t n)
{
	return (flags & HEAP_ZERO_MEMORY) ? calloc(1, n ? n : 1) : malloc(n ? n : 1);
}
inline void *HeapReAlloc(HANDLE, DWORD flags, void *p, size_t n)
{
#ifdef __APPLE__
	const size_t old = p ? malloc_size(p) : 0;
#else
	const size_t old = 0;
#endif
	void *r = realloc(p, n ? n : 1);
	if (r && (flags & HEAP_ZERO_MEMORY) && n > old)
		memset((char *)r + old, 0, n - old);
	return r;
}
inline BOOL HeapFree(HANDLE, DWORD, void *p) { free(p); return TRUE; }

// ---- string helpers of the Windows API and CRT

inline int lstrlenA(const char *s) { return s ? (int)strlen(s) : 0; }
inline char *lstrcpyA(char *d, const char *s) { return strcpy(d, s); }
inline char *lstrcatA(char *d, const char *s) { return strcat(d, s); }
inline int lstrcmpA(const char *a, const char *b) { return strcmp(a, b); }
inline int lstrcmpiA(const char *a, const char *b) { return strcasecmp(a, b); }
inline wchar_t *lstrcpyW(wchar_t *d, const wchar_t *s) { return wcscpy(d, s); }
inline wchar_t *lstrcatW(wchar_t *d, const wchar_t *s) { return wcscat(d, s); }
inline int lstrcmpW(const wchar_t *a, const wchar_t *b) { return wcscmp(a, b); }
inline int lstrcmpiW(const wchar_t *a, const wchar_t *b) { return wcscasecmp(a, b); }
#ifndef lstrlen
#define lstrlen lstrlenW
#define lstrcpy lstrcpyW
#define lstrcat lstrcatW
#define lstrcmp lstrcmpW
#define lstrcmpi lstrcmpiW
#endif
#include <IntStrConv.h> // _wtoi, _wtoi64
#define _ttoi _wtoi
#define _ttoi64 _wtoi64
inline long long _wtoll(const wchar_t *s) { return wcstoll(s, nullptr, 10); }
#define _ttoll _wtoll

inline void ZeroMemory(void *p, size_t n) { memset(p, 0, n); }
#define _tcslen wcslen
#define _tcscpy wcscpy
#define _tcscmp wcscmp
#define _tcsicmp wcscasecmp
#define _wcsicmp wcscasecmp
#define _wcsnicmp wcsncasecmp
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
// OEM code pages are a DOS/Windows console notion; on macOS text is UTF-8
inline BOOL AnsiToOem(const char *src, char *dst) { if (src != dst) strcpy(dst, src); return TRUE; }
inline BOOL OemToAnsi(const char *src, char *dst) { if (src != dst) strcpy(dst, src); return TRUE; }

// far3compat_core: run the main-thread calls workers wait for (weak: tools
// built without far3compat_core still link)
extern "C" void far3compat_DispatchMainThreadCalls() __attribute__((weak));
extern "C" void far3compat_WorkerDetached(int delta) __attribute__((weak));

namespace far3compat_win32 {

// While the main thread waits, a worker of the plugin may be waiting for the
// main thread too (its Message goes there in far2m). Wait in slices and run
// those calls in between.
inline void DispatchMainThreadCalls()
{
	if (far3compat_DispatchMainThreadCalls)
		far3compat_DispatchMainThreadCalls();
}

template <class TryFn>
inline bool WaitSliced(DWORD ms, TryFn try_fn)
{
	const auto start = std::chrono::steady_clock::now();
	for (;;) {
		if (try_fn(20))
			return true;
		DispatchMainThreadCalls();
		if (ms != INFINITE && std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(ms))
			return try_fn(0);
	}
}

struct Object
{
	virtual ~Object() = default;
	virtual DWORD Wait(DWORD ms) = 0;
};

inline std::mutex &RegistryMutex() { static std::mutex m; return m; }
inline std::set<Object *> &Registry() { static std::set<Object *> s; return s; }

inline HANDLE Register(Object *o)
{
	std::lock_guard<std::mutex> lk(RegistryMutex());
	Registry().insert(o);
	return (HANDLE)o;
}

inline Object *Lookup(HANDLE h)
{
	std::lock_guard<std::mutex> lk(RegistryMutex());
	auto it = Registry().find((Object *)h);
	return it == Registry().end() ? nullptr : *it;
}

inline bool Unregister(HANDLE h)
{
	std::lock_guard<std::mutex> lk(RegistryMutex());
	return Registry().erase((Object *)h) != 0;
}

struct Mutex : Object
{
	std::recursive_timed_mutex m;
	DWORD Wait(DWORD ms) override
	{
		return WaitSliced(ms, [this](int slice) {
			return m.try_lock_for(std::chrono::milliseconds(slice));
		}) ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
	}
};

struct Thread : Object
{
	std::mutex mtx;
	std::condition_variable cv;
	bool done = false;
	bool detached = false; // handle closed while running: the thread deletes it
	unsigned exit_code = 0;
	std::thread th;

	DWORD Wait(DWORD ms) override
	{
		return WaitSliced(ms, [this](int slice) {
			std::unique_lock<std::mutex> lk(mtx);
			return cv.wait_for(lk, std::chrono::milliseconds(slice), [this] { return done; });
		}) ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
	}
	~Thread() override
	{
		if (th.joinable()) {
			std::unique_lock<std::mutex> lk(mtx);
			if (done) {
				lk.unlock();
				th.join();
			} else {
				th.detach(); // CloseHandle on a running thread: it goes on, as in Windows
			}
		}
	}
};

} // namespace far3compat_win32

inline HANDLE CreateMutexW(void *, BOOL initial_owner, const wchar_t *)
{
	auto *m = new far3compat_win32::Mutex;
	if (initial_owner)
		m->m.lock();
	return far3compat_win32::Register(m);
}
#ifndef CreateMutex
#define CreateMutex CreateMutexW
#endif

inline BOOL ReleaseMutex(HANDLE h)
{
	auto *m = dynamic_cast<far3compat_win32::Mutex *>(far3compat_win32::Lookup(h));
	if (!m)
		return FALSE;
	m->m.unlock();
	return TRUE;
}

inline uintptr_t _beginthreadex(void *, unsigned, unsigned (WINAPI *proc)(void *), void *arg, unsigned, unsigned *id)
{
	auto *t = new far3compat_win32::Thread;
	far3compat_win32::Register(t);
	// the handle may be closed (and the Thread object detached, not deleted)
	// while the thread runs: keep it alive until the thread ends
	t->th = std::thread([t, proc, arg] {
		const unsigned rc = proc(arg);
		bool detached;
		{
			std::lock_guard<std::mutex> lk(t->mtx);
			t->exit_code = rc;
			t->done = true;
			detached = t->detached;
			t->cv.notify_all();
		}
		if (detached) { // nobody else refers to it now
			delete t;
			if (far3compat_WorkerDetached)
				far3compat_WorkerDetached(-1);
		}
	});
	if (id)
		*id = (unsigned)std::hash<std::thread::id>()(t->th.get_id());
	return (uintptr_t)t;
}

inline DWORD WaitForSingleObject(HANDLE h, DWORD ms)
{
	far3compat_win32::Object *o = far3compat_win32::Lookup(h);
	return o ? o->Wait(ms) : WAIT_FAILED;
}

inline BOOL F3C_CloseHandle(HANDLE h)
{
	if (far3compat_win32::Unregister(h)) {
		auto *t = dynamic_cast<far3compat_win32::Thread *>((far3compat_win32::Object *)h);
		if (t) {
			std::unique_lock<std::mutex> lk(t->mtx);
			if (!t->done) {
				// still running: the thread owns the object from now on
				t->detached = true;
				if (far3compat_WorkerDetached)
					far3compat_WorkerDetached(1);
				t->th.detach();
				lk.unlock();
				return TRUE;
			}
		}
		delete (far3compat_win32::Object *)h;
		return TRUE;
	}
	return WINPORT(CloseHandle)(h);
}
#undef CloseHandle
#define CloseHandle F3C_CloseHandle

// ---- odds and ends

#ifndef S_OK
#define S_OK ((HRESULT)0)
#endif
#ifndef S_FALSE
#define S_FALSE ((HRESULT)1)
#endif
#ifndef MAXDWORD
#define MAXDWORD 0xffffffff
#endif
#ifndef STD_INPUT_HANDLE
#define STD_INPUT_HANDLE ((DWORD)-10)
#define STD_OUTPUT_HANDLE ((DWORD)-11)
#define STD_ERROR_HANDLE ((DWORD)-12)
#endif

inline void OutputDebugStringW(const wchar_t *s) { if (s) fprintf(stderr, "%ls", s); }
inline void OutputDebugStringA(const char *s) { if (s) fputs(s, stderr); }
#define OutputDebugString OutputDebugStringW

// Windows has no console handle argument here; WinPort does
inline BOOL F3C_SetConsoleTitle(const wchar_t *title) { return WINPORT(SetConsoleTitle)(NULL, title); }
inline DWORD F3C_GetConsoleTitle(wchar_t *title, DWORD size) { return WINPORT(GetConsoleTitle)(NULL, title, size); }
#undef SetConsoleTitle
#undef GetConsoleTitle
#define SetConsoleTitle F3C_SetConsoleTitle
#define SetConsoleTitleW F3C_SetConsoleTitle
#define GetConsoleTitle F3C_GetConsoleTitle
#define GetConsoleTitleW F3C_GetConsoleTitle

// the thread ends when its function returns: nothing to do
inline void _endthreadex(unsigned) {}

inline bool operator==(const GUID &a, const GUID &b) { return memcmp(&a, &b, sizeof(GUID)) == 0; }
inline bool operator!=(const GUID &a, const GUID &b) { return !(a == b); }
#ifndef IsEqualGUID
#define IsEqualGUID(a, b) ((a) == (b))
#endif

#ifndef ERROR_DEV_NOT_EXIST
#define ERROR_DEV_NOT_EXIST 55L
#endif

#include "far3compat_serial.h"
#include "far3compat_winsock.h"

inline HANDLE GetStdHandle(DWORD) { return NULL; } // WinPort console calls ignore the handle
