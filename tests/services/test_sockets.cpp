// What the online code expects of Winsock where systems differ, with sockets of this process: on Windows against Winsock, on Linux against linux/src/winsock.cpp. A thread that waits must always get away.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#pragma comment(lib, "ws2_32.lib")
static std::atomic<int>* checks, * failures;
#define CHECK(c, ...) do { ++*checks; if (!(c)) { ++*failures; printf("FAIL test_sockets.cpp line %d: %s  ", __LINE__, #c); printf("" __VA_ARGS__); printf("\n"); } } while (0)
static sockaddr_in at(u_short port) { sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons(port); return a; }
static SOCKET made(int type, bool nb = false) { SOCKET s = ::socket(AF_INET, type, 0); u_long on = nb; ioctlsocket(s, FIONBIO, &on); const sockaddr_in a = at(0); CHECK(!::bind(s, (const sockaddr*)&a, sizeof a)); return s; }
static sockaddr_in of(SOCKET s) { sockaddr_in a{}; int n = sizeof a; CHECK(!::getsockname(s, (sockaddr*)&a, &n)); return a; }
static int look(SOCKET s, int ms, bool* r, bool* w, bool* x) { fd_set f[3]; for (auto& q : f) { FD_ZERO(&q); FD_SET(s, &q); } const timeval t{ ms / 1000, ms % 1000 * 1000 }; const int n = ::select(0, &f[0], &f[1], &f[2], &t); if (r) *r = n > 0 && FD_ISSET(s, &f[0]); if (w) *w = n > 0 && FD_ISSET(s, &f[1]); if (x) *x = n > 0 && FD_ISSET(s, &f[2]); return n; }
static int why(SOCKET s) { int e = 0, n = sizeof e; ::getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&e, &n); return e; }
static void pair(SOCKET& a, SOCKET& b) { const SOCKET l = made(SOCK_STREAM); CHECK(!::listen(l, 4)); const sockaddr_in to = of(l); a = made(SOCK_STREAM); CHECK(!::connect(a, (const sockaddr*)&to, sizeof to)); b = ::accept(l, nullptr, nullptr); CHECK(b != INVALID_SOCKET); closesocket(l); }
template <class F> static void wakes(const char* what, SOCKET s, F&& wait) { // `wait` blocks in another thread; closing the socket ends that
    std::atomic<bool> back{ false }; std::atomic<int> r{ 0 }; std::thread t([&] { r = wait(); back = true; }); Sleep(100); CHECK(!back, "%s does not wait", what); closesocket(s); for (int i = 0; i < 300 && !back; i++) Sleep(10); CHECK(back, "%s waits on after the socket was closed", what); if (!back) { t.detach(); return; } t.join(); CHECK(r < 0, "%s: %d", what, r.load()); }
static int CALLBACK only(LPWSABUF who, LPWSABUF, LPQOS, LPQOS, LPWSABUF, LPWSABUF, GROUP*, DWORD_PTR port) { return ntohs(((const sockaddr_in*)who->buf)->sin_port) == (u_short)port ? CF_ACCEPT : CF_REJECT; }

void test_sockets(std::atomic<int>& c, std::atomic<int>& f) {
    checks = &c; failures = &f; WSADATA wsa; CHECK(!WSAStartup(MAKEWORD(2, 2), &wsa)); char b[64]; DWORD off = 0, got; SOCKET a, z;
    // closed while somebody waits
    { const SOCKET s = made(SOCK_DGRAM); wakes("recvfrom", s, [&] { char d[8]; return ::recv(s, d, 8, 0); }); } pair(a, z); wakes("recv", a, [&] { char d[8]; return ::recv(a, d, 8, 0); }); closesocket(z);
    { const SOCKET s = made(SOCK_STREAM); ::listen(s, 4); wakes("accept", s, [&] { return ::accept(s, nullptr, nullptr) == INVALID_SOCKET ? -1 : 1; }); }
#ifndef _WIN32 // the thread that waited never gets what is for the next socket. Windows gives a number again at once, so a thread that comes late can; here it is promised
    int crossed = 0, missed = 0; for (int i = 0; i < 200; i++) { const SOCKET s = made(SOCK_DGRAM); std::atomic<int> r{ 0 }; std::thread t([&] { char d[8]; do r = ::recv(s, d, 8, 0); while (r >= 0 && !(r = 1)); }); if (i % 2) std::this_thread::yield(); else Sleep(1); closesocket(s); const SOCKET n = made(SOCK_DGRAM); DWORD ms = 1000; ::setsockopt(n, SOL_SOCKET, SO_RCVTIMEO, (char*)&ms, 4); const sockaddr_in to = of(n); ::sendto(n, "new", 3, 0, (const sockaddr*)&to, sizeof to); if (::recv(n, b, 8, 0) != 3) missed++; t.join(); if (r > 0) crossed++; closesocket(n); }
    CHECK(!crossed && !missed, "%d %d", crossed, missed);
#endif
    // a connection that is refused shows as an exception, with its reason; a socket without one never
    bool r, w, x; { const SOCKET s = made(SOCK_STREAM, true), gone = made(SOCK_STREAM); const sockaddr_in to = of(gone); closesocket(gone); CHECK(!look(s, 50, &r, &w, &x), "no connection yet"); CHECK(::connect(s, (const sockaddr*)&to, sizeof to) < 0 && WSAGetLastError() == WSAEWOULDBLOCK, "%d", WSAGetLastError()); CHECK(look(s, 5000, &r, &w, &x) == 1 && x && !w && !r, "%d %d %d", r, w, x); CHECK(why(s) == WSAECONNREFUSED); closesocket(s); }
    // a listener that looks first: nobody is connected before, and those it does not want or leaves standing are refused
    for (const int what : { 0, 1, 2 }) { const SOCKET l = made(SOCK_STREAM), s = made(SOCK_STREAM, true); int on = 1; ::setsockopt(l, SOL_SOCKET, SO_CONDITIONAL_ACCEPT, (char*)&on, sizeof on); CHECK(!::listen(l, 4)); const sockaddr_in to = of(l), me = of(s); CHECK(::connect(s, (const sockaddr*)&to, sizeof to) < 0 && WSAGetLastError() == WSAEWOULDBLOCK);
        CHECK(!look(s, 200, &r, &w, &x), "%d: %d %d %d before it was looked at", what, r, w, x); if (what == 2) closesocket(l); else { CHECK(look(l, 2000, &r, nullptr, nullptr) == 1 && r); z = WSAAccept(l, nullptr, nullptr, only, (DWORD_PTR)ntohs(me.sin_port) + (what == 1)); CHECK((z == INVALID_SOCKET) == (what == 1)); if (what == 1) closesocket(l); /* Windows knocks again by itself while it is there */ }
        if (what) { CHECK(look(s, 5000, &r, &w, &x) == 1 && x && !w, "%d: %d %d %d", what, r, w, x); CHECK(why(s) == WSAECONNREFUSED); } else { CHECK(look(s, 2000, &r, &w, &x) == 1 && w && !x && !r); CHECK(::send(s, "hi", 2, 0) == 2 && ::recv(z, b, 8, 0) == 2); CHECK(::send(z, "yes", 3, 0) == 3 && look(s, 2000, &r, nullptr, nullptr) > 0 && r && ::recv(s, b, 8, 0) == 3); closesocket(z); } closesocket(s); if (!what) closesocket(l); }
#ifndef _WIN32
    { // a connection that failed, then a wait without an exception set and without an end: closing it ends the wait
        const SOCKET l = made(SOCK_STREAM), s = made(SOCK_STREAM, true); const sockaddr_in to = of(l); closesocket(l); ::connect(s, (const sockaddr*)&to, sizeof to); look(s, 2000, &r, &w, &x); CHECK(x, "it failed"); std::atomic<int> back{ 0 }; std::thread t([&] { fd_set a; FD_ZERO(&a); FD_SET(s, &a); ::select(0, &a, nullptr, nullptr, nullptr); back = 1; }); Sleep(150); CHECK(!back, "nothing to read"); closesocket(s); for (int i = 0; i < 40 && !back; i++) Sleep(50); CHECK(back == 1); if (back) t.join(); else t.detach(); }
    { // it knocks and is gone before anybody looks: no waiting for ever, and the next one still gets in
        const SOCKET l = made(SOCK_STREAM), s = made(SOCK_STREAM, true), s3 = made(SOCK_STREAM, true); int on = 1; ::setsockopt(l, SOL_SOCKET, SO_CONDITIONAL_ACCEPT, (char*)&on, sizeof on); ::listen(l, 4); const sockaddr_in to = of(l), me = of(s), me3 = of(s3); CHECK(::connect(s, (const sockaddr*)&to, sizeof to) < 0); closesocket(s); CHECK(look(l, 2000, &r, nullptr, nullptr) == 1 && r);
        std::atomic<int> back{ 0 }; SOCKET z4 = INVALID_SOCKET; std::thread t([&] { z4 = WSAAccept(l, nullptr, nullptr, only, ntohs(me.sin_port)); back = z4 == INVALID_SOCKET && WSAGetLastError() == WSAEWOULDBLOCK ? 1 : 2; }); for (int i = 0; i < 40 && !back; i++) Sleep(50); CHECK(back == 1, "%d", (int)back); if (!back) closesocket(l); t.join();
        if (back) { CHECK(::connect(s3, (const sockaddr*)&to, sizeof to) < 0); CHECK(look(l, 2000, &r, nullptr, nullptr) == 1 && r); const SOCKET z5 = WSAAccept(l, nullptr, nullptr, only, ntohs(me3.sin_port)); CHECK(z5 != INVALID_SOCKET, "%d", WSAGetLastError()); closesocket(z5); closesocket(l); } closesocket(s3); }
#endif
    { const SOCKET l = made(SOCK_STREAM), s = made(SOCK_STREAM); int on = 1; ::setsockopt(l, SOL_SOCKET, SO_CONDITIONAL_ACCEPT, (char*)&on, sizeof on); ::listen(l, 4); const sockaddr_in to = of(l), me = of(s); std::atomic<int> e{ -2 }; std::thread t([&] { e = ::connect(s, (const sockaddr*)&to, sizeof to); }); Sleep(100); CHECK(e == -2, "a call that waits, too"); z = WSAAccept(l, nullptr, nullptr, only, ntohs(me.sin_port)); t.join(); CHECK(!e && z != INVALID_SOCKET); closesocket(z); closesocket(l); closesocket(s); }
    // datagrams: one that is too long is cut and says so, the next is whole; a closed port at the other end does not matter
    { const SOCKET s = made(SOCK_DGRAM), o = made(SOCK_DGRAM), gone = made(SOCK_DGRAM); const sockaddr_in to = of(s), no = of(gone); closesocket(gone); WSAIoctl(o, _WSAIOW(IOC_VENDOR, 12), &off, sizeof off, nullptr, 0, &got, nullptr, nullptr); ::sendto(o, "0123456789", 10, 0, (const sockaddr*)&to, sizeof to); ::sendto(o, "next", 4, 0, (const sockaddr*)&to, sizeof to);
      sockaddr_in from{}; int n = sizeof from; memset(b, 0, sizeof b); CHECK(::recvfrom(s, b, 4, 0, (sockaddr*)&from, &n) < 0 && WSAGetLastError() == WSAEMSGSIZE && !memcmp(b, "0123\0", 5) && from.sin_port == of(o).sin_port); CHECK(::recv(s, b, 8, 0) == 4 && !memcmp(b, "next", 4));
      CHECK(!::connect(o, (const sockaddr*)&no, sizeof no)); for (int i = 0; i < 5; i++) { CHECK(::send(o, "x", 1, 0) == 1, "%d: %d", i, WSAGetLastError()); Sleep(5); } DWORD ms = 60; ::setsockopt(o, SOL_SOCKET, SO_RCVTIMEO, (char*)&ms, 4); CHECK(::recv(o, b, 8, 0) < 0 && WSAGetLastError() == WSAETIMEDOUT, "%d", WSAGetLastError());
      u_long on = 1; ioctlsocket(o, FIONBIO, &on); CHECK(::recv(o, b, 8, 0) < 0 && WSAGetLastError() == WSAEWOULDBLOCK, "%d", WSAGetLastError()); closesocket(s); closesocket(o); }
    // how the other side sees the end: closed, broken
    pair(a, z); closesocket(a); CHECK(::recv(z, b, 8, 0) == 0); closesocket(z); pair(a, z); { linger l{ 1, 0 }; ::setsockopt(a, SOL_SOCKET, SO_LINGER, (char*)&l, sizeof l); } closesocket(a); CHECK(::recv(z, b, 8, 0) < 0 && WSAGetLastError() == WSAECONNRESET, "%d", WSAGetLastError()); CHECK(::send(z, "x", 1, 0) < 0, "and no signal ends the program"); closesocket(z);
    CHECK(::recv(z, b, 8, 0) < 0 && WSAGetLastError() == WSAENOTSOCK, "closed already"); WSACleanup();
}
