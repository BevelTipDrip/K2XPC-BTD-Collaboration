// The part of Winsock that online play uses, on Linux's sockets (linux/src/winsock.cpp). The functions have the names of the system's own; the first argument, a SOCKET and no int, chooses these.
// What differs between the two systems is settled there: error numbers, a connection that failed, datagrams that are cut, a socket that is closed while another thread waits for it.
#pragma once
#include "windows.h"
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>

typedef uintptr_t SOCKET; typedef unsigned int u_int; typedef unsigned int GROUP;
#define INVALID_SOCKET ((SOCKET)-1)
#define SOCKET_ERROR (-1)
#define SD_RECEIVE SHUT_RD
#define SD_SEND SHUT_WR
#define SD_BOTH SHUT_RDWR
#define MAKEWORD(a, b) ((WORD)((a) | (b) << 8))
enum : int { WSAEINTR = 10004, WSAEBADF = 10009, WSAEACCES = 10013, WSAEINVAL = 10022, WSAEMFILE = 10024, WSAEWOULDBLOCK = 10035, WSAEINPROGRESS = 10036, WSAEALREADY = 10037, WSAENOTSOCK = 10038, WSAEMSGSIZE = 10040, WSAENOPROTOOPT = 10042, WSAEADDRINUSE = 10048, WSAEADDRNOTAVAIL = 10049,
    WSAENETDOWN = 10050, WSAENETUNREACH = 10051, WSAENETRESET = 10052, WSAECONNABORTED = 10053, WSAECONNRESET = 10054, WSAENOBUFS = 10055, WSAEISCONN = 10056, WSAENOTCONN = 10057, WSAESHUTDOWN = 10058, WSAETIMEDOUT = 10060, WSAECONNREFUSED = 10061, WSAEHOSTUNREACH = 10065 };
struct WSADATA { WORD wVersion; }; inline int WSAStartup(WORD, WSADATA*) { return 0; } inline int WSACleanup() { return 0; }
int WSAGetLastError(); void WSASetLastError(int e);

// ---- sets of sockets, as Windows has them: lists, so that a number may be of any size
#undef FD_SETSIZE
#undef FD_ZERO
#undef FD_SET
#undef FD_CLR
#undef FD_ISSET
#define FD_SETSIZE 64
struct ws_fd_set { u_int fd_count; SOCKET fd_array[FD_SETSIZE]; };
inline bool ws_isset(SOCKET s, const ws_fd_set* f) { for (u_int i = 0; i < f->fd_count; i++) if (f->fd_array[i] == s) return true; return false; }
inline void ws_set(SOCKET s, ws_fd_set* f) { if (!ws_isset(s, f) && f->fd_count < FD_SETSIZE) f->fd_array[f->fd_count++] = s; }
inline void ws_clr(SOCKET s, ws_fd_set* f) { for (u_int i = 0; i < f->fd_count; i++) if (f->fd_array[i] == s) { for (; i + 1 < f->fd_count; i++) f->fd_array[i] = f->fd_array[i + 1]; f->fd_count--; return; } }
#define fd_set ws_fd_set
#define FD_ZERO(f) ((void)((f)->fd_count = 0))
#define FD_SET(s, f) ws_set(s, f)
#define FD_CLR(s, f) ws_clr(s, f)
#define FD_ISSET(s, f) ws_isset(s, f)
int select(int, ws_fd_set* read, ws_fd_set* write, ws_fd_set* except, const timeval* t);

// ---- sockets
SOCKET ws_socket(int family, int type, int protocol);
#define socket(f, t, p) ws_socket(f, t, p) // the system's has the same arguments
int closesocket(SOCKET s); int bind(SOCKET s, const sockaddr* a, int n); int connect(SOCKET s, const sockaddr* a, int n); int listen(SOCKET s, int most); SOCKET accept(SOCKET s, sockaddr* a, int* n); int shutdown(SOCKET s, int how);
int send(SOCKET s, const char* b, int n, int flags); int sendto(SOCKET s, const char* b, int n, int flags, const sockaddr* to, int tn); int recv(SOCKET s, char* b, int n, int flags); int recvfrom(SOCKET s, char* b, int n, int flags, sockaddr* from, int* fn);
inline int send(SOCKET s, const char* b, size_t n, int flags) { return send(s, b, (int)n, flags); } inline int recv(SOCKET s, char* b, size_t n, int flags) { return recv(s, b, (int)n, flags); } inline int recvfrom(SOCKET s, char* b, size_t n, int flags, sockaddr* from, int* fn) { return recvfrom(s, b, (int)n, flags, from, fn); }
int getsockname(SOCKET s, sockaddr* a, int* n); int getpeername(SOCKET s, sockaddr* a, int* n); int getsockopt(SOCKET s, int level, int name, char* v, int* n); int setsockopt(SOCKET s, int level, int name, const char* v, int n);
int ioctlsocket(SOCKET s, long what, u_long* v); // FIONBIO, FIONREAD
#define SO_CONDITIONAL_ACCEPT 0x3002
#define SO_EXCLUSIVEADDRUSE (~SO_REUSEADDR)
#define TCP_MAXRT 0x7005 // seconds until a connection whose data gets no answer is given up
#define IOC_VENDOR 0x18000000u
#define _WSAIOW(x, y) (0x80000000u | (x) | (y))
int WSAIoctl(SOCKET s, DWORD what, void* in, DWORD n, void* out, DWORD room, DWORD* got, void*, void*); // SIO_UDP_CONNRESET, SIO_TCP_INITIAL_RTO

// A listener with SO_CONDITIONAL_ACCEPT answers nobody until WSAAccept has looked at who it is: here only for sockets of this process, which is all the tunnel needs
struct WSABUF { ULONG len; char* buf; }; typedef WSABUF* LPWSABUF; struct QOS; typedef QOS* LPQOS; enum : int { CF_ACCEPT = 0, CF_REJECT = 1 };
typedef int (CALLBACK* LPCONDITIONPROC)(LPWSABUF, LPWSABUF, LPQOS, LPQOS, LPWSABUF, LPWSABUF, GROUP*, DWORD_PTR);
SOCKET WSAAccept(SOCKET s, sockaddr* a, int* n, LPCONDITIONPROC f, DWORD_PTR more);
