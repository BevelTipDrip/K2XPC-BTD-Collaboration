// Tests (KZ_FREE_TRACE=1) for memory of the engine's main heap that is written by someone who should not: kept in tools/debug, not built (README there).
// - every block the engine frees or is handed (the locked wrappers of its heap) gets the time, per 16 bytes of main memory, and a free its guest stack;
// - every DMA of an SPU into main memory goes into a ring per SPU thread, with the job that did it and the first bytes; one into a block that was
//   handed out after the job began is logged at once (the job cannot have been given it);
// - sub_006A4198, which sets a value and calls the objects listening to it, is done here, and a listener that is no object any more is logged with
//   the SPU writes over it and left out;
// - a FATAL lists the SPU writes near what the registers point to.
#include "runtime.h"
#include "spu.h"
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#define HEAP_HOOKS(X) X(00010AC0) X(00060678) X(00060550) X(000602D8) X(00060398) X(00060468) X(000607B0) X(00060870)
#define DECL(a) PPU_FUNC(orig_##a); PPU_FUNC(sub_##a);
HEAP_HOOKS(DECL) DECL(006A4198) DECL(00648438) DECL(00648360) DECL(006484F8) DECL(0063B210) DECL(006480D8)
extern void (*kz_fatal_watch)(PPUContext* ctx); // runtime.cpp
extern void (*kz_spu_dma_watch)(bool put, u32 ea, u32 size, u32 lsa, const SpuThread& t);
extern void (*kz_spu_job_watch)(bool begins);
extern void (*kz_spu_job_run)(bool begins, const SpuThread& t, const char* name);  // spurs.cpp: a job module is entered or left on this thread

static const bool tracing = [] { const char* e = getenv("KZ_FREE_TRACE"); return e && *e == '1'; }();
static u32 now_us() { static const LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }(); LARGE_INTEGER t; QueryPerformanceCounter(&t); return (u32)(t.QuadPart * 1000000 / f.QuadPart) | 1; } // never 0
static bool in_ram(u32 a) { return (a >= 0x10000 && a < 0x01200000) || (a >= 0x20000000 && a < 0x2FFFFF00); } // the image and main memory, always there
static bool in_heap(u32 a) { return a >= 0x20000000 && a < 0x2FFFFF00; }
static bool in_image(u32 a) { return a >= 0x10000 && a < 0x01200000; }
static bool in_pool(u32 p) { if (!ld32(g_mem + 0xEC1344) || !g_mem[0x11B08B0 + 4]) return false; const u32 b = ld32(g_mem + 0x11B08B0 + 0x1C), n = ld32(g_mem + 0xEC158C) << 8; return p >= b && p < b + n; }
static bool on_stack(u32 a) { return a >= 0xD0000000u && a < 0xDFFFFF00u && !(a & 7); }
struct Stack { u32 pc[24]; int n; };
static Stack walk(u32 sp, u32 lr) { Stack s{ { lr }, 1 }; for (; s.n < 24 && on_stack(sp); s.n++) { const u32 up = (u32)ld64(g_mem + sp); if (up <= sp || !on_stack(up)) break; s.pc[s.n] = (u32)ld64(g_mem + up + 16); sp = up; } return s; }
static std::string text(const Stack& s) { std::string t; char b[16]; for (int i = 0; i < s.n; i++) { snprintf(b, sizeof b, i ? " %08X" : "%08X", s.pc[i]); t += b; } return t; }

// ---- the heap: when each 16 bytes were last handed out and last freed
static u32* const got_us = tracing ? (u32*)VirtualAlloc(nullptr, 0x10000000 / 4, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) : nullptr;
static u32* const gone_us = tracing ? (u32*)VirtualAlloc(nullptr, 0x10000000 / 4, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) : nullptr;
static void stamp(u32* map, u32 from, u32 to, u32 v) { if (!in_heap(from) || to <= from || to > 0x30000000u) return; for (u32 g = (from - 0x20000000u) >> 4, e = (to - 1 - 0x20000000u) >> 4; g <= e; g++) map[g] = v; }
static u32 block_end(u32 p) { const u32 size = ld32(g_mem + p - 4) & 0x7FFFFFF8u; return p + (size > 8 && size < (64u << 20) ? size - 8 : 16); }
struct Freed { u32 end; Stack where; u32 when; u32 thread; };
static std::mutex lock; static std::map<u32, Freed> freed;
static void handed_out(PPUContext& ctx) { const u32 p = (u32)ctx.r[3]; if (tracing && in_heap(p) && p >= 0x20000008u) stamp(got_us, p, block_end(p), now_us()); }
static std::string ages(u32 a) { if (!in_heap(a)) return ""; const u32 g = (a - 0x20000000u) >> 4, now = now_us(); char b[120]; snprintf(b, sizeof b, "handed out %.1f ms ago, freed %.1f ms ago", got_us[g] ? (s32)(now - got_us[g]) / 1000.0 : -1.0, gone_us[g] ? (s32)(now - gone_us[g]) / 1000.0 : -1.0); return b; }
static std::string last_free(u32 a);
static std::atomic<int> doubles{ 0 };
static bool freeing(PPUContext& ctx) { // false: the block is free already (a second free), and is left alone
    if (!tracing) return true; const u32 p = (u32)ctx.r[3]; if (!in_heap(p) || p < 0x20000008u) return true;
    { const u32 g = (p - 0x20000000u) >> 4, gone = gone_us[g], got = got_us[g]; if (gone && (s32)(gone - got) > 0 && (s32)(now_us() - gone) < 2000000) { // freed after it was last handed out
        if (doubles.fetch_add(1) < 30) kz_log("free trace: block %08X freed again (%s); first: %s. Now: %s, r30 %08X r31 %08X", p, ages(p).c_str(), last_free(p).c_str(), text(walk((u32)ctx.r[1], (u32)ctx.lr)).c_str(), (u32)ctx.r[30], (u32)ctx.r[31]);
        return !getenv("KZ_FREE_SKIP"); } }
    Freed f{ block_end(p), walk((u32)ctx.r[1], (u32)ctx.lr), now_us(), GetCurrentThreadId() }; stamp(gone_us, p, f.end, f.when);
    std::lock_guard g(lock); freed[p] = f; return true;
}
static std::string last_free(u32 a) { // of the block that held a
    std::lock_guard g(lock); auto it = freed.upper_bound(a); if (it == freed.begin()) return "no free of it seen"; --it; if (a >= it->second.end) return "no free of it seen";
    char b[120]; snprintf(b, sizeof b, "block %08X..%08X freed %.1f ms ago on thread %u by ", it->first, it->second.end, (s32)(now_us() - it->second.when) / 1000.0, it->second.thread); return b + text(it->second.where);
}
// KZ_QUARANTINE=ms: a freed block is held back that long before the engine gets it back. Heap blocks are filled with 0xDEADBEEF meanwhile and checked
// when they go: whatever changed was written after the free. Pool blocks (sub_00010AC0's own) are only held back: their size is not known here.
static const u32 quarantine_us = [] { const char* e = getenv("KZ_QUARANTINE"); return e ? (u32)atoi(e) * 1000u : 0u; }();
struct Held { u32 p, end, when; int how; Stack where; }; // how: 0 sub_00060678, 1 sub_00060550, 2 sub_00010AC0 (pool)
static std::mutex held_lock; static std::vector<Held> held; static size_t held_first; static thread_local bool releasing; static std::atomic<int> poison_reports{ 0 };
static void release_old(PPUContext& ctx, u8* base, bool all) {
    std::vector<Held> go; { std::lock_guard g(held_lock); const u32 now = now_us(); while (held_first < held.size() && (all || (s32)(now - held[held_first].when) > (s32)quarantine_us)) go.push_back(held[held_first++]); if (held_first > 65536 && held_first * 2 > held.size()) { held.erase(held.begin(), held.begin() + held_first); held_first = 0; } }
    for (const Held& h : go) {
        if (h.how != 2) for (u32 a = h.p; a + 4 <= h.end; a += 4) if (const u32 v = ld32(g_mem + a); v != 0xDEADBEEF) { // written after the free
            if (poison_reports.fetch_add(1) < 40) { std::string w; char b[24]; for (u32 k = a; k < a + 32 && k + 4 <= h.end; k += 4) { snprintf(b, sizeof b, " %08X", ld32(g_mem + k)); w += b; }
                kz_log("free trace: block %08X..%08X was written %u bytes into it after it was freed %.1f ms ago:%s. Freed by %s", h.p, h.end, a - h.p, (s32)(now_us() - h.when) / 1000.0, w.c_str(), text(h.where).c_str()); }
            break; }
        PPUContext c = ctx; c.r[1] -= 0x200; c.r[3] = h.p; releasing = true; if (h.how == 0) orig_00060678(c, base); else if (h.how == 1) orig_00060550(c, base); else orig_00010AC0(c, base); releasing = false;
    }
}
static bool hold(PPUContext& ctx, u8* base, int how) { // true: kept back
    const u32 p = (u32)ctx.r[3]; if (!quarantine_us || releasing || !in_heap(p) || p < 0x20000008u) return false;
    { std::lock_guard g(held_lock); for (size_t i = held_first; i < held.size(); i++) if (held[i].p == p) { kz_log("free trace: block %08X freed a second time while held back (first by %s); now: %s", p, text(held[i].where).c_str(), text(walk((u32)ctx.r[1], (u32)ctx.lr)).c_str()); return true; } }
    const u32 end = how == 2 ? p : block_end(p); for (u32 a = p; a + 4 <= end; a += 4) st32(g_mem + a, 0xDEADBEEF);
    { std::lock_guard g(held_lock); held.push_back({ p, end, now_us(), how, walk((u32)ctx.r[1], (u32)ctx.lr) }); }
    release_old(ctx, base, false); return true;
}
static void zone_free(PPUContext& ctx);
static bool arena_take(PPUContext& ctx);
PPU_FUNC(sub_00060678) { if (tracing && arena_take(ctx)) return; if (tracing) zone_free(ctx); if (!freeing(ctx)) return; if (!hold(ctx, base, 0)) orig_00060678(ctx, base); }
PPU_FUNC(sub_00060550) { if (tracing && arena_take(ctx)) return; if (tracing) zone_free(ctx); if (!freeing(ctx)) return; if (!hold(ctx, base, 1)) orig_00060550(ctx, base); }
PPU_FUNC(sub_00010AC0) { if (!releasing && in_pool((u32)ctx.r[3]) && hold(ctx, base, 2)) return; orig_00010AC0(ctx, base); } // a pool block: held back; others go on to sub_00060550
// ---- guard zones: every block is asked for 32 bytes larger, and what lies behind the size the engine wanted is filled with 0xFD. A free, and a FATAL,
// look whether it still is: whoever wrote there wrote past the end of its block.
static const u32 PAD = 32;
static std::string writes_over(u32 from, u32 to, u32 within_us);
struct Asked { u32 size; Stack by; };
static std::mutex asked_lock; static std::map<u32, Asked> asked; static std::atomic<int> zone_reports{ 0 };
static void zone_set(PPUContext& ctx, u32 size, const Stack& by) {
    const u32 p = (u32)ctx.r[3]; if (!in_heap(p) || p < 0x20000008u) return; const u32 end = block_end(p); if (p + size > end || end - p > (128u << 20)) return;
    for (u32 a = p + size; a < end; a++) g_mem[a] = 0xFD; std::lock_guard g(asked_lock); asked[p] = { size, by };
}
static bool zone_check(u32 p, const Asked& k, const char* when, const std::string& now, bool always = false) { // true: intact
    const u32 end = block_end(p); u32 a = p + k.size; while (a < end && g_mem[a] == 0xFD) a++; if (a >= end) return true;
    if (always || zone_reports.fetch_add(1) < 40) { u32 last = end; while (last > a && g_mem[last - 1] == 0xFD) last--; std::string w; char b[24]; for (u32 x = (a & ~3u); x < last + 3 && x < a + 96; x += 4) { snprintf(b, sizeof b, " %08X", ld32(g_mem + x)); w += b; }
        char m[2048]; snprintf(m, sizeof m, "free trace: %s: block %08X of %u bytes (room %u) was written past its end, from +%u to +%u:%s. Handed out %s by %s. %s", when, p, k.size, end - p, a - p, last - p, w.c_str(), ages(p).c_str(), text(k.by).c_str(), now.c_str()); if (always) { fprintf(stderr, "  %s\n", m); fprintf(stderr, "    SPU writes over the last 96 bytes of the block and its zone: %s\n", writes_over(p + k.size - 96, end, 20000000).c_str()); fprintf(stderr, "    SPU writes into the block at all: %s\n", writes_over(p, p + k.size, 20000000).c_str()); } else kz_log("%s", m); }
    return false;
}
static void zone_free(PPUContext& ctx) {
    const u32 p = (u32)ctx.r[3]; Asked k; { std::lock_guard g(asked_lock); auto it = asked.find(p); if (it == asked.end()) return; k = it->second; asked.erase(it); }
    zone_check(p, k, "at its free", "Freed by " + text(walk((u32)ctx.r[1], (u32)ctx.lr)));
}
static void zones_all() { std::lock_guard g(asked_lock); int bad = 0; for (auto& [p, k] : asked) if (!zone_check(p, k, "at the stop", "", true) && ++bad >= 12) break; fprintf(stderr, "  free trace: %zu blocks with guard zones, %d damaged\n", asked.size(), bad); }
// ---- KZ_POSE_GUARD=1: a pose's joints (asked for at 00638DE4) and matrices (00637EA4) are not taken from the heap but put at the end of pages of their own
// (0x10000000 on, otherwise unused), with nothing behind them: the first write past the end stops the game at the instruction that does it. Freed, the pages go.
static const bool pose_guard = [] { const char* e = getenv("KZ_POSE_GUARD"); return tracing && e && *e == '1'; }();
static constexpr u32 ARENA = 0x10000000, ARENA_END = 0x18000000; static std::atomic<u32> arena_next{ ARENA }; static std::mutex arena_lock; static std::map<u32, std::pair<u32, u32>> arena_blocks; // block -> its pages
static bool in_arena(u32 p) { return p >= ARENA && p < ARENA_END; }
static bool arena_give(PPUContext& ctx) { // sub_00060398 (size, alignment) asked from one of the two places
    if (!pose_guard || ((u32)ctx.lr != 0x638DE4 && (u32)ctx.lr != 0x637EA4)) return false; const u32 size = (u32)ctx.r[3], bytes = (size + 4095) & ~4095u; if (!size) return false;
    const u32 first = arena_next.fetch_add(bytes + 4096); if (first + bytes + 4096 > ARENA_END) return false; // the page after stays without memory
    if (!VirtualAlloc(g_mem + first, bytes, MEM_COMMIT, PAGE_READWRITE)) kz_fatal(nullptr, "free trace: no memory for a guarded pose");
    const u32 p = first + bytes - ((size + 15) & ~15u); { std::lock_guard g(arena_lock); arena_blocks[p] = { first, bytes }; if (arena_blocks.size() == 1) kz_log("free trace: poses are guarded (the first: %u bytes at %08X, asked from %08X)", size, p, (u32)ctx.lr); }
    ctx.r[3] = p; return true;
}
static bool arena_take(PPUContext& ctx) { // a free of such a block
    const u32 p = (u32)ctx.r[3]; if (!in_arena(p)) return false; std::pair<u32, u32> pages; { std::lock_guard g(arena_lock); auto it = arena_blocks.find(p); if (it == arena_blocks.end()) kz_fatal(&ctx, "free trace: free of %08X, which is no guarded pose (or freed twice)", p); pages = it->second; arena_blocks.erase(it); }
    VirtualFree(g_mem + pages.first, pages.second, MEM_DECOMMIT); return true;
}
PPU_FUNC(sub_000602D8) { if (!tracing) { orig_000602D8(ctx, base); return; } const u32 size = (u32)ctx.r[3]; const Stack by = walk((u32)ctx.r[1], (u32)ctx.lr); ctx.r[3] = size + PAD; orig_000602D8(ctx, base); handed_out(ctx); zone_set(ctx, size, by); } // (size)
PPU_FUNC(sub_00060398) { if (!tracing) { orig_00060398(ctx, base); return; } if (arena_give(ctx)) return; const u32 size = (u32)ctx.r[3]; const Stack by = walk((u32)ctx.r[1], (u32)ctx.lr); ctx.r[3] = size + PAD; orig_00060398(ctx, base); handed_out(ctx); zone_set(ctx, size, by); } // (size, alignment)
PPU_FUNC(sub_00060468) { if (!tracing) { orig_00060468(ctx, base); return; } if (in_arena((u32)ctx.r[3])) kz_fatal(&ctx, "free trace: a guarded pose is resized"); const u32 size = (u32)ctx.r[4]; const Stack by = walk((u32)ctx.r[1], (u32)ctx.lr); if (ctx.r[3]) zone_free(ctx); ctx.r[4] = size + PAD; orig_00060468(ctx, base); handed_out(ctx); zone_set(ctx, size, by); } // (block, size)
PPU_FUNC(sub_000607B0) { if (tracing) { std::lock_guard g(asked_lock); asked.erase((u32)ctx.r[3]); } orig_000607B0(ctx, base); } // (block): how much room it has; who asks uses all of it, so its zone ends here
PPU_FUNC(sub_00060870) { orig_00060870(ctx, base); }


// ---- SPU writes
struct Put { u32 ea, size, us, began; const char* job; u32 data[2]; };
struct Ring { static constexpr u32 N = 1u << 20; Put* e = (Put*)VirtualAlloc(nullptr, sizeof(Put) * N, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); std::atomic<u32> n{ 0 }; };
static std::mutex rings_lock; static std::vector<Ring*> rings; static thread_local Ring* ring; static thread_local u32 job_began; static std::atomic<int> early_reports{ 0 };
struct JobLog { struct E { u32 ea, size, lsa, us; bool put; }; static constexpr u32 N = 4096; E e[N]; std::atomic<u32> n{ 0 }; std::atomic<u32> began{ 0 }; std::atomic<const SpuThread*> t{ nullptr }; };
static std::mutex logs_lock; static std::vector<JobLog*> logs; static thread_local JobLog* jlog;
struct Big { u32 us, ea, size, lsa; char kind; char who[11]; };
static thread_local Big big[512]; static thread_local u32 big_n;
static void big_add(char kind, u32 ea, u32 size, u32 lsa, const char* who) { Big& b = big[big_n++ & 511]; b = { now_us(), ea, size, lsa, kind, {} }; if (who) strncpy(b.who, who, 10); }
static void big_print() { const u32 n = big_n, lo = n > 160 ? n - 160 : 0, now = now_us(); fprintf(stderr, "    this SPU's last job starts, ends and large transfers (us ago):\n");
    for (u32 i = lo; i < n; i++) { const Big& b = big[i & 511]; if (b.kind == 'B' || b.kind == 'E') fprintf(stderr, "      %7u %s %s\n", now - b.us, b.kind == 'B' ? "job begins" : "job ends", b.who); else fprintf(stderr, "      %7u %s %s %08X size %X ls %05X\n", now - b.us, b.who, b.kind == 'P' ? "PUT" : "GET", b.ea, b.size, b.lsa); } }
static void job_watch(bool begins) { big_add(begins ? 'B' : 'E', 0, 0, 0, ""); job_began = begins ? now_us() : 0; if (!jlog) { jlog = new JobLog; std::lock_guard g(logs_lock); logs.push_back(jlog); } if (begins) jlog->n = 0; jlog->began = job_began; }
static void dma_watch(bool put, u32 ea, u32 size, u32 lsa, const SpuThread& t) { if (size >= 0x800 || (ea >= 0x30000000u && ea < 0x40000000u && size >= 0x100)) big_add(put ? 'P' : 'G', ea, size, lsa, t.name); if (!jlog || !jlog->began) return; jlog->t = &t; const u32 i = jlog->n.load(std::memory_order_relaxed); if (i < JobLog::N) { jlog->e[i] = { ea, size, lsa, now_us(), put }; jlog->n.store(i + 1, std::memory_order_release); } }
static void job_logs(const SpuThread* dying) { // the DMA of the job that stopped, and what the other jobs running then wrote over what it read
    std::lock_guard g(logs_lock); const JobLog* mine = jlog; if (!mine) for (auto* l : logs) if (l->t == dying) mine = l; if (!mine) { fprintf(stderr, "    no job log\n"); return; }
    const u32 n = std::min(mine->n.load(), JobLog::N), b = mine->began; fprintf(stderr, "    the job's DMA (%u, SPU thread %X, began %u us ago):\n     ", n, dying->id, now_us() - b);
    for (u32 i = n > 400 ? n - 400 : 0; i < n; i++) { const auto& x = mine->e[i]; fprintf(stderr, " %c%08X+%X>%X@%u", x.put ? 'P' : 'G', x.ea, x.size, x.lsa, x.us - b); if (i % 8 == 7) fprintf(stderr, "\n     "); } fprintf(stderr, "\n");
    for (auto* l : logs) { if (l == mine) continue; const u32 lb = l->began; const SpuThread* lt = l->t; fprintf(stderr, "    other SPU thread %X: %s, job began %d us before this one, %u DMA\n", lt ? lt->id : 0, lb ? "in a job" : "no job", lb ? (int)(b - lb) : 0, l->n.load());
        if (!lb) continue; const u32 m = std::min(l->n.load(), JobLog::N); int shown = 0;
        for (u32 i = 0; i < m && shown < 40; i++) { const auto& x = l->e[i]; if (!x.put) continue; for (u32 k = 0; k < n; k++) { const auto& y = mine->e[k]; if (!y.put && x.ea < y.ea + y.size && y.ea < x.ea + x.size) { fprintf(stderr, "      wrote %08X+%X at %d us, which this job read (G%08X+%X at %u us)\n", x.ea, x.size, (int)(x.us - b), y.ea, y.size, y.us - b); shown++; break; } } } }
}
static thread_local u32 last_put_ea, last_put_size, last_put_lsa; static thread_local const SpuThread* last_put_spu;
static void put_watch(u32 ea, u32 size, u32 lsa, const SpuThread& t) {
    last_put_ea = ea; last_put_size = size; last_put_lsa = lsa; last_put_spu = &t;
    if (!in_heap(ea) || ea + size > 0x30000000u) return;
    if (!ring) { ring = new Ring; std::lock_guard g(rings_lock); rings.push_back(ring); }
    const u32 now = now_us(); Put& p = ring->e[ring->n.load(std::memory_order_relaxed) & (Ring::N - 1)]; p = { ea, size, now, job_began, t.name, { 0, 0 } }; memcpy(p.data, t.ls + lsa, std::min<u32>(size, 8)); ring->n.fetch_add(1, std::memory_order_release);
    if (job_began) for (u32 g = (ea - 0x20000000u) >> 4, e = (ea + size - 1 - 0x20000000u) >> 4; g <= e; g++) if (const u32 got = got_us[g]; got && (s32)(got - job_began) > 0) { // handed out after this job began
        if (early_reports.fetch_add(1) < 60) kz_log("free trace: SPU job %s (thread %u) writes %u bytes at %08X (first %08X %08X): the block there was handed out %.2f ms after the job began, %.2f ms ago; before that: %s",
            t.name, t.id, size, ea, _byteswap_ulong(p.data[0]), _byteswap_ulong(p.data[1]), (s32)(got - job_began) / 1000.0, (s32)(now - got) / 1000.0, last_free(0x20000000u + (g << 4)).c_str());
        break; }
}
static Ring* host_ring = nullptr; static std::mutex host_lock;
static void host_watch(u32 ea, u32 size, const char* who) { // a write of the runtime itself: kept with the SPU ones
    if (!in_heap(ea) && !in_heap(ea + size - 1)) return; std::lock_guard g(host_lock); if (!host_ring) { host_ring = new Ring; std::lock_guard r(rings_lock); rings.push_back(host_ring); }
    Put& p = host_ring->e[host_ring->n.load() & (Ring::N - 1)]; p = { ea, size, now_us(), 0, who, { 0, 0 } }; memcpy(p.data, g_mem + ea, std::min<u32>(size, 8)); host_ring->n.fetch_add(1, std::memory_order_release);
}
static std::string writes_over(u32 from, u32 to, u32 within_us) { // the SPU writes that touched [from, to) lately, newest first
    std::vector<Put> hit; const u32 now = now_us(); { std::lock_guard g(rings_lock); for (Ring* r : rings) { const u32 n = r->n.load(std::memory_order_acquire); for (u32 i = 0; i < std::min(n, Ring::N); i++) { const Put& p = r->e[i]; if (p.ea < to && p.ea + p.size > from && now - p.us < within_us) hit.push_back(p); } } }
    if (hit.empty()) return "no SPU wrote there"; std::sort(hit.begin(), hit.end(), [&](const Put& a, const Put& b) { return now - a.us < now - b.us; });
    std::string s; char b[200]; for (size_t i = 0; i < hit.size() && i < 6; i++) { const Put& p = hit[i]; snprintf(b, sizeof b, "%s%s wrote %u bytes at %08X %.2f ms ago (first %08X %08X)", i ? "; " : "", p.job, p.size, p.ea, (now - p.us) / 1000.0, _byteswap_ulong(p.data[0]), _byteswap_ulong(p.data[1])); s += b; }
    snprintf(b, sizeof b, " [%zu in all]", hit.size()); return s + b;
}
// ---- what goes into the animation batches: a pose pushed (sub_00648438), a blend (sub_0063B210), joints stored (sub_006484F8), matrices (sub_00648360), a skeleton (sub_006480D8)
struct Step { char what; u32 batch, arg, held, of_skeleton, us; float f; Stack by; };
static std::mutex steps_lock; static std::vector<Step> steps(1 << 16); static u32 steps_n;
static u32 held_joints(u32 pose) { if (!in_ram(pose) && !in_arena(pose)) return 0; const u32 b = ld32(g_mem + pose + 8), e = ld32(g_mem + pose + 0xC); return b && e > b ? (e - b) / 48 : 0; }
static u32 skel_joints(u32 sk) { if (!in_ram(sk)) return 0; const u32 n = ld32(g_mem + sk + 0x4C); return in_ram(n) ? g_mem[n + 0xD] : 0; }
static void step(char what, PPUContext& ctx, u32 arg, u32 held, u32 of_skeleton) { if (!tracing) return; Step x{ what, (u32)ctx.r[3], arg, held, of_skeleton, now_us(), (float)ctx.f[1].d, walk((u32)ctx.r[1], (u32)ctx.lr) }; std::lock_guard g(steps_lock); steps[steps_n++ & 0xFFFF] = x; }
PPU_FUNC(sub_00648438) { const u32 p = (u32)ctx.r[4]; step('P', ctx, p, held_joints(p), (in_ram(p) || in_arena(p)) ? skel_joints(ld32(g_mem + p)) : 0); orig_00648438(ctx, base); }
PPU_FUNC(sub_006484F8) { const u32 p = (u32)ctx.r[4]; step('J', ctx, p, held_joints(p), (in_ram(p) || in_arena(p)) ? skel_joints(ld32(g_mem + p)) : 0); orig_006484F8(ctx, base); }
PPU_FUNC(sub_00648360) { step('M', ctx, (u32)ctx.r[4], 0, 0); orig_00648360(ctx, base); }
PPU_FUNC(sub_0063B210) { step('B', ctx, 0, 0, 0); orig_0063B210(ctx, base); }
PPU_FUNC(sub_006480D8) { step('S', ctx, (u32)ctx.r[4], 0, skel_joints((u32)ctx.r[4])); orig_006480D8(ctx, base); }
static void steps_for(u32 buffer) { // the steps of the batch that last had its matrices sent to this buffer
    std::lock_guard g(steps_lock); const u32 n = steps_n, lo = n > 0x10000 ? n - 0x10000 : 0; u32 at = ~0u; for (u32 i = n; i-- > lo;) if (steps[i & 0xFFFF].what == 'M' && steps[i & 0xFFFF].arg == buffer) { at = i; break; }
    if (at == ~0u) { fprintf(stderr, "    no batch sent matrices to %08X lately\n", buffer); return; } const u32 batch = steps[at & 0xFFFF].batch, now = now_us(); std::vector<u32> mine; for (u32 i = at + 1; i-- > lo && mine.size() < 14;) if (steps[i & 0xFFFF].batch == batch) mine.push_back(i);
    { const u32 c = in_ram(batch) ? ld32(g_mem + batch) : 0; auto there = [](u32 a) { MEMORY_BASIC_INFORMATION m; return a >= 0x10000 && VirtualQuery(g_mem + a, &m, sizeof m) && m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD)); };
      if (there(c) && there(c + 0x11C)) { const u32 n = ld32(g_mem + c + 4), room = ld32(g_mem + c + 8), ids = ld32(g_mem + c + 0xC), end = ld32(g_mem + c + 0x118); fprintf(stderr, "    the batch's list now: %08X, %u commands of %u, numbers at %08X, values up to %08X:\n     ", c, n, room, ids, end);
        u32 v = ids + room * 8; for (u32 i = 0; i < n && i < 130 && there(ids + i * 8) && there(v + 16); i++) { const u32 id = ld32(g_mem + ids + i * 8); fprintf(stderr, " %u(%X,%X)", id, ld32(g_mem + v), ld32(g_mem + v + 4)); v += 16; } fprintf(stderr, "\n");
        { char fn[96]; snprintf(fn, sizeof fn, "build/runs/dump_%u_list_%08X.bin", GetCurrentProcessId(), c); if (FILE* f = fopen(fn, "wb")) { fwrite(g_mem + c, 1, std::min<u32>(end + 16 - c, 0x10000), f); fclose(f); }
          v = ids + room * 8; for (u32 i = 0; i < n && i < 130; i++, v += 16) if (ld32(g_mem + ids + i * 8) == 13) { const u32 ea = ld32(g_mem + v), sz = ld32(g_mem + v + 4); if (there(ea) && sz < 0x10000) { snprintf(fn, sizeof fn, "build/runs/dump_%u_skel_%08X.bin", GetCurrentProcessId(), ea); if (FILE* f = fopen(fn, "wb")) { fwrite(g_mem + ea, 1, sz, f); fclose(f); } } } } } }
    for (size_t k = mine.size(); k-- > 0;) { const Step& x = steps[mine[k] & 0xFFFF]; fprintf(stderr, "    %.2f ms ago, batch %08X: %s %08X, holds %u joints, its skeleton %u, f1 %g; by %s\n", (now - x.us) / 1000.0, x.batch, x.what == 'P' ? "pose pushed" : x.what == 'J' ? "joints stored to pose" : x.what == 'M' ? "matrices to" : x.what == 'B' ? "blend" : "skeleton", x.arg, x.held, x.of_skeleton, x.f, text(x.by).c_str()); }
}
static void words(const char* what, u32 at, const u8* m, int before, int after) { fprintf(stderr, "    %s %08X:", what, at); for (int i = -before; i < after; i++) fprintf(stderr, "%s%08X", i == 0 ? " [" : " ", ld32((u8*)m + i * 4)), i == 0 ? fprintf(stderr, "]") : 0; fprintf(stderr, "\n"); }
static void spu_stop() { // an SPU stopped on a write: where the address it wrote to is kept, in its local store and in main memory
    extern const SpuThread* kz_dying_spu; const SpuThread* t = kz_dying_spu; if (!t) return; const u32 ea = t->c.mfc.eal; last_put_size = t->c.mfc.size; last_put_lsa = t->c.mfc.lsa; u32 block = 0, first = 0, bytes = 0; { std::lock_guard g(arena_lock); auto it = arena_blocks.upper_bound(ea); if (it != arena_blocks.begin()) { --it; block = it->first; first = it->second.first; bytes = it->second.second; } }
    fprintf(stderr, "  free trace: the SPU's last write: %u bytes from %05X to %08X; the guarded block there: %08X, %u bytes to the end of its pages\n", last_put_size, last_put_lsa, ea, block, first + bytes - block);
    if (block) steps_for(block);
    big_print();
    { char fn[96]; snprintf(fn, sizeof fn, "build/runs/dump_%u_ls.bin", GetCurrentProcessId()); if (FILE* f = fopen(fn, "wb")) { fwrite(t->ls, 1, 0x40000, f); fclose(f); }
      snprintf(fn, sizeof fn, "build/runs/dump_%u_regs.bin", GetCurrentProcessId()); if (FILE* f = fopen(fn, "wb")) { fwrite(&t->c, 1, sizeof t->c, f); fclose(f); } fprintf(stderr, "    local store and registers written to build/runs/dump_%u_*\n", GetCurrentProcessId()); }
    job_logs(t);
    for (u32 a = 0; a + 4 <= 0x40000; a += 4) if (const u32 v = ld32((u8*)t->ls + a); v == ea || (block && v == block)) words("local store", a, t->ls + a, 40, 40);
    int hits = 0; for (u32 a = 0x20000000; a < 0x30000000 && hits < 24;) { MEMORY_BASIC_INFORMATION m; if (!VirtualQuery(g_mem + a, &m, sizeof m)) break; const u32 end = (u32)std::min<u64>((u8*)m.BaseAddress + m.RegionSize - g_mem, 0x30000000u);
        if (m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) for (u32 x = a; x + 4 <= end && hits < 24; x += 4) if (const u32 v = ld32(g_mem + x); block && v == block) { hits++; words("main memory", x, g_mem + x, 16, 24); fprintf(stderr, "      %s\n", ages(x).c_str()); { std::lock_guard g(asked_lock); auto it = asked.upper_bound(x); if (it != asked.begin()) { --it; fprintf(stderr, "      in the block %08X of %u bytes handed out by %s\n", it->first, it->second.size, text(it->second.by).c_str()); } } }
        a = end; }
}
static void fatal_watch(PPUContext* c) {
    if (!c) { spu_stop(); return; }
    zones_all();
    { const u32 b = ld32(g_mem + 0x11B08B0 + 0x1C), n = ld32(g_mem + 0xEC158C) << 8; fprintf(stderr, "  free trace: the region sub_00010AC0 does not free: %08X..%08X (on %u %u)\n", b, b + n, ld32(g_mem + 0xEC1344), g_mem[0x11B08B0 + 4]); }
    for (int i = 3; i < 32; i++) { const u32 a = (u32)c->r[i]; if (i == 13 || !in_heap(a)) continue; const std::string w = writes_over(a & ~15u, (a & ~15u) + 64, 5000000);
        fprintf(stderr, "  free trace r%d %08X%s: %s; %s; %s\n", i, a, in_pool(a) ? " (in that region)" : "", ages(a).c_str(), last_free(a).c_str(), w.c_str()); }
}

// ---- sub_006A4198 (values, which, f1 the new value) as the engine has it: a value of 20 bytes {.., +4 listeners, +8 list of {object, argument}, +10 the value}
static bool good(u32 o) { if (!in_ram(o) || (o & 3)) return false; const u32 t = ld32(g_mem + o); if (!in_image(t) || (t & 3)) return false; const u32 d = ld32(g_mem + t + 0x18); if (!in_image(d) || (d & 3)) return false; const u32 c = ld32(g_mem + d); return c >= kz_text_begin && c < kz_text_end && !(c & 3); }
PPU_FUNC(sub_006A4198) {
    if (!tracing) { orig_006A4198(ctx, base); return; }
    const u32 v = (u32)ctx.r[3]; const int k = (int)ctx.r[4]; const int count = (int)ld32(g_mem + v + 0x28);
    if (k < 0 || k > count - 1) return; const u32 e = ld32(g_mem + v + 0x2C) + (u32)k * 20; if (!e) return;
    if (ldf32(g_mem + e + 0x10) == ctx.f[1].d) return;
    const int n = (int)ld32(g_mem + e + 4); stf32(g_mem + e + 0x10, ctx.f[1].d);
    const u32 sp = (u32)ctx.r[1] - 0xA0; st64(g_mem + sp, ctx.r[1]);
    for (int i = 0; i < n; i++) {
        const u32 list = ld32(g_mem + e + 8), o = in_ram(list + i * 8) ? ld32(g_mem + list + i * 8) : 0, arg = in_ram(list + i * 8) ? ld32(g_mem + list + i * 8 + 4) : 0;
        if (!good(o)) {
            char b[64] = ""; if (in_ram(o)) snprintf(b, sizeof b, " holding %08X %08X %08X %08X", ld32(g_mem + o), ld32(g_mem + o + 4), ld32(g_mem + o + 8), ld32(g_mem + o + 12));
            kz_log("free trace: value %d of %08X (entry %08X, %d listeners, list %08X): listener %d %08X is no object%s. It: %s; %s; %s. The list: %s; %s. The entry: %s. Now: %s", k, v, e, n, list, i, o, b,
                ages(o).c_str(), last_free(o).c_str(), in_heap(o) ? writes_over(o, o + 32, 5000000).c_str() : "", ages(list).c_str(), in_heap(list) ? writes_over(list, list + n * 8, 5000000).c_str() : "", in_heap(e) ? writes_over(e, e + 20, 5000000).c_str() : "", text(walk((u32)ctx.r[1], (u32)ctx.lr)).c_str());
            continue;
        }
        const u32 d = ld32(g_mem + ld32(g_mem + o) + 0x18);
        PPUContext c = ctx; c.r[1] = sp; c.r[3] = o; c.r[4] = arg; c.r[5] = e + 0x10; c.r[6] = 1; c.r[7] = 1; c.lr = 0x6A4254; guest_call(c, d);
    }
}
static const bool watching = [] { if (tracing) { kz_spu_put_watch = put_watch; kz_spu_job_watch = job_watch; kz_spu_dma_watch = dma_watch; kz_fatal_watch = fatal_watch; kz_host_write_watch = host_watch; kz_log("free trace: on"); } return true; }();
