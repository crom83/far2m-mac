// far3compat: Windows COM ports on macOS serial devices.
// Included by far3compat_win32.h (C++ only).
//
// COM1, COM2... are the serial devices /dev/cu.usbmodem* and
// /dev/cu.usbserial*, sorted by name (a Flipper Zero is
// /dev/cu.usbmodemflip_<name>1). QueryDosDevice("COMn") tells whether one
// exists; CreateFile("\\.\COMn") opens it; GetCommState/SetCommState,
// SetCommTimeouts, ReadFile/WriteFile, PurgeComm work on it through termios.
// Other names and handles go to WinPort as before.
#pragma once

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <algorithm>
#include <string>
#include <vector>

typedef struct _DCB {
	DWORD DCBlength;
	DWORD BaudRate;
	DWORD fBinary: 1;
	DWORD fParity: 1;
	DWORD fOutxCtsFlow: 1;
	DWORD fOutxDsrFlow: 1;
	DWORD fDtrControl: 2;
	DWORD fDsrSensitivity: 1;
	DWORD fTXContinueOnXoff: 1;
	DWORD fOutX: 1;
	DWORD fInX: 1;
	DWORD fErrorChar: 1;
	DWORD fNull: 1;
	DWORD fRtsControl: 2;
	DWORD fAbortOnError: 1;
	DWORD fDummy2: 17;
	WORD wReserved;
	WORD XonLim;
	WORD XoffLim;
	BYTE ByteSize;
	BYTE Parity;
	BYTE StopBits;
	char XonChar;
	char XoffChar;
	char ErrorChar;
	char EofChar;
	char EvtChar;
	WORD wReserved1;
} DCB, *LPDCB;

typedef struct _COMMTIMEOUTS {
	DWORD ReadIntervalTimeout;
	DWORD ReadTotalTimeoutMultiplier;
	DWORD ReadTotalTimeoutConstant;
	DWORD WriteTotalTimeoutMultiplier;
	DWORD WriteTotalTimeoutConstant;
} COMMTIMEOUTS, *LPCOMMTIMEOUTS;

#define DTR_CONTROL_DISABLE 0x00
#define DTR_CONTROL_ENABLE 0x01
#define DTR_CONTROL_HANDSHAKE 0x02
#define RTS_CONTROL_DISABLE 0x00
#define RTS_CONTROL_ENABLE 0x01
#define RTS_CONTROL_HANDSHAKE 0x02
#define RTS_CONTROL_TOGGLE 0x03
#define NOPARITY 0
#define ODDPARITY 1
#define EVENPARITY 2
#define ONESTOPBIT 0
#define ONE5STOPBITS 1
#define TWOSTOPBITS 2
#define CBR_9600 9600
#define CBR_19200 19200
#define CBR_38400 38400
#define CBR_57600 57600
#define CBR_115200 115200
#define CBR_230400 230400
#define PURGE_TXABORT 0x0001
#define PURGE_RXABORT 0x0002
#define PURGE_TXCLEAR 0x0004
#define PURGE_RXCLEAR 0x0008

namespace far3compat_win32 {

inline std::vector<std::string> SerialDevices()
{
	std::vector<std::string> out;
	if (DIR *d = opendir("/dev")) {
		while (struct dirent *e = readdir(d)) {
			if (strncmp(e->d_name, "cu.usbmodem", 11) == 0 || strncmp(e->d_name, "cu.usbserial", 12) == 0)
				out.push_back(std::string("/dev/") + e->d_name);
		}
		closedir(d);
	}
	std::sort(out.begin(), out.end());
	return out;
}

// "COM3", "\\.\COM3" -> 3; 0 if not a COM port name
inline int ComPortNumber(const wchar_t *name)
{
	if (!name)
		return 0;
	if (wcsncmp(name, L"\\\\.\\", 4) == 0)
		name+= 4;
	if (wcsncasecmp(name, L"COM", 3) != 0 || !iswdigit(name[3]))
		return 0;
	return (int)wcstol(name + 3, nullptr, 10);
}

inline std::string ComPortDevice(int n)
{
	const auto &devs = SerialDevices();
	return (n >= 1 && (size_t)n <= devs.size()) ? devs[n - 1] : std::string();
}

// F3C_SERIAL_TRACE=1 in the environment dumps the traffic to stderr
inline void Trace(const char *dir, const void *buf, DWORD n)
{
	static const bool on = getenv("F3C_SERIAL_TRACE") != nullptr;
	if (!on)
		return;
	fprintf(stderr, "[serial %s %u]", dir, (unsigned)n);
	for (DWORD i = 0; i < n; ++i) {
		const unsigned char c = ((const unsigned char *)buf)[i];
		if (c >= 0x20 && c < 0x7f) fprintf(stderr, "%c", c); else fprintf(stderr, "\\x%02x", c);
	}
	fprintf(stderr, "\n");
}

struct Serial : Object
{
	int fd = -1;
	DCB dcb{};
	COMMTIMEOUTS timeouts{};
	// USB CDC devices answer the DTR that open() raises only after a while
	// (a Flipper prints its CLI banner ~160 ms later). Windows code reads with
	// short timeouts right after CreateFile: until this moment, a read that
	// got nothing yet waits for the device.
	std::chrono::steady_clock::time_point settle{};

	~Serial() override { if (fd != -1) close(fd); }
	DWORD Wait(DWORD) override { return WAIT_FAILED; }

	static speed_t Speed(DWORD baud)
	{
		switch (baud) {
			case 9600: return B9600;
			case 19200: return B19200;
			case 38400: return B38400;
			case 57600: return B57600;
			case 230400: return B230400;
			default: return B115200;
		}
	}

	bool Apply()
	{
		struct termios t;
		if (tcgetattr(fd, &t) != 0)
			return false;
		cfmakeraw(&t);
		cfsetspeed(&t, Speed(dcb.BaudRate));
		t.c_cflag|= CLOCAL | CREAD;
		t.c_cflag&= ~CSIZE;
		t.c_cflag|= (dcb.ByteSize == 7) ? CS7 : CS8;
		t.c_cflag&= ~(PARENB | PARODD);
		if (dcb.Parity == ODDPARITY) t.c_cflag|= PARENB | PARODD;
		else if (dcb.Parity == EVENPARITY) t.c_cflag|= PARENB;
		if (dcb.StopBits == TWOSTOPBITS) t.c_cflag|= CSTOPB; else t.c_cflag&= ~CSTOPB;
		if (dcb.fOutxCtsFlow) t.c_cflag|= CRTSCTS; else t.c_cflag&= ~CRTSCTS;
		// software flow control would eat 0x11/0x13 in binary protocols: raw stays raw
		t.c_cc[VMIN] = 0;
		t.c_cc[VTIME] = 0;
		if (tcsetattr(fd, TCSANOW, &t) != 0)
			return false;
		int bits = 0;
		if (dcb.fDtrControl == DTR_CONTROL_ENABLE) bits|= TIOCM_DTR;
		if (dcb.fRtsControl == RTS_CONTROL_ENABLE) bits|= TIOCM_RTS;
		if (bits) ioctl(fd, TIOCMBIS, &bits);
		return true;
	}

	// Windows semantics: wait at most Constant + Multiplier * n ms in all;
	// once data started, stop after an Interval ms pause. All zero: block.
	BOOL Read(void *buf, DWORD n, DWORD *got)
	{
		DWORD done = 0;
		const bool unlimited = !timeouts.ReadIntervalTimeout && !timeouts.ReadTotalTimeoutConstant
			&& !timeouts.ReadTotalTimeoutMultiplier;
		const long long total = (long long)timeouts.ReadTotalTimeoutConstant
			+ (long long)timeouts.ReadTotalTimeoutMultiplier * n;
		const auto start = std::chrono::steady_clock::now();
		while (done < n) {
			int wait_ms = -1;
			if (!unlimited) {
				const long long spent = std::chrono::duration_cast<std::chrono::milliseconds>(
					std::chrono::steady_clock::now() - start).count();
				long long left = (timeouts.ReadTotalTimeoutConstant || timeouts.ReadTotalTimeoutMultiplier)
					? total - spent : 0x7fffffff;
				if (done && timeouts.ReadIntervalTimeout && timeouts.ReadIntervalTimeout != 0xFFFFFFFF)
					left = std::min<long long>(left, timeouts.ReadIntervalTimeout);
				if (timeouts.ReadIntervalTimeout == 0xFFFFFFFF && !timeouts.ReadTotalTimeoutConstant
						&& !timeouts.ReadTotalTimeoutMultiplier)
					left = 0; // return at once with what is there
				if (left <= 0 && done)
					break;
				wait_ms = (int)std::max<long long>(left, 0);
			}
			if (!done && wait_ms != -1) {
				const long long settle_left = std::chrono::duration_cast<std::chrono::milliseconds>(
					settle - std::chrono::steady_clock::now()).count();
				if (settle_left > wait_ms)
					wait_ms = (int)settle_left;
			}
			// poll in slices: a worker may wait for the main thread meanwhile
			struct pollfd pfd = {fd, POLLIN, 0};
			int pr;
			for (;;) {
				const int slice = (wait_ms == -1 || wait_ms > 20) ? 20 : wait_ms;
				pr = poll(&pfd, 1, slice);
				if (pr != 0 || (wait_ms != -1 && (wait_ms-= slice) <= 0))
					break;
				DispatchMainThreadCalls();
			}
			if (pr < 0) {
				if (errno == EINTR) continue;
				break;
			}
			if (pr == 0)
				break; // timeout
			if ((pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) && !(pfd.revents & POLLIN)) {
				if (got) *got = done;
				return FALSE; // device gone, as ReadFile fails on Windows
			}
			const ssize_t r = read(fd, (char *)buf + done, n - done);
			if (r < 0) {
				if (errno == EINTR || errno == EAGAIN) continue;
				if (got) *got = done;
				return FALSE;
			}
			if (r == 0) { // readable but no data: hangup
				if (got) *got = done;
				return FALSE;
			}
			done+= (DWORD)r;
		}
		if (got) *got = done;
		{ char l[32]; snprintf(l, sizeof l, "rd %u of", (unsigned)n); Trace(l, buf, done); }
		return TRUE;
	}

	BOOL Write(const void *buf, DWORD n, DWORD *put)
	{
		DWORD done = 0;
		while (done < n) {
			const ssize_t r = write(fd, (const char *)buf + done, n - done);
			if (r < 0) {
				if (errno == EINTR || errno == EAGAIN) {
					struct pollfd pfd = {fd, POLLOUT, 0};
					poll(&pfd, 1, 1000);
					continue;
				}
				if (put) *put = done;
				return FALSE;
			}
			done+= (DWORD)r;
		}
		if (put) *put = done;
		Trace("wr", buf, done);
		return TRUE;
	}
};

inline Serial *LookupSerial(HANDLE h) { return dynamic_cast<Serial *>(Lookup(h)); }

} // namespace far3compat_win32

inline DWORD QueryDosDeviceW(const wchar_t *name, wchar_t *target, DWORD max)
{
	const int n = far3compat_win32::ComPortNumber(name);
	const std::string &dev = n ? far3compat_win32::ComPortDevice(n) : std::string();
	if (dev.empty() || !target || max < dev.size() + 2)
		return 0;
	for (size_t i = 0; i < dev.size(); ++i)
		target[i] = (wchar_t)(unsigned char)dev[i];
	target[dev.size()] = 0;
	target[dev.size() + 1] = 0; // a list of names, double-NUL ended
	return (DWORD)dev.size() + 2;
}
#define QueryDosDevice QueryDosDeviceW

inline HANDLE F3C_CreateFile(const wchar_t *name, DWORD access, DWORD share, const void *,
	DWORD disposition, DWORD flags, HANDLE templ)
{
	const int n = far3compat_win32::ComPortNumber(name);
	if (n) {
		const std::string &dev = far3compat_win32::ComPortDevice(n);
		if (dev.empty())
			return INVALID_HANDLE_VALUE;
		const int fd = open(dev.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
		if (fd == -1)
			return INVALID_HANDLE_VALUE;
		ioctl(fd, TIOCEXCL); // exclusive, as a COM port is on Windows
		auto *s = new far3compat_win32::Serial;
		s->fd = fd;
		s->settle = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
		s->dcb.DCBlength = sizeof(DCB);
		s->dcb.BaudRate = CBR_115200;
		s->dcb.ByteSize = 8;
		s->dcb.fBinary = 1;
		s->Apply();
		return far3compat_win32::Register(s);
	}
	return WINPORT(CreateFile)(name, access, share, nullptr, disposition, flags, templ);
}
#undef CreateFile
#define CreateFile F3C_CreateFile
#define CreateFileW F3C_CreateFile

inline BOOL GetCommState(HANDLE h, DCB *dcb)
{
	auto *s = far3compat_win32::LookupSerial(h);
	if (!s || !dcb) return FALSE;
	*dcb = s->dcb;
	return TRUE;
}
inline BOOL SetCommState(HANDLE h, const DCB *dcb)
{
	auto *s = far3compat_win32::LookupSerial(h);
	if (!s || !dcb) return FALSE;
	s->dcb = *dcb;
	return s->Apply() ? TRUE : FALSE;
}
inline BOOL GetCommTimeouts(HANDLE h, COMMTIMEOUTS *t)
{
	auto *s = far3compat_win32::LookupSerial(h);
	if (!s || !t) return FALSE;
	*t = s->timeouts;
	return TRUE;
}
inline BOOL SetCommTimeouts(HANDLE h, const COMMTIMEOUTS *t)
{
	auto *s = far3compat_win32::LookupSerial(h);
	if (!s || !t) return FALSE;
	s->timeouts = *t;
	return TRUE;
}
inline BOOL PurgeComm(HANDLE h, DWORD flags)
{
	auto *s = far3compat_win32::LookupSerial(h);
	if (!s) return FALSE;
	const bool rx = flags & (PURGE_RXCLEAR | PURGE_RXABORT), tx = flags & (PURGE_TXCLEAR | PURGE_TXABORT);
	tcflush(s->fd, rx && tx ? TCIOFLUSH : rx ? TCIFLUSH : TCOFLUSH);
	return TRUE;
}

inline BOOL F3C_ReadFile(HANDLE h, void *buf, DWORD n, DWORD *got, void *ov)
{
	if (auto *s = far3compat_win32::LookupSerial(h))
		return s->Read(buf, n, got);
	return WINPORT(ReadFile)(h, buf, n, got, (LPOVERLAPPED)ov);
}
inline BOOL F3C_WriteFile(HANDLE h, const void *buf, DWORD n, DWORD *put, void *ov)
{
	if (auto *s = far3compat_win32::LookupSerial(h))
		return s->Write(buf, n, put);
	return WINPORT(WriteFile)(h, buf, n, put, (LPOVERLAPPED)ov);
}
inline BOOL F3C_FlushFileBuffers(HANDLE h)
{
	if (auto *s = far3compat_win32::LookupSerial(h))
		return tcdrain(s->fd) == 0;
	return WINPORT(FlushFileBuffers)(h);
}
#undef ReadFile
#undef WriteFile
#undef FlushFileBuffers
#define ReadFile F3C_ReadFile
#define WriteFile F3C_WriteFile
#define FlushFileBuffers F3C_FlushFileBuffers
