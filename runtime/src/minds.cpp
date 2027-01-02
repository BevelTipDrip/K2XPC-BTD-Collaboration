// KZ_MINDS=file (a measurement, test branch only): what the minds of the AI soldiers take. AIManager's update (sub_005877B0, once a tick) goes through a list of them (sub_00B8A658) and calls for each: what he perceives (+64), his new plan
// (+68; both for a third of them at each tick), carrying it out (+72), how he walks (+76). One line for each call: what, who, when (ns), how long by the clock and by the thread's own processor time (ns). Kept in memory, written at the end.
#include "audit.h"
#include "replace.h"
#include "runtime.h"
#include <kz/game_link.h>
#include <kz/ppu_context.h>
#include <cstdio>
#include <ctime>
#include <iterator>
#include <utility>
#include <vector>
struct Row { u32 what, who; u64 at, clock, own; }; static std::vector<Row> rows; static const char* file; static void (*before)(); static bool asked;
static u64 own_time() {
#ifdef _WIN32
    return 0;
#else
    timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return (u64)t.tv_sec * 1000000000 + t.tv_nsec;
#endif
}
static void at_exit() {
    if (FILE* f = fopen(file, "w")) { for (const Row& r : rows) fprintf(f, "%u %08X %llu %llu %llu\n", r.what, r.who, (unsigned long long)r.at, (unsigned long long)r.clock, (unsigned long long)r.own); fclose(f); }
    kz_log("minds: %zu calls written to %s", rows.size(), file); if (before) before();
}
static constexpr u32 PLACES[] = { 0x579280, 0x57A7B0, 0x57A8C8, 0x57B760, 0xB8A658, 0x5877B0, 0xB8A938, 0x62A7A0, 0x326920 }; static PPUFunc* was[std::size(PLACES)];
template<u32 N> static PPU_FUNC(timed) {
    if (!asked) { asked = true; before = kz_at_exit; kz_at_exit = at_exit; } // (here and not at the start: others set theirs without calling the one before)
    const u32 who = N == 4 || N == 6 ? ld32(base + (u32)ctx.r[3]) : (u32)ctx.r[3]; // (4 and 6: how many are in the list)
    const u64 c = own_time(), t = audit::now(); was[N](ctx, base); const u64 e = audit::now(), d = own_time(); if (rows.size() < rows.capacity()) rows.push_back({ N, who, t, e - t, d - c });
}
template<u32... N> static void put(std::integer_sequence<u32, N...>) {
    PPUFunc* const mine[] = { &timed<N>... };
    for (u32 n = 0; n < sizeof...(N); n++) for (u32 i = 0; i < kz_func_count; i++) if (kz_func_entries[i].addr == PLACES[n]) was[n] = (PPUFunc*)kz::replace_function((void*)kz_func_entries[i].fn, (void*)mine[n]);
}
void minds_start() {
    file = getenv("KZ_MINDS"); if (!file || !*file) return; rows.reserve(4000000); put(std::make_integer_sequence<u32, (u32)std::size(PLACES)>());
    u32 n = 0; for (PPUFunc* w : was) n += w != nullptr; kz_log("KZ_MINDS: %u of %u functions are timed", n, (u32)std::size(PLACES));
}
