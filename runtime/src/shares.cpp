// Lists of rays that several threads go through together (spu_native.h, Rays). The main thread waits for all of a frame's jobs before it goes on. The engine's ray tests (wws04) are jobs of 0.1 to 0.3 ms, but now and then there is one of
// 1.7 to 3.2 ms, and in the slowest frames of a fight (log of build 147) it waited for that single one: geometry was done 2.0 ms after the flip, the job 0.9 ms later, and by then all other workers of its kind slept. In a physics step
// it is the casts (elf04): one task had a list of 40 to 90, 0.65 ms in every step, and the five others waited for it, awake. Now those who have nothing to do take items of the list as well: a worker before it goes to sleep, a task of
// the physics where it waits for a line to change (spu.cpp, poll_line). (Build 150 showed that in the physics all six have a list of their own at once, so since build 152 idle job workers come as well.) They work on a copy of the job's local store and context, so nobody writes where another one reads; results go to main memory, each to its own place.
// The copies cost some 10 us on either side: a job asks after 0.12 ms, and has to wake somebody; in the physics, where the others are there already, after 0.01. KZ_SHARES=0: every one by itself, as before.
// The third kind (since build 151) is the physics' collision of one body with hundreds of triangles (elf01; spu_native.h, Triangles): there the job keeps its order, and the others only work results out ahead of it, without changing main memory.
#include "shares.h"
#ifndef _WIN32 // a handheld (Linux) has eight processors, which are all at work, and nobody to come and help: there every one does its own list, as with KZ_SHARES=0
std::atomic<u32> shares_open{ 0 };
Shared::Shared(SpuThread& t, int, const void*, void (*)(void*, u32), void*) : on(t) {}
Shared::~Shared() {}
bool share_help(const void*, SpuThread&, bool (*)(kz::SpuContext& c), const void*, u32, bool) { return false; }
void share_dry(SpuThread& t, u32) { share_halt(t); }
void share_halt(SpuThread&) { kz_fatal(nullptr, "shares.cpp: there are none here"); }
void share_lost() { kz_fatal(nullptr, "shares.cpp: there are none here"); }
void share_log() {}
#else
#include "diag.h"
#include "gcm.h"
#include "cpus.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <csetjmp>
#ifdef __MINGW32__ // compile checks elsewhere
#define KZ_SETJMP(b) _setjmp(b, nullptr)
#else
#define KZ_SETJMP(b) _setjmp(b)
#endif
#include <algorithm>
#include <cstdlib>
#include <cstring>
using namespace kz;
constexpr u32 OPEN = 1u << 31, MOST[4] = { 0, 2, 5, 5 } /* others in one list */; constexpr u64 SOON[4] = { 0, 500000, 40000, 0 } /* ticks: 0.12 ms at 4.2 GHz, 0.01 */;
struct Share : SpuShare {
    std::atomic<u32> state{ 0 }; std::atomic<bool> used{ false }; // state: OPEN, and how many others are in it
    alignas(64) SpuContext c; u8* ls = nullptr; const void* team = nullptr; int kind = 0; void (*ring)(void*, u32) = nullptr; void* who = nullptr; const SpuThread* of = nullptr; u64 from = 0; SpuMemo* own = nullptr;
    u32 left() const { u32 n = 0; for (int i = 0; i < 2; i++) { const u32 at = std::atomic_ref<u32>(const_cast<u32&>(next[i])).load(std::memory_order_relaxed); n += at < items[i] ? items[i] - at : 0; } return n; }
};
namespace {
Share slots[18]; struct Stat { std::atomic<u64> shared{ 0 }, listed{ 0 }, late{ 0 }, rest{ 0 }, joins{ 0 }, took_ns{ 0 }, helped_ns{ 0 }, wait_ns{ 0 }, longest{ 0 }; } stats[4]; std::atomic<u64> given_up{ 0 }, faults{ 0 };
std::atomic<u32> longest_is[5]; std::atomic<u64> own_wait{ 0 }, calls_kept{ 0 }, calls_known{ 0 }; // of the longest list of triangles: its hits, triangles worked out ahead, taken from others, done itself, and us of waiting for one that somebody was at. (Two that end at once may mix; it is for the log)
// Of the others of a SpuMemo: a call that may be broken off, back to here, when it wants to change main memory. The jump goes straight to these registers (Frame = 0: Windows does not walk through the functions in between, there is nothing to clean up).
struct Break { jmp_buf to; }; thread_local Break* breaking;
__declspec(noinline) u32 guard(SpuContext& c, u32 (*go)(void*), void* arg) {
    alignas(64) SpuContext was; memcpy((void*)&was, (const void*)&c, sizeof was); Break b, * const before = breaking; breaking = &b; volatile u32 r = ~0u; const u32 csr = _mm_getcsr();
    if (!KZ_SETJMP(b.to)) { *(u64*)&b.to = 0; r = go(arg); } else { _mm_setcsr(csr); memcpy((void*)&c, (const void*)&was, sizeof was); given_up.fetch_add(1, std::memory_order_relaxed); r = ~0u; }
    breaking = before; return r;
}
void begin_sharing(SpuShare& b, const SpuContext& c, const u8* ls) {
    Share& s = static_cast<Share&>(b); if (!s.ls) s.ls = (u8*)VirtualAlloc(nullptr, kSpuLsSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (s.memo) { for (u32 i = 0; i < s.memo->sectors; i++) memcpy(s.memo->copy + 512 * i, g_mem + s.memo->ea[i], 512); s.memo->list++; }
    memcpy((void*)&s.c, (const void*)&c, sizeof s.c); memcpy(s.ls + s.low, ls + s.low, kSpuLsSize - s.low); s.opened = true; if (KZ_WATCHES) { Stat& z = stats[s.kind]; s.from = gcm_time_ns(); z.shared++; z.listed += s.items[0] + s.items[1]; if (!s.memo) z.late += s.items[1]; z.rest += s.left(); }
    if (KZ_WATCHES && s.memo) timeline("list opens", s.items[0]); s.state.store(OPEN, std::memory_order_release); shares_open++; if (s.ring) s.ring(s.who, 1);
}
void end_sharing(SpuShare& b) {
    Share& s = static_cast<Share&>(b); s.opened = false; shares_open--; if (KZ_WATCHES && s.memo) timeline("list over", s.memo->took, s.memo->mine); if (s.memo) { s.state.fetch_and(~OPEN, std::memory_order_acq_rel); if (KZ_WATCHES) { Stat& z = stats[3]; const u64 all = gcm_time_ns() - s.from; z.took_ns += all; z.late += s.next[0]; const u64 w = s.memo->waited / 4200; own_wait += w; calls_kept += std::min<u32>(s.memo->calls, SpuMemo::CALLS - 1); calls_known += s.memo->known; // rdtsc of a 7800X3D
            u64 l = z.longest.load(); while (all > l && !z.longest.compare_exchange_weak(l, all)); if (all > l) { const u32 is[5] = { s.items[0], s.next[0], s.memo->took, s.memo->mine, (u32)w }; for (int i = 0; i < 5; i++) longest_is[i] = is[i]; } } return; } // nobody has to be waited for
    if (s.state.fetch_and(~OPEN, std::memory_order_acq_rel) == OPEN) { if (KZ_WATCHES) stats[s.kind].took_ns += gcm_time_ns() - s.from; return; }
    const u64 t = KZ_WATCHES ? gcm_time_ns() : 0; while (s.state.load(std::memory_order_acquire)) _mm_pause();
    if (KZ_WATCHES) { Stat& z = stats[s.kind]; const u64 now = gcm_time_ns(), all = now - s.from; z.wait_ns += now - t; z.took_ns += all; u64 l = z.longest.load(); while (all > l && !z.longest.compare_exchange_weak(l, all)); }
}
}
std::atomic<u32> shares_open{ 0 };
Shared::Shared(SpuThread& t, int kind, const void* team, void (*ring)(void*, u32), void* who) : on(t) {
    static const bool off = [] { const char* e = getenv("KZ_SHARES"); return e ? *e == '0' : cpu_count() < 12; }(); if (!kind || off) return;
    for (Share& x : slots) if (!x.used.load(std::memory_order_relaxed) && !x.used.exchange(true)) { s = &x; break; }
    if (!s) return; s->open = begin_sharing; s->close = end_sharing; s->opened = false; s->soon = SOON[kind]; s->kind = kind; s->team = team; s->ring = ring; s->who = who; s->of = &t; s->mem = g_mem; s->inside = (const u32*)&s->state;
    if (kind == 3) { if (!s->own) { s->own = new SpuMemo{}; s->own->item = (SpuMemo::Item*)VirtualAlloc(nullptr, sizeof(SpuMemo::Item) * SpuMemo::ITEMS, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); s->own->copy = (u8*)VirtualAlloc(nullptr, SpuMemo::SECTORS * 512, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); s->own->guard = guard; if (static const bool off = [] { const char* e = getenv("KZ_KNOWN_CALLS"); return e && *e == '0'; }(); !off) s->own->call = (SpuMemo::Call*)VirtualAlloc(nullptr, sizeof(SpuMemo::Call) * SpuMemo::CALLS, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); } s->memo = s->own; } else s->memo = nullptr;
    t.c.share = s;
}
Shared::~Shared() { if (s) { if (s->opened) s->close(*s); while (s->state.load(std::memory_order_acquire)) _mm_pause(); on.c.share = nullptr; s->used.store(false, std::memory_order_release); } }
bool share_help(const void* team, SpuThread& mine, bool (*leave)(SpuContext& c), const void* bell, u32 rung, bool lift) {
    static thread_local bool at_it; if (at_it) return false; // not one inside the other
    static thread_local SpuThread* t; static thread_local u8* kept; static thread_local const Share* last; static thread_local u32 last_list; bool any = false;
    for (Share& s : slots) {
        u32 v = s.state.load(std::memory_order_acquire); bool in = false; while (v & OPEN && s.team == team && (v & ~OPEN) < MOST[s.kind] && s.left() && !(s.memo && last == &s && last_list == s.memo->list) && !(in = s.state.compare_exchange_weak(v, v + 1, std::memory_order_acq_rel))) {} if (!in) continue;
        const u64 t0 = KZ_WATCHES ? gcm_time_ns() : 0; if (!t) t = spu_new("rays"); if (const u32 n = (v & ~OPEN) + 1; s.ring && n < MOST[s.kind] && s.left() > 8) s.ring(s.who, 1); // the next one
        spu_reset(*t); t->name = s.of->name; t->id = s.of->id; t->owner = mine.owner; t->ext = mine.ext; t->stop = mine.stop; t->event = mine.event; t->line_stored = mine.line_stored; t->watch_line = mine.watch_line; t->wrote = nullptr;
        SpuContext& c = t->c; memcpy((void*)&c, (const void*)&s.c, sizeof c); memcpy(t->ls + s.low, s.ls + s.low, kSpuLsSize - s.low); c.ls = t->ls; c.user = t; c.beside = nullptr; c.share = &s; c.leave = leave; c.bell = bell; c.rung = rung; c.int_pending = 0;
        if (s.memo) { last = &s; last_list = s.memo->list; if (!kept) kept = (u8*)VirtualAlloc(nullptr, SpuTrial::AT + sizeof(SpuTrial), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); c.kept = kept; c.mem = nullptr; t->dry = &s; }
        const u32 csr = _mm_getcsr(); _mm_setcsr(kSpuMxcsr); spu_bind(t); if (lift) SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); at_it = true;
        if (!s.memo) s.work(c, t->ls, 0); else { struct Work { Share& s; SpuContext& c; } w{ s, c }; guard(c, [](void* p) { Work& w = *(Work*)p; return w.s.work(w.c, w.c.ls, 0); }, &w); } at_it = false; if (lift) SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL); spu_bind(&mine); _mm_setcsr(csr); t->dry = nullptr; any = true;
        if (KZ_WATCHES) { const u64 n = gcm_time_ns() - t0; Stat& z = stats[s.kind]; z.joins++; z.helped_ns += n; timeline(s.kind == 1 ? "wws04b" : s.kind == 2 ? "elf04b" : "elf01b", GetCurrentProcessorNumber() << 16, (u32)n); }
        s.state.fetch_sub(1, std::memory_order_release);
    }
    return any;
}
[[noreturn]] static void share_stop(SpuThread& t, u32 op) { if (breaking) longjmp(breaking->to, 1); spu_die(t, "MFC command %02X by one who may only read", op); }
void share_dry(SpuThread& t, u32 op) {
    const SpuMfcParams p = t.c.mfc; const SpuMemo& m = *t.dry->memo; const u32 lsa = p.lsa & kSpuLsMask;
    SpuTrial& trial = *(SpuTrial*)(t.c.kept + SpuTrial::AT); if (op == 0xC0) return; const u32 kind = op & ~3u; if (kind != 0x40 && !(m.call && t.c.calls)) share_stop(t, op);
    if (op == 0xD0 || op == 0xB4 || op == 0xB0) { // a line, looked at or stored: the latter only here
        const u32 ea = p.eal & ~127u; u8* const l = t.ls + (p.lsa & 0x3FF80); if (ea < 0x10000 || ++trial.looks > SpuTrial::LOOKS) share_stop(t, op); if (op == 0xD0) { line_read(ea, l); trial.over(l, ea, 128); } else if (!trial.put(ea, l, 128, [](u32, u8*) {})) share_stop(t, op);
        t.atomic_status = op == 0xD0 ? 4 : op == 0xB4 ? 0 : 2; t.atomic_ready = true; std::atomic_signal_fence(std::memory_order_seq_cst); if (__atomic_load_n(&m.over, __ATOMIC_ACQUIRE)) share_stop(t, op); return;
    }
    if (kind == 0x20) { if (p.eal < 0x10000 || p.size > 0x1000 || lsa + p.size > kSpuLsSize || !trial.put(p.eal, t.ls + lsa, p.size, [](u32 line, u8* d) { memcpy(d, g_mem + line, 128); })) share_stop(t, op); trial.looks++; return; }
    if (kind != 0x40) share_stop(t, op); // not a plain GET
    if (p.size > 0x4000 || lsa + p.size > kSpuLsSize) spu_die(t, "invalid DMA: GET lsa %X ea %08X size %X", lsa, p.eal, p.size);
    for (u32 i = 0; i < m.sectors; i++) if (p.eal - m.ea[i] < 512) { memcpy(t.ls + lsa, m.copy + 512 * i + (p.eal - m.ea[i]), std::min(p.size, 512 - (p.eal - m.ea[i]))); if (trial.lines) trial.over(t.ls + lsa, p.eal, p.size); return; }
    memcpy(t.ls + lsa, g_mem + p.eal, p.size); if (trial.lines) trial.over(t.ls + lsa, p.eal, p.size);
    // The job may have come to its end meanwhile and given back what the old list stood in: then this is somebody else's by now. (Build 151 went on with it: one who joined in the last moment took the list's addresses from there, and
    // the first one led nowhere: a crash after 4,500 frames.) The job says so (over) before it gives anything back, so what was read before that is good.
    std::atomic_signal_fence(std::memory_order_seq_cst); if (__atomic_load_n(&m.over, __ATOMIC_ACQUIRE) && breaking) longjmp(breaking->to, 1);
}
void share_halt(SpuThread& t) { share_stop(t, 0); }
void share_lost() { faults++; if (breaking) longjmp(breaking->to, 1); kz_fatal(nullptr, "one of the others of a list is lost"); }
bool share_fault(_EXCEPTION_POINTERS* e) {
    if (!breaking) return false; auto& c = *e->ContextRecord; c.Rsp = ((c.Rsp - 1024) & ~15ull) - 8; c.Rip = (DWORD64)&share_lost; return true; // goes on there, as if called
}
void share_log() {
    for (int i = 1; i < 3; i++) if (Stat& z = stats[i]; const u64 n = z.shared.exchange(0)) { const double k = (double)n; const u64 j = z.joins.exchange(0);
        kz_log("rays: %s: %llu lists open to others, %.0f items each (%.0f of the second kind), %.0f of them left then, and %.3f ms more; others came %llu times, for %.3f ms each; %.3f ms of waiting for them at the end; the longest took %.2f ms more", i == 1 ? "long jobs" : "physics", (unsigned long long)n, (double)z.listed.exchange(0) / k,
            (double)z.late.exchange(0) / k, (double)z.rest.exchange(0) / k, z.took_ns.exchange(0) / k / 1e6, (unsigned long long)j, z.helped_ns.exchange(0) / 1e6 / (double)std::max<u64>(j, 1), z.wait_ns.exchange(0) / k / 1e6, z.longest.exchange(0) / 1e6); }
    if (Stat& z = stats[3]; const u64 n = z.shared.exchange(0)) { const double k = (double)n; const u64 j = z.joins.exchange(0); z.rest = 0; z.wait_ns = 0;
        kz_log("collisions: %llu long lists worked at by others too, %.0f hits each, %.0f bodies' triangles, %.3f ms; others came %llu times, for %.3f ms each, and gave up %llu triangles; the longest took %.2f ms (%u hits, %u triangles ahead, %u of them of use, %u done itself, %u us of waiting for one); %llu us of such waiting in all; %llu calls of the others kept, %llu of them of use; %llu mishaps", (unsigned long long)n, (double)z.listed.exchange(0) / k, (double)z.late.exchange(0) / k, z.took_ns.exchange(0) / k / 1e6,
            (unsigned long long)j, z.helped_ns.exchange(0) / 1e6 / (double)std::max<u64>(j, 1), (unsigned long long)given_up.exchange(0), z.longest.exchange(0) / 1e6, longest_is[0].load(), longest_is[1].load(), longest_is[2].load(), longest_is[3].load(), longest_is[4].load(), (unsigned long long)own_wait.exchange(0), (unsigned long long)calls_kept.exchange(0), (unsigned long long)calls_known.exchange(0), (unsigned long long)faults.exchange(0)); }
}
#endif
