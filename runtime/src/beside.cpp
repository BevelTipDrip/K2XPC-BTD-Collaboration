// The second thread of geometry (elf08) and, since build 143, of the particle manager (wws03): the two never run at the same time. Since build 148 there is a third one, for geometry only, with 16 processors or more. Every frame waits for that program, 2.2 to 4.6 ms in a fight, nine tenths of it one long loop on one thread. spu_native.h (Halves) cuts the loop in two; here is the thread for the first half.
// It must be there at once, so it is woken when geometry starts and stays awake: the loop begins 0.15 to 0.25 ms later. Like geometry it has a core to itself while it works (room.cpp), and with that the two take as much of the
// processor as one did before, for half as long. Where the list is cut follows from how long the halves took in the frames before. KZ_HALVES=0: all on one thread, as before; 2: geometry on two at most.
#include "beside.h"
#include "diag.h"
#include "gcm.h"
#include "cpus.h"
#include "room.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <thread>
using namespace kz;
namespace {
enum : u32 { REST, WARM, WORK, DONE };
struct Other : SpuBeside { SpuThread* t = nullptr; std::atomic<u32> state{ REST }; std::atomic<bool> asleep{ false }, taken{ false }; u32 (*work)(SpuContext&, u8*, u32) = nullptr; u64 from = 0, took = 0, idle = 0; int kind = 0; } others[2];
struct Kind { const char* what, * things, * mark[2]; u32 share = 512, three[2] = { 341, 341 }; std::atomic<u64> runs{ 0 }, first_ns{ 0 }, own_ns{ 0 }, wait_ns{ 0 }, listed{ 0 }, whole{ 0 }, filled{ 0 }, fullest{ 0 }, middle_ns{ 0 }, runs3{ 0 }; } kinds[2] = { { "geometry", "things to draw", { "elf08b", "elf08c" } }, { "particles", "systems", { "wws03b", "wws03c" } } }; // whole: runs that were not cut
void tell(Other& o, u32 s) { o.state.store(s); if (o.asleep.load()) WakeByAddressSingle(&o.state); }
void other_main(Other& o) {
    const int n = (int)(&o - others); SetThreadDescription(GetCurrentThread(), n ? L"geometry 3" : L"geometry 2"); thread_critical(); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); ULONG guard = 0x8000; SetThreadStackGuarantee(&guard); Seat* const seat = room_join(true); spu_bind(o.t);
    for (;;) {
        u32 s = o.state.load(std::memory_order_acquire);
        if (s == WARM || s == WORK) {
            const RoomHold room(seat, 3 + n); const u64 since = gcm_time_ns(); while ((s = o.state.load(std::memory_order_acquire)) == WARM && gcm_time_ns() - since < 2000000) for (int i = 0; i < 4; i++) _mm_pause();
            if (s == WORK) { const u64 t0 = gcm_time_ns(); _mm_setcsr(kSpuMxcsr); o.work(*o.c, o.ls, 0); o.took = gcm_time_ns() - t0; timeline(kinds[o.kind].mark[n], GetCurrentProcessorNumber() << 16, (u32)o.took); o.state.store(DONE, std::memory_order_release); continue; }
        }
        o.asleep = true; if (o.state.load() == s) WaitOnAddress(&o.state, &s, 4, INFINITE); o.asleep = false;
    }
}
void start(SpuBeside& b, u32 (*work)(SpuContext&, u8*, u32)) { Other& o = static_cast<Other&>(b); o.work = work; o.idle = 0; o.from = gcm_time_ns(); tell(o, WORK); }
void until_done(Other& o) { while (o.state.load(std::memory_order_acquire) != DONE) _mm_pause(); }
void peek(SpuBeside& b) { Other& o = static_cast<Other&>(b); const u64 t = gcm_time_ns(); until_done(o); o.idle += gcm_time_ns() - t; }
void wait(SpuBeside& b) { // for all that have begun
    Other& o = static_cast<Other&>(b), * d = static_cast<Other*>(o.next); if (d && d->state.load(std::memory_order_relaxed) == WARM) d = nullptr; Kind& k = kinds[o.kind];
    const u64 t = gcm_time_ns(), own = t - (d ? d : &o)->from - o.idle; until_done(o); if (d) until_done(*d);
    // all parts should take the same time: a quarter of the way there with each frame
    if (d) { const double r[3] = { k.three[0] / (double)std::max<u64>(o.took, 1), k.three[1] / (double)std::max<u64>(d->took, 1), (1024. - k.three[0] - k.three[1]) / (double)std::max<u64>(own, 1) }; for (int i = 0; i < 2; i++) k.three[i] = (u32)std::clamp(k.three[i] + (1024 * r[i] / (r[0] + r[1] + r[2]) - k.three[i]) / 4 + .5, 128., 448.); }
    else { const s64 e = (s64)own - (s64)o.took, all = (s64)(own + o.took); k.share = (u32)std::clamp<s64>((s64)k.share + e * 256 / std::max<s64>(all, 1), 128, 896); }
    if (KZ_WATCHES) { k.runs++; k.first_ns += o.took; if (d) k.middle_ns += d->took, k.runs3++; k.own_ns += own; k.wait_ns += gcm_time_ns() - t + o.idle; k.listed += o.items; }
}
void ready(Other& o, SpuThread& t, int kind) {
    if (!o.t) { o.t = spu_new(&o == others ? "geometry 2" : "geometry 3"); o.c = &o.t->c; o.ls = o.t->ls; o.start = start; o.wait = wait; o.peek = peek; o.items = o.cut = 0; o.full = ~0u; /* unknown: the first run is whole */ std::thread(other_main, std::ref(o)).detach(); }
    o.kind = kind; o.away = false; o.next = nullptr; SpuThread& n = *o.t; spu_reset(n); n.name = t.name; n.id = t.id; n.owner = t.owner; n.ext = t.ext; n.stop = t.stop; n.event = t.event; n.line_stored = t.line_stored; n.watch_line = t.watch_line; n.wrote = nullptr;
}
}
Second::Second(SpuThread& t, int wanted) : on(t) {
    static const int most = [] { const char* e = getenv("KZ_HALVES"); const int n = std::min(e ? atoi(e) : 3, cpu_count() >= 16 ? 3 : cpu_count() >= 12 ? 2 : 0); kz_log("geometry on %d threads, particles on %d", std::max(n, 1), n > 1 ? 2 : 1); return n; }();
    Other& o = others[0], & d = others[1]; if (most < 2 || !wanted || !t.c.mem || o.taken.exchange(true)) return; mine = true; const Kind& k = kinds[wanted - 1]; ready(o, t, wanted - 1); o.share = k.share;
    if (wanted == 1 && most > 2 && !d.taken.exchange(true)) { ready(d, t, 0); o.next = &d; o.share = k.three[0]; d.share = k.three[1]; tell(d, WARM); }
    t.c.beside = &o; tell(o, WARM);
}
Second::~Second() {
    if (!mine) return; Other& o = others[0], & d = others[1]; Kind& k = kinds[o.kind]; if (KZ_WATCHES && o.kind == 1) { k.filled += o.full >> 10; if (o.full >> 10 > k.fullest) k.fullest = o.full >> 10; } if (KZ_WATCHES && o.state.load() != DONE) k.whole++;
    on.c.beside = nullptr; if (o.next) { o.next = nullptr; d.state.store(REST, std::memory_order_release); d.taken = false; } o.state.store(REST, std::memory_order_release); o.taken = false;
}
void second_log() {
    for (Kind& k : kinds) if (const u64 n = k.runs.exchange(0), all = k.whole.exchange(0), n3 = k.runs3.exchange(0); n + all) { const double ms = 1e6 * (double)std::max<u64>(n, 1);
        kz_log("%s: on three threads %llu times, on two %llu, on one %llu, %.0f %s: the first part %.2f ms, the last %.2f, one between %.2f, then %.2f ms of waiting; cut at %.0f %% or %.0f and %.0f %%", k.what, (unsigned long long)n3, (unsigned long long)(n - n3), (unsigned long long)all, (double)k.listed.exchange(0) / (double)std::max<u64>(n, 1), k.things,
            k.first_ns.exchange(0) / ms, k.own_ns.exchange(0) / ms, k.middle_ns.exchange(0) / (1e6 * (double)std::max<u64>(n3, 1)), k.wait_ns.exchange(0) / ms, k.share / 10.24, k.three[0] / 10.24, (k.three[0] + k.three[1]) / 10.24);
        if (&k == &kinds[1]) kz_log("particles: %.0f of 2048 KB of their buffer taken on average, %llu at most", (double)k.filled.exchange(0) / (double)(n + all), (unsigned long long)k.fullest.exchange(0)); }
}
