#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../audit.h"
#include "../runtime.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

u64 gcm_time_ns();
namespace rsx { u64 hash_bytes(const void* p, size_t n); }
namespace audit {
static const char* const file = [] { const char* e = getenv("KZ_WAITS"); return e && *e ? e : nullptr; }();
const bool on = file != nullptr; static const bool hash_wanted = [] { const char* e = getenv("KZ_WAITS_HASH"); return file && e && *e == '1'; }();
Total totals[COUNTERS]; std::atomic<bool> jobs_now{ false }, hash_now{ false };
static const bool jobs_wanted = [] { const char* e = getenv("KZ_WAITS_JOBS"); return file && e && *e == '1'; }();
static const std::string touch_wanted = [] { const char* e = getenv("KZ_WAITS_TOUCH"); const std::string s = file && e ? e : ""; return s == "1" ? "elf06,elf07,elf08,elf09,elf11,elf13" : s == "0" ? "" : s; }(); static std::atomic<bool> touch_now{ !touch_wanted.empty() }; // until the first flip all of it: programs without a picture (tests/spurs)
u32 touch_begin(const char* program) { static std::atomic<u32> run{ 0 }; return touch_now.load(std::memory_order_relaxed) && touch_wanted.find(program) != std::string::npos ? ++run : 0; }
// The file: "KZWAITS1", the size of an event, the number of names, the number of events; the names (length, text); the events.
struct Event { u64 t0, t1, bytes; u32 kind, a, b, name, thread, frame; }; static_assert(sizeof(Event) == 48);
static constexpr u32 BLOCK = 1u << 16, BLOCKS = 512; // 33 million events, 1.6 GB at the very most; 3 MB at a time
// KZ_WAITS_LAST=MB: only the last so many are kept, round and round: for a long session of play, of which the end is wanted.
static const u64 ROOM = [] { const char* e = getenv("KZ_WAITS_LAST"); const int mb = e ? atoi(e) : 0; return (u64)BLOCK * (mb > 0 ? (u64)std::clamp(mb / 3, 2, (int)BLOCKS) : (u64)BLOCKS); }(); static const bool rounds = getenv("KZ_WAITS_LAST") != nullptr;
static std::atomic<Event*> blocks[BLOCKS]; static std::atomic<u64> used{ 0 }; static std::atomic<u32> frame{ 0 }; static std::atomic<bool> closed{ false };
static std::mutex names_lock; static std::vector<std::string> names{ "" }; static std::unordered_map<const void*, u32> name_of;
u64 now() { return gcm_time_ns(); }
u64 cycles() { ULONG64 c = 0; QueryThreadCycleTime(GetCurrentThread(), &c); return c; }
static u32 name_find(const char* s) {
    std::lock_guard g(names_lock); auto [i, fresh] = name_of.try_emplace(s, 0); if (!fresh) return i->second;
    for (u32 k = 0; k < names.size(); k++) if (names[k] == s) return i->second = k;
    i->second = (u32)names.size(); names.push_back(s); return i->second;
}
static u32 name_id(const char* s) {                                      // most names come again: no lock
    static thread_local struct { const char* s; u32 id; } last[16]; auto& c = last[(u64)s >> 4 & 15]; if (c.s != s) c = { s, name_find(s) }; return c.id;
}
void put(u32 kind, u64 t0, u64 t1, u32 a, u32 b, u64 bytes, const char* name) {
    if (!on || closed.load(std::memory_order_relaxed)) return;
    u64 i = used.fetch_add(1, std::memory_order_relaxed); if (i >= ROOM) { if (!rounds) return; i %= ROOM; }
    auto& at = blocks[i / BLOCK]; Event* p = at.load(std::memory_order_acquire);
    if (!p) { Event* mine = new Event[BLOCK](); if (at.compare_exchange_strong(p, mine)) p = mine; else delete[] mine; }
    p[i % BLOCK] = { t0, t1, bytes, kind, a, b, name ? name_id(name) : 0, (u32)GetCurrentThreadId(), frame.load(std::memory_order_relaxed) };
}
// The renderer's thread counts several times in every draw, so it has counters of its own, which nobody else touches: with those of all threads each count was two locked additions, to lines the SPU workers write too.
static thread_local bool drawing_thread; static u64 own_n[COUNTERS], own_bytes[COUNTERS];
void count_now(Counter c, u64 bytes, u64 n) { if (drawing_thread) { own_n[c] += n; own_bytes[c] += bytes; return; } totals[c].n.fetch_add(n, std::memory_order_relaxed); totals[c].bytes.fetch_add(bytes, std::memory_order_relaxed); }
bool same(u64 key, const void* p, size_t n) {
    static std::unordered_map<u64, u64> last; if (last.size() > 200000) last.clear();
    const u64 h = rsx::hash_bytes(p, n); auto [i, fresh] = last.try_emplace(key, h); const bool s = !fresh && i->second == h; i->second = h; return s;
}
static void write() {
    if (closed.exchange(true)) return; Sleep(20);                        // whoever is in put() now gets to its end
    FILE* f = fopen(file, "wb"); if (!f) { kz_log("waits: cannot write %s", file); return; }
    const u64 all = used.load(), n = std::min<u64>(all, ROOM), first = rounds && all > n ? all % ROOM : 0; std::lock_guard g(names_lock); // first: the oldest one kept
    const u32 head[2] = { sizeof(Event), (u32)names.size() }; fwrite("KZWAITS1", 1, 8, f); fwrite(head, 4, 2, f); fwrite(&n, 8, 1, f);
    for (auto& s : names) { const u32 k = (u32)s.size(); fwrite(&k, 4, 1, f); fwrite(s.data(), 1, k, f); }
    const std::vector<Event> none(BLOCK);
    auto part = [&](u64 from, u64 to) { while (from < to) { const Event* p = blocks[from / BLOCK].load(); const u64 k = std::min<u64>(BLOCK - from % BLOCK, to - from); fwrite(p ? p + from % BLOCK : none.data(), sizeof(Event), (size_t)k, f); from += k; } }; part(first, n); part(0, first);
    fclose(f); kz_log("waits: %llu events written to %s%s", (unsigned long long)n, file, all > n ? rounds ? " (the last ones)" : " (more happened: full)" : "");
}
static const bool early = !touch_wanted.empty() && (kz_at_exit = [] { write(); }, true); // tests/spurs ends its process without a flip and without the exit handlers
static const bool at_end = on && (std::atexit([] { write(); }), true);   // programs that return from main, or end before the first frame
void flip(u64 number) {                                                  // on the queue thread, after KZ_TRANSFERS has set its own kz_at_exit
    if (!on) return; static void (*before)(); drawing_thread = true;
    static const bool once = [] { before = kz_at_exit; kz_at_exit = [] { write(); if (before) before(); }; kz_log("waits: kept in memory, written to %s at the end%s", file, hash_wanted ? "; vertices and indices are hashed in 128 of 1024 frames" : ""); return true; }(); (void)once;
    const u64 t = now(); put(FLIP, t, t, (u32)number); static u64 n0[COUNTERS], b0[COUNTERS];
    for (u32 c = 0; c < COUNTERS; c++) {
        const u64 n = totals[c].n.load(std::memory_order_relaxed) + own_n[c], b = totals[c].bytes.load(std::memory_order_relaxed) + own_bytes[c];
        if (n != n0[c] || b != b0[c]) put(COUNT + c, t, t, (u32)(n - n0[c]), 0, b - b0[c]); n0[c] = n; b0[c] = b;
    }
    frame.store((u32)number + 1, std::memory_order_relaxed); const u32 at = (u32)(number + 1) & 1023; if (jobs_wanted) jobs_now.store(at < 256, std::memory_order_relaxed); if (!touch_wanted.empty()) touch_now.store((at & 127) < 4, std::memory_order_relaxed); if (hash_wanted) hash_now.store(at >= 512 && at < 640, std::memory_order_relaxed);
}
}
