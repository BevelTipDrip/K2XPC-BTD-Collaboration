// SPU channels and MFC. Contract: docs/SPU.md. Design and known races: docs/SPURS.md.
// DMA runs synchronously inside the command, so a tag group is complete unless one of its lists is stalled.
#include "shares.h"
#include "spu.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <condition_variable>
#include <algorithm>
#include <map>
#include <vector>
#include "gcm.h"
#include "cpus.h"
#include <intrin.h>
#pragma comment(lib, "synchronization.lib")
using namespace kz;

enum : u32 { MFC_PUT = 0x20, MFC_GET = 0x40, MFC_BARRIER_FLAG = 1, MFC_FENCE = 2, MFC_LIST = 4,
             MFC_PUTLLUC = 0xB0, MFC_PUTLLC = 0xB4, MFC_BARRIER = 0xC0, MFC_GETLLAR = 0xD0 };

static thread_local SpuThread* tl_spu;
void spu_bind(SpuThread* t) { tl_spu = t; }

// ---- fatal errors
void spu_die(SpuThread& t, const char* fmt, ...) {
    if (t.dry) share_lost();
    char b[1024]; va_list v; va_start(v, fmt); vsnprintf(b, sizeof b, fmt, v); va_end(v);
    char regs[512]; int n = 0;
    for (int i = 0; i < 12; i++) n += snprintf(regs + n, sizeof regs - n, "%s$%d %08X%08X%08X%08X", i % 2 ? "  " : "\n    ", i, ((u32*)&t.c.r[i])[3], ((u32*)&t.c.r[i])[2], ((u32*)&t.c.r[i])[1], ((u32*)&t.c.r[i])[0]);
    if (getenv("KZ_DUMP_MEM")) if (FILE* f = fopen("ls_dump.bin", "wb")) { fwrite(t.ls, 1, kSpuLsSize, f); fclose(f); }
    kz_fatal(nullptr, "SPU %08X (%s, program %s): %s\n  last MFC parameters lsa %X ea %08X_%08X size %X tag %u; registers as of the last function boundary:%s",
             t.id, t.name, t.c.program ? t.c.program->name : "-", b, t.c.mfc.lsa, t.c.mfc.eah, t.c.mfc.eal, t.c.mfc.size, t.c.mfc.tag, regs);
}
void kz::spu_fatal(const SpuContext& c, uint32_t pc, const char* what) { spu_die(*(SpuThread*)c.user, "%s at %05X", what, pc); }
static LONG CALLBACK spu_fault(EXCEPTION_POINTERS* e) {
    auto& r = *e->ExceptionRecord;
    if (!tl_spu) return EXCEPTION_CONTINUE_SEARCH;
    if (r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
#ifdef _WIN32
        if (tl_spu->dry && share_fault(e)) return EXCEPTION_CONTINUE_EXECUTION;
#endif
        u64 a = r.ExceptionInformation[1] - (u64)g_mem; const char* k = r.ExceptionInformation[0] ? "write" : "read";
        if (a < (1ull << 32) + 0x10000) spu_die(*tl_spu, "DMA %s of unmapped guest address %08llX", k, a);
        spu_die(*tl_spu, "host access violation (%s) at %s, address %llX, local store %p, guest memory %p", k, host_place(r.ExceptionAddress).c_str(), r.ExceptionInformation[1], tl_spu->ls, g_mem);
    }
    if (r.ExceptionCode == EXCEPTION_STACK_OVERFLOW) { fputs("FATAL: host stack overflow on an SPU thread\n", stderr); TerminateProcess(GetCurrentProcess(), 3); }
    return EXCEPTION_CONTINUE_SEARCH;
}

// ---- life cycle
static void wake_line(std::atomic<u32>& w) { WakeByAddressAll(&w); }
SpuThread* spu_new(const char* name) {
    static std::once_flag once; std::call_once(once, [] { AddVectoredExceptionHandler(1, spu_fault); });
    auto* t = new SpuThread; t->name = name;
    // Unmapped pages on both sides turn a stray host access into a fault.
    u8* p = (u8*)VirtualAlloc(nullptr, kSpuLsSize + 0x20000, MEM_RESERVE, PAGE_READWRITE);
    if (!p || !VirtualAlloc(p + 0x10000, kSpuLsSize, MEM_COMMIT, PAGE_READWRITE)) kz_fatal(nullptr, "cannot allocate SPU local store (error %lu)", GetLastError());
    t->ls = p + 0x10000; spu_reset(*t); return t;
}
void spu_delete(SpuThread* t) { VirtualFree(t->ls - 0x10000, 0, MEM_RELEASE); delete t; }
// Lines that SPUs sleep on. A DMA transfer into one wakes the sleeper; without this only conditional stores would.
alignas(64) static std::atomic<u32> sleep_on[16];
static void send_put_off(SpuThread& t);
void spu_reset(SpuThread& t) {
    if (t.put_off_n && t.event) send_put_off(t); spu_context_init(t.c, t.ls, &t); t.c.mem = g_mem; t.c.sleep_on = (u32*)sleep_on;
    t.res_ea = 0; t.atomic_ready = false; t.spin_count = 0; t.behind = false; t.numbers = false; t.holds = nullptr; t.number_from = 0; t.put_off_n = 0;
    t.stalled = t.stall_notify = 0; t.held.clear();
    t.ev_status = t.ev_mask = 0; t.dec_base = kz_timebase(); t.out_full = false; t.in_mbox.clear();
}
static const bool hooks = [] { res_wake = wake_line; res_yield = [] { SwitchToThread(); }; return true; }();

// ---- lines
static __forceinline void copy128(void* d, const void* s) {
    for (int i = 0; i < 4; i++) _mm256_storeu_si256((__m256i*)d + i, _mm256_loadu_si256((const __m256i*)s + i));
}
static std::atomic<u32> sleep_slots{ 0 };
static u32 sleep_slot() { thread_local u32 n = sleep_slots++ & 15; return n; }
std::atomic<u64> spu_wait_stat[4];                           // sleeps, woken in time, line had changed without a wake-up, SPU time in sleeps (us)
static __forceinline void lines_written(u32 ea, u32 size) {
    // The stores must be visible before the sleepers are looked up. A fence here would cost 3% of all SPU time, as it waits for every pending store. Sleeping is
    // rare, so the sleeper pays: it makes all processors finish their stores after it has announced itself (line_sleep).
    std::atomic_signal_fence(std::memory_order_seq_cst); u32 a = ea & ~127u, n = ea + size - a;
    for (auto& s : sleep_on) if (u32 e = s.load(std::memory_order_relaxed); e && e - a < n) { auto& w = res_word(e); w.fetch_and(~kResWaiters); WakeByAddressAll(&w); }
}
void kz::spu_lines_written(uint32_t ea, uint32_t size) { lines_written(ea, size); }
static __forceinline bool same128(const void* a, const void* b) {
    __m256i x = _mm256_setzero_si256();
    for (int i = 0; i < 4; i++) x = _mm256_or_si256(x, _mm256_xor_si256(_mm256_loadu_si256((const __m256i*)a + i), _mm256_loadu_si256((const __m256i*)b + i)));
    return _mm256_testz_si256(x, x);
}
u32 line_read(u32 ea, void* out) {
    auto& w = res_word(ea);
    for (;;) {
        u32 v = res_version(w);
        std::atomic_signal_fence(std::memory_order_seq_cst); copy128(out, g_mem + (ea & ~127u)); std::atomic_signal_fence(std::memory_order_seq_cst);
        if (!((w.load(std::memory_order_acquire) ^ v) & ~kResWaiters)) return v;
    }
}
// Writes 16 bytes of a conditional store at once. Plain stores of other threads that land after the line was compared count as later than this
// store, so whatever they wrote stays. The size matters: PPU code reads job manager records of 16 bytes entry by entry and relies on two entries
// that a PUTLLC changes together never appearing one without the other (0x3BD660; test "handover").
static void store_quad(u64* p, const u64* old, const u64* val) {
    alignas(16) long long cur[2] = { (long long)old[0], (long long)old[1] }; u64 next[2] = { val[0], val[1] };
    while (!_InterlockedCompareExchange128((volatile long long*)p, (long long)next[1], (long long)next[0], cur)) for (int w = 0; w < 2; w++) {
        next[w] = 0;
        for (int i = 0; i < 64; i += 32) {
            u32 c = (u32)((u64)cur[w] >> i), o = (u32)(old[w] >> i), n = (u32)(val[w] >> i), r = n;
            if (c != o) r = n == o ? c : ((c ^ o) & 0xFFFF ? c & 0xFFFF : n & 0xFFFF) | ((c ^ o) >> 16 ? c & 0xFFFF0000 : n & 0xFFFF0000);
            next[w] |= (u64)r << i;
        }
    }
}
static bool line_store(u32 ea, const u8* old, const u8* val) {  // the version word is locked
    u64* p = (u64*)(g_mem + ea);
    if (!same128(p, old)) return false;
    u64 o[16], n[16]; memcpy(o, old, 128); memcpy(n, val, 128);
    for (int i = 0; i < 16; i += 2) if (o[i] != n[i] || o[i + 1] != n[i + 1]) store_quad(p + i, o + i, n + i);
    return true;
}
static bool res_lost(SpuThread& t) {
    return ((res_word(t.res_ea).load(std::memory_order_acquire) ^ t.res_ver) & ~kResWaiters) || !same128(g_mem + t.res_ea, t.res_data);
}
static const bool has_mwaitx = [] { int r[4]; __cpuidex(r, (int)0x80000000u, 0); if ((u32)r[0] < 0x80000001u) return false; __cpuidex(r, (int)0x80000001u, 0); return (r[2] >> 29 & 1) != 0; }();
static struct Polled { std::atomic<const char*> name{ nullptr }; std::atomic<u64> awake{ 0 }, times{ 0 }, slept{ 0 }, sleeps{ 0 }; } polled[32]; // for the log
static Polled& polled_by(const char* n) { for (auto& p : polled) { const char* have = p.name.load(std::memory_order_acquire); if (have == n || (!have && (p.name.compare_exchange_strong(have, n) || have == n))) return p; } return polled[31]; }
void spu_polls_log() {
    std::string s; char b[160]; for (auto& p : polled) if (const char* n = p.name.load()) { const u64 a = p.awake.exchange(0), k = p.times.exchange(0), z = p.slept.exchange(0), m = p.sleeps.exchange(0); if (a + z > 1000000) { snprintf(b, sizeof b, " %s %llu times, awake %.1f ms, asleep %llu times for %.1f ms;", n, (unsigned long long)k, a / 1e6, (unsigned long long)m, z / 1e6); s += b; } }
    kz_log("spu: programs that waited for a line in 600 frames%s:%s", has_mwaitx ? "" : " (no MWAITX)", s.empty() ? " none for a millisecond" : s.c_str());
}
static void line_sleep(SpuThread& t, std::atomic<u32>& w, u32 want, u32 ms) { // want: the word as it must still be, with the waiter bit set
    auto& s = sleep_on[sleep_slot()]; s.store(t.res_ea, std::memory_order_seq_cst); FlushProcessWriteBuffers(); // announced first, then checked: a write before this is seen here, a later one wakes
    if (!res_lost(t)) {
        u64 t0 = KZ_WATCHES ? kz_timebase() : 0; bool woken = WaitOnAddress(&w, &want, 4, ms);
        if (KZ_WATCHES) spu_wait_stat[0]++, spu_wait_stat[1] += woken, spu_wait_stat[3] += (u64)((kz_timebase() - t0) / 79.8);
        if (KZ_WATCHES) { t.waited += (u64)((kz_timebase() - t0) / 79.8 * 1000); auto& p = polled_by(t.name); p.sleeps.fetch_add(1, std::memory_order_relaxed); p.slept.fetch_add((u64)((kz_timebase() - t0) / 79.8 * 1000), std::memory_order_relaxed); }
        if (KZ_WATCHES && !woken && res_lost(t)) spu_wait_stat[2]++;
    }
    s.store(0, std::memory_order_release);
}
// A program that looks at a line until it changes. Sleeping on it costs up to a millisecond too much: a conditional store wakes the sleeper, but a plain store, such as the one by which a PPU thread gives back a
// lock, is only seen when the time is up. The tasks of the physics wait like that for each other and for the main thread, and the frame waits for them: in the log of build 138 a step took 0.5 ms, or else 2, 4 or
// 9 ms on all six threads at once. So for the first 12 ms the thread stays awake (KZ_SPU_AWAKE=microseconds; 0: as before, also with fewer than 12 processors). AMD's MWAITX lets the core rest until something
// is written to the line, a microsecond at most, and leaves all of it to the core's other half; elsewhere a few pauses.
static const u64 awake_ns = [] { const char* e = getenv("KZ_SPU_AWAKE"); return e ? (u64)atoi(e) * 1000 : cpu_count() >= 12 ? 12000000ull : 0ull; }();
__attribute__((target("mwaitx"), noinline)) static void rest_on(const void* line) { __builtin_ia32_monitorx(line, 0, 0); __builtin_ia32_mwaitx(2, 0xF0, 4000); } // 2: with a time limit, about 4000 ticks of the time stamp's clock; F0: no deeper state
// But it must not keep a processor from those who have work. The six tasks of the physics have the same high priority, and so has the engine's thread that they send messages to. In each long step (3 to 10 ms) one task alone was
// busy and the five others waited for it, awake; and in a recorded one it stood still for a millisecond in the middle, in the call that wakes that thread (build 141). So whoever waits goes one step down: still before the
// ordinary jobs, behind every task that has something to do. KZ_STAND_BACK=0: as before.
static const bool may_stand_back = [] { const char* e = getenv("KZ_STAND_BACK"); return !e || *e != '0'; }();
#ifndef _WIN32 // a program may not raise a thread there (winlite.cpp), so there is nothing to step down from
static void stand_back(SpuThread&) {} static void step_up(SpuThread&) {}
#else
static void stand_back(SpuThread& t) { if (may_stand_back && !t.behind && GetThreadPriority(GetCurrentThread()) == THREAD_PRIORITY_HIGHEST) t.behind = SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL); }
static __forceinline void step_up(SpuThread& t) { if (t.behind) [[unlikely]] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); t.behind = false; } }
#endif
static bool poll_line(SpuThread& t, bool first) { // false: it has looked long enough, time to sleep. first: the first look at a line that has not changed for a while
    if (!awake_ns) return false; const u64 now = gcm_time_ns(); if (first) { stand_back(t); t.poll_from = now; if (KZ_WATCHES) polled_by(t.name).times.fetch_add(1, std::memory_order_relaxed); }
    if (now - t.poll_from > awake_ns) return false;
    if (shares_open.load(std::memory_order_relaxed) && t.res_ea) { step_up(t); const bool did = share_help(t.name, t, [](SpuContext& c) { return res_lost(*(SpuThread*)c.bell); }, &t, 0); stand_back(t); if (did) return true; } // it waits for one that has a list: it takes a part of it, until its line changes
    if (has_mwaitx && t.res_ea) { if (!res_lost(t)) rest_on(g_mem + t.res_ea); } else for (int i = 0; i < 16; i++) _mm_pause();
    if (KZ_WATCHES) { const u64 d = gcm_time_ns() - now; t.waited += d; polled_by(t.name).awake.fetch_add(d, std::memory_order_relaxed); }
    return true;
}
// ---- locks with numbers (cellSyncMutex: {u16 now serving, u16 next number}), as the queue of the physics' jobs has one. A task draws a number and waits until it is served. It has the lock for 3 to 10 us, 60 times a step.
// But whoever is next may have lost its processor, for the five others wait awake: then nobody gets on until Windows gives it another one. In the recordings of build 149 the lock stood still for 5 to 25 ms, and in every session since
// build 138 the longest steps (4 to 15 ms) were those where all six tasks of the first part (elf00, 0.2 ms) took as long as that. So a task draws no number while somebody has the lock, just as the engine's own thread does
// (cellSyncMutexTryLock): its conditional store fails, once the line has changed, and the program tries again. Then whoever has a processor goes on, and nobody waits for one who has none. Two more things: the event that wakes the
// engine's thread was sent with the lock in hand (20 to 50 us, and the thread that wakes wants the lock, perhaps on this processor); it goes out right behind it now. And if somebody has the lock for more than 30 us all the same, then
// he has lost his processor in the middle: those who wait raise his priority until he gives it back. Only locks that the engine itself has set up as such, for ordinary counters look the same. KZ_NUMBERS=0: as before.
static constexpr u32 EVENT_FULL = 0x8001000A;                          // EBUSY, event_queue_push
struct Number { std::atomic<u32> at{ 0 }, vain{ 0 }; /* vain: how often one after the other somebody waited for nothing. Then it is no lock any more: its memory holds something else that counts */ std::atomic<bool> shared{ false }; std::atomic<HANDLE> by{ nullptr }, raised{ nullptr }; std::atomic<int> was{ 0 }; }; // shared: tasks use it too; by: the thread that has it; raised: the one whose priority has been raised, was: from what
static Number numbers[4096]; static std::atomic<u64> num_taken, num_waited, num_longest, num_long, num_raised, num_off, num_drawn; // for the log
static const bool numbers_on = [] { const char* e = getenv("KZ_NUMBERS"); return !e || *e != '0'; }();
static Number* number_slot(u32 line, u32 i) { return &numbers[((line >> 7) * 2654435761u >> 20) + i & 4095]; }
static Number* number_at(u32 ea) { for (u32 i = 0; i < 16; i++) { Number* n = number_slot(ea & ~127u, i); const u32 at = n->at.load(std::memory_order_acquire); if (!at) return nullptr; if (at == ea) return n; } return nullptr; }
#ifndef _WIN32 // there the owner cannot be helped by a higher priority: whoever waits gives his own processor away instead (number_wait)
static HANDLE own_handle() { static thread_local char me; return (HANDLE)&me; }
static void number_given(Number& n) { HANDLE h = own_handle(); n.by.compare_exchange_strong(h, nullptr); }
static void number_raise(Number&) { sched_yield(); }
#else
static HANDLE own_handle() { static thread_local const HANDLE h = OpenThread(THREAD_SET_INFORMATION | THREAD_QUERY_INFORMATION, FALSE, GetCurrentThreadId()); return h; }
static void number_given(Number& n) { // the lock may have its next owner already
    HANDLE me = own_handle(), h = me; n.by.compare_exchange_strong(h, nullptr); h = me; const int was = n.was.load(); if (n.raised.load() == me && n.raised.compare_exchange_strong(h, nullptr)) SetThreadPriority(GetCurrentThread(), was);
}
static void number_raise(Number& n) {
    const HANDLE h = n.by.load(); if (!h || n.raised.load()) return;
    HANDLE none = nullptr; if (!n.raised.compare_exchange_strong(none, INVALID_HANDLE_VALUE)) return; // first the right to do it, then the note of what it was: two who note at once could leave the owner with somebody else's priority for good
    const int p = GetThreadPriority(h); if (p >= THREAD_PRIORITY_TIME_CRITICAL) { n.raised = nullptr; return; } n.was = p; n.raised = h; SetThreadPriority(h, THREAD_PRIORITY_TIME_CRITICAL); if (KZ_WATCHES) num_raised++;
    if (n.by.load() != h || n.raised.load() != h) { none = h; n.raised.compare_exchange_strong(none, nullptr); SetThreadPriority(h, p); } // it has just given the lock back
}
#endif
void number_seen(u32 ea, NumberSeen what) {
    if (!numbers_on) return; Number* n = number_at(ea);
    if (n) { if (!n->shared.load(std::memory_order_relaxed)) return; if (what == NumberSeen::TAKEN) n->by = own_handle(); else if (what == NumberSeen::GIVEN) number_given(*n); return; }
    if (what != NumberSeen::GIVEN) for (u32 i = 0; i < 16; i++) { u32 none = 0; auto& at = number_slot(ea & ~127u, i)->at; if (at.compare_exchange_strong(none, ea) || none == ea) return; }
}
void number_log() {
    const u64 k = num_taken.exchange(0), w = num_waited.exchange(0), l = num_longest.exchange(0), o = num_long.exchange(0), r = num_raised.exchange(0), p = num_off.exchange(0), d = num_drawn.exchange(0);
    if (k) kz_log("physics: its tasks took the queue's lock %llu times, %llu after waiting, %.3f ms at most, %llu times over 0.1 ms; its owner was helped to a processor %llu times; %llu wake-ups put off until it was free; %llu numbers drawn in vain", (unsigned long long)k, (unsigned long long)w, l / 1e6, (unsigned long long)o, (unsigned long long)r, (unsigned long long)p, (unsigned long long)d);
}
static void send_put_off(SpuThread& t) { // the program has been told that they arrived. So if the queue is full they are sent again until they have
    const u32 n = t.put_off_n; t.put_off_n = 0; for (u32 i = 0; i < n; i++) for (u32 k = 0; t.event(t, t.put_off[i].v >> 24 & 63, t.put_off[i].v & 0xFFFFFF, t.put_off[i].d1) == EVENT_FULL; k++) {
        if (k == 0 || k == 1000) { static std::atomic<u32> said{ 0 }; if (said++ < 10) kz_log("SPU %s: the queue for its event %08X is full%s", t.name, t.put_off[i].v, k ? ", given up" : ", it tries again"); } if (k == 1000) break; Sleep(k < 100 ? 0 : 1); }
}
static bool number_wait(SpuThread& t, Number& n) { // somebody has it. false: it has taken so long that the program shall draw its number after all
    const u64 from = gcm_time_ns(); if (!t.number_from) t.number_from = from; u64 now = from; if (now - t.number_from > 20000000) { if (KZ_WATCHES) num_drawn++; t.number_from = 0; n.vain.fetch_add(1, std::memory_order_relaxed); return false; }
    while (!res_lost(t) && now - from < 1000000) {
        if (has_mwaitx) rest_on(g_mem + t.res_ea); else for (int i = 0; i < 8; i++) _mm_pause();
        now = gcm_time_ns(); if (now - t.number_from > 30000) { stand_back(t); number_raise(n); }
    }
    if (KZ_WATCHES) { t.waited += now - from; polled_by(t.name).awake.fetch_add(now - from, std::memory_order_relaxed); }
    return true;
}
static void getllar(SpuThread& t, u32 lsa, u32 ea) {
    ea &= ~127u; if (KZ_WATCHES) t.looks++;
    alignas(32) u8 now[128]; t.res_ver = line_read(ea, now); t.res_ea = ea;
    // The version tells of conditional stores only. Until build 138 it alone decided, so a line that others change with plain stores counted as untouched for ever, and once a program had looked a thousand times it slept at every look.
    const bool untouched = t.spin_ea == ea && !((t.spin_ver ^ t.res_ver) & ~kResWaiters) && same128(now, t.res_data); copy128(t.res_data, now);
    copy128(t.ls + (lsa & 0x3FF80), t.res_data);
    // A program polling a line nobody touches: slow down, then sleep in short steps until the line changes.
    if (untouched) {
        if (++t.spin_count > 64) { if (poll_line(t, t.spin_count == 65)) {} else if (!awake_ns && t.spin_count < 1024) for (int i = 0; i < 16; i++) _mm_pause(); else {
            u32 v = t.res_ver; auto& w = res_word(ea);
            if ((v & kResWaiters) || w.compare_exchange_strong(v, v | kResWaiters)) line_sleep(t, w, v | kResWaiters, 1);
        } }
    } else { step_up(t); t.spin_ea = ea; t.spin_ver = t.res_ver; t.spin_count = 0; }
    t.atomic_status = 4; t.atomic_ready = true;
}
static void putllc(SpuThread& t, u32 lsa, u32 ea) {
    ea &= ~127u; bool ok = false; Number* n = nullptr; bool take = false, give = false;
    if (t.res_ea == ea && ea) {
        if (t.numbers) [[unlikely]] for (u32 i = 0; i < 16; i++) {
            Number* const k = number_slot(ea, i); const u32 at = k->at.load(std::memory_order_acquire); if (!at) break; if ((at ^ ea) >= 128) continue;
            const u32 a = ld32(t.res_data + (at & 127)), b = ld32(t.ls + (lsa & 0x3FF80) + (at & 127)); if (t.holds == k) { if (b == a + 0x10000) { n = k; give = true; } break; }
            if (b != ((a & 0xFFFF0000) | ((a + 1) & 0xFFFF))) continue; n = k; k->shared.store(true, std::memory_order_relaxed); take = a >> 16 == (a & 0xFFFF);
            if (take) { if (k->vain.load(std::memory_order_relaxed)) k->vain.store(0, std::memory_order_relaxed); } else if (k->vain.load(std::memory_order_relaxed) < 3 && number_wait(t, *k)) { t.res_ea = 0; t.spin_count = 0; t.atomic_status = 1; t.atomic_ready = true; return; } break;
        }
        auto& w = res_word(ea); u32 v = t.res_ver;
        if (res_lock_if(w, v)) { ok = line_store(ea, t.res_data, t.ls + (lsa & 0x3FF80)); res_unlock(w, v, ok); }
    }
    if (ok && take) {
        step_up(t); n->by = own_handle(); t.holds = n;
        if (KZ_WATCHES) { num_taken++; if (t.number_from) { const u64 l = gcm_time_ns() - t.number_from; num_waited++; num_long += l > 100000; u64 m = num_longest.load(); while (l > m && !num_longest.compare_exchange_weak(m, l)); } } t.number_from = 0;
    }
    step_up(t); t.res_ea = 0; t.spin_count = 0; t.atomic_status = ok ? 0 : 1; t.atomic_ready = true;
    if (ok && give) { t.holds = nullptr; number_given(*n); if (t.put_off_n) send_put_off(t); }
    if (ok && ea == t.watch_line && t.line_stored) { t.wrote = t.ls + (lsa & 0x3FF80); t.line_stored(t, ea); t.wrote = nullptr; }
}
static void putlluc(SpuThread& t, u32 lsa, u32 ea) {
    ea &= ~127u; auto& w = res_word(ea); u32 v = res_lock(w);
    copy128(g_mem + ea, t.ls + (lsa & 0x3FF80)); res_unlock(w, v, true);
    if (t.res_ea == ea) t.res_ea = 0;
    t.atomic_status = 2; t.atomic_ready = true;
    if (ea == t.watch_line && t.line_stored) t.line_stored(t, ea);
}

// ---- DMA
thread_local std::string* dbg_dma;
// ---- loads. Before each job the job manager brings its whole program and all its inputs into the local store, several hundred times a frame: 100 MB, half of all that is copied. But the instructions
// are not run from there, the memory behind the program's end is loaded with whatever follows it in the executable, and the light probe job reads some 2 of its 211 KB. docs/NATIVE.md
struct CodeSpans { const char* name; std::vector<std::pair<u32, u32>> at; };
static const CodeSpans code_spans[] = {
#include "spu_code_spans.inc"                              // tools/analysis/spucode.py: local store addresses of nothing but instructions
};
// Work buffers the programs fill before they read them, and what their start code clears (the end of wws01 and wws02). The variables between them are read before they are set, so those are loaded,
// and so is the 16 KB buffer of wws02 (20200): it puts out records with three bytes it never sets.
static const CodeSpans work_buffers[] = { { "wws01", { { 0x8980, 0x18980 }, { 0x1B980, 0x28880 } } }, { "wws02", { { 0x10180, 0x20180 }, { 0x27800, 0x27A00 } } } };
typedef std::vector<std::pair<u32, u32>> Unread;           // offsets in the image
static const Unread& unread(const SpuProgram& p) {
    static const std::map<const SpuProgram*, Unread> all = [] { std::map<const SpuProgram*, Unread> m; for (u32 i = 0; i < kSpuProgramCount; i++) { const SpuProgram& p = *kSpuPrograms[i]; Unread& u = m[&p]; if (strncmp(p.name, "wws", 3)) continue;
        for (auto& c : code_spans) if (!strcmp(c.name, p.name)) for (auto [a, b] : c.at) u.push_back({ a - p.link_base, b - p.link_base }); for (auto& c : work_buffers) if (!strcmp(c.name, p.name)) for (auto [a, b] : c.at) u.push_back({ a - p.link_base, b - p.link_base }); std::sort(u.begin(), u.end()); } return m; }();
    return all.at(&p);
}
static const SpuProgram* image_at(u32 ea) { // is this the beginning of a program?
    struct Seen { u32 ea; u8 id[16]; const SpuProgram* p; }; static thread_local Seen seen[64]; Seen& s = seen[(ea >> 7 ^ ea >> 13) & 63]; if (s.ea != ea || memcmp(s.id, g_mem + ea, 16)) { s.ea = ea; memcpy(s.id, g_mem + ea, 16); s.p = spu_find_program(s.id); } return s.p;
}
static void copy_image(SpuThread& t, u32 lsa, u32 ea, u32 size) {
    u32 at = ea - t.image_ea; const u32 end = at + size; const auto copy = [&](u32 to) { if (to > at) memcpy(t.ls + t.image_ls + at, g_mem + t.image_ea + at, to - at); };
    for (auto [a, b] : unread(*t.image)) { if (b <= at) continue; if (a >= end) break; copy(a); at = std::min(b, end); } copy(end);
}
// Ash01Live: of 1.1.1's loads only the programs. Large inputs are left to be read in place there by his own light probe routine; ours (`light`) takes them from the local store. True: done
static bool load(SpuThread& t, u32 lsa, u32 ea, u32 size) {
    if (size < 256 || lsa + size > kSpuLsSize) return false;
    if (!(t.image && ea - t.image_ea < t.image->mem_size && ea - t.image_ea == lsa - t.image_ls)) { t.image = image_at(ea); t.image_ea = ea; t.image_ls = lsa; }
    if (!t.image) return false; copy_image(t, lsa, ea, size); return true;
}
static void transfer(SpuThread& t, bool put, u32 lsa, u32 ea, u32 size) {
    if (!size) return; if (dbg_dma) { char b[64]; snprintf(b, sizeof b, " %s %X %08X %X;", put ? "P" : "G", lsa, ea, size); *dbg_dma += b; }
    lsa &= kSpuLsMask;
    if (size > 0x4000 || (size < 16 ? (size & (size - 1)) || ((lsa ^ ea) & 15) || (ea & (size - 1)) : ((size | lsa | ea) & 15)))
        spu_die(t, "invalid DMA: %s lsa %X ea %08X size %X", put ? "PUT" : "GET", lsa, ea, size);
    if (t.loads && !put && load(t, lsa, ea, size)) return;
    u8* g = g_mem + ea; u8* l = t.ls + lsa; u8* d = put ? g : l; const u8* s = put ? l : g;
    if (put && size <= 16) { switch (size) { case 1: *(volatile u8*)d = *(volatile u8*)s; break; case 2: *(volatile u16*)d = *(volatile u16*)s; break; case 4: *(volatile u32*)d = *(volatile u32*)s; break; case 8: *(volatile u64*)d = *(volatile u64*)s; break; default: _mm_store_si128((__m128i*)d, _mm_load_si128((const __m128i*)s)); } return lines_written(ea, size); }
    switch (size) { // single copy atomic, as on the console
    case 1: *(volatile u8*)d = *(volatile u8*)s; return;
    case 2: *(volatile u16*)d = *(volatile u16*)s; return;
    case 4: *(volatile u32*)d = *(volatile u32*)s; return;
    case 8: *(volatile u64*)d = *(volatile u64*)s; return;
    case 16: _mm_store_si128((__m128i*)d, _mm_load_si128((const __m128i*)s)); return;
    }
    if (u32 room = kSpuLsSize - lsa; size > room) { transfer(t, put, lsa, ea, room); transfer(t, put, 0, ea + room, size - room); return; }
    if (size == 128) copy128(d, s); else memcpy(d, s, size);
    if (put) lines_written(ea, size); else if (t.got) t.got(t, lsa, ea, size);
}
static void set_pending(SpuThread& t) { t.c.int_pending = (t.ev_status & t.ev_mask) != 0; }
// Runs a list until its end or a stall. cmd is updated to what is left. True when finished.
static bool run_list(SpuThread& t, SpuThread::Cmd& m) {
    bool put = !(m.op & MFC_GET);
    if ((m.size & 7) || (m.eal & 7) || m.size > 0x4000) spu_die(t, "invalid DMA list at %X size %X", m.eal, m.size);
    while (m.size) {
        u32 a = m.eal & kSpuLsMask, w = ls32(t, a), ea = ls32(t, a + 4), n = w & 0x7FFF;
        u32 lsa = n < 16 ? (m.lsa & ~15u) | (ea & 15) : m.lsa;
        transfer(t, put, lsa, ea, n);
        m.lsa = (m.lsa + n + 15) & ~15u; m.eal += 8; m.size -= 8;
        if (w >> 31) { t.stalled |= 1u << m.tag; t.stall_notify |= 1u << m.tag; t.ev_status |= SPU_EV_STALL; set_pending(t); return false; }
    }
    return true;
}
static bool execute(SpuThread& t, SpuThread::Cmd& m) { // false: stalled, m holds the rest
    if (m.op & MFC_LIST) return run_list(t, m);
    transfer(t, !(m.op & MFC_GET), m.lsa, m.eal, m.size); return true;
}
static bool held_tag(const SpuThread& t, u32 tag) { for (auto& h : t.held) if (h.tag == tag) return true; return false; }
static void resume(SpuThread& t, u32 tag) {
    t.stalled &= ~(1u << tag);
    for (size_t i = 0; i < t.held.size();) {
        if (t.held[i].tag != tag) { i++; continue; }
        SpuThread::Cmd m = t.held[i];
        if (!execute(t, m)) { t.held[i] = m; return; } // (still busy)
        t.held.erase(t.held.begin() + i);
    }
    t.c.busy = t.stalled || !t.held.empty();
}
void kz::spu_mfc_command(SpuContext& c, uint32_t word) {
    SpuThread& t = spu_of(c); u32 op = word & 0xFF; SpuMfcParams p = c.mfc;
    if (p.eah) spu_die(t, "MFC command %02X with a 64-bit address", op);
    if (t.dry) [[unlikely]] return share_dry(t, op);
    switch (op) {
    case MFC_GETLLAR: getllar(t, p.lsa, p.eal); return;
    case MFC_PUTLLC: putllc(t, p.lsa, p.eal); return;
    case MFC_PUTLLUC: putlluc(t, p.lsa, p.eal); return;
    case MFC_BARRIER: return; // everything before it has already happened; a stalled list continues after the stall by definition
    }
    if (p.tag > 31) spu_die(t, "MFC command %02X with tag %u", op, p.tag);
    if (u32 f = op & ~7u; (f != MFC_PUT && f != MFC_GET) || (op & 3) == 3) spu_die(t, "MFC command %02X is not supported", op);
    SpuThread::Cmd m{ op, p.lsa, p.eal, p.size, p.tag };
    // Behind a stalled list of the same tag, a fence or barrier waits, and so does everything after it. Commands without
    // either may overtake it, which is also what keeps two lists of one tag from being stalled at the same time.
    if (!t.held.empty() && held_tag(t, m.tag)) {
        bool wait = op & (MFC_BARRIER_FLAG | MFC_FENCE | MFC_LIST), first = true;
        for (auto& h : t.held) if (h.tag == m.tag) { if (!first) wait = true; first = false; }
        if (wait) { t.held.push_back(m); return; }
    }
    if (!execute(t, m)) t.held.push_back(m);
    t.c.busy = t.stalled || !t.held.empty();
}

// ---- events
static void poll_events(SpuThread& t) {
    if ((t.ev_mask & SPU_EV_LOCKLINE) && t.res_ea && res_lost(t)) { t.res_ea = 0; t.ev_status |= SPU_EV_LOCKLINE; }
    if ((t.ev_mask & SPU_EV_DEC) && (s64)(kz_timebase() - t.dec_base) > 0) t.ev_status |= SPU_EV_DEC;
}
// Reservation loss is the only event a program can sleep for: everything else is raised by the program itself or by time.
#ifdef _WIN32
static constexpr u32 AWAKE_LOOKS = 256;         // about 50 us
#else
static constexpr u32 AWAKE_LOOKS = 40;          // some 7 us: a wake-up costs little there, and the processor's power is the graphics chip's too (0.5 ms a frame on a Steam Deck)
#endif
static u32 wait_event(SpuThread& t) {
    if (t.put_off_n) [[unlikely]] send_put_off(t);
    for (u32 n = 0, naps = 0;; n++) {
        poll_events(t);
        if (u32 e = t.ev_status & t.ev_mask) { step_up(t); return e; }
        if (n < AWAKE_LOOKS) { for (int i = 0; i < 8; i++) _mm_pause(); continue; }   // about 50 us
        if (poll_line(t, n == AWAKE_LOOKS)) continue;
        if (!t.res_ea) {
            if (!(t.ev_mask & SPU_EV_DEC)) spu_die(t, "waits for events %X but holds no reservation", t.ev_mask);
            SwitchToThread(); continue;
        }
        // Conditional stores wake the sleeper at once. Plain stores and DMA are only seen when the time is up.
        auto& w = res_word(t.res_ea); u32 v = t.res_ver & ~kResWaiters, want = v | kResWaiters;
        if (w.compare_exchange_strong(v, want) || v == want) line_sleep(t, w, want, naps++ < 1000 ? 1 : 2);
    }
}

// ---- mailboxes. sys_spu_thread_send_event and throw_event travel through the two outbound ones.
static std::mutex mbox_lock; static std::condition_variable mbox_cv;
void spu_mbox_push(SpuThread& t, u32 v) { { std::lock_guard g(mbox_lock); t.in_mbox.push_back(v); } mbox_cv.notify_all(); }
static void interrupt_mbox(SpuThread& t, u32 v) {
    u32 d1 = t.out_mbox; if (!t.out_full) spu_die(t, "interrupt mailbox %08X without data in the outbound mailbox", v);
    t.out_full = false;
    if (v >= 0x80000000) spu_die(t, "event flag request %08X through the interrupt mailbox is not supported", v);
    if (!t.event) spu_die(t, "event %08X sent, but nothing receives events here", v);
    if (t.holds && t.put_off_n < 4) { t.put_off[t.put_off_n++] = { v, d1 }; if (KZ_WATCHES) num_off++; if (v < 0x40000000) spu_mbox_push(t, 0); return; } // it has the lock that the woken one will want: once it is free
    u32 r = t.event(t, v >> 24 & 63, v & 0xFFFFFF, d1);
    if (v < 0x40000000) spu_mbox_push(t, r);               // send_event reports back, throw_event does not
}

// ---- channels
uint32_t kz::spu_rdch(SpuContext& c, uint32_t ch) {
    SpuThread& t = spu_of(c);
    switch (ch) {
    case 0: if (t.dry) share_halt(t); return wait_event(t);
    case 8: return (u32)(t.dec_base - kz_timebase());
    case 11: return t.ev_mask;
    case 13: return c.int_enabled;
    case 24: {
        if (!t.c.tag_requested) spu_die(t, "tag status read without a request");
        t.c.tag_requested = false; u32 done = t.c.tag_mask & ~t.stalled;
        if (t.c.tag_update == 2 ? done != t.c.tag_mask : t.c.tag_update == 1 && !done && t.c.tag_mask) spu_die(t, "waits for tags %X while lists on %X are stalled", t.c.tag_mask, t.stalled);
        return done; }
    case 25: { if (!t.stall_notify) spu_die(t, "reads list stall status, but no list is stalled"); u32 v = t.stall_notify; t.stall_notify = 0; return v; }
    case 27: if (!t.atomic_ready) spu_die(t, "atomic status read without a command"); t.atomic_ready = false; return t.atomic_status;
    case 29: { if (t.dry) share_halt(t); std::unique_lock l(mbox_lock); mbox_cv.wait(l, [&] { return !t.in_mbox.empty(); }); u32 v = t.in_mbox.front(); t.in_mbox.erase(t.in_mbox.begin()); return v; }
    }
    spu_die(t, "read of channel %u is not supported", ch);
}
void kz::spu_wrch(SpuContext& c, uint32_t ch, uint32_t v) {
    SpuThread& t = spu_of(c);
    switch (ch) {
    case 1: t.ev_mask = v; if (v & ~(SPU_EV_TAG | SPU_EV_STALL | SPU_EV_DEC | SPU_EV_LOCKLINE)) spu_die(t, "event mask %X is not supported", v); set_pending(t); return;
    case 2: t.ev_status &= ~v; set_pending(t); return;
    case 7: t.dec_base = kz_timebase() + v; return;
    case 22: t.c.tag_mask = v; return;
    case 23: if (v > 2) spu_die(t, "tag update request %X", v); t.c.tag_update = v; t.c.tag_requested = true; return;
    case 26: if (!(t.stalled >> (v & 31) & 1)) spu_die(t, "acknowledges a stall on tag %u, which is not stalled", v); resume(t, v & 31); return;
    case 28: if (t.dry) share_halt(t); if (t.out_full) spu_die(t, "outbound mailbox overrun"); t.out_mbox = v; t.out_full = true; return;
    case 30: if (t.dry) share_halt(t); interrupt_mbox(t, v); return;
    case 69: return; // performance monitor bookmark (elf08): has no effect on the program
    }
    spu_die(t, "write of %08X to channel %u is not supported", v, ch);
}
uint32_t kz::spu_rchcnt(SpuContext& c, uint32_t ch) {
    SpuThread& t = spu_of(c);
    switch (ch) {
    case 0: poll_events(t); return (t.ev_status & t.ev_mask) != 0;
    case 21: return 16;
    case 22: case 23: return 1;
    case 24: return t.c.tag_requested && (t.c.tag_update == 0 || !t.c.tag_mask || (t.c.tag_update == 2 ? !(t.c.tag_mask & t.stalled) : (t.c.tag_mask & ~t.stalled) != 0));
    case 25: return t.stall_notify != 0;
    case 27: return t.atomic_ready;
    case 28: return !t.out_full;
    case 29: { std::lock_guard g(mbox_lock); return (u32)t.in_mbox.size(); }
    case 30: return 1;
    }
    spu_die(t, "count of channel %u is not supported", ch);
}

// ---- control
uint32_t kz::spu_stop(SpuContext& c, uint32_t signal, uint32_t pc, uint32_t) {
    SpuThread& t = spu_of(c); if (t.dry) share_halt(t); if (t.stop) return t.stop(t, signal, pc);
    spu_die(t, "stop %X at %05X", signal, pc);
}
uint32_t kz::spu_halt(SpuContext& c, uint32_t pc) { spu_die(spu_of(c), "halt instruction at %05X: an assertion in the SPU program failed", pc); }
uint32_t kz::spu_extern_branch(SpuContext& c, uint32_t target) {
    SpuThread& t = spu_of(c); if (t.dry) share_halt(t); if (t.ext) return t.ext(t, target);
    spu_die(t, "branch to %05X, outside the program", target);
}
// The WWS job manager's interrupt handler saves every register it uses, so it runs as a nested program and then goes on.
uint32_t kz::spu_interrupts_enabled(SpuContext& c, uint32_t next) {
    SpuThread& t = spu_of(c); if (t.dry) share_halt(t); c.srr0 = next; c.int_enabled = 0;
    if (!t.ext) spu_die(t, "interrupt without a handler");
    return t.ext(t, 0);
}

// Only called by SPU code generated with --verify.
void kz::spu_verify_failed(__m128i fast, __m128i exact, uint32_t pc) { alignas(16) u32 a[4], b[4]; _mm_store_si128((__m128i*)a, fast); _mm_store_si128((__m128i*)b, exact); kz_fatal(nullptr, "SPU float run at %05X: %08X %08X %08X %08X, exact %08X %08X %08X %08X", pc, a[3], a[2], a[1], a[0], b[3], b[2], b[1], b[0]); }
// ... and with --count: every 1200 pictures, the float runs that had to be computed again most often, per picture.
void kz::spu_run_again(const char* program, uint32_t pc) {
    static std::mutex m; static std::map<std::pair<const char*, u32>, u64> n; static u64 from = gcm_flips(); std::lock_guard g(m); n[{ program, pc }]++; const u64 f = gcm_flips(); if (f < from + 1200) return;
    std::vector<std::pair<u64, std::pair<const char*, u32>>> v; u64 all = 0; for (auto& [k, c] : n) { v.push_back({ c, k }); all += c; } std::sort(v.rbegin(), v.rend()); std::string t; for (size_t i = 0; i < v.size() && i < 40; i++) { char b[64]; snprintf(b, sizeof b, " %s:%05X %.1f;", v[i].second.first, v[i].second.second, (double)v[i].first / (f - from)); t += b; }
    kz_log("float runs computed again per picture: %.1f in %zu places:%s", (double)all / (f - from), n.size(), t.c_str()); n.clear(); from = f;
}
