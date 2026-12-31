// Visible surfaces (elf13) and geometry (elf08) run one after the other, and the whole frame waits for them. Two threads share a core, and Windows often leaves a job beside them though other cores have nothing to do
// (6 to 7 threads work at a time, on 8 cores). Timelines of 24 December, the same scene: elf08 takes 2.25 to 2.3 ms with a core to itself, 3.4 to 3.9 beside a job; elf13 0.9 against 1.1 to 1.5.
// So is the particle manager (wws03, 1.1 to 2.2 ms), a job: it hands out the particle work, and the next frame began 0.1 to 0.4 ms after its end in each of 24 frames.
// Whoever has room must also come before the others (THREAD_PRIORITY_HIGHEST): bound to one processor, it has nowhere to go when Windows gives that to somebody else. In build 71 the particle manager had the usual
// priority, and 20 times in ten minutes it stood still for 32 ms, one time slice, behind a worker that waited for work.
// A core kept free for them all the time gained nothing (builds 56 to 60): the others missed it. So here nobody has a core of his own. While one of the two runs, whoever works on the other half of its core is sent to the
// remaining ones, and goes where he likes again with his next job. KZ_ROOM=0: Windows decides, as before.
#include "room.h"
#include "cpus.h"
#include "gcm.h"
#include <algorithm>
#include <cstdlib>
#include <vector>
// The queue thread: in 4 of 7 slow frames recorded on 24 December (build 72) it had no pause at all, 6.2 to 6.3 ms of work, and its work was the length of the frame. So it has a core of its own, all the time, that neither job
// workers nor the main thread nor the recorder go to: 6 to 7 threads work at a time, and there are 7 more cores. Builds 56 to 60 gained nothing by that, but then the frame waited for other things. KZ_QUEUE_CORE=0: without.
std::atomic<bool> room_on{ true }, queue_core{ [] { const char* e = getenv("KZ_QUEUE_CORE");
#ifdef _WIN32
    return !e || *e != '0'; }() };
#else
    return e && *e != '0'; }() }; // on four cores it cost 1.7 % (build 13)
#endif
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
struct Seat { HANDLE h = nullptr; bool always = false, queue = false, apart = false; /* apart: queue_core as this thread last saw it */ std::atomic<u32> cpu{ ~0u }; std::atomic<bool> away{ false }; };
namespace {
constexpr u32 NOBODY = ~0u, SEATS = 64; Seat* seats[SEATS]; std::atomic<u32> count{ 0 }, first[3] = { NOBODY, NOBODY, NOBODY }; std::atomic<Seat*> holder[3]; // first: the processor of the one who has room, and those of the second and third thread of geometry (beside.cpp)
bool holds(const Seat* s, u32 but) { for (u32 i = 0; i < 3; i++) if (i != but && holder[i].load() == s) return true; return false; }
struct Cores { DWORD_PTR all = 0, core[64] = {}, queue = 0; /* the core for the queue thread */ bool ok = false; };
// Two threads to each of at least six cores, all of them for the game, and one third-level cache for all of them: else everything stays with Windows. With two such caches (Ryzen 3000, 5900X, 7950X3D) the last core may be far from
// all that the queue thread works with, and nobody has measured that. With six or seven cores the queue thread gets none of its own: beside geometry's two that left three for all the others.
const Cores& cores() {
    static const Cores c = [] { Cores r; DWORD_PTR sys = 0; if (const char* e = getenv("KZ_ROOM"); e && *e == '0') return r; if (!GetProcessAffinityMask(GetCurrentProcess(), &r.all, &sys) || r.all != sys || cpu_count() < 12) return r;
        DWORD n = 0; GetLogicalProcessorInformation(nullptr, &n); std::vector<SYSTEM_LOGICAL_PROCESSOR_INFORMATION> v(n / sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION) + 1); n = (DWORD)(v.size() * sizeof v[0]); if (!GetLogicalProcessorInformation(v.data(), &n)) return r;
        u32 k = 0, l3 = 0; bool two = true; for (size_t i = 0; i < n / sizeof v[0]; i++) if (v[i].Relationship == RelationCache && v[i].Cache.Level == 3) l3++; else if (v[i].Relationship == RelationProcessorCore) { const DWORD_PTR m = v[i].ProcessorMask; two &= __popcnt64(m) == 2; k++; r.queue = m; for (u32 b = 0; b < 64; b++) if (m >> b & 1) r.core[b] = m; }
        r.ok = two && k >= 6 && l3 <= 1; if (k < 8 && !getenv("KZ_QUEUE_CORE")) queue_core = false; kz_log("room: %u cores, %u third-level caches%s", k, l3, !r.ok ? ", left to Windows" : queue_core ? ": visible surfaces and geometry have one to themselves while they run, the queue thread the last one" : ": visible surfaces and geometry have one to themselves while they run"); return r; }(); return c;
}
DWORD_PTR where(const Cores& c, const Seat* s) { return !queue_core.load(std::memory_order_relaxed) ? c.all : s->queue ? c.queue : c.all & ~c.queue; } // where a thread may go when nobody else needs room
DWORD_PTR taken(const Cores& c) { DWORD_PTR m = 0; for (auto& f : first) if (const u32 at = f.load(std::memory_order_acquire); at != NOBODY) m |= c.core[at]; return m; } // the cores of those who have room
}
Seat* room_join(bool always, int queue) { auto* s = new Seat; s->queue = queue == 1; s->h = OpenThread(THREAD_SET_INFORMATION | THREAD_QUERY_INFORMATION, FALSE, GetCurrentThreadId()); s->always = always; if (const Cores& c = cores(); always && c.ok && s->h) SetThreadAffinityMask(s->h, where(c, s)); if (const u32 i = count.fetch_add(1); s->h && i < SEATS) std::atomic_ref<Seat*>(seats[i]).store(s, std::memory_order_release); return s; }
void room_job(Seat* s) {
    const Cores& c = cores(); if (!c.ok || !s->h) return; const DWORD_PTR no = taken(c); u32 at = GetCurrentProcessorNumber(); if (at > 63) return;
    if (const bool q = queue_core.load(std::memory_order_relaxed); q != s->apart) s->apart = q, s->away = true;
    if (no) { if (no >> at & 1) { SetThreadAffinityMask(s->h, where(c, s) & ~no); s->away = true; at = GetCurrentProcessorNumber(); } }
    else if (s->away.load(std::memory_order_relaxed) && s->away.exchange(false)) SetThreadAffinityMask(s->h, where(c, s)), at = GetCurrentProcessorNumber();
    s->cpu.store(at, std::memory_order_release);
}
void room_rest(Seat* s) { s->cpu.store(NOBODY, std::memory_order_relaxed); }
RoomHold::RoomHold(Seat* s, int wanted) : lane(wanted > 2 ? wanted - 2 : 0), seat(s) {
    const Cores& c = cores(); if (!wanted || !c.ok || !s->h || !room_on.load(std::memory_order_relaxed)) return; if (const bool q = queue_core.load(std::memory_order_relaxed); q != s->apart) s->apart = q, s->away = true; if (s->away.exchange(false)) SetThreadAffinityMask(s->h, where(c, s));
    at = GetCurrentProcessorNumber(); u32 none = NOBODY; if (at > 63) return; if (lane) if (const DWORD_PTR no = taken(c); no >> at & 1) { SetThreadAffinityMask(s->h, where(c, s) & ~no); at = GetCurrentProcessorNumber(); if (at > 63) return; } /* two of the three woke on the same core */ if (wanted >= 2) first[lane] = at; else if (!first[0].compare_exchange_strong(none, at)) return; held = true; s->cpu.store(at, std::memory_order_release); SetThreadAffinityMask(s->h, (DWORD_PTR)1 << at); // it stays where it is
    if (Seat* old = holder[lane].exchange(s); old && old != s) { SetThreadAffinityMask(old->h, where(c, old) & ~taken(c)); old->away = true; } // whoever had room before may go on anywhere but here
    u32 sent = 0; for (u32 i = 0; i < std::min(count.load(), SEATS); i++) { Seat* o = std::atomic_ref<Seat*>(seats[i]).load(std::memory_order_acquire); if (!o || o == s || holds(o, lane) || (o->queue && !(where(c, o) & ~c.core[at]))) continue; const u32 p = o->cpu.load(std::memory_order_acquire); if (!o->always && (p > 63 || !(c.core[at] >> p & 1))) continue;
        SetThreadAffinityMask(o->h, where(c, o) & ~taken(c)); if (!o->always) o->away = true, sent++; }
    timeline("room", at, sent);
}
RoomHold::~RoomHold() {
    if (!held) return; const Cores& c = cores(); Seat* me = seat; holder[lane].compare_exchange_strong(me, nullptr); u32 mine = at; const bool over = first[lane].compare_exchange_strong(mine, NOBODY); SetThreadAffinityMask(seat->h, where(c, seat) & ~taken(c)); if (taken(c)) seat->away = true; if (!over) return; // geometry has taken over
    for (u32 i = 0; i < std::min<u32>(count.load(), SEATS); i++) if (Seat* o = std::atomic_ref<Seat*>(seats[i]).load(std::memory_order_acquire); o && (o->always || o->away.load()) && !holds(o, lane)) for (DWORD_PTR no = taken(c);;) { if (!o->always) o->away = no != 0; SetThreadAffinityMask(o->h, where(c, o) & ~no); if (const DWORD_PTR now = taken(c); now == no) break; else no = now; } // again: the three of geometry end at nearly the same time
    // The workers too, since build 153. Until then they came back with their next job. But a step of the physics that began while geometry had three cores put six threads on the other four, and whoever had been sent there had no
    // processor any more and could not go to those that stood idle 0.3 ms later: jobs of 0.2 ms took 3 to 13, and one of the physics' tasks among them held up the five others. Of 48 steps that began beside geometry 25 hung, of 54 others one.
}
#else
// Linux, for handhelds: four cores, two threads each. There geometry took 6 ms of a 20 ms frame (logs of Deck builds 7 to 10; 2.3 on the recording PC), with a job beside it nearly always. The same as above, but
// whoever has room is bound to his core, not to one processor of it, for no thread can be raised above the others. Compared on the handheld in turns of 3 s (build 12): geometry 3.8 ms against 5.2, the frame 6.4 % shorter, in 14
// of 17 pairs. With queue_core the queue thread and the recorder share a core of their own: slower in 16 of 29 pairs, by 14 % in the heaviest fights, so it is off (KZ_QUEUE_CORE=1). KZ_ROOM=0: without, 1: also where a core has one thread (tests)
#include <cstdio>
#include <cstring>
#include <sched.h>
#include <string>
#include <sys/syscall.h>
#include <unistd.h>
struct Seat { pid_t h = 0; bool always = false, apart = false /* queue_core as it last saw it */; int queue = 0; std::atomic<u32> cpu{ ~0u }; std::atomic<bool> away{ false }; };
namespace {
constexpr u32 NOBODY = ~0u, SEATS = 64; Seat* seats[SEATS]; std::atomic<u32> count{ 0 }, first{ NOBODY }; std::atomic<Seat*> holder{ nullptr };
struct Cores { u64 all = 0, core[64] = {}, queue = 0; bool ok = false; };
const Cores& cores() {
    static const Cores c = [] { Cores r; const char* e = getenv("KZ_ROOM"); if (e && *e == '0') return r; cpu_set_t set; CPU_ZERO(&set); if (sched_getaffinity(0, sizeof set, &set)) return r; for (u32 i = 0; i < 64; i++) if (CPU_ISSET(i, &set)) r.all |= 1ull << i;
        u32 k = 0; bool two = true; for (u32 i = 0; i < 64; i++) if (r.all >> i & 1) { char l[64]{}; if (FILE* f = fopen(("/sys/devices/system/cpu/cpu" + std::to_string(i) + "/topology/thread_siblings_list").c_str(), "r")) { if (!fgets(l, sizeof l, f)) l[0] = 0; fclose(f); }
            u64 m = 0; for (char* s = l; *s >= '0' && *s <= '9';) { u32 a = (u32)strtoul(s, &s, 10), b = a; if (*s == '-') b = (u32)strtoul(s + 1, &s, 10); for (; a <= b && a < 64; a++) m |= 1ull << a; if (*s == ',') s++; }
            if (e && *e == '1') m = 1ull << i; else two &= __builtin_popcountll(m) == 2 && !(m & ~r.all); r.core[i] = r.queue = m; k += m && (u32)__builtin_ctzll(m) == i; }
        r.ok = two && k >= (e && *e == '1' ? 2u : 4u); kz_log("room: %u cores%s", k, r.ok ? ": geometry, visible surfaces and the particle manager have one to themselves while they run" : ", left to the system"); return r; }(); return c;
}
u64 where(const Cores& c, const Seat* s) { return !queue_core.load(std::memory_order_relaxed) ? c.all : s->queue ? c.queue : c.all & ~c.queue; }
void bind(const Seat* s, u64 mask) { cpu_set_t set; CPU_ZERO(&set); for (u32 i = 0; i < 64; i++) if (mask >> i & 1) CPU_SET(i, &set); sched_setaffinity(s->h, sizeof set, &set); }
}
Seat* room_join(bool always, int queue) { auto* s = new Seat; s->h = (pid_t)syscall(SYS_gettid); s->always = always; s->queue = queue; cores(); if (const u32 i = count.fetch_add(1); i < SEATS) std::atomic_ref<Seat*>(seats[i]).store(s, std::memory_order_release); return s; }
void room_job(Seat* s) {
    const Cores& c = cores(); if (!c.ok) return; const u32 f = first.load(std::memory_order_acquire); u32 at = (u32)sched_getcpu(); if (at > 63) return;
    if (const bool q = queue_core.load(std::memory_order_relaxed); q != s->apart) s->apart = q, s->away = true;
    if (f != NOBODY) { if (const u64 may = where(c, s) & ~c.core[f]; !(may >> at & 1)) { bind(s, may); s->away = true; at = (u32)sched_getcpu(); } }
    else if (s->away.load(std::memory_order_relaxed) && s->away.exchange(false)) bind(s, where(c, s)), at = (u32)sched_getcpu();
    s->cpu.store(at, std::memory_order_release);
}
void room_rest(Seat* s) { s->cpu.store(NOBODY, std::memory_order_relaxed); }
RoomHold::RoomHold(Seat* s, int wanted) : lane(0), seat(s) { // geometry on more than one thread (3, 4) is for twelve processors and more
    const Cores& c = cores(); if (!wanted || !c.ok || !room_on.load(std::memory_order_relaxed)) return; if (const bool q = queue_core.load(std::memory_order_relaxed); q != s->apart) s->apart = q, s->away = true; if (s->away.exchange(false)) bind(s, where(c, s));
    at = (u32)sched_getcpu(); u32 none = NOBODY; if (at > 63) return; if (wanted == 2) first = at; else if (!first.compare_exchange_strong(none, at)) return; held = true; s->cpu.store(at, std::memory_order_release); bind(s, c.core[at]);
    if (Seat* old = holder.exchange(s); old && old != s) { bind(old, where(c, old) & ~c.core[at]); old->away = true; } // whoever had room before may go on anywhere but here
    u32 sent = 0; for (u32 i = 0; i < std::min(count.load(), SEATS); i++) { Seat* o = std::atomic_ref<Seat*>(seats[i]).load(std::memory_order_acquire); if (!o || o == s || !(where(c, o) & ~c.core[at])) continue; const u32 p = o->cpu.load(std::memory_order_acquire); if (!o->always && (p > 63 || !(c.core[at] >> p & 1))) continue;
        bind(o, where(c, o) & ~c.core[at]); if (!o->always) o->away = true, sent++; }
    timeline("room", at, sent);
}
RoomHold::~RoomHold() {
    if (!held) return; const Cores& c = cores(); Seat* me = seat; holder.compare_exchange_strong(me, nullptr); bind(seat, where(c, seat)); u32 mine = at; if (!first.compare_exchange_strong(mine, NOBODY)) return; // geometry has taken over
    for (u32 i = 0; i < std::min<u32>(count.load(), SEATS); i++) if (Seat* o = std::atomic_ref<Seat*>(seats[i]).load(std::memory_order_acquire); o && o != seat && (o->always || o->away.load())) // whoever was sent away too, not only with his next job (build 153)
        for (u32 f = first.load(std::memory_order_acquire);;) { if (holder.load() == o) break; if (!o->always) o->away = f != NOBODY; const u64 all = where(c, o), may = f != NOBODY && all & ~c.core[f] ? all & ~c.core[f] : all; bind(o, may); if (const u32 now = first.load(std::memory_order_acquire); now == f) break; else f = now; }
}
#endif
