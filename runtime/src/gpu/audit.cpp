#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef KZ_PLAYER
#include <windows.h>
#include "../audit.h"
#include "../runtime.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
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
#ifdef _WIN32
u64 cycles() { ULONG64 c = 0; QueryThreadCycleTime(GetCurrentThread(), &c); return c; }
#else
u64 cycles() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return (u64)t.tv_sec * 1000000000ull + (u64)t.tv_nsec; } // (ns, not cycles)
#endif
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
static void head_and_names(FILE* f, u64 n) { std::vector<std::string> all; { std::lock_guard g(names_lock); all = names; } const u32 head[2] = { sizeof(Event), (u32)all.size() }; fwrite("KZWAITS1", 1, 8, f); fwrite(head, 4, 2, f); fwrite(&n, 8, 1, f); for (auto& s : all) { const u32 k = (u32)s.size(); fwrite(&k, 4, 1, f); fwrite(s.data(), 1, k, f); } }
#ifdef _WIN32
// F8, with KZ_WAITS_LAST: the minute before the key was pressed and five seconds after it go into a file of their own (NAME-f8-1.waits ..) while the game runs on. Nothing is copied: the thread below reads them where they lie, which is
// minutes before their place is used again. It is a thread of the lowest priority, for the processor and for the disk. A beep when the key is taken, a higher one when the file is there.
static std::atomic<u32> marks{ 0 }; static std::atomic<bool> saving{ false };
static void save_moment(u32 number, u64 pressed) {
    static constexpr u64 BEFORE = 60000000000, AFTER = 5000000000; SetThreadDescription(GetCurrentThread(), L"last minute"); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST); Beep(880, 90);
    while (now() < pressed + AFTER && !closed.load()) Sleep(50); Sleep(20);
    auto at = [&](u64 i) -> const Event* { const Event* p = blocks[i % ROOM / BLOCK].load(std::memory_order_acquire); return p ? p + i % BLOCK : nullptr; };
    const u64 kept = ROOM - std::min<u64>(BLOCK * 4, ROOM / 4), end = used.load(), oldest = end > kept ? end - kept : 0; // the oldest places are the next to be used again
    u64 from = end; while (from > oldest) { from = from - oldest > 4096 ? from - 4096 : oldest; if (const Event* e = at(from); e && e->t0 && e->t0 + BEFORE < pressed) break; }
    std::string name = file; const size_t dot = name.rfind('.'); name.insert(dot == std::string::npos ? name.size() : dot, "-f8-" + std::to_string(number)); FILE* f = fopen(name.c_str(), "wb"); if (!f) { kz_log("waits: cannot write %s", name.c_str()); saving = false; return; }
    head_and_names(f, end - from); static const std::vector<Event> none(BLOCK); SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
    for (u64 i = from; i < end;) { const Event* e = at(i); const u64 k = std::min<u64>({ (u64)BLOCK - i % BLOCK, end - i, 16384 }); fwrite(e ? e : none.data(), sizeof(Event), (size_t)k, f); i += k; }
    fclose(f); SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_END); kz_log("waits: F8, number %u: %llu events written to %s in %.1f s", number, (unsigned long long)(end - from), name.c_str(), (double)(s64)(now() - pressed - AFTER) / 1e9); if (!closed.load()) Beep(1320, 90); saving = false;
}
static void look_at_key() { // on the queue thread, once a frame
    static std::atomic<bool> pressed_now{ false }; static const bool asks = [] { std::thread([] { SetThreadDescription(GetCurrentThread(), L"waits: F8"); for (bool was = false;; Sleep(10)) { const bool down = GetAsyncKeyState(VK_F8) & 0x8000; if (down == was) continue; was = down; DWORD who = 0; if (down) GetWindowThreadProcessId(GetForegroundWindow(), &who); if (who == GetCurrentProcessId()) pressed_now = true; } }).detach(); return true; }(); (void)asks; // on a thread of its own: with a fast mouse Windows takes 20 to 30 times as long to answer (measured in MGS2)
    if (!pressed_now.load(std::memory_order_relaxed) || !pressed_now.exchange(false) || saving.load()) return;
    const u32 n = ++marks; const u64 t = now(); put(MARK, t, t, n); if (n > 20) { kz_log("waits: F8: twenty are enough"); return; } saving = true; std::thread(save_moment, n, t).detach();
}
#else
static std::atomic<bool> saving{ false }; static void look_at_key() {} // (no F8 here)
#endif
static void write() {
    if (closed.exchange(true)) return; for (int i = 0; i < 1000 && saving.load(); i++) Sleep(20); Sleep(20);                        // whoever is in put() now gets to its end
    FILE* f = fopen(file, "wb"); if (!f) { kz_log("waits: cannot write %s", file); return; }
    const u64 all = used.load(), n = std::min<u64>(all, ROOM), first = rounds && all > n ? all % ROOM : 0; head_and_names(f, n); // first: the oldest one kept
    const std::vector<Event> none(BLOCK);
    auto part = [&](u64 from, u64 to) { while (from < to) { const Event* p = blocks[from / BLOCK].load(); const u64 k = std::min<u64>(BLOCK - from % BLOCK, to - from); fwrite(p ? p + from % BLOCK : none.data(), sizeof(Event), (size_t)k, f); from += k; } }; part(first, n); part(0, first);
    fclose(f); kz_log("waits: %llu events written to %s%s", (unsigned long long)n, file, all > n ? rounds ? " (the last ones)" : " (more happened: full)" : "");
}
static const bool early = !touch_wanted.empty() && (kz_at_exit = [] { write(); }, true); // tests/spurs ends its process without a flip and without the exit handlers
static const bool at_end = on && (std::atexit([] { write(); }), true);   // programs that return from main, or end before the first frame
void flip(u64 number) {                                                  // on the queue thread, after KZ_TRANSFERS has set its own kz_at_exit
    if (!on) return; static void (*before)(); drawing_thread = true; if (rounds) look_at_key();
    static const bool once = [] { before = kz_at_exit; kz_at_exit = [] { write(); if (before) before(); }; kz_log("waits: kept in memory, written to %s at the end%s", file, hash_wanted ? "; vertices and indices are hashed in 128 of 1024 frames" : rounds ? "; F8 saves the last minute at once" : ""); return true; }(); (void)once;
    const u64 t = now(); put(FLIP, t, t, (u32)number); static u64 n0[COUNTERS], b0[COUNTERS];
    for (u32 c = 0; c < COUNTERS; c++) {
        const u64 n = totals[c].n.load(std::memory_order_relaxed) + own_n[c], b = totals[c].bytes.load(std::memory_order_relaxed) + own_bytes[c];
        if (n != n0[c] || b != b0[c]) put(COUNT + c, t, t, (u32)(n - n0[c]), 0, b - b0[c]); n0[c] = n; b0[c] = b;
    }
    frame.store((u32)number + 1, std::memory_order_relaxed); const u32 at = (u32)(number + 1) & 1023; if (jobs_wanted) jobs_now.store(rounds || at < 256, std::memory_order_relaxed); if (!touch_wanted.empty()) touch_now.store((at & 127) < 4, std::memory_order_relaxed); if (hash_wanted) hash_now.store(at >= 512 && at < 640, std::memory_order_relaxed);
}
}
#endif
