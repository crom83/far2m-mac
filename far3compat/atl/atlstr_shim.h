// far3compat ATL/WTL shim: CString, CSimpleArray, CSimpleMap.
//
// Windows FAR plugins are often written with ATL/WTL; these are small
// stand-ins with the same interface, enough for plugins that use them as
// plain containers. Unicode only (TCHAR is wchar_t).
//
// CSimpleArray keeps ATL's layout and behaviour (m_aT/m_nSize/m_nAllocSize,
// realloc-based storage), since plugins derive from it and touch those
// members; CString is a single pointer, so moving it with realloc/memcpy, as
// ATL's arrays do, is safe.
#pragma once

#include <windows.h>
#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>
#include <new>
#include <string>
#include <WideMB.h>

#ifndef _T
#define _T(x) L##x
#endif
#ifndef _TEXT
#define _TEXT(x) L##x
#endif
#ifndef ATLASSERT
#define ATLASSERT(e) assert(e)
#endif
#ifndef ASSERT
#define ASSERT(e) assert(e)
#endif

#include <far3compat_format.h>
namespace far3compat_atl = far3compat_fmt;

class CString;
// CString arguments of Format: pass the text, as MSVC effectively does
template <class T> inline const T &F3cFmtArg(const T &x) { return x; }

class CString
{
	wchar_t *m_p = nullptr; // malloc'ed, NUL-terminated, or nullptr for empty

	// char strings are UTF-8 in far2m (not the locale's: far2mac started from
	// the Finder may run with the C locale)
	void AssignMB(const char *s) { Assign(MB2Wide(s)); }
	void Assign(const wchar_t *s, size_t n)
	{
		wchar_t *p = nullptr;
		if (n) {
			p = (wchar_t *)malloc((n + 1) * sizeof(wchar_t));
			wmemcpy(p, s, n);
			p[n] = 0;
		}
		free(m_p);
		m_p = p;
	}
	void Assign(const std::wstring &s) { Assign(s.data(), s.size()); }
	std::wstring Str() const { return m_p ? std::wstring(m_p) : std::wstring(); }

public:
	CString() = default;
	CString(const CString &s) { Assign(s.GetString(), s.GetLength()); }
	CString(CString &&s) noexcept : m_p(s.m_p) { s.m_p = nullptr; }
	CString(const wchar_t *s) { if (s) Assign(s, wcslen(s)); }
	CString(const wchar_t *s, int n) { if (s && n > 0) Assign(s, wcsnlen(s, n)); }
	CString(wchar_t ch, int repeat = 1) { if (repeat > 0) Assign(std::wstring(repeat, ch)); }
	CString(const char *s) { if (s) AssignMB(s); }
	// the first n chars of s (ATL: in the ANSI code page; here UTF-8)
	CString(const char *s, int n) { if (s && n > 0) AssignMB(std::string(s, strnlen(s, n)).c_str()); }
	CString(const unsigned char *s) : CString((const char *)s) {}
	CString(const std::wstring &s) { Assign(s); }
	~CString() { free(m_p); }

	CString &operator=(const CString &s) { if (this != &s) Assign(s.GetString(), s.GetLength()); return *this; }
	CString &operator=(CString &&s) noexcept { if (this != &s) { free(m_p); m_p = s.m_p; s.m_p = nullptr; } return *this; }
	CString &operator=(const wchar_t *s) { CString t(s); return *this = std::move(t); }
	CString &operator=(wchar_t ch) { Assign(&ch, 1); return *this; }

	operator const wchar_t *() const { return GetString(); }
	const wchar_t *GetString() const { return m_p ? m_p : L""; }
	int GetAllocLength() const { return GetLength(); }
	int GetLength() const { return m_p ? (int)wcslen(m_p) : 0; }
	bool IsEmpty() const { return !m_p || !*m_p; }
	void Empty() { free(m_p); m_p = nullptr; }

	wchar_t GetAt(int i) const { return GetString()[i]; }
	wchar_t operator[](int i) const { return GetString()[i]; }
	void SetAt(int i, wchar_t ch) { if (m_p && i >= 0 && i < GetLength()) m_p[i] = ch; }

	CString &operator+=(const CString &s) { Assign(Str() + s.GetString()); return *this; }
	CString &operator+=(const wchar_t *s) { if (s) Assign(Str() + s); return *this; }
	CString &operator+=(wchar_t ch) { Assign(Str() + ch); return *this; }
	CString &Append(const wchar_t *s) { return *this+= s; }
	CString &AppendChar(wchar_t ch) { return *this+= ch; }

	friend CString operator+(const CString &a, const CString &b) { CString r(a); r+= b; return r; }
	friend CString operator+(const CString &a, const wchar_t *b) { CString r(a); r+= b; return r; }
	friend CString operator+(const wchar_t *a, const CString &b) { CString r(a); r+= b; return r; }
	friend CString operator+(const CString &a, wchar_t b) { CString r(a); r+= b; return r; }
	friend CString operator+(wchar_t a, const CString &b) { CString r(a); r+= b; return r; }

	int Compare(const wchar_t *s) const { return wcscmp(GetString(), s ? s : L""); }
	int CompareNoCase(const wchar_t *s) const { return wcscasecmp(GetString(), s ? s : L""); }
	friend bool operator==(const CString &a, const CString &b) { return a.Compare(b) == 0; }
	friend bool operator==(const CString &a, const wchar_t *b) { return a.Compare(b) == 0; }
	friend bool operator==(const wchar_t *a, const CString &b) { return b.Compare(a) == 0; }
	friend bool operator!=(const CString &a, const CString &b) { return a.Compare(b) != 0; }
	friend bool operator!=(const CString &a, const wchar_t *b) { return a.Compare(b) != 0; }
	friend bool operator!=(const wchar_t *a, const CString &b) { return b.Compare(a) != 0; }
	friend bool operator<(const CString &a, const CString &b) { return a.Compare(b) < 0; }
	friend bool operator>(const CString &a, const CString &b) { return a.Compare(b) > 0; }

	template <class... A> void Format(const wchar_t *fmt, const A &... a) { FormatImpl(fmt, F3cFmtArg(a)...); }
	void FormatImpl(const wchar_t *fmt, ...)
	{
		va_list ap;
		va_start(ap, fmt);
		Assign(far3compat_atl::VFormat(fmt, ap));
		va_end(ap);
	}
	void FormatV(const wchar_t *fmt, va_list ap) { Assign(far3compat_atl::VFormat(fmt, ap)); }
	template <class... A> void AppendFormat(const wchar_t *fmt, const A &... a) { AppendFormatImpl(fmt, F3cFmtArg(a)...); }
	void AppendFormatImpl(const wchar_t *fmt, ...)
	{
		va_list ap;
		va_start(ap, fmt);
		Assign(Str() + far3compat_atl::VFormat(fmt, ap));
		va_end(ap);
	}

	CString Left(int n) const { const std::wstring &s = Str(); return CString(s.substr(0, n < 0 ? 0 : (size_t)n)); }
	CString Right(int n) const
	{
		const std::wstring &s = Str();
		if (n <= 0) return CString();
		return (size_t)n >= s.size() ? CString(s) : CString(s.substr(s.size() - n));
	}
	CString Mid(int first) const { return Mid(first, GetLength()); }
	CString Mid(int first, int n) const
	{
		const std::wstring &s = Str();
		if (first < 0) first = 0;
		if ((size_t)first >= s.size() || n <= 0) return CString();
		return CString(s.substr(first, n));
	}

	int Find(wchar_t ch, int start = 0) const
	{
		if (start < 0 || start >= GetLength()) return -1;
		const wchar_t *p = wcschr(GetString() + start, ch);
		return p ? (int)(p - GetString()) : -1;
	}
	int Find(const wchar_t *sub, int start = 0) const
	{
		if (!sub || start < 0 || start > GetLength()) return -1;
		const wchar_t *p = wcsstr(GetString() + start, sub);
		return p ? (int)(p - GetString()) : -1;
	}
	int ReverseFind(wchar_t ch) const
	{
		const wchar_t *p = wcsrchr(GetString(), ch);
		return p ? (int)(p - GetString()) : -1;
	}
	int FindOneOf(const wchar_t *set) const
	{
		const size_t n = wcscspn(GetString(), set);
		return n < (size_t)GetLength() ? (int)n : -1;
	}

	int Replace(wchar_t from, wchar_t to)
	{
		int n = 0;
		for (wchar_t *p = m_p; p && *p; ++p)
			if (*p == from) { *p = to; ++n; }
		return n;
	}
	int Replace(const wchar_t *from, const wchar_t *to)
	{
		if (!from || !*from || !m_p) return 0;
		std::wstring s = Str(), t = to ? to : L"";
		const size_t fl = wcslen(from);
		int n = 0;
		for (size_t pos = 0; (pos = s.find(from, pos)) != std::wstring::npos; pos+= t.size()) {
			s.replace(pos, fl, t);
			++n;
		}
		if (n) Assign(s);
		return n;
	}
	int Remove(wchar_t ch)
	{
		std::wstring s = Str(), out;
		for (wchar_t c : s) if (c != ch) out+= c;
		const int n = (int)(s.size() - out.size());
		if (n) Assign(out);
		return n;
	}
	int Insert(int i, wchar_t ch) { return Insert(i, CString(ch)); }
	int Insert(int i, const wchar_t *s)
	{
		std::wstring str = Str();
		if (i < 0) i = 0;
		if ((size_t)i > str.size()) i = (int)str.size();
		str.insert(i, s ? s : L"");
		Assign(str);
		return GetLength();
	}
	int Delete(int i, int n = 1)
	{
		std::wstring s = Str();
		if (i >= 0 && (size_t)i < s.size() && n > 0) {
			s.erase(i, n);
			Assign(s);
		}
		return GetLength();
	}

	CString &TrimLeft() { return TrimLeft(L" \t\r\n"); }
	CString &TrimRight() { return TrimRight(L" \t\r\n"); }
	CString &Trim() { TrimLeft(); return TrimRight(); }
	CString &TrimLeft(wchar_t ch) { wchar_t set[2] = {ch, 0}; return TrimLeft(set); }
	CString &TrimRight(wchar_t ch) { wchar_t set[2] = {ch, 0}; return TrimRight(set); }
	CString &Trim(wchar_t ch) { TrimLeft(ch); return TrimRight(ch); }
	CString &TrimLeft(const wchar_t *set)
	{
		const std::wstring &s = Str();
		const size_t p = s.find_first_not_of(set);
		Assign(p == std::wstring::npos ? std::wstring() : s.substr(p));
		return *this;
	}
	CString &TrimRight(const wchar_t *set)
	{
		const std::wstring &s = Str();
		const size_t p = s.find_last_not_of(set);
		Assign(p == std::wstring::npos ? std::wstring() : s.substr(0, p + 1));
		return *this;
	}

	CString &MakeLower() { for (wchar_t *p = m_p; p && *p; ++p) *p = towlower(*p); return *this; }
	CString &MakeUpper() { for (wchar_t *p = m_p; p && *p; ++p) *p = towupper(*p); return *this; }
	CString &MakeReverse() { std::wstring s = Str(); Assign(std::wstring(s.rbegin(), s.rend())); return *this; }

	CString Tokenize(const wchar_t *set, int &start) const
	{
		const std::wstring &s = Str();
		if (start < 0 || (size_t)start >= s.size()) { start = -1; return CString(); }
		const size_t b = s.find_first_not_of(set, start);
		if (b == std::wstring::npos) { start = -1; return CString(); }
		size_t e = s.find_first_of(set, b);
		if (e == std::wstring::npos) e = s.size();
		start = (int)e + 1;
		return CString(s.substr(b, e - b));
	}

	// Direct buffer access, as ATL: GetBuffer(n) gives room for n chars
	wchar_t *GetBuffer(int min_len = 0)
	{
		const int len = GetLength();
		const int cap = (min_len > len ? min_len : len);
		wchar_t *p = (wchar_t *)realloc(m_p, (cap + 1) * sizeof(wchar_t));
		if (!m_p) p[0] = 0;
		p[len] = 0;
		p[cap] = 0;
		m_p = p;
		return m_p;
	}
	wchar_t *GetBufferSetLength(int len) { GetBuffer(len); m_p[len] = 0; return m_p; }
	void ReleaseBuffer(int len = -1)
	{
		if (!m_p) return;
		if (len >= 0) m_p[len] = 0;
		if (!*m_p) Empty();
	}
	void Preallocate(int) {}
	void FreeExtra() {}
};

inline const wchar_t *F3cFmtArg(const CString &s) { return s.GetString(); }

typedef CString CStringW;

template <class T>
class CSimpleArray
{
public:
	T *m_aT = nullptr;
	int m_nSize = 0;
	int m_nAllocSize = 0;

	CSimpleArray() = default;
	CSimpleArray(const CSimpleArray &src) { for (int i = 0; i < src.GetSize(); ++i) Add(src[i]); }
	CSimpleArray &operator=(const CSimpleArray &src)
	{
		if (this != &src) {
			RemoveAll();
			for (int i = 0; i < src.GetSize(); ++i) Add(src[i]);
		}
		return *this;
	}
	~CSimpleArray() { RemoveAll(); }

	int GetSize() const { return m_nSize; }
	T *GetData() const { return m_aT; }

	BOOL Add(const T &t)
	{
		if (m_nSize == m_nAllocSize) {
			// t may live in this array: copy it before the storage moves
			T tmp(t);
			const int n = m_nAllocSize ? m_nAllocSize * 2 : 1;
			T *p = (T *)realloc((void *)m_aT, n * sizeof(T));
			if (!p) return FALSE;
			m_aT = p;
			m_nAllocSize = n;
			new (&m_aT[m_nSize++]) T(std::move(tmp));
			return TRUE;
		}
		new (&m_aT[m_nSize++]) T(t);
		return TRUE;
	}
	BOOL Remove(const T &t)
	{
		const int i = Find(t);
		return i == -1 ? FALSE : RemoveAt(i);
	}
	BOOL RemoveAt(int i)
	{
		if (i < 0 || i >= m_nSize) return FALSE;
		m_aT[i].~T();
		if (i != m_nSize - 1)
			memmove((void *)&m_aT[i], (void *)&m_aT[i + 1], (m_nSize - i - 1) * sizeof(T));
		--m_nSize;
		return TRUE;
	}
	void RemoveAll()
	{
		for (int i = 0; i < m_nSize; ++i) m_aT[i].~T();
		free((void *)m_aT);
		m_aT = nullptr;
		m_nSize = m_nAllocSize = 0;
	}
	BOOL SetAtIndex(int i, const T &t)
	{
		if (i < 0 || i >= m_nSize) return FALSE;
		m_aT[i] = t;
		return TRUE;
	}
	int Find(const T &t) const
	{
		for (int i = 0; i < m_nSize; ++i)
			if (m_aT[i] == t) return i;
		return -1;
	}
	T &operator[](int i) { ATLASSERT(i >= 0 && i < m_nSize); return m_aT[i]; }
	const T &operator[](int i) const { ATLASSERT(i >= 0 && i < m_nSize); return m_aT[i]; }
};

template <class TKey, class TVal>
class CSimpleMap
{
public:
	CSimpleArray<TKey> m_aKey;
	CSimpleArray<TVal> m_aVal;

	int GetSize() const { return m_aKey.GetSize(); }
	BOOL Add(const TKey &k, const TVal &v) { return m_aKey.Add(k) && m_aVal.Add(v); }
	BOOL Remove(const TKey &k)
	{
		const int i = FindKey(k);
		return i == -1 ? FALSE : RemoveAt(i);
	}
	BOOL RemoveAt(int i) { return m_aKey.RemoveAt(i) && m_aVal.RemoveAt(i); }
	void RemoveAll() { m_aKey.RemoveAll(); m_aVal.RemoveAll(); }
	BOOL SetAt(const TKey &k, const TVal &v)
	{
		const int i = FindKey(k);
		return i == -1 ? FALSE : m_aVal.SetAtIndex(i, v);
	}
	BOOL SetAtIndex(int i, const TKey &k, const TVal &v) { return m_aKey.SetAtIndex(i, k) && m_aVal.SetAtIndex(i, v); }
	TVal Lookup(const TKey &k) const
	{
		const int i = FindKey(k);
		return i == -1 ? TVal() : m_aVal[i];
	}
	TKey ReverseLookup(const TVal &v) const
	{
		const int i = FindVal(v);
		return i == -1 ? TKey() : m_aKey[i];
	}
	TKey &GetKeyAt(int i) { return m_aKey[i]; }
	const TKey &GetKeyAt(int i) const { return m_aKey[i]; }
	TVal &GetValueAt(int i) { return m_aVal[i]; }
	const TVal &GetValueAt(int i) const { return m_aVal[i]; }
	int FindKey(const TKey &k) const { return m_aKey.Find(k); }
	int FindVal(const TVal &v) const { return m_aVal.Find(v); }
};
