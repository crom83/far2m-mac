// far3compat: printf formats of Windows code on POSIX.
// MSVC's wide printf takes %s as wchar_t* and %S as char*; POSIX wants %ls
// and %s. %I64 and %I (size_t) map to ll and z. Explicit sizes (%ls, %hs)
// mean the same on both and stay.
#pragma once

#include <stdarg.h>
#include <wchar.h>
#include <wctype.h>
#include <string>

namespace far3compat_fmt {

inline std::wstring MsvcFormatToPosix(const wchar_t *fmt)
{
	std::wstring out;
	for (const wchar_t *p = fmt; *p; ++p) {
		if (*p != L'%') {
			out+= *p;
			continue;
		}
		out+= *p++;
		if (*p == L'%') {
			out+= *p;
			continue;
		}
		// flags, width, precision
		while (*p && wcschr(L"-+ #0123456789.*", *p))
			out+= *p++;
		bool has_len = false;
		if (p[0] == L'I' && p[1] == L'6' && p[2] == L'4') {
			out+= L"ll";
			p+= 3;
			has_len = true;
		} else if (*p == L'I') { // size_t
			out+= L'z';
			++p;
			has_len = true;
		}
		while (*p && wcschr(L"hlLqjzt", *p)) {
			out+= *p++;
			has_len = true;
		}
		if (!*p)
			break;
		if ((*p == L's' || *p == L'c') && !has_len) {
			out+= L'l';
			out+= *p;
		} else if (*p == L'S' || *p == L'C') {
			out+= (wchar_t)towlower(*p); // narrow string/char
		} else {
			out+= *p;
		}
	}
	return out;
}

// libc's vswprintf: WinPort (WINPORT_DIRECT) redefines it as vswprintf_ws2ls,
// which converts %s once more and would turn our %ls into %lls
#pragma push_macro("vswprintf")
#undef vswprintf
inline int PosixVswprintf(wchar_t *buf, size_t size, const wchar_t *fmt, va_list ap)
{
	return vswprintf(buf, size, fmt, ap);
}
#pragma pop_macro("vswprintf")

inline std::wstring VFormat(const wchar_t *fmt, va_list args)
{
	const std::wstring &posix = MsvcFormatToPosix(fmt);
	std::wstring out(256, L'\0');
	for (;;) {
		va_list ap;
		va_copy(ap, args);
		const int n = PosixVswprintf(&out[0], out.size(), posix.c_str(), ap);
		va_end(ap);
		if (n >= 0 && (size_t)n < out.size()) {
			out.resize(n);
			return out;
		}
		if (out.size() > (1u << 26))
			return std::wstring();
		out.resize(out.size() * 2);
	}
}

} // namespace far3compat_fmt
