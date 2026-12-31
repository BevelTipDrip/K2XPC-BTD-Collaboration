// Which lists are made next (1.29): elf11, "DeferredRenderingSPU", natively. KZ_SCHEDULE_NATIVE=1 (off unless set).
// Runs once elf13 has said what the camera sees. It starts the geometry pass (elf08) at once, then goes through all that is to be seen, takes out what the forward pass has to draw (what is transparent, particles), puts that in order
// and starts the forward pass (elf07) for the full picture and for the two smaller ones. The program fetched each record whole, 240 bytes, one after the other; of four in five it needs the two words that say no.
//
// All numbers are big-endian, offsets hexadecimal.
// The task's arguments: {parameters, what elf13 has found, a word that is not 0 once that is there, counter to be taken down at the end}.
// What elf13 has found (30): +C, +10 how many lights and their list, +18, +1C how many things and their list (addresses of records, lists.h).
// The parameters (80): +0, +4 arguments for the geometry pass, +8 its program, +C its taskset. +10 the lights' (elf09) if they are to be started here: arguments +10, +14, +24, +1C, taskset +18, program +20; +7C not 0: the geometry pass does it.
//   +28, +2C arguments for the forward pass, +30 its program, +34 taskset, the same for the smaller pictures at +38 to +44; +50 the eye, +60 where it looks, +70, +74 where the two lists go, +78 8: there are smaller pictures.
// Of a record: +B4 bits 20 to 17 (decimal) in which of 16 steps, 16, 15 how it is put in order within one: 0 as it comes, 1 from the front, 2 from the back; +B6 bit 6 not this one; +C0 bit 12 (hexadecimal) for the full picture, 13 to 15 for the smaller ones.
#include "numbers.h"
#include <algorithm>
using namespace lists; using namespace numbers;

namespace {
constexpr u32 STARTS = 0x5758, STARTS_FROM = 0x5D50, STARTS_TO = 0x5D70, MOST = 0x400, KINDS = 48; constexpr Tables NO_TABLES = {};

struct Schedule : List {
    alignas(16) u8 found[0x30], how[0x80]; const u32 sp; struct Thing { int away; u32 ea, kind; }; struct Queue { u32 n = 0; Thing things[MOST]; } full, smaller;
    // For each kind {how many, then where they begin; how many are there already}. The smaller pictures' come first, the full one's follow, and a kind can be one too many (step 15, order 3): it is counted where it is in the program,
    // and then leaves gaps in the order, where another thing is drawn once more, or none (never seen)
    u16 kinds[2 * KINDS + 1][2] = {}; u32 places[4 * MOST]; bool gaps = false; alignas(16) u8 out[MOST * 4 + 16] = {};
    Schedule(Job& j) : List(j, work(), NO_TABLES), sp(j.word(1) & kz::kSpuLsMask) {}
    u32 f(u32 at_) const { return w(found + at_); } u32 h(u32 at_) const { return w(how + at_); }

    void take(Queue& q, u16 (*c)[2], const Thing& x) { if (q.n == MOST) return; gaps |= x.kind == KINDS; q.things[q.n++] = x; c[x.kind][0]++; }
    void look_through() {
        const u32 n = f(0x18); const u8* const list = n <= LISTS ? see_large(f(0x1C), n * 4, (u8*)k.lists) : g_mem + f(0x1C); const V eye = get(how + 0x50), looks = get(how + 0x60);
        for (u32 i = 0; i < n; i++) {
            if (i + 24 < n) _mm_prefetch((const char*)(g_mem + w(list + (i + 24) * 4) + 0xB4), _MM_HINT_T0); const u32 ea = w(list + i * 4); alignas(32) u8 b[RECORD]; const u8* r = see_large(ea, RECORD, b); const u32 bits_ = w(r + 0xB4); if (bits_ & 0x4000) continue; const u32 kinds_ = w(r + 0xC0); if (!(kinds_ & 0x3C0000)) continue;
            const V away = quickly([&](auto& n) { const V v = n.sub(n.place(rows(r), get(r + 0xA0)), eye), q = n.done(n.sum3(n.mul(v, v))); return n.is_above(ZERO, n.sum3(n.mul(v, looks))) ? neg(q) : q; }); // squared; less than nothing behind the eye
            const Thing x = { _mm_cvtsi128_si32(spu::order(away)), ea, (bits_ >> 17 & 15) * 3 + (bits_ >> 15 & 3) }; if (kinds_ & 0x40000) take(full, kinds + KINDS, x); if (kinds_ & 0x380000) take(smaller, kinds, x);
        }
    }
    void put_out(Queue& q, u16 (*c)[2], u32 to) { // step after step; within one those that are in no order, from the front, from the back. The same distance: as they came
        if (!q.n) return; if (gaps) memset(q.things + q.n, 0, (MOST - q.n) * sizeof(Thing)); u32 sum = 0; for (u32 i = 0; i < KINDS; i++) { const u32 many = c[i][0]; c[i][0] = (u16)sum; sum += many; } for (u32 i = 0; i < q.n; i++) { u16* const k_ = c[q.things[i].kind]; places[(k_[0] + k_[1]++) % std::size(places)] = i; }
        for (u32 i = 1; i < KINDS; i++) if (const u32 many = c[i][1], from_ = c[i][0]; i % 3 && many > 1) {
            u64 keys[MOST]; const u32 turn = i % 3 == 1 ? 0x80000000 : 0x7FFFFFFF; for (u32 x = 0; x < many; x++) { const u32 y = places[from_ + x] % MOST; keys[x] = (u64)((u32)q.things[y].away ^ turn) << 32 | y; } std::sort(keys, keys + many); for (u32 x = 0; x < many; x++) places[from_ + x] = (u32)keys[x]; }
        for (u32 i = 0; i < q.n; i++) st32(out + i * 4, q.things[places[i] % MOST].ea); const u32 bytes = q.n * 4 + 15 & ~15u; memcpy(g_mem + to, out, bytes); wrote(to, bytes); // (what fills the last 16 bytes is the program's, too: nothing, or what the first list had there)
    }
    void start(u32 taskset, u32 elf, u32 a, u32 b, u32 c, u32 d) const { start_task("elf11", STARTS, sp, taskset, elf, a, b, c, d); }
    void run(const u32* a) {
        see(a[1], sizeof found, found); for (u32 round = 0;; round++) { alignas(64) u8 l[128]; Job::look(a[2], l); if (ld32(l + (a[2] & 127))) break; for (int i = 0; i < 64; i++) _mm_pause(); if (round > 100) std::this_thread::yield(); } see(a[0], sizeof how, how);
        start(h(0xC), h(8), f(0x1C), f(0x18), h(0), h(4)); if (!how[0x7C]) { const u32 to = h(0x10); st32(g_mem + to + 0xA0C, f(0x10)); wrote(to + 0xA0C, 4); st32(g_mem + to + 0xA10, f(0xC)); wrote(to + 0xA10, 4); start(h(0x18), h(0x20), to, h(0x14), h(0x24), h(0x1C)); }
        look_through(); if (gaps) memset(places, 0, sizeof places); put_out(full, kinds + KINDS, h(0x70)); put_out(smaller, kinds, h(0x74)); start(h(0x34), h(0x30), h(0x70), full.n, h(0x28), h(0x2C)); if (h(0x78) == 8) start(h(0x44), h(0x40), h(0x74), smaller.n, h(0x38), h(0x3C)); count(a[3], -1);
    }
};
bool schedule(Job& j) {
    SpuThread& t = j.t; if (recorded(t)) return false; alignas(16) u32 a[4]; _mm_store_si128((__m128i*)a, _mm_shuffle_epi32(t.c.r[3], 0x1B)); Rounding toward_zero; Schedule s(j); s.run(a); st32(t.ls + 0x2FD0, 0); return true;
}
const native::AddJob mine({ "elf11", 0x78, "KZ_SCHEDULE_NATIVE", "the order of the draw lists", schedule, STARTS_FROM, STARTS_TO });
}
