// The reverb of the game's sound (elf20, "Snd.Reverb"), a whole job done natively (native.h): KZ_REVERB_NATIVE=1. Two of them run for every 256 samples (5.3 ms) of sound.
//
// What it is: a network of 16 delay lines that feed each other. The input goes into a ring first ("before"). Four taps of that ring, made duller by a filter, are the early echoes. They are heard, and go into the lines. What comes out of the
// 16 lines goes through three filters each (one makes up for the part of a sample in the line's length, which is moved up and down slowly; one takes away what does not swing; one takes away the highs), gets weaker by what the
// line's length asks for, is mixed (each with each, a Hadamard matrix) and goes back into the lines. Four of the 16 are heard. Two last filters, then it is added to the channels of the mix, each with its loudness.
// The other way round (settings + 10: 1; Blood Meridian): the input goes into the lines as it is. Those four, added up, go into the first ring, with the input and the fourth echo, and what is heard are the echoes alone.
//
// The rings (the first one second long, the 16 lines 600 to 1450 samples each; 260 KB in all) are read and written where they lie; the program copied a piece of each into its local store and back. So is the state, 6400 bytes, if it was not loaded.
// The arithmetic is the console's: cut off instead of rounded, in the program's order. What it makes is the same to the last bit, so nothing can add up over time.
//
// Settings, from + 10: 0 the way round, 4 how loud in all, 8 and C when the echoes come: the first after so many seconds, the others over so many, 10 how loud the echoes are, 14 how much of the fourth goes round, 18 how dull they are, 1C seconds until a
// thousandth is left, 20 how loud the lines are, 24 how dull, 2C and 30 the last two filters. The other way round, 20 is for what is heard and for what goes from the lines into the ring (half of it), 10 for the input on its way there.
//
// The job's parameters (context + 20): .., .., where the state begins behind the settings, the state in main memory, its size, .., which of the eight buses it listens to. Buffers of the job: 1 the mix, eight channels of 256 numbers; 2 the
// buses, likewise; 3 the settings (780) and behind them the state (1900); 5 the synthesiser's block: how many channels, which, and at what angle they stand.
#include "native.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
using kz::kSpuLsSize;

namespace {
using V = __m128; using W = __m256;
constexpr u32 N = 256, LINES = 16, SETTINGS = 0x780, STATE = 0x1900, PART = N * 4; // samples a job, delay lines, sizes in bytes
constexpr u32 BIG = 0x53800000;                                                    // 2^40: from here on the original runs, whose numbers go further than ours
const __m256i TURN = _mm256_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
constexpr float bits(u32 v) { return std::bit_cast<float>(v); }
float fused(float a, float b, float c) { return _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(a), _mm_set_ss(b), _mm_set_ss(c))); } // a b + c, cut off once, on every system
u32 word(const u8* p) { return ld32((u8*)p); }
float num(const u8* p) { return bits(word(p)); }
void set(u8* p, u32 v) { st32(p, v); }
void set(u8* p, float v) { st32(p, std::bit_cast<u32>(v + 0.f)); }                  // (+ 0: the console knows no -0)
V four(const u8* p) { return _mm_castsi128_ps(_mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)p), _mm256_castsi256_si128(TURN))); }
void four(u8* p, V v) { _mm_storeu_si128((__m128i*)p, _mm_shuffle_epi8(_mm_castps_si128(_mm_add_ps(v, _mm_setzero_ps())), _mm256_castsi256_si128(TURN))); }
void as_is(u8* p, V v) { _mm_storeu_si128((__m128i*)p, _mm_shuffle_epi8(_mm_castps_si128(v), _mm256_castsi256_si128(TURN))); } // what the program only copies
void same(u8* p, float v) { four(p, _mm_set1_ps(v)); }
W eight(const u8* p) { return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)p), TURN)); }
void eight(u8* p, W v) { _mm256_storeu_si256((__m256i*)p, _mm256_shuffle_epi8(_mm256_castps_si256(_mm256_add_ps(v, _mm256_setzero_ps())), TURN)); }
W pair(const u8* a, const u8* b) { return _mm256_set_m128(four(b), four(a)); }
void pair(u8* a, u8* b, W v) { four(a, _mm256_castps256_ps128(v)); four(b, _mm256_extractf128_ps(v, 1)); }
bool small(float v) { return std::fabs(v) < 1e9f; }
void turned(W* r) { // 8 x 8
    const W a0 = _mm256_unpacklo_ps(r[0], r[1]), a1 = _mm256_unpackhi_ps(r[0], r[1]), a2 = _mm256_unpacklo_ps(r[2], r[3]), a3 = _mm256_unpackhi_ps(r[2], r[3]), a4 = _mm256_unpacklo_ps(r[4], r[5]), a5 = _mm256_unpackhi_ps(r[4], r[5]), a6 = _mm256_unpacklo_ps(r[6], r[7]), a7 = _mm256_unpackhi_ps(r[6], r[7]);
    const W b0 = _mm256_shuffle_ps(a0, a2, 0x44), b1 = _mm256_shuffle_ps(a0, a2, 0xEE), b2 = _mm256_shuffle_ps(a1, a3, 0x44), b3 = _mm256_shuffle_ps(a1, a3, 0xEE), b4 = _mm256_shuffle_ps(a4, a6, 0x44), b5 = _mm256_shuffle_ps(a4, a6, 0xEE), b6 = _mm256_shuffle_ps(a5, a7, 0x44), b7 = _mm256_shuffle_ps(a5, a7, 0xEE);
    r[0] = _mm256_permute2f128_ps(b0, b4, 0x20); r[1] = _mm256_permute2f128_ps(b1, b5, 0x20); r[2] = _mm256_permute2f128_ps(b2, b6, 0x20); r[3] = _mm256_permute2f128_ps(b3, b7, 0x20); r[4] = _mm256_permute2f128_ps(b0, b4, 0x31); r[5] = _mm256_permute2f128_ps(b1, b5, 0x31); r[6] = _mm256_permute2f128_ps(b2, b6, 0x31); r[7] = _mm256_permute2f128_ps(b3, b7, 0x31);
}
// four channels, 8 samples of each <-> 8 samples, four channels in each
void turned4(W* r) { const W a = _mm256_unpacklo_ps(r[0], r[1]), b = _mm256_unpackhi_ps(r[0], r[1]), c = _mm256_unpacklo_ps(r[2], r[3]), d = _mm256_unpackhi_ps(r[2], r[3]); r[0] = _mm256_shuffle_ps(a, c, 0x44); r[1] = _mm256_shuffle_ps(a, c, 0xEE); r[2] = _mm256_shuffle_ps(b, d, 0x44); r[3] = _mm256_shuffle_ps(b, d, 0xEE); } // (sample k with sample k + 4)

// ---- filters. y = b0 x + b1 x1 + b2 x2 - a2 y2 - a1 y1, in this order. In the state: a1 a2 b0 b1 b2 x2 x1 y2 y1, of four channels each; 192 bytes
struct Pass { float a1 = 0, a2 = 0, b0 = 1, b1 = 0, b2 = 0; };
Pass pass(bool high, float hertz) { // the usual second-order low or high pass, not steep; sine and cosine as the console's library works them out
    const float w = std::max(std::min(hertz * bits(0x3909421D), bits(0x40490FB0)), bits(0x32A501AC)), k = w * bits(0x3F22F983) + 0.f, k5 = k + 0.5f; const int q = (int)k5; const float n = (float)q;
    const float x = fused(-n, bits(0x33A22168), fused(-n, bits(0x3FC90FD9), w)), x2 = x * x, x3 = x2 * x;
    const float c = fused(fused(fused(x2, bits(0xBAB24992), bits(0x3D2AA035)), x2, bits(0xBEFFFFDF)), x2, 1.f), s = fused(fused(fused(x2, bits(0xB94C8C6D), bits(0x3C088342)), x2, bits(0xBE2AAAA1)), x3, x);
    float sine = q & 1 ? c : s; if (q & 2) sine = -sine; const int p = (q & 3) + 1; float cosine = p & 1 ? c : s; if (p & 2) cosine = -cosine;
    const float d = sine + 1.f, r = 1.f / d, off = fused(-r, d, 1.f), by = fused(off, r, r), t = (high ? -1.f : 1.f) - cosine, h = t * (high ? -0.5f : 0.5f), a1 = cosine * -2.f, a2 = 1.f - sine;
    return { a1 * by, a2 * by, h * by, t * by, h * by };
}
void keep(u8* f, const Pass& p) { same(f, p.a1); same(f + 0x10, p.a2); same(f + 0x20, p.b0); same(f + 0x30, p.b1); same(f + 0x40, p.b2); }
template <class T> struct Second { T x2, x1, y2, y1; };
__forceinline V next(const Pass& p, Second<V>& s, V x) {
    V y = _mm_mul_ps(_mm_set1_ps(p.b0), x); y = _mm_fmadd_ps(_mm_set1_ps(p.b1), s.x1, y); y = _mm_fmadd_ps(_mm_set1_ps(p.b2), s.x2, y); y = _mm_fnmadd_ps(_mm_set1_ps(p.a2), s.y2, y); y = _mm_fnmadd_ps(_mm_set1_ps(p.a1), s.y1, y);
    s.x2 = s.x1; s.x1 = x; s.y2 = s.y1; s.y1 = y; return y;
}
Second<V> second(const u8* f) { return { four(f + 0x50), four(f + 0x60), four(f + 0x70), four(f + 0x80) }; }
void second(u8* f, const Second<V>& s) { four(f + 0x50, s.x2); four(f + 0x60, s.x1); four(f + 0x70, s.y2); four(f + 0x80, s.y1); }
// First order, y = b0 x + b1 x1 - a1 y1, with numbers that move to their new values during the job. In the state: a1 b0 b1, what is added to them each sample, x1 y1; 176 bytes apart
struct First { W a1, b0, b1, da1, db0, db1, x1, y1; };
First first(const u8* a, const u8* b, W a1, W b0, W b1) { // two groups of four channels
    const W k = _mm256_set1_ps(1.f / N); auto at = [&](u32 o) { return pair(a + o, b + o); }; First f; f.a1 = at(0); f.b0 = at(0x10); f.b1 = at(0x20); f.da1 = _mm256_mul_ps(_mm256_sub_ps(a1, f.a1), k); f.db0 = _mm256_mul_ps(_mm256_sub_ps(b0, f.b0), k); f.db1 = _mm256_mul_ps(_mm256_sub_ps(b1, f.b1), k); f.x1 = at(0x60); f.y1 = at(0x70); return f;
}
void first(u8* a, u8* b, const First& f) { const W v[8] = { f.a1, f.b0, f.b1, f.da1, f.db0, f.db1, f.x1, f.y1 }; for (u32 i = 0; i < 8; i++) pair(a + i * 16, b + i * 16, v[i]); }
__forceinline W next(First& f, W x) { // its numbers move
    const W y = _mm256_fnmadd_ps(f.a1, f.y1, _mm256_fmadd_ps(f.b0, x, _mm256_mul_ps(f.b1, f.x1))); f.b1 = _mm256_add_ps(f.b1, f.db1); f.b0 = _mm256_add_ps(f.b0, f.db0); f.a1 = _mm256_add_ps(f.a1, f.da1); f.x1 = x; f.y1 = y; return y;
}

// ---- rings. In the state: begin, end, samples, bytes, ..
struct Ring { u32 begin, end, samples, bytes; explicit Ring(const u8* p) : begin(word(p)), end(word(p + 4)), samples(word(p + 8)), bytes(word(p + 12)) {} bool good() const { return begin && !(begin & 127) && bytes == samples * 4 && end == begin + bytes && samples >= N; } u32 on(u32 at) const { return end > at + PART ? at + PART : at + PART - bytes; } };
const u8* piece(const Ring& r, u32 at, u8* room) { if (at + PART <= r.end) return g_mem + at; const u32 a = r.end - at; memcpy(room, g_mem + at, a); memcpy(room + a, g_mem + r.begin, PART - a); return room; } // the 256 samples from here

struct Line { u32 whole, read, write, filled; float length, rest; u32 left[4]; };  // left: numbers that the original keeps in the state and nobody needs
struct Work { alignas(64) W x[N][2]; alignas(64) V early[N], heard[N]; alignas(64) u8 room[LINES][PART]; alignas(64) float in[N]; };

// Mixed, each with each; the early echoes come in, or the other way round the input; back into the lines. The third four are heard, or go with the input and the fourth echo into the first ring
template <bool ROUND> void mixed(Work& w, u8* const* to, const W* fade, const W* first_by, const W heard, u8* const ring, float lines_by, float input_by, float echo_by) {
    const W quarter = _mm256_set1_ps(.25f), from_lines = _mm256_set1_ps(lines_by), from_input = _mm256_set1_ps(input_by), from_echo = _mm256_set1_ps(echo_by);
    for (u32 i = 0; i < N; i += 8) {
        W a[16], c[16], z[4]; for (u32 h = 0; h < 2; h++) { for (u32 k = 0; k < 8; k++) a[h * 8 + k] = _mm256_mul_ps(w.x[i + k][h], fade[h]); turned(a + h * 8); }
        auto step = [](const W* x, W* y) { for (u32 k = 0; k < 8; k++) { y[k] = _mm256_add_ps(x[k * 2], x[k * 2 + 1]); y[k + 8] = _mm256_sub_ps(x[k * 2], x[k * 2 + 1]); } }; step(a, c); step(c, a); step(a, c); step(c, a); for (W& x : a) x = _mm256_mul_ps(quarter, x);
        for (u32 k = 0; k < 4; k++) z[k] = _mm256_set_m128(w.early[i + k + 4], w.early[i + k]); turned4(z);
        if constexpr (ROUND) {
            const W x = _mm256_load_ps(w.in + i); W sum = _mm256_mul_ps(from_lines, a[8]); for (u32 k = 9; k < 12; k++) sum = _mm256_add_ps(sum, _mm256_mul_ps(from_lines, a[k])); eight(ring + i * 4, _mm256_add_ps(_mm256_fmadd_ps(x, from_input, sum), _mm256_mul_ps(from_echo, z[3])));
            for (u32 k = 0; k < 4; k++) { eight(to[k] + i * 4, _mm256_add_ps(a[k], x)); eight(to[k + 4] + i * 4, _mm256_sub_ps(a[k + 4], x)); eight(to[k + 8] + i * 4, a[k + 8]); eight(to[k + 12] + i * 4, a[k + 12]); z[k] = _mm256_mul_ps(first_by[k], z[k]); }
        } else for (u32 k = 0; k < 4; k++) { eight(to[k] + i * 4, _mm256_add_ps(z[k], a[k])); eight(to[k + 4] + i * 4, _mm256_sub_ps(a[k + 4], z[k])); eight(to[k + 8] + i * 4, a[k + 8]); eight(to[k + 12] + i * 4, a[k + 12]); z[k] = _mm256_fmadd_ps(heard, a[k + 8], _mm256_mul_ps(first_by[k], z[k])); }
        turned4(z); for (u32 k = 0; k < 4; k++) { w.heard[i + k] = _mm256_castps256_ps128(z[k]); w.heard[i + k + 4] = _mm256_extractf128_ps(z[k], 1); }
    }
}

const char* reverb(native::Job& j) { // null: done; else why it is left to the program
    // ---- is it a job as we know it? Nothing is written yet, and nothing asked
    const u32 user = j.ls32(j.context + 0x20) & (kSpuLsSize - 1), state_ea = j.ls32(user + 12), bus = j.ls32(user + 24); if (j.ls32(user + 8) != SETTINGS || j.ls32(user + 16) != STATE || bus > 7 || !state_ea || state_ea & 127) return "arguments";
    const u32 mix = j.buffer(1), buses = j.buffer(2), settings = j.buffer(3), block = j.buffer(5); if (std::max({ mix, buses, settings }) > kSpuLsSize - 0x2400 || std::min({ mix, buses, settings, block }) < 0x4000) return "buffers";
    const u8 *const p = j.input(settings, SETTINGS), *const s0 = j.input(settings + SETTINGS, STATE), *const b = j.input(block, 0x100), *const q = p + 0x10, *const r = s0 + 0x10; auto P = [&](u32 o) { return num(q + o); };
    for (u32 o = 0; o < 0x34; o += 4) if (!small(P(o))) return "settings that are no numbers";
    if (word(p + 4) != word(s0 + 4)) return "another length of the lines: all is laid out anew"; if (!word(s0 + 8)) return "not laid out"; const bool round = word(q) == 1; if (word(q) > 1) return "a third way round"; if (P(4) == 0) return "switched off";
    const float tap_from = P(8), tap_by = P(12), early = P(4) * P(0x10), late = P(4) * P(0x20), seconds = P(0x1C); if (tap_from + tap_by - 1.f > 0) return "echoes later than a second"; if (!(tap_from > 0 || tap_by > 0)) return "no time before the echoes"; if (!(late > 0) || !(P(0x20) > 0)) return "no reverb after the echoes"; if (!(seconds > 0) || !(seconds < 10)) return "how long it lasts"; if (!(P(0x14) > 0)) return "no echo that goes round";
    for (u32 o = 0; o < 32; o += 4) if (word(p + 0x6C0 + o) || word(s0 + 0x17A0 + o)) return "sent to other buses";            // what goes to other buses: not seen
    for (u32 o = 0; o < 16; o += 4) if (word(p + 0x700 + o)) return "a filter on the output";                                  // one more filter at the end: not seen
    const u32 speakers = word(b + 0x20), standing = word(b + 0x1C); { // where it is heard: only from all around
        const u8* a = p + 0x6E0; const float at = num(a), width = num(a + 4); if (!small(at) || !small(width) || !small(num(a + 16)) || !small(num(a + 20))) return "no direction"; if (word(a + 8) != 2) return "another way to spread it"; if (word(a + 24) != 0xE4969569) return "loudness given for each speaker"; if (speakers & ~0x7Fu) return "an eighth speaker"; if (standing != ((word(a + 12) == ~0u ? speakers : word(a + 12)) & speakers)) return "not all speakers";
        const float low = fused(width, -0.5f, at), high = fused(width, 0.5f, at), circle = bits(0x40C90FDA); auto in = [&](float v) { if (v < 0) v = v + circle; return v > circle ? v - circle : v; };
        if (word(b + 0x18) > 1) for (u32 k = 0; k < 7; k++) if (standing >> k & 1) { const float t = num(b + 0x30 + k * 4), x = in(high - t), y = in(t - low), sum = y + x; if (!small(t) || sum - bits(0x358637BD) > width) return "a narrow direction"; }
    }
    __m256i most = _mm256_setzero_si256(); const __m256i plain = _mm256_set1_epi32(0x7FFFFFFF); auto see = [&](W v) { most = _mm256_max_epi32(most, _mm256_and_si256(_mm256_castps_si256(v), plain)); }; // (as whole numbers: so one that is none counts as large)
    for (u32 o = 0x260; o < 0x3C0; o += 32) see(eight(r + o)); for (u32 o = 0xBD0; o < 0x1790; o += 32) see(eight(r + o));

    // ---- the ring before the lines: its four taps
    const Ring before(r); const u32 at = word(r + 0x10), filled = word(r + 0x1C); u32 tap_read[4], tap_long[4]; float tap[4], tap_rest[4]; bool tap_new[4]; static_assert(N * 4 == 0x400);
    if (!before.good() || before.bytes & 127 || at < before.begin || at + PART > before.end || at & 15) return "the first ring"; const u8* const places = j.input(0xF170, 16); // (constants of the program)
    for (u32 k = 0; k < 4; k++) {
        float t = fused(tap_by, num(places + k * 4), tap_from); t = bits(0x3BAEC33E) > t ? bits(0x3BAEC33E) : t > 1.f ? 1.f : t; tap[k] = t; tap_read[k] = word(r + 0x160 + k * 4); tap_long[k] = word(r + 0x120 + k * 4); tap_new[k] = num(r + 0xA0 + k * 4) != t;
        if (tap_new[k]) { const float n = t * 48000.f; const int w = (int)n; tap_rest[k] = 1.f - (n - (float)w); tap_long[k] = n > (float)w ? w + 1 : w; const u32 a = at - tap_long[k] * 4; tap_read[k] = before.begin > a ? a + before.bytes : a; }
        if (tap_read[k] < before.begin || tap_read[k] >= before.end || tap_read[k] & 3) return "a tap of the first ring";
    }

    // ---- the lines: how long each is this time. A slow sine moves them by up to 6 samples, one sine for each
    Line line[LINES]; V sine[4], sine1[4];
    for (u32 g = 0; g < 4; g++) {
        const u8* m = r + 0x1490 + g * 0x60; const V s1 = four(m + 0x30), one = _mm_set1_ps(1.f), minus = _mm_set1_ps(-1.f); V n = _mm_fmsub_ps(four(m + 0x20), s1, four(m + 0x40)); n = _mm_blendv_ps(n, one, _mm_cmpgt_ps(n, one)); n = _mm_blendv_ps(n, minus, _mm_cmpgt_ps(minus, n)); sine[g] = n; sine1[g] = s1;
        alignas(16) float want[4]; _mm_store_ps(want, _mm_fmadd_ps(four(m), n, four(m + 0x10)));
        for (u32 k = 0; k < 4; k++) {
            const u8* d = r + 0x3D0 + (g * 4 + k) * 0x80; const Ring ring(d); Line& l = line[g * 4 + k]; const float last = num(d + 0x1C), least = last - 128.f; l.write = word(d + 0x28); l.filled = word(d + 0x2C);
            if (!ring.good()) return "a line"; if (l.filled < ring.samples) return "lines not full yet"; if (l.write < ring.begin || l.write >= ring.end || l.write & 3 || !(least >= N) || !(last <= (float)ring.samples) || !(std::fabs(want[k]) < 1e6f)) return "a line's place or length";
            l.length = least > want[k] ? least : want[k] > last ? last : want[k]; l.whole = (u32)(int)l.length; l.rest = l.length - (float)(int)l.length; const u32 a = l.write - l.whole * 4; l.read = ring.begin > a ? a + ring.bytes : a;
            const u32 over = ring.bytes - l.whole * 4, end = ring.end - l.write, count = ring.samples - l.whole + N; // what stands where it was read from: the original fetches one piece from the place to write to the place to read, or two
            if (over + PART > end) { l.left[0] = end / 4; l.left[1] = count - end / 4; l.left[2] = end > over ? end / 4 - over / 4 : 0; l.left[3] = N - l.left[2]; if (end <= over) l.read = ring.begin + (l.read & 127); } else { l.left[0] = count; l.left[1] = 0; l.left[2] = N; l.left[3] = 0; } // (& 127: as the original does it)
        }
    }

    // ---- what is in the rings, all of it before anything is written
    static thread_local Work& w = *new (_mm_malloc(sizeof(Work), 64)) Work; const u8* from[LINES]; for (u32 k = 0; k < LINES; k++) from[k] = piece(Ring(r + 0x3D0 + k * 0x80), line[k].read, w.room[k]);
    for (u32 i = 0; i < N; i += 8) for (u32 h = 0; h < 2; h++) { W v[8]; for (u32 k = 0; k < 8; k++) { v[k] = eight(from[h * 8 + k] + i * 4); see(v[k]); } turned(v); for (u32 k = 0; k < 8; k++) w.x[i + k][h] = v[k]; }
    u8 room[4][PART]; const u8* t[4]; static const u8 silence[PART] = {}; for (u32 k = 0; k < 4; k++) t[k] = tap_long[k] > filled ? silence : piece(before, tap_read[k], room[k]); /* (the ring has not run for so long yet) */ const u8* const in = j.input(buses + bus * PART, PART); u8* const channels = j.inout(mix, 8 * PART);
    for (u32 i = 0; i < N; i += 8) { W v[4]; for (u32 k = 0; k < 4; k++) { v[k] = eight(t[k] + i * 4); see(v[k]); } turned4(v); for (u32 k = 0; k < 4; k++) { w.early[i + k] = _mm256_castps256_ps128(v[k]); w.early[i + k + 4] = _mm256_extractf128_ps(v[k], 1); } const W x = eight(in + i * 4); see(x); _mm256_store_ps(w.in + i, x); }
    if (_mm256_movemask_epi8(_mm256_cmpgt_epi32(most, _mm256_set1_epi32(BIG)))) return "numbers too large";

    // ---- it is. What the program asks of the job manager, in its order
    j.manager(0x34, { 0, 5, 0, 0 }); j.manager(0x34, { 0, 3, 0, 1 }); j.manager(0x44, { j.word(3) }); j.manager(0x34, { 0, 1, 0, 0 }); j.manager(0x34, { 0, 2, 0, 0 }); j.manager(0x34, { 0, 4, 0, 1 });
    u8* const s = j.out(state_ea, STATE); if (s != s0) memcpy(s, s0, STATE); u8* const o = s + 0x10; const float rate = 48000.f; // from here on in the state itself, in main memory
    set(s, word(p)); memset(s + 0x17C0, 0, 32); keep(s + 0x1840, Pass());

    // the early echoes, and what goes into the first ring
    const Pass dull = pass(false, rate * (P(8 + 0x10) * P(8 + 0x10) * 0.5f)); keep(o + 0x260, dull); Second<V> e = second(o + 0x260); for (u32 i = 0; i < N; i++) w.early[i] = next(dull, e, w.early[i]); second(o + 0x260, e); as_is(o + 0x2B0, e.x2); as_is(o + 0x2C0, e.x1); // (samples of the ring)
    { V a = _mm_set1_ps(bits(0x3F7FF972)); __asm__("" : "+x"(a)); const V b0 = _mm_mul_ps(_mm_add_ps(a, _mm_set1_ps(1.f)), _mm_set1_ps(.5f)), no = _mm_set1_ps(-0.f), want[3] = { _mm_xor_ps(a, no), b0, _mm_xor_ps(b0, no) }; for (u32 k = 0; k < 3; k++) four(o + 0x350 + k * 16, _mm_mul_ps(_mm_sub_ps(want[k], four(o + 0x320 + k * 16)), _mm_set1_ps(1.f / N))); } // (one more filter, which is never used)
    if (!round) { u8* const to = j.out(at, PART); const W by = _mm256_set1_ps(P(0x14)); for (u32 i = 0; i < N; i += 8) { const W a = _mm256_set_m128(_mm_unpackhi_ps(w.early[i + 4], w.early[i + 5]), _mm_unpackhi_ps(w.early[i], w.early[i + 1])), c = _mm256_set_m128(_mm_unpackhi_ps(w.early[i + 6], w.early[i + 7]), _mm_unpackhi_ps(w.early[i + 2], w.early[i + 3])); eight(to + i * 4, _mm256_add_ps(_mm256_load_ps(w.in + i), _mm256_mul_ps(by, _mm256_shuffle_ps(a, c, 0xEE)))); } j.wrote(at, PART); } // the fourth echo goes round
    for (u32 k = 0; k < 4; k++) {
        if (tap_new[k]) { set(o + 0xA0 + k * 4, tap[k]); set(o + 0xE0 + k * 4, tap_rest[k]); set(o + 0x120 + k * 4, tap_long[k]); set(o + 0x20 + k * 4, tap_read[k] & 15); set(o + 0x60 + k * 4, tap_read[k] & 127); }
        set(o + 0x160 + k * 4, before.on(tap_read[k])); for (u32 z : { 0x1A0, 0x1E0, 0x220 }) set(o + z + k * 4, 0u);
    }
    set(o + 0x10, before.on(at)); set(o + 0x14, 4u); set(o + 0x18, 0u); set(o + 0x1C, std::min(filled + N, before.samples));

    // the 16 lines' filters
    const Pass highs = pass(false, rate * (P(0x24) * P(0x24) * 0.5f)); alignas(32) float rest[LINES]; for (u32 k = 0; k < LINES; k++) rest[k] = line[k].rest > 1.f ? 1.f : line[k].rest > 0.f ? line[k].rest : 0.f;
    First whole[2], still[2]; W x2[2], x1[2], y2[2], y1[2]; u8* const all = o + 0x11D0, * const dc = o + 0xF10, * const low = o + 0xC10; bool rests = true;
    for (u32 h = 0; h < 2; h++) {
        const W one = _mm256_set1_ps(1.f), v = _mm256_load_ps(rest + h * 8), n = _mm256_sub_ps(one, v), d = _mm256_add_ps(v, one), by = _mm256_div_ps(one, d), c = _mm256_mul_ps(n, by), k = _mm256_fmadd_ps(_mm256_fnmadd_ps(c, d, n), by, c); whole[h] = first(all + h * 0x160, all + h * 0x160 + 0xB0, k, k, one);
        W a = _mm256_set1_ps(bits(0x3F7FF972)); __asm__("" : "+x"(a)); const W b0 = _mm256_mul_ps(_mm256_add_ps(a, one), _mm256_set1_ps(.5f)), no = _mm256_set1_ps(-0.f); First& f = still[h] = first(dc + h * 0x160, dc + h * 0x160 + 0xB0, _mm256_xor_ps(a, no), b0, _mm256_xor_ps(b0, no));
        auto stays = [](W x, W by) { return _mm256_movemask_ps(_mm256_cmp_ps(_mm256_add_ps(x, by), x, _CMP_EQ_OQ)) == 255; }; rests = rests && stays(f.a1, f.da1) && stays(f.b0, f.db0) && stays(f.b1, f.db1); // its numbers have long arrived
        const u8* q0 = low + h * 0x180, * q1 = q0 + 0xC0; x2[h] = pair(q0 + 0x50, q1 + 0x50); x1[h] = pair(q0 + 0x60, q1 + 0x60); y2[h] = pair(q0 + 0x70, q1 + 0x70); y1[h] = pair(q0 + 0x80, q1 + 0x80);
    }
    { First f0 = whole[0], f1 = whole[1]; for (u32 i = 0; i < N; i++) { w.x[i][0] = next(f0, w.x[i][0]); w.x[i][1] = next(f1, w.x[i][1]); } whole[0] = f0; whole[1] = f1; }
    if (rests) { First& f = still[0], & g = still[1]; const W a0 = f.a1, b0 = f.b0, c0 = f.b1, a1 = g.a1, b1 = g.b0, c1 = g.b1; W u0 = f.x1, v0 = f.y1, u1 = g.x1, v1 = g.y1; for (u32 i = 0; i < N; i++) { const W x = w.x[i][0], y = w.x[i][1]; v0 = _mm256_fnmadd_ps(a0, v0, _mm256_fmadd_ps(b0, x, _mm256_mul_ps(c0, u0))); v1 = _mm256_fnmadd_ps(a1, v1, _mm256_fmadd_ps(b1, y, _mm256_mul_ps(c1, u1))); u0 = x; u1 = y; w.x[i][0] = v0; w.x[i][1] = v1; } f.x1 = u0; f.y1 = v0; g.x1 = u1; g.y1 = v1; }
    else { First f0 = still[0], f1 = still[1]; for (u32 i = 0; i < N; i++) { w.x[i][0] = next(f0, w.x[i][0]); w.x[i][1] = next(f1, w.x[i][1]); } still[0] = f0; still[1] = f1; }
    {
        const W b0 = _mm256_set1_ps(highs.b0), b1 = _mm256_set1_ps(highs.b1), b2 = _mm256_set1_ps(highs.b2), a1 = _mm256_set1_ps(highs.a1), a2 = _mm256_set1_ps(highs.a2); W p2 = x2[0], p1 = x1[0], q2 = y2[0], q1 = y1[0], r2 = x2[1], r1 = x1[1], t2 = y2[1], t1 = y1[1];
        for (u32 i = 0; i < N; i++) {
            const W x = w.x[i][0], y = w.x[i][1]; W u = _mm256_mul_ps(b0, x), v = _mm256_mul_ps(b0, y); u = _mm256_fmadd_ps(b1, p1, u); v = _mm256_fmadd_ps(b1, r1, v); u = _mm256_fmadd_ps(b2, p2, u); v = _mm256_fmadd_ps(b2, r2, v); u = _mm256_fnmadd_ps(a2, q2, u); v = _mm256_fnmadd_ps(a2, t2, v); u = _mm256_fnmadd_ps(a1, q1, u); v = _mm256_fnmadd_ps(a1, t1, v);
            p2 = p1; p1 = x; r2 = r1; r1 = y; q2 = q1; q1 = u; t2 = t1; t1 = v; w.x[i][0] = u; w.x[i][1] = v;
        }
        x2[0] = p2; x1[0] = p1; y2[0] = q2; y1[0] = q1; x2[1] = r2; x1[1] = r1; y2[1] = t2; y1[1] = t1;
    }
    for (u32 h = 0; h < 2; h++) { first(all + h * 0x160, all + h * 0x160 + 0xB0, whole[h]); first(dc + h * 0x160, dc + h * 0x160 + 0xB0, still[h]); u8* q0 = low + h * 0x180, * q1 = q0 + 0xC0; keep(q0, highs); keep(q1, highs); pair(q0 + 0x50, q1 + 0x50, x2[h]); pair(q0 + 0x60, q1 + 0x60, x1[h]); pair(q0 + 0x70, q1 + 0x70, y2[h]); pair(q0 + 0x80, q1 + 0x80, y1[h]); }

    // how much weaker each gets on its way: a thousandth is left after so many seconds. 10 ^ (-3 length / (seconds rate)), as the console's library works it out
    W fade[2]; {
        const float each = bits(0x37AEC33E), by = 1.f / seconds, a = each * by, e1 = fused(-a, seconds, each), per = fused(e1, by, a); const u8* const lengths = j.input(0xF130, 64);
        for (u32 h = 0; h < 2; h++) {
            const W y = _mm256_mul_ps(_mm256_mul_ps(_mm256_set1_ps(per), _mm256_mul_ps(eight(lengths + h * 32), _mm256_set1_ps(-3.f))), _mm256_set1_ps(bits(0x40549A77))), up = _mm256_andnot_ps(_mm256_castsi256_ps(_mm256_srai_epi32(_mm256_castps_si256(y), 31)), _mm256_set1_ps(bits(0x3F7FFFFF)));
            const __m256i n = _mm256_cvttps_epi32(_mm256_add_ps(y, up)); const W f = _mm256_mul_ps(_mm256_sub_ps(_mm256_cvtepi32_ps(n), y), _mm256_set1_ps(bits(0x3F317217))), f2 = _mm256_mul_ps(f, f), f4 = _mm256_mul_ps(f2, f2); auto c = [](u32 v) { return _mm256_set1_ps(bits(v)); };
            const W l = _mm256_fmadd_ps(f, _mm256_fmadd_ps(f, _mm256_fmadd_ps(f, c(0xBE2AAA4F), c(0x3EFFFFFD)), c(0xBF800000)), c(0x3F800000)), g = _mm256_fmadd_ps(f, _mm256_fmadd_ps(f, _mm256_fmadd_ps(f, c(0xB9142E40), c(0x3AAE4F6F)), c(0xBC08026D)), c(0x3D2AA0E5)); const W two = _mm256_castsi256_ps(_mm256_slli_epi32(_mm256_add_epi32(n, _mm256_set1_epi32(126)), 23));
            W v = _mm256_mul_ps(_mm256_fmadd_ps(f4, g, l), _mm256_add_ps(two, two)); v = _mm256_blendv_ps(v, _mm256_setzero_ps(), _mm256_cmp_ps(c(0xC2FC0000), y, _CMP_GT_OQ)); fade[h] = v; pair(o + 0xBD0 + h * 32, o + 0xBE0 + h * 32, v);
        }
    }

    // mixed, and back into the lines
    u8* to[LINES]; for (u32 k = 0; k < LINES; k++) { const Ring ring(r + 0x3D0 + k * 0x80); to[k] = line[k].write + PART <= ring.end ? j.out(line[k].write, PART) : w.room[k]; }
    const W heard = _mm256_set1_ps(late); W first_by[4]; for (u32 k = 0; k < 4; k++) first_by[k] = _mm256_mul_ps(_mm256_set1_ps(k == 0 || k == 3 ? bits(0x3F6B851E) : bits(0xBF1EB851)), _mm256_set1_ps(round ? late : early));
    if (round) { u8* const ring = j.out(at, PART); mixed<true>(w, to, fade, first_by, _mm256_setzero_ps(), ring, late * .5f, early, P(0x14)); j.wrote(at, PART); } else mixed<false>(w, to, fade, first_by, heard, nullptr, 0, 0, 0);
    for (u32 k = 0; k < LINES; k++) {
        u8* d = o + 0x3D0 + k * 0x80; const Ring ring(d); const Line& l = line[k]; if (to[k] == w.room[k]) { const u32 a = ring.end - l.write; memcpy(j.out(l.write, a), to[k], a); memcpy(j.out(ring.begin, PART - a), to[k] + a, PART - a); j.wrote(l.write, a); j.wrote(ring.begin, PART - a); } else j.wrote(l.write, PART);
        set(d + 0x14, l.length); set(d + 0x18, l.rest); set(d + 0x20, l.whole); set(d + 0x24, ring.begin > l.write - l.whole * 4 ? l.write - l.whole * 4 + ring.bytes : l.write - l.whole * 4); set(d + 0x28, ring.on(l.write)); set(d + 0x2C, std::min(l.filled + N, ring.samples));
        memset(d + 0x30, 0, 0x30); set(d + 0x48, l.left[0]); set(d + 0x54, l.left[1]); set(d + 0x58, l.left[2]); set(d + 0x5C, l.left[3]);
    }
    for (u32 g = 0; g < 4; g++) { four(o + 0x1490 + g * 0x60 + 0x40, sine1[g]); four(o + 0x1490 + g * 0x60 + 0x30, sine[g]); }

    // the last two filters, and into the mix
    if (!(P(0x2C) > bits(0x3F5C28F5))) { const Pass f = pass(false, rate * (P(0x2C) * 0.5f)); u8* const m = o + 0x1610; keep(m, f); Second<V> x = second(m); for (V& v : w.heard) v = next(f, x, v); second(m, x); } else keep(o + 0x1610, Pass());
    if (!(bits(0x3AB78034) > P(0x30))) { const Pass f = pass(true, rate * (P(0x30) * 0.5f)); u8* const m = o + 0x16D0; keep(m, f); Second<V> x = second(m); for (V& v : w.heard) v = next(f, x, v); second(m, x); } else keep(o + 0x16D0, Pass());
    {
        const u8* const a = p + 0x6E0; u8* const g = s + 0x17E0; const float loud = num(a + 16), deep = loud * num(a + 20); int back = -1, way = 1; u8* channel = channels;
        for (u32 k = 0; k < 8; k++) { const float want = k == 7 ? deep : standing >> k & 1 ? loud : 0.f, is = num(g + k * 4); set(g + 0x20 + k * 4, (want - is) * (1.f / N)); int from_ = -1; if (k < 7 && standing >> k & 1) { from_ = back; do { from_ += way; if (from_ > 3 || from_ < 0) { from_ -= way; way = -way; } } while (from_ == back); back = from_; } set(g + 0x40 + k * 4, (u32)from_); } // which of the four goes to which speaker: 0 1 2 3 2 1 ..
        for (u32 k = 0; k < 7; k++) if (speakers >> k & 1) {
            u8* const c = channel; channel += PART; const int lane = (int)word(g + 0x40 + k * 4); const float is = num(g + k * 4), by = num(g + 0x20 + k * 4); if (lane < 0 || (is == 0 && by == 0)) continue;
            const float by4 = by * 4.f; const V more = _mm_set1_ps(by4); V l = _mm_setr_ps(is, is + by, is + (by + by), fused(by, 3.f, is));
            for (u32 i = 0; i < N; i += 4) { const V x = _mm_setr_ps(((float*)&w.heard[i])[lane], ((float*)&w.heard[i + 1])[lane], ((float*)&w.heard[i + 2])[lane], ((float*)&w.heard[i + 3])[lane]); four(c + i * 4, _mm_add_ps(four(c + i * 4), _mm_mul_ps(l, x))); l = _mm_add_ps(l, more); } set(g + k * 4, _mm_cvtss_f32(l));
        }
    }
    j.wrote(state_ea, STATE); return nullptr;
}
constinit native::Reasons given_back{ "KZ_REVERB_NATIVE" };
__declspec(noinline) const char* as_the_console(native::Job& j) { return reverb(j); }
bool run(native::Job& j) { const u32 was = _mm_getcsr(); _mm_setcsr(kz::kSpuMxcsr); const char* const why = as_the_console(j); _mm_setcsr(was); return given_back.done(why); } // numbers are cut off, not rounded
const native::AddJob mine({ "elf20", 0x80, "KZ_REVERB_NATIVE", "reverb", run });
}
