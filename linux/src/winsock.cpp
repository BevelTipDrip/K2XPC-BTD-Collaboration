// See winsock2.h in linux/include/winlite.
// A SOCKET is a number of its own that is never used again, and stands for the system's descriptor. So a thread that still waits when another one closes the socket gets an error, as on Windows, and never the
// descriptor's next owner: closing wakes it (Linux by itself would let it wait for ever), and the descriptor goes when the last call that uses it is back.
#include "winsock2.h"
#undef socket
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <deque>
#include <fcntl.h>
#include <map>
#include <memory>
#include <mutex>
#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>

int WSAGetLastError() { return (int)GetLastError(); } void WSASetLastError(int e) { SetLastError((DWORD)e); }
static int wsa(int e) { // Windows' numbers are BSD's plus 10000, Linux has its own
    switch (e) { case 0: return 0; case EINTR: return WSAEINTR; case EBADF: case ENOTSOCK: return WSAENOTSOCK; case EACCES: case EPERM: return WSAEACCES; case EFAULT: return 10014; case EINVAL: return WSAEINVAL; case EMFILE: case ENFILE: return WSAEMFILE; case EAGAIN: return WSAEWOULDBLOCK;
    case EINPROGRESS: return WSAEWOULDBLOCK; case EALREADY: return WSAEALREADY; case EDESTADDRREQ: return 10039; case EMSGSIZE: return WSAEMSGSIZE; case EPROTOTYPE: return 10041; case ENOPROTOOPT: return WSAENOPROTOOPT; case EOPNOTSUPP: return 10045; case EAFNOSUPPORT: return 10047;
    case EADDRINUSE: return WSAEADDRINUSE; case EADDRNOTAVAIL: return WSAEADDRNOTAVAIL; case ENETDOWN: return WSAENETDOWN; case ENETUNREACH: return WSAENETUNREACH; case ENETRESET: return WSAENETRESET; case ECONNABORTED: case EPIPE: return WSAECONNABORTED; case ECONNRESET: return WSAECONNRESET;
    case ENOBUFS: case ENOMEM: return WSAENOBUFS; case EISCONN: return WSAEISCONN; case ENOTCONN: return WSAENOTCONN; case ESHUTDOWN: return WSAESHUTDOWN; case ETIMEDOUT: return WSAETIMEDOUT; case ECONNREFUSED: return WSAECONNREFUSED; case EHOSTDOWN: return 10064; case EHOSTUNREACH: return WSAEHOSTUNREACH; default: return WSAEINVAL; } }
static int fail(int e) { WSASetLastError(e); return -1; }

namespace {
struct Bell { int fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK); ~Bell() { if (fd >= 0) close(fd); } void ring() { const uint64_t one = 1; if (write(fd, &one, 8)) {} } void quiet() { uint64_t n; if (read(fd, &n, 8)) {} } };
enum State { FRESH, LISTENS, CONNECTING, KNOCKS, CONNECTED, FAILED }; // of a TCP socket. KNOCKS: at a listener of this process that has not looked yet
struct Sock {
    const int fd; const bool tcp; std::atomic<bool> nb{ false }, closed{ false }; std::atomic<int> state{ FRESH }, error{ 0 }; // error: why a connection failed, until SO_ERROR asks
    bool conditional = false; uint16_t door = 0; std::deque<std::shared_ptr<Sock>> knocking; sockaddr_in to{}; std::unique_ptr<Bell> bell; // by `doors`: a listener with SO_CONDITIONAL_ACCEPT, its port and who is there; where one that knocks wants to go
    Sock(int f, bool t) : fd(f), tcp(t) {} ~Sock() { ::close(fd); }
};
using Ref = std::shared_ptr<Sock>;
std::mutex table_lock; std::unordered_map<SOCKET, Ref> table; SOCKET next = 0x100;
std::mutex doors; std::map<uint16_t, Sock*> listeners;
Ref of(SOCKET s) { std::lock_guard g(table_lock); const auto i = table.find(s); if (i == table.end()) { WSASetLastError(WSAENOTSOCK); return nullptr; } return i->second; }
SOCKET add(Ref k) { std::lock_guard g(table_lock); next += 4; table[next] = std::move(k); return next; }
int answer(const Ref& k, long r) { if (r >= 0) return (int)r; const int e = errno; return fail(k->closed ? WSAENOTSOCK : wsa(e)); }
void settled(Sock& k, int error) { k.error = error; k.state = error ? FAILED : CONNECTED; if (k.bell) k.bell->ring(); } // under `doors`
int waited(int fd, short what, int ms) { pollfd p{ fd, what, 0 }; int r; do r = poll(&p, 1, ms); while (r < 0 && errno == EINTR); return r; }
}

SOCKET ws_socket(int family, int type, int protocol) {
    const int f = ::socket(family, type | SOCK_CLOEXEC, protocol); if (f < 0) { fail(wsa(errno)); return INVALID_SOCKET; } const bool tcp = type == SOCK_STREAM;
    if (tcp) { const unsigned ms = 21000; ::setsockopt(f, IPPROTO_TCP, TCP_USER_TIMEOUT, &ms, sizeof ms); } // Windows gives up after about that long, Linux after a quarter of an hour
    return add(std::make_shared<Sock>(f, tcp)); }
int closesocket(SOCKET s) {
    Ref k; { std::lock_guard g(table_lock); const auto i = table.find(s); if (i == table.end()) return fail(WSAENOTSOCK); k = std::move(i->second); table.erase(i); } k->closed = true;
    { std::lock_guard g(doors); if (k->door) { listeners.erase(k->door); for (Ref& w : k->knocking) settled(*w, WSAECONNREFUSED); k->knocking.clear(); } if (k->bell) k->bell->ring(); }
    linger l{}; socklen_t n = sizeof l; if (k->tcp && !::getsockopt(k->fd, SOL_SOCKET, SO_LINGER, &l, &n) && l.l_onoff && !l.l_linger) { sockaddr none{}; none.sa_family = AF_UNSPEC; ::connect(k->fd, &none, sizeof none); } // the other side is to see a broken connection, not an end
    else if (k.use_count() > 1 || !k->tcp) ::shutdown(k->fd, SHUT_RDWR); // wakes those who wait; the ENOTCONN of a socket without a connection does not matter
    return 0; }
int bind(SOCKET s, const sockaddr* a, int n) { const Ref k = of(s); if (!k) return -1; if (k->tcp) { const int on = 1; ::setsockopt(k->fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on); } return answer(k, ::bind(k->fd, a, (socklen_t)n)); } // for TCP: only past connections do not matter, as on Windows
int listen(SOCKET s, int most) {
    const Ref k = of(s); if (!k) return -1; if (::listen(k->fd, most)) return answer(k, -1); std::lock_guard g(doors); k->state = LISTENS;
    if (k->conditional && !k->door) { sockaddr_in a{}; socklen_t n = sizeof a; if (!::getsockname(k->fd, (sockaddr*)&a, &n) && a.sin_family == AF_INET) { k->door = ntohs(a.sin_port); listeners[k->door] = k.get(); } } return 0; }
int connect(SOCKET s, const sockaddr* a, int n) {
    const Ref k = of(s); if (!k) return -1; if (!k->tcp) return answer(k, ::connect(k->fd, a, (socklen_t)n)); const auto* in = (const sockaddr_in*)a;
    if (k->state == KNOCKS) return fail(WSAEALREADY);
    if (a->sa_family == AF_INET && in->sin_addr.s_addr == htonl(INADDR_LOOPBACK)) {
        std::unique_lock g(doors); if (const auto i = listeners.find(ntohs(in->sin_port)); i != listeners.end()) {
            if (!k->bell) k->bell = std::make_unique<Bell>(); k->bell->quiet(); k->to = *in; k->error = 0; k->state = KNOCKS; i->second->knocking.push_back(k); i->second->bell->ring(); g.unlock(); if (k->nb) return fail(WSAEWOULDBLOCK);
            for (int i = 0; k->state == KNOCKS && !k->closed && i < 45; i++) waited(k->bell->fd, POLLIN, 1000); if (k->state == CONNECTED) return 0; int e = k->error.exchange(0); if (k->closed) e = WSAENOTSOCK; return fail(e ? e : WSAETIMEDOUT); } }
    const int was = k->state; k->state = CONNECTING; int r; do r = ::connect(k->fd, a, (socklen_t)n); while (r < 0 && errno == EINTR);
    if (!r) { k->state = CONNECTED; return 0; } const int e = errno; if (e == EINPROGRESS || e == EALREADY) return answer(k, -1); if (e == EISCONN) k->state = CONNECTED; else k->state = was == CONNECTED ? CONNECTED : FRESH; errno = e; return answer(k, -1); }
static SOCKET take(const Ref& k, sockaddr* a, int* n) {
    socklen_t l = n ? (socklen_t)*n : 0; int f; do f = ::accept4(k->fd, a, n ? &l : nullptr, SOCK_CLOEXEC); while (f < 0 && errno == EINTR); if (f < 0) { answer(k, -1); return INVALID_SOCKET; } if (n) *n = (int)l;
    auto q = std::make_shared<Sock>(f, true); q->state = CONNECTED; return add(q); }
SOCKET accept(SOCKET s, sockaddr* a, int* n) { const Ref k = of(s); return k ? take(k, a, n) : INVALID_SOCKET; }
SOCKET WSAAccept(SOCKET s, sockaddr* a, int* n, LPCONDITIONPROC f, DWORD_PTR more) {
    const Ref k = of(s); if (!k) return INVALID_SOCKET; Ref w; { std::lock_guard g(doors); while (!w && !k->knocking.empty()) { w = k->knocking.front(); k->knocking.pop_front(); if (w->closed) w = nullptr; } if (k->bell && k->knocking.empty()) k->bell->quiet(); }
    if (!w && k->conditional && waited(k->fd, POLLIN, 0) <= 0) { fail(WSAEWOULDBLOCK); return INVALID_SOCKET; } // whoever knocked has gone again: accept() would wait for ever
    auto let = [&](sockaddr_in who) { WSABUF b{ sizeof who, (char*)&who }; return !f || f(&b, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, more) == CF_ACCEPT; };
    auto no = [&](int e) { if (w) { std::lock_guard g(doors); settled(*w, WSAECONNREFUSED); } fail(e); return INVALID_SOCKET; };
    if (w) { // now it may really connect
        sockaddr_in who{}; socklen_t l = sizeof who; ::getsockname(w->fd, (sockaddr*)&who, &l); if (!who.sin_addr.s_addr) who.sin_addr.s_addr = htonl(INADDR_LOOPBACK); if (!let(who)) return no(WSAECONNREFUSED);
        if (::connect(w->fd, (const sockaddr*)&w->to, sizeof w->to) && errno != EINPROGRESS) return no(wsa(errno)); if (waited(w->fd, POLLOUT, 2000) <= 0) return no(WSAETIMEDOUT); int e = 0; l = sizeof e; ::getsockopt(w->fd, SOL_SOCKET, SO_ERROR, &e, &l); if (e) return no(wsa(e));
        l = sizeof who; ::getsockname(w->fd, (sockaddr*)&who, &l); }
    for (int i = 0; i < 20; i++) { // another program may have come in between
        if (w && waited(k->fd, POLLIN, 2000) <= 0) return no(WSAETIMEDOUT); sockaddr_in h{}; int l = sizeof h; const SOCKET r = take(k, (sockaddr*)&h, &l); if (r == INVALID_SOCKET) return w ? no(WSAGetLastError()) : INVALID_SOCKET;
        if (!let(h)) { closesocket(r); if (w) continue; fail(WSAECONNREFUSED); return INVALID_SOCKET; }
        if (a && n) { memcpy(a, &h, std::min((size_t)*n, sizeof h)); *n = l; } if (w) { std::lock_guard g(doors); settled(*w, 0); } return r; }
    return no(WSAECONNREFUSED); }
int shutdown(SOCKET s, int how) { const Ref k = of(s); return k ? answer(k, ::shutdown(k->fd, how)) : -1; }

// ---- data. What a closed port answers to a datagram comes back as an error of the next call: every socket here has that turned off on Windows (SIO_UDP_CONNRESET), so it is passed over
static int put(SOCKET s, const char* b, int n, int flags, const sockaddr* to, int tn) {
    const Ref k = of(s); if (!k) return -1; ssize_t r; int again = 0; do r = ::sendto(k->fd, (const void*)b, (size_t)n, flags | MSG_NOSIGNAL, to, (socklen_t)tn); while (r < 0 && (errno == EINTR || (!k->tcp && errno == ECONNREFUSED && again++ < 4)));
    if (r < 0 && errno == EAGAIN && !k->nb && !(flags & MSG_DONTWAIT)) return fail(WSAETIMEDOUT); return answer(k, r); }
int send(SOCKET s, const char* b, int n, int flags) { return put(s, b, n, flags, nullptr, 0); } int sendto(SOCKET s, const char* b, int n, int flags, const sockaddr* to, int tn) { return put(s, b, n, flags, to, tn); }
int recvfrom(SOCKET s, char* b, int n, int flags, sockaddr* from, int* fn) {
    const Ref k = of(s); if (!k) return -1; iovec v{ b, (size_t)n }; msghdr m{}; ssize_t r;
    do { m = {}; m.msg_iov = &v; m.msg_iovlen = 1; m.msg_name = from; m.msg_namelen = from && fn ? (socklen_t)*fn : 0; r = ::recvmsg(k->fd, &m, flags); } while (r < 0 && (errno == EINTR || (!k->tcp && errno == ECONNREFUSED)) && !k->closed);
    if (r >= 0 && k->closed) return fail(WSAENOTSOCK); if (r < 0) { if (errno == EAGAIN && !k->nb && !(flags & MSG_DONTWAIT)) return fail(WSAETIMEDOUT); return answer(k, r); }
    if (from && fn) *fn = (int)m.msg_namelen; if (!k->tcp && m.msg_flags & MSG_TRUNC) return fail(WSAEMSGSIZE); return (int)r; }
int recv(SOCKET s, char* b, int n, int flags) { return recvfrom(s, b, n, flags, nullptr, nullptr); }

// ---- options
int getsockname(SOCKET s, sockaddr* a, int* n) { const Ref k = of(s); if (!k) return -1; socklen_t l = (socklen_t)*n; const int r = ::getsockname(k->fd, a, &l); *n = (int)l; return answer(k, r); }
int getpeername(SOCKET s, sockaddr* a, int* n) { const Ref k = of(s); if (!k) return -1; socklen_t l = (socklen_t)*n; const int r = ::getpeername(k->fd, a, &l); *n = (int)l; return answer(k, r); }
int getsockopt(SOCKET s, int level, int name, char* v, int* n) {
    const Ref k = of(s); if (!k) return -1; socklen_t l = (socklen_t)*n;
    if (level == SOL_SOCKET && name == SO_ERROR) { int e = k->error.exchange(0); if (!e) { l = sizeof e; if (::getsockopt(k->fd, level, name, &e, &l)) return answer(k, -1); e = wsa(e); } memcpy(v, &e, 4); *n = 4; return 0; }
    if (level == SOL_SOCKET && (name == SO_RCVTIMEO || name == SO_SNDTIMEO)) { timeval t{}; l = sizeof t; if (::getsockopt(k->fd, level, name, &t, &l)) return answer(k, -1); const DWORD ms = (DWORD)(t.tv_sec * 1000 + t.tv_usec / 1000); memcpy(v, &ms, 4); *n = 4; return 0; }
    const int r = ::getsockopt(k->fd, level, name, v, &l); *n = (int)l; return answer(k, r); }
int setsockopt(SOCKET s, int level, int name, const char* v, int n) {
    const Ref k = of(s); if (!k) return -1; DWORD d = 0; if (n >= 4) memcpy(&d, v, 4);
    if (level == SOL_SOCKET && name == SO_CONDITIONAL_ACCEPT) { std::lock_guard g(doors); k->conditional = d != 0; if (d && !k->bell) k->bell = std::make_unique<Bell>(); return 0; }
    if (level == SOL_SOCKET && (name == SO_RCVTIMEO || name == SO_SNDTIMEO)) { const timeval t{ (time_t)(d / 1000), (suseconds_t)(d % 1000 * 1000) }; return answer(k, ::setsockopt(k->fd, level, name, &t, sizeof t)); }
    if (level == IPPROTO_TCP && name == TCP_MAXRT) { const unsigned ms = d * 1000; return answer(k, ::setsockopt(k->fd, IPPROTO_TCP, TCP_USER_TIMEOUT, &ms, sizeof ms)); }
    return answer(k, ::setsockopt(k->fd, level, name, (const void*)v, (socklen_t)n)); }
int ioctlsocket(SOCKET s, long what, u_long* v) {
    const Ref k = of(s); if (!k) return -1; if (what == (long)FIONREAD) { int n = 0; const int r = ::ioctl(k->fd, FIONREAD, &n); *v = (u_long)n; return answer(k, r); } if (what != (long)FIONBIO) return fail(WSAEINVAL);
    const int f = fcntl(k->fd, F_GETFL); if (f < 0 || fcntl(k->fd, F_SETFL, *v ? f | O_NONBLOCK : f & ~O_NONBLOCK)) return answer(k, -1); k->nb = *v != 0; return 0; }
int WSAIoctl(SOCKET s, DWORD what, void* in, DWORD n, void*, DWORD, DWORD* got, void*, void*) {
    const Ref k = of(s); if (!k) return -1; if (got) *got = 0; if (what == _WSAIOW(IOC_VENDOR, 12)) return 0;
    if (what == _WSAIOW(IOC_VENDOR, 17) && n >= 4) { const int tries = ((const uint8_t*)in)[2]; return answer(k, ::setsockopt(k->fd, IPPROTO_TCP, TCP_SYNCNT, &tries, sizeof tries)); } return fail(WSAEINVAL); } // the first after 1 s, then twice as long each time, on both systems

// ---- waiting. Windows shows a connection that failed only as an exception, and a TCP socket without a connection never
int select(int, ws_fd_set* r, ws_fd_set* w, ws_fd_set* x, const timeval* t) {
    struct Look { SOCKET s; Ref k; bool in[3], out[3]; }; std::vector<Look> all; ws_fd_set* const sets[3] = { r, w, x };
    for (int i = 0; i < 3; i++) if (sets[i]) for (u_int j = 0; j < sets[i]->fd_count; j++) { const SOCKET s = sets[i]->fd_array[j]; auto at = std::find_if(all.begin(), all.end(), [&](const Look& l) { return l.s == s; }); if (at == all.end()) { Ref k = of(s); if (!k) return -1; all.push_back({ s, k, {}, {} }); at = all.end() - 1; } at->in[i] = true; }
    if (all.empty()) return fail(WSAEINVAL); timespec now; auto ms = [&] { clock_gettime(CLOCK_MONOTONIC, &now); return now.tv_sec * 1000ll + now.tv_nsec / 1000000; }; const long long until = t ? ms() + t->tv_sec * 1000ll + (t->tv_usec + 999) / 1000 : 0; int found = 0; std::vector<pollfd> p; std::vector<size_t> whose; std::vector<char> deaf(all.size());
    for (bool last = false;;) {
        p.clear(); whose.clear(); bool fresh = false; for (size_t i = 0; i < all.size(); i++) { Look& l = all[i]; Sock& k = *l.k; const int st = k.state; auto ask = [&](int fd, short e) { p.push_back({ fd, e, 0 }); whose.push_back(i); };
            if (k.closed) { for (int o = 0; o < 3; o++) { l.out[o] = l.in[o]; found += l.out[o]; } } else if (k.tcp && st == FAILED) { l.out[2] = l.in[2]; found += l.out[2]; fresh = true; /* nothing more comes from it, only closing it ends the wait */ } else if (k.tcp && st == KNOCKS) ask(k.bell->fd, POLLIN); else if (k.tcp && st == CONNECTING) ask(k.fd, POLLOUT); else if (k.tcp && st == FRESH) fresh = true; // another thread may connect it meanwhile
            else if (deaf[i]) fresh = true; else { ask(k.fd, (short)((l.in[0] ? POLLIN : 0) | (l.in[1] ? POLLOUT : 0) | (l.in[2] ? POLLPRI : 0))); if (st == LISTENS && k.conditional) ask(k.bell->fd, POLLIN); } }
        const long long left = found ? 0 : t ? std::max(0ll, until - ms()) : -1; last = t && !left; int n = poll(p.data(), p.size(), fresh && (left < 0 || left > 100) ? 100 : left > 1000000 ? 1000000 : (int)left); if (n < 0 && errno != EINTR) return fail(wsa(errno));
        if (n > 0) for (size_t j = 0; j < p.size(); j++) if (const short e = p[j].revents) { Look& l = all[whose[j]]; Sock& k = *l.k; const int st = k.state; auto on = [&](int i) { if (l.in[i] && !l.out[i]) { l.out[i] = true; found++; } };
            if (k.bell && p[j].fd == k.bell->fd) { if (st == LISTENS) on(0); else if (st == CONNECTED) on(1); else if (st == FAILED) on(2); if (st != LISTENS && st != KNOCKS && !found) k.bell->quiet(); continue; }
            if (k.tcp && st == CONNECTING) { int why = 0; socklen_t s = sizeof why; ::getsockopt(k.fd, SOL_SOCKET, SO_ERROR, &why, &s); if (why) { k.error = wsa(why); k.state = FAILED; on(2); } else if (e & (POLLERR | POLLNVAL)) { k.state = FAILED; on(2); } else if (e & POLLOUT) { k.state = CONNECTED; on(1); } continue; }
            if (!k.tcp && e & POLLERR && !(e & (POLLIN | POLLHUP))) { int why; socklen_t s = sizeof why; ::getsockopt(k.fd, SOL_SOCKET, SO_ERROR, &why, &s); if (e & POLLOUT) on(1); continue; }
            if (e & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) on(0); if (e & (POLLOUT | POLLHUP | POLLERR | POLLNVAL)) on(1); if (e & POLLPRI) on(2); if (!l.out[0] && !l.out[1] && !l.out[2]) deaf[whose[j]] = 1; }
        if (found || last) break; }
    for (int i = 0; i < 3; i++) if (sets[i]) { sets[i]->fd_count = 0; for (const Look& l : all) if (l.out[i]) sets[i]->fd_array[sets[i]->fd_count++] = l.s; } return found; }
