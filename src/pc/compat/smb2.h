/* Goes in front of every libsmb2 source on the PC. Its own Windows branch (_WINDOWS) fits; the one for mingw declares
 * again what mingw-w64 has, so it is kept from seeing the compiler's name once the system's headers are in. */
#pragma once
#ifndef _GNU_SOURCE
#define _GNU_SOURCE                     /* asprintf, with a newer mingw-w64 */
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* It reads errno where its Windows branch is for Microsoft's compiler only. */
static inline int pc_errno(int e) {
    return e == WSAEWOULDBLOCK ? EAGAIN : e == WSAECONNREFUSED ? ECONNREFUSED : e == WSAETIMEDOUT ? ETIMEDOUT :
           e == WSAEHOSTUNREACH || e == WSAENETUNREACH ? EHOSTUNREACH : e ? ECONNRESET : 0;
}
static inline int pc_connect(SOCKET s, const struct sockaddr *a, int n) {
    int r = connect(s, a, n);
    if (r) { int e = WSAGetLastError(); errno = e == WSAEWOULDBLOCK ? EINPROGRESS : pc_errno(e); }
    return r;
}
static inline int pc_send(SOCKET s, WSABUF *v, DWORD n, DWORD *sent, DWORD flags, WSAOVERLAPPED *o, LPWSAOVERLAPPED_COMPLETION_ROUTINE f) {
    int r = WSASend(s, v, n, sent, flags, o, f);
    if (r) errno = pc_errno(WSAGetLastError());
    return r;
}
static inline int pc_sockopt(SOCKET s, int level, int name, void *v, int *n) {
    int r = getsockopt(s, level, name, v, n);
    if (!r && level == SOL_SOCKET && name == SO_ERROR) *(int *)v = pc_errno(*(int *)v);
    return r;
}
#define connect pc_connect
#define WSASend pc_send
#define getsockopt pc_sockopt
#undef __MINGW32__
#define _WINDOWS
#define vasprintf vasprintf
#define asprintf asprintf
