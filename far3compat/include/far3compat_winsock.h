// far3compat: the WinSock calls Windows plugins use, over BSD sockets.
// WinPort's WinCompat.h already has SOCKET (an fd), SOCKET_ERROR and
// INVALID_SOCKET. far2m ignores SIGPIPE, so a send() to a closed peer
// fails with EPIPE instead of killing far2m.
#pragma once

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

struct WSADATA
{
	WORD wVersion;
	WORD wHighVersion;
};
typedef WSADATA *LPWSADATA;

// no library to load: these only keep the Windows call sequence
inline int WSAStartup(WORD version, LPWSADATA data)
{
	if (data)
		data->wVersion = data->wHighVersion = version;
	return 0;
}
inline int WSACleanup() { return 0; }
inline int WSAGetLastError() { return errno; }
inline int closesocket(SOCKET s) { return close(s); }

#define WSAEWOULDBLOCK 10035
#define WSAECONNRESET 10054
#define WSAECONNREFUSED 10061
