#include "before.h"
#include <algorithm>
#include <cstring>
#include <immintrin.h>

namespace before {
bool on; std::atomic<bool> active{ false }; std::atomic<u64> bits[(LINES + 63) / 64];
static std::atomic<u64> slots[LINES]; // update << 32 | (1: being made, 2 + n: pool[n])
std::atomic<u8> dirty[(LINES + 4095) / 4096]; // which 512 bytes of bits have one set
struct alignas(64) Kept { u8 old[128]; std::atomic<u64> changed[2]; std::atomic<u32> busy; }; // changed: a bit for each byte that the update has written
static Kept pool[MOST];
static std::atomic<u32> used{ 0 }; static u32 now = 0, frame = 0, before_it = 0, showing = 0; // ours and the engine's number of the update, that of the update before it, the frame of the draw lists: they change while nobody else runs
static std::atomic<u16> stamps[LINES]; // eights of bytes where an update has stored its number

u32 role(const char* p) {
    if (!p) return NONE;
    if (!strncmp(p, "wws0", 4)) return p[4] >= '1' && p[4] <= '3' && !p[5] ? WRITES : NONE;
    if (strncmp(p, "elf", 3)) return NONE;
    if (!strcmp(p + 3, "13")) return READS_ALL;
    for (const char* n : { "11", "07", "08", "09", "06" }) if (!strcmp(p + 3, n)) return READS;
    return NONE;
}
void begin(u32 update, u32 last) {
    for (u32 i = 0; i < std::size(dirty); i++) if (dirty[i].load(std::memory_order_relaxed)) { dirty[i].store(0, std::memory_order_relaxed); memset((void*)&bits[i * 64], 0, std::min<size_t>(512, sizeof bits - i * 512)); }
    now++; frame = showing = update; before_it = last; used.store(0); active.store(true, std::memory_order_seq_cst);
}
void shown_in(u32 n) { showing = n; }
void end() { active.store(false, std::memory_order_seq_cst); }

static Kept& settled(u32 l) { u64 v; while ((u32)(v = slots[l].load(std::memory_order_acquire)) == 1) _mm_pause(); return pool[(u32)v - 2]; }
static Kept* kept_line(u32 l) { // nullptr: no room
    u64 v = slots[l].load(std::memory_order_acquire); if (v >> 32 == now) return &settled(l);
    if (used.load(std::memory_order_relaxed) + 64 > MOST) { static std::atomic<bool> said; if (!said.exchange(true)) kz_log("particles: the update has changed more than %u lines", MOST - 64); return nullptr; } // (64: more than there are workers)
    if (!slots[l].compare_exchange_strong(v, (u64)now << 32 | 1)) return &settled(l); // another worker makes it
    const u32 n = used.fetch_add(1, std::memory_order_relaxed);
    Kept& k = pool[n]; k.changed[0].store(0, std::memory_order_relaxed); k.changed[1].store(0, std::memory_order_relaxed); k.busy.store(0, std::memory_order_relaxed);
    slots[l].store((u64)now << 32 | (n + 2), std::memory_order_release); dirty[l >> 12].store(1, std::memory_order_relaxed); bits[l >> 6].fetch_or(1ull << (l & 63)); return &k;
}
static u64 whole(u32 eight) { return _pdep_u64(eight, 0x0101010101010101ull) * 255; } // a byte for each bit
static u64 get8(const u8* p) { u64 v; memcpy(&v, p, 8); return v; }
static void put8(u8* p, u64 v) { memcpy(p, &v, 8); }
static void blend(u8* to, const u8* from, u64 lo, u64 hi) { // the bytes with a bit
    for (u32 h = 0; h < 2; h++) for (u64 m = h ? hi : lo; m;) { const u32 q = (u32)_tzcnt_u64(m) >> 3, e = (u32)(m >> q * 8 & 255); u8* t = to + h * 64 + q * 8;
        if (e == 255) put8(t, get8(from + h * 64 + q * 8)); else { const u64 w = whole(e); put8(t, (get8(t) & ~w) | (get8(from + h * 64 + q * 8) & w)); } m &= ~(255ull << q * 8); }
}
// Only the bytes that the update writes are kept, each as it was just before the first time: others share lines with it, the main thread among them, and what they write has to be seen.
void keep(u32 ea, u32 size, const u8* was, const u8* val) {
    if (!active.load(std::memory_order_relaxed) || size > 256 || !size || ea - LOW >= END - LOW || ea - OWN < OWN_SIZE) return;
    for (u32 at = ea, end = ea + size; at < end;) {
        const u32 l = (at - LOW) >> 7, o = at & 127, n = std::min(end - at, 128 - o); at += n; if (l >= LINES) return;
        u64 m[2]; for (u32 h = 0; h < 2; h++) { const u32 a = std::max(o, h * 64), b = std::min(o + n, h * 64 + 64); m[h] = a < b ? (b - a == 64 ? ~0ull : ((1ull << (b - a)) - 1) << (a - h * 64)) : 0; }
        if (was) for (u32 h = 0; h < 2; h++) { u64 d = 0; for (u32 v = 0; v < 2; v++) d |= (u64)(u32)~_mm256_movemask_epi8(_mm256_cmpeq_epi8(_mm256_loadu_si256((const __m256i*)(was + h * 64 + v * 32)), _mm256_loadu_si256((const __m256i*)(val + h * 64 + v * 32)))) << v * 32; m[h] &= d; } // a conditional store
        if (!(m[0] | m[1])) continue;
        if (was) for (u32 i = 0; i < 128; i += 8) if (ld32((u8*)val + i) == frame && ld32((u8*)was + i) != frame) stamps[l].fetch_or((u16)(1 << i / 8), std::memory_order_relaxed);
        Kept* const line = kept_line(l); if (!line) continue; Kept& k = *line; if (!(m[0] & ~k.changed[0].load(std::memory_order_acquire)) && !(m[1] & ~k.changed[1].load(std::memory_order_acquire))) continue;
        while (k.busy.exchange(1, std::memory_order_acquire)) _mm_pause();
        const u64 c0 = k.changed[0].load(std::memory_order_relaxed), c1 = k.changed[1].load(std::memory_order_relaxed); blend(k.old, g_mem + LOW + l * 128, m[0] & ~c0, m[1] & ~c1);
        k.changed[0].store(c0 | m[0]); k.changed[1].store(c1 | m[1]); k.busy.store(0, std::memory_order_release); // (seen by add_kept, or this had its bytes)
    }
}
template <class F> static bool each(u32 ea, u32 size, F f) { // f(kept, first byte of the line, bits of the bytes that are kept and in the range)
    bool some = false;
    for (u32 at = ea, end = ea + size; at < end;) {
        const u32 l = (at - LOW) >> 7, o = at & 127, n = std::min(end - at, 128 - o); if (l >= LINES) break;
        if (bits[l >> 6].load(std::memory_order_acquire) >> (l & 63) & 1) {
            Kept& k = settled(l); u64 m[2]; for (u32 h = 0; h < 2; h++) { const u32 a = std::max(o, h * 64), b = std::min(o + n, h * 64 + 64); m[h] = (a < b ? (b - a == 64 ? ~0ull : ((1ull << (b - a)) - 1) << (a - h * 64)) : 0) & k.changed[h].load(std::memory_order_acquire); }
            if (m[0] | m[1]) { f(k, (int)(at - o - ea), m[0], m[1]); some = true; }
        }
        at += n;
    }
    return some;
}
bool show_kept(u8* to, u32 ea, u32 size) { return each(ea, size, [&](Kept& k, int at, u64 lo, u64 hi) { for (u32 h = 0; h < 2; h++) for (u64 m = h ? hi : lo; m;) { const u32 b = (u32)_tzcnt_u64(m), c = b + (u32)_tzcnt_u64(~(m >> b)); memcpy(to + (at + (int)(h * 64 + b)), k.old + h * 64 + b, std::min(c, 64u) - b); if (c >= 64) break; m &= ~0ull << c; } }); }
void stamp(u8* object, u32 ea) {
    const u32 at = ea + 0x18 - LOW; if (at >= END - LOW || !active.load(std::memory_order_relaxed) || !(stamps[at >> 7].load(std::memory_order_relaxed) >> (at >> 3 & 15) & 1)) return;
    if (ld32(object + 0x18) == before_it) st32(object + 0x18, showing);
}
void add_kept(u32 ea, const u8* from, const u8* unchanged, u32 size) {
    std::atomic_thread_fence(std::memory_order_seq_cst); if (!any(ea, size)) return;
    each(ea, size, [&](Kept& k, int at, u64 lo, u64 hi) { for (u32 h = 0; h < 2; h++) for (u64 m = h ? hi : lo; m; m &= m - 1) { const int i = (int)(h * 64 + (u32)_tzcnt_u64(m)); if (!unchanged || from[at + i] != unchanged[at + i]) k.old[i] = from[at + i]; } });
}
}
