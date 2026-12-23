// Tests of the SPU runtime and the native cellSpurs. Uses the recompiled engine code for the PPU side of the job manager and of EDGE
// zlib, so the structures in guest memory are exercised by the original code on both sides. usage: spurs_tests <EBOOT.elf> <data> [test]
#include "../../runtime/src/hle.h"
#include "../../runtime/src/spurs.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <timeapi.h>
#include <chrono>
#include <deque>
#include <functional>
#include <thread>
using namespace kz;
using Clock = std::chrono::steady_clock;

static int failures = 0; static std::atomic<int> checks{ 0 }; static const char* data_file;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL line %d: %s  ", __LINE__, #c); printf("" __VA_ARGS__); printf("\n"); } } while (0)
static double seconds() { return std::chrono::duration<double>(Clock::now().time_since_epoch()).count(); }

// ---- calling guest code and library functions from a guest thread
static PPUContext& self() { return thread_self()->ctx; }
template <class... T> static void set_args(PPUContext& c, T... a) {
    u64 v[] = { (u64)a..., 0 }; c.r[1] = thread_self()->stack + thread_self()->stack_size - 0x1000; st64(g_mem + c.r[1], 0);
    for (u32 i = 0; i < sizeof...(a); i++) if (i < 8) c.r[3 + i] = v[i]; else st64(g_mem + c.r[1] + 0x70 + (i - 8) * 8, v[i]);
}
template <class... T> static u32 lib(const char* name, T... a) {
    ImportFn f = import_lookup(name); if (!f) kz_fatal(nullptr, "%s is not implemented", name);
    set_args(self(), a...); f(self(), g_mem); return (u32)self().r[3];
}
template <class... T> static u64 guest(u32 code, T... a) {
    PPUContext& ctx = self(); u8* base = g_mem; set_args(ctx, a...); ctx.r[2] = 0xEC3038; KZ_CALL_INDIRECT(0, code); return ctx.r[3];
}
static std::mutex heap_lock; static u32 heap_at, heap_end;
static u32 galloc(u32 n, u32 al = 128) { std::lock_guard g(heap_lock); heap_at = (heap_at + al - 1) & ~(al - 1); u32 a = heap_at; heap_at += n; if (heap_at > heap_end) kz_fatal(nullptr, "test heap exhausted"); memset(P(a), 0, n); return a; }
static std::deque<std::function<void()>> guest_body; static constexpr u32 HOOK = 0x10234; // an address inside the text range that is no function
static void hook(PPUContext& __restrict c, u8*) { guest_body[c.r[3]](); }
static void on_guest_threads(std::vector<std::function<void()>> f) {
    size_t base = guest_body.size(); for (auto& x : f) guest_body.push_back(std::move(x));
    static u32 opd = 0; if (!opd) { opd = galloc(8); st32(P(opd), HOOK); st32(P(opd + 4), 0xEC3038); }
    std::vector<GuestThread*> t; for (size_t i = base; i < guest_body.size(); i++) { t.push_back(thread_new(opd, i, 1000, 0x40000, "test", true)); thread_start(t.back()); }
    for (auto* x : t) WaitForSingleObject(x->handle, INFINITE);
}
static double cpu_seconds() { FILETIME a, b, k, u; GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u); auto v = [](FILETIME f) { return ((u64)f.dwHighDateTime << 32 | f.dwLowDateTime) * 1e-7; }; return v(k) + v(u); }

// ---- 1. reservations
static void mfc(SpuThread& t, u32 op, u32 lsa, u32 ea, u32 size, u32 tag) { t.c.mfc = { lsa, 0, ea, size, tag }; spu_mfc_command(t.c, op); }
static bool spu_add(SpuThread& t, u32 ea, std::initializer_list<u32> words) {
    mfc(t, 0xD0, 0x80, ea, 128, 0); if (spu_rdch(t.c, 27) != 4) return false;
    for (u32 o : words) ls_w32(t, 0x80 + o, ls32(t, 0x80 + o) + 1);
    mfc(t, 0xB4, 0x80, ea, 128, 0); return spu_rdch(t.c, 27) == 0;
}
static void test_rules() {
    u32 l = galloc(256); PPUContext a{}, b{}; SpuThread* s = spu_new("t"); u8* base = g_mem;
    auto ok = [](PPUContext& c) { return c.cr[2] != 0; };
    lwarx(a, base, l); stwcx(a, base, l, 5); CHECK(ok(a) && ld32(P(l)) == 5);
    stwcx(a, base, l, 6); CHECK(!ok(a) && ld32(P(l)) == 5, "no reservation");
    lwarx(a, base, l); lwarx(b, base, l); stwcx(b, base, l, 9); lwarx(b, base, l); stwcx(b, base, l, 5); stwcx(a, base, l, 7); CHECK(!ok(a) && ld32(P(l)) == 5, "A-B-A must be noticed");
    lwarx(a, base, l); lwarx(b, base, l + 64); stwcx(b, base, l + 64, 1); stwcx(a, base, l, 7); CHECK(!ok(a), "a store to the same line must break the reservation");
    mfc(*s, 0xD0, 0x80, l, 128, 0); spu_rdch(s->c, 27); lwarx(b, base, l + 4); stwcx(b, base, l + 4, 1); mfc(*s, 0xB4, 0x80, l, 128, 0); CHECK(spu_rdch(s->c, 27) == 1, "stwcx against PUTLLC");
    mfc(*s, 0xD0, 0x80, l, 128, 0); spu_rdch(s->c, 27); st8(P(l + 127), 3); mfc(*s, 0xB4, 0x80, l, 128, 0); CHECK(spu_rdch(s->c, 27) == 1, "plain store against PUTLLC");
    ldarx(a, base, l); CHECK(spu_add(*s, l, { 8 })); stdcx(a, base, l, 1); CHECK(!ok(a), "PUTLLC against stdcx");
    mfc(*s, 0xB4, 0x80, l, 128, 0); CHECK(spu_rdch(s->c, 27) == 1, "PUTLLC without reservation");
    memset(s->ls + 0x100, 0x5A, 128); mfc(*s, 0xB0, 0x100, l, 128, 0); CHECK(spu_rdch(s->c, 27) == 2 && !memcmp(P(l), s->ls + 0x100, 128), "PUTLLUC");
    spu_delete(s);
}
static void test_atomics() { // counters in one line: 0 by everybody, 4 by PPU threads, 8 by SPUs, 64 bits at 16 by stdcx, plain stores at 12 and 24
    u32 l = galloc(128); const u32 n = 200000; std::vector<std::thread> t; std::atomic<bool> stop{ false }; std::atomic<u64> lost{ 0 }, plain{ 0 }, spu_fail{ 0 };
    for (int i = 0; i < 3; i++) t.emplace_back([=] {
        PPUContext c{}; u8* base = g_mem;
        for (u32 k = 0; k < n; k++) {
            do { u32 v = lwarx(c, base, l); stwcx(c, base, l, v + 1); } while (!c.cr[2]);
            do { u32 v = lwarx(c, base, l + 4); stwcx(c, base, l + 4, v + 1); } while (!c.cr[2]);
            if (!(k & 7)) do { u64 v = ldarx(c, base, l + 16); stdcx(c, base, l + 16, v + 0x100000001ull); } while (!c.cr[2]);
        }
    });
    for (int i = 0; i < 3; i++) t.emplace_back([=, &spu_fail] {
        SpuThread* s = spu_new("t"); u64 f = 0; for (u32 k = 0; k < n; k++) while (!spu_add(*s, l, { 0, 8 })) f++; spu_fail += f; spu_delete(s);
    });
    for (u32 o : { 12u, 24u }) t.emplace_back([=, &stop, &lost, &plain] { // only this thread writes the word, so it must always read back its own value
        u32 i = 0; while (!stop) { st32(P(l + o), ++i); for (int k = 0; k < 40; k++) if (ld32(P(l + o)) != i) { lost++; break; } } plain += i;
    });
    for (int i = 0; i < 6; i++) t[i].join(); stop = true; t[6].join(); t[7].join();
    CHECK(ld32(P(l)) == 6 * n, "%u", ld32(P(l))); CHECK(ld32(P(l + 4)) == 3 * n); CHECK(ld32(P(l + 8)) == 3 * n); CHECK(ld64(P(l + 16)) == 3 * (n / 8) * 0x100000001ull); CHECK(lost == 0, "%llu plain stores lost", lost.load());
    printf("  %u conditional stores, %llu plain stores, %llu PUTLLC retries\n", 6 * n + 3 * n, plain.load(), spu_fail.load());
}

// The job manager's record {u16 announced, u16 next job to take, u16 job of SPU 0..5 (0xFFFF = none)}. Taking a job changes "next" and the SPU's own
// entry in one PUTLLC. The engine (0x3C9760) reads the entries in order with plain loads; the smallest is the oldest job that may still run. If it sees
// the new "next" but not yet the entry of the SPU, it takes a job for done that has only begun, and frees its data.
static void test_handover() {
    u32 l = galloc(128); u64 early = 0, reads = 0; const u32 jobs = 50000; SpuThread* s = spu_new("t");
    for (u32 round = 0; round < 12; round++) {
        memset(P(l), 0xFF, 16); st16(P(l), (u16)jobs); st16(P(l + 2), 0); std::atomic<u32> finished{ 0 }; std::atomic<bool> stop{ false }; std::atomic<u64> e{ 0 }, r{ 0 }; std::vector<std::thread> t;
        for (int k = 0; k < 2; k++) t.emplace_back([&] { while (!stop) { u16 m = 0xFFFF; for (u32 i = 1; i < 8; i++) m = std::min(m, ld16(P(l + i * 2))); e += m > finished; r++; } });
        auto change = [&](auto f) { do { mfc(*s, 0xD0, 0x1000, l, 128, 0); spu_rdch(s->c, 27); f(s->ls + 0x1000); mfc(*s, 0xB4, 0x1000, l, 128, 0); } while (spu_rdch(s->c, 27)); };
        for (u32 j = 0; j < jobs; j++) { u32 me = 2 + j % 6; change([&](u8* q) { st16(q + 2, (u16)(j + 1)); st16(q + me * 2, (u16)j); }); for (int i = 0; i < 20; i++) _mm_pause(); finished = j + 1; change([&](u8* q) { st16(q + me * 2, 0xFFFF); }); }
        stop = true; for (auto& x : t) x.join(); early += e; reads += r;
    }
    spu_delete(s); CHECK(early == 0, "a job was taken for done too early in %llu of %llu reads", early, reads); printf("  %u jobs, %llu reads\n", 12 * jobs, reads);
}

// ---- 2. DMA
static void test_dma() {
    u32 g = galloc(0x20000); SpuThread* s = spu_new("t"); auto tags = [&](u32 m, u32 mode) { spu_wrch(s->c, 22, m); spu_wrch(s->c, 23, mode); return spu_rdch(s->c, 24); };
    for (u32 i = 0; i < 0x20000; i++) P(g)[i] = (u8)(i * 7 + (i >> 8));
    for (u32 n : { 1u, 2u, 4u, 8u, 16u, 48u, 128u, 0x4000u }) {
        memset(s->ls + 0x10000, 0, 0x8000); u32 o = n < 16 ? n : 0; mfc(*s, 0x40, 0x10000 + o, g + 0x80 + o, n, 3); CHECK(!memcmp(s->ls + 0x10000 + o, P(g + 0x80 + o), n) && !s->ls[0x10000 + o + n], "GET %X", n);
        mfc(*s, 0x22, 0x10000 + o, g + 0x10000 + o, n, 3); CHECK(!memcmp(P(g + 0x10000 + o), s->ls + 0x10000 + o, n), "PUTF %X", n);
    }
    CHECK(tags(0xFF, 2) == 0xFF);
    // list: sizes 32, 4 (takes the low address bits of the EA), 0, 0x3FF0
    u32 list[] = { 32, g, 4, g + 0x104, 0, 0, 0x3FF0, g + 0x400 }; for (u32 i = 0; i < 8; i++) ls_w32(*s, 0x3000 + i * 4, list[i]);
    memset(s->ls + 0x8000, 0xEE, 0x5000); mfc(*s, 0x44, 0x8000, 0x3000, 32, 5);
    CHECK(!memcmp(s->ls + 0x8000, P(g), 32) && !memcmp(s->ls + 0x8024, P(g + 0x104), 4) && s->ls[0x8020] == 0xEE && !memcmp(s->ls + 0x8030, P(g + 0x400), 0x3FF0));
    // stall after the first of two elements; a command with a barrier behind it has to wait, one on another tag does not
    u32 st[] = { 0x80000010, g + 0x20, 0x10, g + 0x40 }; for (u32 i = 0; i < 4; i++) ls_w32(*s, 0x3100 + i * 4, st[i]);
    memset(s->ls + 0x9000, 0, 256); spu_wrch(s->c, 1, 2); CHECK(spu_rchcnt(s->c, 0) == 0); mfc(*s, 0x44, 0x9000, 0x3100, 16, 5); mfc(*s, 0x41, 0x9040, g, 16, 5); mfc(*s, 0x40, 0x9080, g, 16, 6);
    CHECK(!memcmp(s->ls + 0x9000, P(g + 0x20), 16) && !s->ls[0x9010] && !s->ls[0x9040 + 1] && !memcmp(s->ls + 0x9080, P(g), 16));
    CHECK(s->c.int_pending && spu_rchcnt(s->c, 0) == 1 && spu_rdch(s->c, 0) == 2 && tags(0x60, 0) == 0x40 && spu_rchcnt(s->c, 25) == 1 && spu_rdch(s->c, 25) == 0x20 && spu_rchcnt(s->c, 25) == 0);
    spu_wrch(s->c, 2, 2); CHECK(!s->c.int_pending); spu_wrch(s->c, 26, 5);
    CHECK(tags(0x60, 2) == 0x60 && !memcmp(s->ls + 0x9010, P(g + 0x40), 16) && !memcmp(s->ls + 0x9040, P(g), 16) && s->held.empty());
    spu_delete(s);
}

// ---- 3. waiting for a lost reservation
static void test_lockline() {
    u32 l = galloc(128); std::atomic<u32> seen{ 0 }; std::atomic<double> cpu{ 0 }; std::atomic<bool> stop{ false };
    std::thread t([&] {
        SpuThread* s = spu_new("t"); spu_wrch(s->c, 1, 0x400); u32 want = 1;
        while (!stop) {
            mfc(*s, 0xD0, 0x80, l, 128, 0); spu_rdch(s->c, 27);
            if (ls32(*s, 0x80) >= want) { seen = want++; continue; }
            u32 e = spu_rdch(s->c, 0); spu_wrch(s->c, 2, e);
        }
        FILETIME a, b, k, u; GetThreadTimes(GetCurrentThread(), &a, &b, &k, &u); cpu = (k.dwLowDateTime + u.dwLowDateTime) * 1e-7; spu_delete(s);
    });
    timeBeginPeriod(1); PPUContext c{}; u8* base = g_mem; double worst = 0, sum = 0; const int n = 100;
    for (u32 i = 1; i <= n; i++) { Sleep(10); double a = seconds(); do { u32 v = lwarx(c, base, l); stwcx(c, base, l, v + 1); } while (!c.cr[2]); while (seen != i) _mm_pause(); a = seconds() - a; sum += a; worst = std::max(worst, a); }
    Sleep(50); double a = seconds(); st32(P(l), n + 1); while (seen != n + 1 && seconds() - a < 1) _mm_pause(); double p = seconds() - a; CHECK(seen == n + 1, "plain store not noticed");
    stop = true; st32(P(l), n + 2); t.join();
    printf("  wake-up after a conditional store %.0f us on average, %.0f us at worst; after a plain store %.1f ms; %.0f ms CPU for 1 s of waiting\n", sum / n * 1e6, worst * 1e6, p * 1e3, cpu.load() * 1e3);
    CHECK(sum / n < 0.0004); CHECK(cpu < 0.3);
}

// Says what things looked like when a test does not finish.
static std::atomic<int> progress{ 0 };
static void watchdog(std::initializer_list<u32> lines) {
    std::vector<u32> l(lines); std::thread([l] {
        for (int last = -1;;) { Sleep(5000); int p = progress; if (p == last && p) { for (u32 a : l) { printf("  %08X:", a); for (u32 i = 0; i < 32; i++) printf("%s%08X", i % 8 ? " " : "\n    ", ld32(P(a + i * 4))); printf("\n"); } printf("FAIL: no progress for 5 s\n"); TerminateProcess(GetCurrentProcess(), 1); } last = p; }
    }).detach();
}
// ---- library set-up shared by the scheduler tests
static u32 spurs_new(u32 nspus) {
    u32 a = galloc(512), s = galloc(4096); CHECK(lib("_cellSpursAttributeInitialize", a, 2, 0x240001, nspus, 0x80, 0x258, 0) == 0);
    CHECK(lib("cellSpursInitializeWithAttribute", s, a) == 0); return s;
}
static u32 taskset_new(u32 spurs, u32 max_contention) {
    u32 a = galloc(512), t = galloc(0x1900), p = galloc(16); memset(P(p), 8, 8); CHECK(lib("_cellSpursTasksetAttributeInitialize", a, 1, 0x240001, 0, p, max_contention) == 0);
    CHECK(lib("cellSpursCreateTasksetWithAttribute", spurs, t, a) == 0); return t;
}

// ---- 4. EDGE zlib: real tasks that wait on a queue, real PPU library
static void run_inflate(u32 s, int tasks, int rounds, u32 singles, bool idle) {
    FILE* f = fopen(data_file, "rb"); if (!f) { CHECK(false, "no test data"); return; }
    struct Item { u32 raw, packed, src, size, dst; std::vector<u8> want; }; std::vector<Item> v; u32 n = 0; fread(&n, 4, 1, f);
    for (u32 i = 0; i < n; i++) { Item t; fread(&t.raw, 4, 1, f); fread(&t.packed, 4, 1, f); t.want.resize(t.raw); fread(t.want.data(), 1, t.raw, f); t.src = galloc(t.packed + 16) + i % 16; fread(P(t.src), 1, t.packed, f); t.dst = galloc(t.raw + 128) + 16 + (i % 3) * 16; v.push_back(std::move(t)); }
    fclose(f);
    u32 ts = taskset_new(s, 8), flag = galloc(128), counter = galloc(128), depth = 5, q = galloc(128 + depth * 32), at = galloc(32);
    // The EDGE library's one-time set-up, minus its atexit registration, which needs a C runtime that was started.
    st32(P(at), 2); st32(P(at + 4), 0x20); CHECK(lib("sys_lwmutex_create", 0xFE1820, at) == 0); st32(P(0xFE1838), 1);
    CHECK(lib("_cellSpursEventFlagInitialize", 0, ts, flag, 0, 1) == 0); CHECK(lib("cellSpursEventFlagAttachLv2EventQueue", flag) == 0);
    CHECK((u32)guest(0x3C8FB0, ts, depth, q, 128 + depth * 32, 2) == q);               // edge: create the queue
    for (int i = 0; i < tasks; i++) CHECK((u32)guest(0x3C8F50, ts, galloc(0xC00), q) == (u32)i); // edge: create an inflate task
    watchdog({ q, flag, ts, s, counter });
    double t0 = seconds(); u64 bytes = 0;
    for (int r = 0; r < rounds; r++) {
        for (auto& t : v) memset(P(t.dst - 16), 0xCD, t.raw + 32);
        st32(P(counter), (u32)v.size());
        for (auto& t : v) { progress++; bytes += t.raw; guest(0x3C8E40, q, t.src, t.packed, t.dst, t.raw, counter, flag, 1, 1); } // edge: add an element. Blocks while the queue is full.
        u32 m = galloc(16); st16(P(m), 1); CHECK(lib("cellSpursEventFlagWait", flag, m, 1) == 0); CHECK(ld16(P(m)) == 1); CHECK(ld32(P(counter)) == 0);
        for (size_t i = 0; i < v.size(); i++) { auto& t = v[i]; u32 bad = 0; while (bad < t.raw && P(t.dst)[bad] == t.want[bad]) bad++; CHECK(bad == t.raw, "item %zu differs at %u of %u", i, bad, t.raw); CHECK(P(t.dst)[-1] == 0xCD && P(t.dst)[t.raw] == 0xCD, "item %zu: wrote outside", i); }
    }
    if (rounds) printf("  %zu streams, %.1f MB in %.0f ms\n", v.size() * rounds, bytes / 1e6, (seconds() - t0) * 1e3);
    // Elements one by one, each while the consumers are on their way to sleep: a signal may come before its receiver waits.
    if (u32 n = singles) {
        Item& t = v[0]; t0 = seconds();
        for (u32 i = 0; i < n; i++) { progress++; st32(P(counter), 1); guest(0x3C8E40, q, t.src, t.packed, t.dst, t.raw, counter, 0, 0, 1); while (ld32(P(counter))) _mm_pause(); for (u32 k = i % 64; k--;) _mm_pause(); }
        printf("  %u single elements, %.1f us each\n", n, (seconds() - t0) / n * 1e6);
    }
    if (idle) { Sleep(100); u64 c0 = find_inst(s)->bells[0].epoch; double cpu = cpu_seconds(); Sleep(1000); cpu = cpu_seconds() - cpu; printf("  idle: %.0f ms CPU per second, %llu wake-ups\n", cpu * 1e3, find_inst(s)->bells[0].epoch.load() - c0); CHECK(cpu < 0.05, "workers do not idle"); }
    while (any(set_load(P(ts + T_RUNNING))) || any(set_load(P(ts + T_READY)))) Sleep(1); // they go back to the queue after the last event
    CHECK(count(set_load(P(ts + T_WAITING))) == (u32)tasks, "all tasks wait for work");
    CHECK(lib("cellSpursEventFlagDetachLv2EventQueue", flag) == 0); CHECK(lib("cellSpursFinalize", s) == (CORE_E | E_BUSY));
    CHECK(lib("cellSpursShutdownTaskset", ts) == 0); CHECK(lib("cellSpursJoinTaskset", ts) == 0);
}
static void test_inflate() { u32 s = spurs_new(4); run_inflate(s, 6, 6, 5000, true); run_inflate(s, 1, 0, 50000, false); CHECK(lib("cellSpursFinalize", s) == 0); }

// ---- 5. WWS job manager: engine code builds and adds jobs, policy0 and wws22 run on the workers. wws22 writes a word when it runs.
extern u64 spurs_lost_wakes(); // spurs.cpp
static void run_jobs(u32 s, u32 ROUNDS, bool shared, const u32 LISTS = 3, const u32 JOBS = 500, bool closed = false) { // closed: the last SPU may not run them
    u32 prio = galloc(16), code = galloc(16), out = galloc(LISTS * JOBS * 4), info = galloc(64), pool = galloc(LISTS * JOBS * 384), lists[3]; memset(P(prio), 8, 6); if (closed) st8(P(prio + 5), 0);
    guest(0x3CCAE8, code, 0xD81900, 0x310, 0);                                          // code reference
    for (u32 i = 0; i < LISTS; i++) {
        u32 entries = 0x400, size = (entries * 8 + 0x107) & ~0x7Fu, o = lists[i] = galloc(64);
        guest(0x3CC580, o, galloc(size), size, 0xBD9478); guest(0x3C9D28, o, s, prio, 5, 0x10, 0); // list, then its workload
    }
    watchdog({ lists[0], ld32(P(lists[0])), s });
    double t0 = seconds(), worst = 0;
    for (u32 r = 0; r < ROUNDS; r++) {
        if (JOBS == 1) for (double x = seconds(); seconds() - x < 150e-6;) {} // long enough for the workers to fall asleep
        memset(P(out), 0, LISTS * JOBS * 4); double a = seconds(); u32 used = 0;
        for (u32 i = 0; i < LISTS; i++) { progress++; guest(0x3CB818, lists[i]); guest(0x3CC3B0, lists[i]); } // restart the list, as the engine does before filling it
        for (u32 j = 0; j < JOBS; j++) for (u32 i = 0; i < LISTS; i++) {
            u32 b = pool + used, buf = b + 128, user = b + 32, cmd = b + 48, id = b + 64, ea = out + (j * LISTS + i) * 4;
            st32(P(user), ea); st32(P(user + 4), (r + 1) * 1000000 + j * LISTS + i);
            guest(0x7A8400, b, buf, 0x100); guest(0x7A8440, b); u32 pages = (u32)guest(0x3CC7D0, code);
            guest(0x7A8468, b, 0, 1, 0x10, pages); guest(0x7A8730, b, 0, 0, code, 2); guest(0x7A8610, b, 1); guest(0x7A8698, b, 0, 0); guest(0x7A86E0, b, user, 0x10); guest(0x7A8640, cmd, b);
            guest(0x3CBFA8, id, lists[i], ld64(P(cmd)), 8); used += 384;
        }
        for (u32 i = 0; i < LISTS; i++) for (;;) { // the engine's test for "all done": ready count zero, and after that contention zero
            u32 w = ld32(P(lists[i] + 8)); lib("cellSpursGetWorkloadInfo", s, w, info); if (ld8(P(info + 0x23))) continue; lib("cellSpursGetWorkloadInfo", s, w, info); if (!ld8(P(info + 0x20))) break;
        }
        worst = std::max(worst, seconds() - a); u32 bad = 0; for (u32 k = 0; k < LISTS * JOBS; k++) bad += ld32(P(out + k * 4)) != (r + 1) * 1000000 + k; CHECK(!bad, "round %u: %u jobs missing", r, bad);
    }
    double t = seconds() - t0; Inst* in = find_inst(s); printf("  %llu jobs, %.2f us each including the PPU side\n", in->jobs.load(), t / (LISTS * JOBS * ROUNDS) * 1e6);
    CHECK(in->jobs == LISTS * JOBS * ROUNDS, "%llu", in->jobs.load());
    if (!shared) { Sleep(50); double cpu = cpu_seconds(); Sleep(1000); cpu = cpu_seconds() - cpu; printf("  idle: %.0f ms CPU per second\n", cpu * 1e3); CHECK(cpu < 0.05, "workers do not idle"); }
    for (u32 i = 0; i < LISTS; i++) guest(0x3C9B00, lists[i]);                           // shutdown, wait, remove
}
static void test_jobs() { u32 s = spurs_new(5); run_jobs(s, 40, false); CHECK(lib("cellSpursFinalize", s) == 0); }
// One job at a time to sleeping workers, on a list that the last SPU may not serve, as the game's MP3 decoder: with KZ_WAKE_FEW the one worker woken must be one that can take it.
static void test_closed() { u32 s = spurs_new(6); const u64 a = spurs_lost_wakes(); run_jobs(s, 3000, true, 1, 1, true); CHECK(spurs_lost_wakes() == a, "%llu wake-ups lost", spurs_lost_wakes() - a); CHECK(lib("cellSpursFinalize", s) == 0); }
static void test_single() { u32 s = spurs_new(6); const u64 a = spurs_lost_wakes(); run_jobs(s, 3000, true, 1, 1, false); CHECK(spurs_lost_wakes() == a, "%llu wake-ups lost", spurs_lost_wakes() - a); CHECK(lib("cellSpursFinalize", s) == 0); }
// A list is only reported as done when the lists whose jobs add jobs to it are done as well: the engine empties it after that answer (issue 70, docs/STATUS.md).
static void test_fed() {
    u32 s = spurs_new(2), prio = galloc(16), info = galloc(64), id[3], lists[3]; memset(P(prio), 8, 6);
    for (u32 i = 0; i < 3; i++) { u32 o = lists[i] = galloc(64); guest(0x3CC580, o, galloc(0x2180), 0x2180, 0xBD9478); guest(0x3C9D28, o, s, prio, 5, 0x10, 0); id[i] = ld32(P(o + 8)); }
    Inst* in = find_inst(s); const u32 A = id[0], B = id[1], C = id[2];
    auto cont = [&](u32 w) { CHECK(lib("cellSpursGetWorkloadInfo", s, w, info) == 0); return (u32)ld8(P(info + 0x20)); };
    auto idle = [&] { for (int i = 0; i < 2000; i++) { bool busy = false; { std::lock_guard l(in->m); for (u32 w : id) busy |= in->w[w].cont || ld8(P(s + w)); } if (!busy) return true; Sleep(1); } return false; };
    auto busy = [&](u32 w, int n) { std::lock_guard l(in->m); in->w[w].cont += n; };        // as if an SPU ran it
    CHECK(lib("cellSpursReadyCountStore", s, C, 1) == 0); CHECK(idle()); SpuThread* ran = nullptr; for (auto& w : in->workers) if (w->spu->line_stored) ran = w->spu; CHECK(ran); if (!ran) return;
    busy(B, 1); CHECK(cont(A) == 0, "nobody has added anything to A yet"); busy(B, -1);
    Worker me; me.in = in; me.wid = (int)B; SpuThread* t = spu_new("test"); t->owner = &me; t->watch_line = s; t->line_stored = ran->line_stored;
    mfc(*t, 0xD0, 0x80, s, 128, 0); CHECK(spu_rdch(t->c, 27) == 4); t->ls[0x80 + A] = 1; mfc(*t, 0xB4, 0x80, s, 128, 0); CHECK(spu_rdch(t->c, 27) == 0); // a job of B adds one to A
    CHECK(idle()); CHECK(cont(A) == 0); CHECK(cont(B) == 0);
    busy(B, 1); CHECK(cont(A) == 1, "B still runs"); CHECK(cont(C) == 0, "nothing adds to C"); busy(B, -1); CHECK(cont(A) == 0, "B is done");
    busy(A, 1); CHECK(cont(B) == 0, "it does not go the other way"); busy(A, -1);
    double a = seconds(); busy(B, 1); while (cont(A) && seconds() - a < 5) {} a = seconds() - a; CHECK(a > 1.9 && a < 3, "gives up after %.1f s", a); busy(B, -1); CHECK(cont(A) == 0);
    busy(B, 1); CHECK(cont(A) == 1, "and waits again the next time"); busy(B, -1);
    guest(0x3C9B00, lists[1]); CHECK(!in->fed_by[A], "a removed list feeds nobody"); guest(0x3C9B00, lists[0]); guest(0x3C9B00, lists[2]); spu_delete(t);
    CHECK(lib("cellSpursFinalize", s) == 0);
}
// Jobs and waiting tasks compete for the same SPUs, so the job manager has to give SPUs up at its polls and take them back.
static void test_mixed() {
    u32 s = spurs_new(3); 
    on_guest_threads({ [=] { run_inflate(s, 6, 30, 0, false); }, [=] { run_jobs(s, 400, true); } });
    CHECK(lib("cellSpursFinalize", s) == 0);
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    setvbuf(stdout, nullptr, _IONBF, 0); data_file = argv[2]; FILE* f = fopen(argv[1], "rb"); if (!f) return 2;
    _fseeki64(f, 0, SEEK_END); std::vector<u8> elf((size_t)_ftelli64(f)); rewind(f); fread(elf.data(), 1, elf.size(), f); fclose(f);
    mem_init(); u64 ph = ld64(&elf[32]);
    for (u32 i = 0, n = ld16(&elf[56]); i < n; i++) { u8* p = &elf[ph + i * 56]; u32 va = (u32)ld64(p + 16), msz = (u32)ld64(p + 40); if (ld32(p) == 1 && msz) { mem_commit(va, msz); memcpy(g_mem + va, &elf[ld64(p + 8)], (u32)ld64(p + 32)); } }
    if (const char* e = kz_game_attach(nullptr)) { printf("%s\n", e); return 2; } // the game code is linked in
    kz_func_table[(HOOK - kz_text_begin) / 4] = hook; heap_at = mem_alloc(64 << 20, 0x10000); heap_end = heap_at + (64 << 20);
    struct { const char* name; void (*fn)(); bool guest; } tests[] = { { "rules", test_rules }, { "atomics", test_atomics }, { "handover", test_handover }, { "dma", test_dma }, { "lockline", test_lockline }, { "inflate", test_inflate, true }, { "jobs", test_jobs, true }, { "single", test_single, true }, { "closed", test_closed, true }, { "fed", test_fed, true }, { "mixed", test_mixed, true } };
    for (auto& t : tests) { if (argc > 3 && strcmp(argv[3], t.name)) continue; int before = failures; double a = seconds(); printf("%s\n", t.name); if (t.guest) on_guest_threads({ t.fn }); else t.fn(); printf("  %s, %.1f s\n", failures == before ? "ok" : "FAILED", seconds() - a); }
    printf("%d checks, %d failed\n", checks.load(), failures); fflush(stdout); if (kz_at_exit) kz_at_exit(); TerminateProcess(GetCurrentProcess(), failures ? 1 : 0);
}
