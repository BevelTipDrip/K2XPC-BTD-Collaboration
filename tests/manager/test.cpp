// manager.h: the list of the job manager, with workers that take from it natively, workers that do it as the translated manager does (a model of it, from docs/SPURS.md and its code), and workers that go from one to the other, while a main
// thread and jobs put entries there. Each job once; nothing passes for done that is not; no job behind a barrier begins before it is open; no worker sleeps while there is work; the list is empty at the end and is used again. And the form of a
// job's commands: what is known, what is not, and what the job then finds in its local store.
#include <manager.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <random>
#include <thread>
#include <vector>
#define NOMINMAX
#include <windows.h>
#pragma comment(lib, "synchronization.lib")
u8* g_mem; void (*line_others)(u32, u32); void kz_log(const char*, ...) {}
u32 line_read(u32 ea, void* out) { auto& w = kz::res_word(ea); for (;;) { const u32 v = kz::res_version(w); std::atomic_signal_fence(std::memory_order_seq_cst); for (u32 i = 0; i < 128; i += 32) _mm256_storeu_si256((__m256i*)((u8*)out + i), _mm256_loadu_si256((const __m256i*)(g_mem + (ea & ~127u) + i))); std::atomic_signal_fence(std::memory_order_seq_cst); if (!((w.load(std::memory_order_acquire) ^ v) & ~kz::kResWaiters)) return v; } } // spu.cpp
static std::atomic<u64> checks, wrong; static bool check(bool ok, const char* what, u32 a = 0, u32 b = 0) { checks.fetch_add(1, std::memory_order_relaxed); if (!ok && wrong++ < 20) { printf("  wrong: %s (%u, %u)\n", what, a, b); fflush(stdout); } return ok; }

enum : u32 { SPURS = 0x10000, LIST = 0x10080, GATE = 0x10100, ARRAY = 0x20000, WORK = 0x100000, MOST = 2000, WORKERS = 6, WID = 3, READY = 8 }; // two arrays (kinds 3 and 2), MOST + 20 entries each
// A job's memory: {what it is, its number, how many more jobs it puts on the list, .}
enum : u32 { NATIVE, FOREIGN, GIVES_BACK };
static u16 row16(u32 kind, u32 k) { return _byteswap_ushort(std::atomic_ref<u16>(*(u16*)(g_mem + LIST + 0x40 + kind * 16 + k * 2)).load(std::memory_order_acquire)); }

// ---- SPURS, as in spurs.cpp: who gets a worker, and who is woken
static std::mutex m; static u32 cont; alignas(64) static std::atomic<u32> epoch; static std::atomic<u32> sleepers; static std::atomic<bool> quit; static std::atomic<u64> slept, kicks, progress;
static void kick(u32 n) { epoch.fetch_add(1); kicks++; const u32 s = sleepers.load(); if (!s) return; if (n >= s) WakeByAddressAll(&epoch); else while (n--) WakeByAddressSingle(&epoch); }
static u32 hands(u32 ready) { const u32 want = ready ? ready + 7 : 0, have = std::atomic_ref<u32>(cont).load(std::memory_order_relaxed); return want > have ? std::min<u32>(want - have, WORKERS) : 0; }
static void ready_store(u8 n) { line_update(SPURS, [&](u8* g) { std::atomic_ref<u8>(g[WID]).store(n); return true; }); if (n) kick(hands(n)); }

// ---- the jobs of a round
struct Job { std::atomic<u32> begun{ 0 }, ended{ 0 }; }; static std::vector<Job> job(MOST + 64); static std::atomic<u32> number; static u32 behind; static std::atomic<u64> by[3]; // behind: the first job that waits at the barrier
static u32 make(std::mt19937& r, u32 what, u32 more) { const u32 i = number++, ea = WORK + i * 32; st32(g_mem + ea, what); st32(g_mem + ea + 4, i); st32(g_mem + ea + 8, more); return ea; }
static void add(u32 kind, u32 ea, bool told) { // as the particle manager does it (feeder.cpp): the first free place from the announced one on
    alignas(64) u8 h[128]; line_read(LIST, h); const u32 from = ld16(h + 0x40 + kind * 16), array = ld32(h + 0x30 + kind * 4); u32 i = from; for (bool put = false; !put;) line_update(array + i * 8, [&](u8*) { std::atomic_ref<u64> e(*(u64*)(g_mem + array + i * 8)); if (e.load()) { i++; return false; } e.store(_byteswap_uint64(0x0020000100000000ull | ea)); return put = true; });
    if (++i, told || (i ^ from) & ~15u) line_update(LIST, [&](u8* l) { u8* p = l + 0x40 + kind * 16; if (i <= ld16(p)) return false; std::atomic_ref<u32> w(*(u32*)p); u32 was = w.load(); while (!w.compare_exchange_weak(was, _byteswap_ulong((_byteswap_ulong(was) & 0xFFFF) | i << 16))); return true; });
    if (std::atomic_ref<u8>(g_mem[SPURS + WID]).load() != READY) ready_store(READY);
}
static thread_local std::mt19937 rnd; static std::atomic<u32> more_from; // the kind of array that jobs add to
static void begin(u32 ea) { const u32 i = ld32(g_mem + ea + 4); check(i < number, "a job that is none", i); check(job[i].begun++ == 0, "begun twice", i); if (i >= behind) check(!ld16(g_mem + GATE), "begun before the barrier was open", i); for (u32 k = rnd() % 60; k; k--) _mm_pause(); }
static void work(u32 ea, u32 how) { const u32 i = ld32(g_mem + ea + 4); for (u32 n = ld32(g_mem + ea + 8); n; n--) add(more_from, make(rnd, rnd() % 10 ? NATIVE : FOREIGN, 0), false); for (u32 k = rnd() % 60; k; k--) _mm_pause(); by[how]++; check(job[i].ended++ == 0, "ended twice", i); }
static bool ours(u32 ea) { return ld32(g_mem + ea) != FOREIGN && (behind == ~0u || ld32(g_mem + ea + 4) >= behind); } // those before a barrier have a command that the native loop does not know: to count it down
static void after(u32 ea) { // commands of type 4: a counter that goes down once the job is reported; the last one wakes workers
    if (const u32 i = ld32(g_mem + ea + 4); i >= behind || behind == ~0u) return; bool last = false; line_update(GATE, [&](u8* g) { std::atomic_ref<u16> c(*(u16*)g); const u16 n = _byteswap_ushort(c.load()) - 1; c.store(_byteswap_ushort(n)); last = !n; return true; }); if (last) ready_store(READY); progress++;
}

// ---- the translated manager
struct Spu { u32 ea = 0, ver = 0; alignas(64) u8 was[128]; void get(u32 a, u8* to) { ver = line_read(a, was); ea = a; memcpy(to, was, 128); }
    bool put(const u8* val) { // as PUTLLC in spu.cpp: the version, all 128 bytes, then the quadwords that are other
        auto& w = kz::res_word(ea); u32 v = ver; if (!kz::res_lock_if(w, v)) return false; const bool ok = !memcmp(g_mem + ea, was, 128); if (ok) for (u32 i = 0; i < 128; i += 16) if (memcmp(was + i, val + i, 16)) { alignas(16) long long o[2], n[2]; memcpy(o, was + i, 16); memcpy(n, val + i, 16); while (!_InterlockedCompareExchange128((volatile long long*)(g_mem + ea + i), n[1], n[0], o)) {} } kz::res_unlock(w, v, ok); return ok; } };
struct Translated {
    u32 worker; bool gives_way; Spu s; struct Held { u32 ea = 0, kind = 0, taken = 0xFFFF; } held[3]; int loading = -1, running = -1, next = 0; bool again = false;
    bool take(Held& h) { // 02468
        for (;;) {
            alignas(64) u8 l[128]; s.get(LIST, l); const u32 kind = ld32(l + 8); u8* const row = l + 0x40 + kind * 16; const u32 taken = ld16(row + 2), at = ld32(l + 0x30 + kind * 4) + taken * 8; const u64 e = _byteswap_uint64(std::atomic_ref<u64>(*(u64*)(g_mem + at)).load()); const u32 type = (u32)(e >> 32) & 0xFFFF;
            if (!type) return false; st16(row + 2, (u16)(taken + 1)); st16(row, (u16)std::max<u32>(ld16(row), taken + 1)); if (type == 1) { u8* own = row + 4 + worker * 2; st16(own, (u16)std::min<u32>(ld16(own), taken)); }
            if (type == 2 && ld16(g_mem + (u32)e)) return false; if (type == 4) { st32(l + 8, (u32)e); st32(l + 12, ld32(l + 12) - 1); } if (!s.put(l) || type != 1) continue; h = { (u32)e, kind, taken }; return true;
        }
    }
    void fetch() { // 03098
        Held h; if (!take(h)) { u8 was; alignas(64) u8 l[128]; do { s.get(SPURS, l); was = l[WID]; l[WID] = 0; } while (!s.put(l)); if (!take(h)) return; bool did = false; for (;;) { s.get(SPURS, l); if (l[WID]) break; l[WID] = was; if (s.put(l)) { did = true; break; } } if (did && was) kick(hands(was)); }
        held[loading = next] = h; next = next == 2 ? 0 : next + 1;
    }
    bool stay() { if (rnd() % 64 == 0) return false; if (!gives_way) return true; manager::Entry e; if (manager::look(LIST, e) == manager::JOB && ours(e.commands)) { again = true; return false; } return true; }
    void finish(int k) { // 03390: the lowest job of this list that it still holds
        const Held h = held[k]; held[k] = {}; u32 first = 0xFFFF; for (auto& o : held) if (o.ea && o.kind == h.kind) first = std::min(first, o.taken); alignas(64) u8 l[128]; do { s.get(LIST, l); st16(l + 0x44 + h.kind * 16 + worker * 2, (u16)first); } while (!s.put(l)); after(h.ea);
    }
    void run(const manager::Entry* given) { // 02CB8. given: it starts where it has just taken this one
        bool open = true; if (given) held[0] = { given->commands, given->kind, given->taken }, loading = 0, next = 1;
        for (;;) { if (loading < 0 && open) fetch(); if (loading < 0) return; const int k = running = loading; loading = -1; const u32 ea = held[k].ea; begin(ea); if (stay()) fetch(); else open = false; work(ea, given && !k && ld32(g_mem + ea) == GIVES_BACK ? 2 : 1); finish(k); running = -1; }
    }
};
// ---- the native loop
struct Host { bool known(const manager::Entry& e) { return e.size == 32 && ours(e.commands); } bool run(const manager::Entry& e) { if (ld32(g_mem + e.commands) == GIVES_BACK) return false; begin(e.commands); work(e.commands, 0); ran = e.commands; return true; } bool stay() { return rnd() % 64 != 0; } void wake(u32 n) { kick(hands(n)); } u32 ran = 0; };
static void visit(u32 worker, bool native) {
    if (!native) { Translated t{ worker, false }; t.run(nullptr); return; }
    for (;;) {
        Host h; manager::Entry e; const manager::End end = manager::jobs(h, LIST, SPURS, WID, worker, e); if (end == manager::EMPTY || end == manager::LEAVE) return;
        Translated t{ worker, true }; t.run(end == manager::BACK ? &e : nullptr); if (!t.again) return;
    }
}
static void worker_main(u32 k, u32 seed, const u32* natives) { // spurs.cpp
    rnd.seed(seed); bool in = false;
    while (!quit) {
        u32 e = epoch.load(); { std::lock_guard g(m); if (in) cont--, in = false; const u32 ready = std::atomic_ref<u8>(g_mem[SPURS + WID]).load(); if (ready && ready + 7 > cont) cont++, in = true; }
        if (!in) { for (u32 i = 0; i < 50 && epoch.load(std::memory_order_relaxed) == e; i++) _mm_pause(); sleepers++; slept++; WaitOnAddress(&epoch, &e, 4, INFINITE); sleepers--; continue; }
        visit(k, std::atomic_ref<const u32>(*natives).load() > k); progress++;
    }
}
// ---- the main thread: sub_003C98B0 (announces), sub_003C9800 (how far is it), sub_003CA678 (all done?), sub_003C9710 (the list is empty again)
static u32 upto(u32 kind) { u32 n = row16(kind, 1); std::atomic_thread_fence(std::memory_order_seq_cst); for (u32 k = 2; k < 8; k++) n = std::min<u32>(n, row16(kind, k)); return n; }
static bool idle() { { if (std::atomic_ref<u8>(g_mem[SPURS + WID]).load()) return false; } std::atomic_thread_fence(std::memory_order_seq_cst); std::lock_guard g(m); return !cont; }
// dry: one entry at a time, just when the one before has been taken, so that it comes while a worker finds the list empty and lowers the ready count; if that one is lost, nobody else wakes anybody
static void rounds(const char* name, u32 natives, u32 times, u32 seed, u32 foreign, u32 back, bool dry = false) {
    std::mt19937 r(seed); quit = false; cont = 0; for (auto& b : by) b = 0; slept = kicks = 0; memset(g_mem + SPURS, 0, 0x180); st32(g_mem + LIST + 8, 3); u32 kind = 3; const auto array = [](u32 k) { return ARRAY + (k & 1) * (MOST + 20) * 8; }; for (u32 k : { 2u, 3u }) { st32(g_mem + LIST + 0x30 + k * 4, array(k)); for (u32 i = 2; i < 8; i++) st16(g_mem + LIST + 0x40 + k * 16 + i * 2, 0xFFFF); } memset(g_mem + ARRAY, 0, (MOST + 20) * 16);
    std::vector<std::thread> w; for (u32 k = 0; k < WORKERS; k++) w.emplace_back(worker_main, k, seed * 7 + k, &natives); u64 all = 0; const auto t0 = std::chrono::steady_clock::now(); const u64 before = wrong;
    for (u32 round = 0; round < times && wrong == before; round++) {
        const u32 sizes[4] = { 1 + r() % 4, 1 + r() % 60, 1 + r() % 600, MOST - 400 }, n = dry ? 1000 : sizes[r() % 8 ? r() % 3 : 3], batch = 1 + r() % 40, pause = r() % 3 ? r() % 400 : 0, barrier = !dry && n > 8 && r() % 5 == 0 ? 1 + r() % (n - 4) : ~0u; const bool change = !dry && r() % 3 == 0; // change: the last entry goes on in the other array
        for (auto& j : job) j.begun = j.ended = 0; number = 0; more_from = kind; behind = barrier; st16(g_mem + GATE, (u16)(barrier == ~0u ? 0 : barrier)); u32 at = 0, seen = 0; const u32 from = array(kind); std::atomic_thread_fence(std::memory_order_seq_cst);
        const auto entry = [&](u64 e) { for (;;) { std::atomic_ref<u64> p(*(u64*)(g_mem + from + at * 8)); u64 none = 0; bool put = false; line_update(from + at * 8, [&](u8*) { return put = p.compare_exchange_strong(none, _byteswap_uint64(e)); }); at++; if (put) return; } }; // (a job may have been quicker)
        const auto look = [&] { const u32 to = upto(kind); for (; seen < to; seen++) { const u64 e = _byteswap_uint64(*(u64*)(g_mem + from + seen * 8)); if ((e >> 32 & 0xFFFF) == 1) check(job[ld32(g_mem + (u32)e + 4)].ended == 1, "passes for done", seen, to); } };
        u64 last = progress; auto since = std::chrono::steady_clock::now(); const auto watch = [&] { // does anything go on?
            if (const auto t = std::chrono::steady_clock::now(); progress != last) last = progress, since = t; else if (t - since > std::chrono::seconds(10)) { printf("  wrong: %s, round %u: nothing goes on. Ready %u, %u at work, %u of %u asleep; taken %u of %u entries, %u done; jobs %u\n", name, round, g_mem[SPURS + WID], cont, sleepers.load(), WORKERS, row16(kind, 1), at, upto(kind), number.load()); exit(1); } _mm_pause(); };
        if (dry) for (u32 i = 0; i < n; i++) { const bool whole = r() % 4 == 0; while (row16(kind, 1) < at || (whole && upto(kind) < at)) watch(); for (u32 k = r() % 2 ? r() % 12 : r() % 120; k; k--) _mm_pause(); const u32 ea = make(r, r() % 1000 < foreign ? FOREIGN : NATIVE, 0); add(kind, ea, r() % 2); at++; look(); }
        else for (u32 i = 0; i < n;) {
            for (u32 k = 0; k < batch && i < n; k++, i++) { if (i == barrier) entry(0x0000000200000000ull | GATE); if (r() % 50 == 0) entry(0x0000000300000000ull); const u32 q = r() % 1000; entry(0x0020000100000000ull | make(r, q < foreign ? FOREIGN : q < foreign + back ? GIVES_BACK : NATIVE, barrier == ~0u && !change && at < MOST - 500 && r() % 40 == 0 ? r() % 6 : 0)); }
            if (change && i == n) entry(0x0000000400000000ull | (kind ^ 1));
            line_update(LIST, [&](u8* l) { u8* p = l + 0x40 + kind * 16; if (at <= ld16(p)) return false; std::atomic_ref<u32> a(*(u32*)p); u32 was = a.load(); while (!a.compare_exchange_weak(was, _byteswap_ulong((_byteswap_ulong(was) & 0xFFFF) | at << 16))); return true; }); ready_store(READY); look(); for (u32 k = pause; k; k--) _mm_pause();
        }
        for (;;) { // all before its end done, and nobody at it any more
            u32 end = 0; while (*(u64*)(g_mem + from + end * 8)) end++; look(); if (upto(kind) >= end && idle()) { look(); bool more = false; for (u32 i = 0; i < number; i++) more |= job[i].ended != 1; if (*(u64*)(g_mem + from + end * 8)) continue; check(!more, "nobody is at work, but not all is done", number, round); break; }
            watch();
        }
        check(row16(kind, 1) >= at, "taken", row16(kind, 1), at); check(row16(kind, 0) >= row16(kind, 1), "announced less than taken", row16(kind, 0), row16(kind, 1)); for (u32 k = 2; k < 8; k++) check(row16(kind, k) == 0xFFFF, "a worker still has a job", k, row16(kind, k)); check(!ld16(g_mem + GATE), "the barrier", ld16(g_mem + GATE)); all += number;
        for (u32 k = 2; k < 8; k++) st16(g_mem + LIST + 0x40 + kind * 16 + k * 2, 0xFFFF); std::atomic_thread_fence(std::memory_order_seq_cst); st16(g_mem + LIST + 0x42 + kind * 16, 0); st16(g_mem + LIST + 0x40 + kind * 16, 0); memset(g_mem + from, 0, (MOST + 20) * 8); if (change) kind ^= 1; check(ld32(g_mem + LIST + 8) == kind, "the array in use", ld32(g_mem + LIST + 8), kind);
    }
    quit = true; epoch++; WakeByAddressAll(&epoch); for (auto& t : w) { while (!WaitForSingleObject((HANDLE)t.native_handle(), 1) == 0) {} WakeByAddressAll(&epoch); } for (auto& t : w) t.join(); const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    printf("%-44s %8llu jobs in %u rounds: %llu natively, %llu by the translated manager, %llu given back to it; %llu times asleep, %llu calls; %.2f us a job\n", name, all, times, by[0].load(), by[1].load(), by[2].load(), slept.load(), kicks.load(), s * 1e6 / all); fflush(stdout);
}

// ---- what a job's commands say, and what the job finds
static void forms() {
    SpuThread t; t.ls = (u8*)_aligned_malloc(kz::kSpuLsSize, 128); manager::Plan p; u8 c[256]{}; const auto put = [&](std::initializer_list<u32> v) { memset(c, 0, sizeof c); u32 at = 0; for (u32 x : v) st32(c + at, x), at += 4; };
    const u32 big[] = { 0x200, 0x10060100, 0x220, 0x16040100, 0x240, 0x1A010100, 0x260, 0x1CB60100, 0x01D0A400, 0x200000, 0x0368A420, 0x210000, 0x440, 0, 0x002C460 & 0xFFFF | 0x00080000, 0x220000, 0x600, 15, 0xA00, 0, 0, 0, 1, 2, 3, 4 };
    memset(c, 0, 256); for (u32 i = 0; i < std::size(big); i++) st32(c + i * 4, big[i]); const u32 size = 112; const bool ok = manager::read(c, size, p); check(ok, "a known form is not known"); if (!ok) return;
    check(p.program == 0 && p.arguments == 80, "arguments", p.program, p.arguments); check(p.made == 15 && p.filled == 15, "rooms", p.made, p.filled); check(p.room[1].size == 0xDA0 && p.room[1].ea == 0x210000 && p.room[1].page == 0x16 && p.room[1].kb == 4, "room 1", p.room[1].size, p.room[1].page);
    // room 3 from a list: three pieces, the first two lie one behind the other
    const u32 list[] = { 0x1000, 0x300000, 0x400, 0x301000, 0, 0, 0x2000, 0x400000 }; for (u32 i = 0; i < 8; i++) st32(g_mem + 0x220000 + i * 4, list[i]); t.later_n = 0; check(manager::lay_out(t, p, nullptr), "a known list is not known");
    const auto note = [&](u32 k, u32 ls, u32 ea, u32 n) { check(k < t.later_n && t.later[k].ls == ls && t.later[k].ea == ea && t.later[k].size == n, "note", k, k < t.later_n ? t.later[k].size : 0); }; check(t.later_n == 4, "notes", t.later_n); note(0, 0x4000, 0x200000, 0x740); note(1, 0x5800, 0x210000, 0xDA0); note(2, 0x7000, 0x300000, 0x1400); note(3, 0x8400, 0x400000, 0x2000);
    const auto room = [&](u32 k) { const u32 e = ld32(t.ls + manager::AT_ROOMS + k * 4); return t.ls[manager::AT_PLACES + (e & 255)] * (e >> 16 & 255) + (e >> 24) << 10; }; for (u32 k = 0; k < 4; k++) check(room(k) == p.room[k].page << 10, "where a room is", k, room(k)); check(!ld32(t.ls + manager::AT_ROOMS + 16), "a room too many");
    const u32 d = ld32(t.ls + manager::AT_BUFFERS + 8); check((d & 0x3FFF00) >> 4 == 0xDA0 && ld32(t.ls + manager::AT_BUFFERS + 12) == 0x210001, "buffer 1", d);
    st32(g_mem + 0x220000, 0x80001000); check(!manager::lay_out(t, p, nullptr), "a list that stops in between"); st32(g_mem + 0x220000, 0x1008); check(!manager::lay_out(t, p, nullptr), "a list of other sizes"); st32(g_mem + 0x220000, 0x4000); for (u32 i = 1; i < 4; i++) st32(g_mem + 0x220000 + i * 8, 0x4000); st32(g_mem + 0x220000 + 4, 0x300000); manager::Plan small = p; small.room[3].kb = 32; check(!manager::lay_out(t, small, nullptr), "a list longer than its room");
    // each word that is another: known only where it says the same
    const auto good = [&](u32 i, u32 v, bool want, const char* what) { const u32 was = ld32(c + i * 4); st32(c + i * 4, v); check(manager::read(c, size, p) == want, what, i, v); st32(c + i * 4, was); };
    good(8, 0x01D0B400, false, "stored after the job"); good(8, 0x01D08400, true, "loaded always"); good(8, 0x01D0A401, false, "a second buffer of the room"); good(8, 0x01D2A400, false, "a bit that is not known"); good(8, 0x01D0A600, false, "an unknown command"); good(1, 0x10060200, false, "a room of two"); good(1, 0x08060100, false, "a room in the job manager"); good(1, 0xFC060100, false, "a room past the end"); good(0, 0x220, false, "a room twice");
    good(9, 0, false, "nothing to load"); good(9, 0x200001, false, "a bit in the address"); good(8, 0x01D02400, false, "a program that is not loaded"); good(10, 0x0768A420, false, "more than its room"); good(16, 0x800, false, "a counter to count down"); good(18, 0xA40, false, "begins elsewhere"); good(18, 0, false, "never begins"); good(6, 0, false, "a buffer without a room"); good(12, 0, true, "a room with nothing said of it"); check(!manager::read(c, 80, p), "no arguments"); check(!manager::read(c, 72, p), "an odd length"); check(!manager::read(c, 272, p), "too long"); _aligned_free(t.ls);
}
int main(int argc, char** argv) {
    g_mem = (u8*)VirtualAlloc(nullptr, 1ull << 32, MEM_RESERVE, PAGE_READWRITE); VirtualAlloc(g_mem, 0x500000, MEM_COMMIT, PAGE_READWRITE); kz::res_yield = [] { SwitchToThread(); }; const u32 n = argc > 1 ? atoi(argv[1]) : 1500;
    forms(); for (u32 natives : { 6u, 3u, 0u }) rounds(natives == 6 ? "one at a time, all natively" : natives ? "one at a time, three and three" : "one at a time, by the translated manager", natives, n / 3, 7 + natives, 0, 0, true); rounds("one at a time, from one to the other", 6, n / 3, 20, 200, 0, true); rounds("all natively", 6, n, 1, 0, 0); rounds("all by the translated manager", 0, n, 2, 0, 0); rounds("three and three", 3, n, 3, 0, 0); rounds("from one to the other: 5 % not native", 6, n, 4, 50, 20); rounds("half of them not native, three and three", 3, n, 5, 500, 100); rounds("most not native, one of six natively", 1, n, 6, 800, 50);
    printf("manager: %llu checks, %llu wrong\n", checks.load(), wrong.load()); return wrong != 0;
}
