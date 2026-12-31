// The second half of the game's MP3 decoder for music in 5.1 (elf22, "Snd.MP3.Surround"), a whole job done natively (native.h): KZ_MP3_NATIVE=1. The first half (elf21, mp3.cpp) has made the two channels of an ordinary MP3 frame.
//
// What it is: "MP3 Surround". The six channels were mixed down to two before they were encoded; how loud each of them was stands in the bytes that an MP3 frame may carry besides its music (46 of them here), for 20 bands of frequencies and
// two halves of the frame. A job takes 1152 samples of the two channels, twice 576. Each time: windowed and brought to frequencies (1024 samples, 513 frequencies), left, right and both together (front left, front right, centre, bass, back
// left, back right take from: left, right, both, both, left, right), each channel's bands made as loud as written there (the six together as loud as the two were), back to samples, windowed, added to the end of the last one.
//
// The program copies its whole room, 120 KB, in and out. Here the state is changed where it lies, and what only lives within a job is not in memory at all. The arithmetic is the console's: cut off instead of rounded, in the program's
// order; so what goes on into the next job is the same to the last bit.
//
// Buffer 1 of the job: 0 the bytes from the frame as they were read; 400 numbers that never change (channels, bands and where they begin, tables of loudness); 1C84 where everything lies (addresses in the local store, from 6410 on), and at
//   +1AC, 1CC how much of each channel is heard, +270 where the reader stands; 1FE4 samples made, and of the stream: samples to leave out at its beginning, its length, .., .., made so far; 1FF0 the two channels, 1152 pairs; 43F0 the
//   bytes; 63F0 the stream's numbers again, and where the samples go (18). From 6410 on (HEAP): 0 how the bands run into each other, FD0 the window, 3050 .. 58A0 how loud both together were (now, last time, how alike), 6100 the last 576
//   samples of each of the two, 8500 for each of the six, 2310 apart: samples (what is still to come from the last time: 576), .., loudness; 158A0 the bands' codes, 190 for each channel. Out: 1152 times six numbers.
#include "native.h"
#include <kz/spu_ops.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
using kz::kSpuLsSize;

namespace {
using V = __m128; using W = __m256; using I = __m256i;
constexpr u32 CH = 6, BANDS = 20, HOP = 576, FFT = 1024, BINS = 513, ROOM = 520, FRAME = 2 * HOP; // channels, bands, samples each time, .., frequencies (and room for whole vectors)
constexpr u32 CONF = 0x400, STATE = 0x1C84, TRAILER = 0x1FE4, PCM = 0x1FF0, BYTES = PCM + FRAME * 8, STREAM = 0x63F0, HEAP = 0x6410, SIZE = 0x1E000, OUT = FRAME * CH * 4;
const I TURN = _mm256_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12), BACK = _mm256_setr_epi32(7, 6, 5, 4, 3, 2, 1, 0);
constexpr float bits(u32 v) { return std::bit_cast<float>(v); }
float fused(float a, float b, float c) { return _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(a), _mm_set_ss(b), _mm_set_ss(c))); } // a b + c, cut off once
u32 word(const u8* p) { return ld32((u8*)p); }
float num(const u8* p) { return bits(word(p)); }
W all(float v) { return _mm256_set1_ps(v); }
W eight(const u8* p) { return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_loadu_si256((const I*)p), TURN)); }
W zero(W v) { return _mm256_add_ps(v, _mm256_setzero_ps()); }                                   // the console knows no -0
void eight(u8* p, W v) { _mm256_storeu_si256((I*)p, _mm256_shuffle_epi8(_mm256_castps_si256(v), TURN)); }
void from(float* to, const u8* p, u32 n) { for (u32 i = 0; i < n; i += 8) _mm256_storeu_ps(to + i, eight(p + i * 4)); }
void into(u8* p, const float* v, u32 n) { u32 i = 0; for (; i + 8 <= n; i += 8) eight(p + i * 4, _mm256_loadu_ps(v + i)); for (; i < n; i++) st32(p + i * 4, std::bit_cast<u32>(v[i])); }
W back(const float* p) { return _mm256_permutevar8x32_ps(_mm256_loadu_ps(p), BACK); }           // eight numbers, the last one first
void back(float* p, W v) { _mm256_storeu_ps(p, _mm256_permutevar8x32_ps(v, BACK)); }
void turned(W* r) { // 8 x 8
    const W a0 = _mm256_unpacklo_ps(r[0], r[1]), a1 = _mm256_unpackhi_ps(r[0], r[1]), a2 = _mm256_unpacklo_ps(r[2], r[3]), a3 = _mm256_unpackhi_ps(r[2], r[3]), a4 = _mm256_unpacklo_ps(r[4], r[5]), a5 = _mm256_unpackhi_ps(r[4], r[5]), a6 = _mm256_unpacklo_ps(r[6], r[7]), a7 = _mm256_unpackhi_ps(r[6], r[7]);
    const W b0 = _mm256_shuffle_ps(a0, a2, 0x44), b1 = _mm256_shuffle_ps(a0, a2, 0xEE), b2 = _mm256_shuffle_ps(a1, a3, 0x44), b3 = _mm256_shuffle_ps(a1, a3, 0xEE), b4 = _mm256_shuffle_ps(a4, a6, 0x44), b5 = _mm256_shuffle_ps(a4, a6, 0xEE), b6 = _mm256_shuffle_ps(a5, a7, 0x44), b7 = _mm256_shuffle_ps(a5, a7, 0xEE);
    r[0] = _mm256_permute2f128_ps(b0, b4, 0x20); r[1] = _mm256_permute2f128_ps(b1, b5, 0x20); r[2] = _mm256_permute2f128_ps(b2, b6, 0x20); r[3] = _mm256_permute2f128_ps(b3, b7, 0x20); r[4] = _mm256_permute2f128_ps(b0, b4, 0x31); r[5] = _mm256_permute2f128_ps(b1, b5, 0x31); r[6] = _mm256_permute2f128_ps(b2, b6, 0x31); r[7] = _mm256_permute2f128_ps(b3, b7, 0x31);
}
// numbers that the console's library works out in steps: 1 / x and n / x (a guess, one step nearer), the root (r: a guess at 1 / root)
constexpr float ONE = bits(0x3F800001);
W over(W n, W d) { const W r = _mm256_div_ps(all(1.f), d), a = _mm256_mul_ps(n, r); return _mm256_fmadd_ps(_mm256_fnmadd_ps(a, d, n), r, a); }
W root(W v, W r) { const W a = _mm256_mul_ps(r, v); return _mm256_fmadd_ps(_mm256_fnmadd_ps(r, a, all(ONE)), _mm256_mul_ps(a, all(.5f)), a); }
W guess(W v) { return _mm256_div_ps(all(1.f), _mm256_sqrt_ps(v)); }
float power(float x, float y) { // x ^ y, x > 0: 2 ^ (y log x)
    const u32 u = std::bit_cast<u32>(x); const float m = bits((u & 0x7FFFFF) | 0x3F000000); const bool low = bits(0x3F3504F3) > m; const float a = low ? m + m : m, d = a + 1.f, n = a - 1.f, r = 1.f / d, q = n * r, t = fused(fused(-d, r, ONE), q, q), t2 = t * t;
    const float p = fused(fused(t2, bits(0x3E990214), bits(0x3ECCAE10)), t2, bits(0x3F2AAABF)), l = fused(n, bits(0x3FB8AA3A), (float)((int)(u >> 23) - 126 - low)) + fused(n, bits(0x32A5705F), t * fused(p, t2, -n) * bits(0x3FB8AA3B));
    const float z = y * l; const int k = (int)(z + (z < 0 ? 0.f : bits(0x3F7FFFFF))); const float f = ((float)k - z) * bits(0x3F317217), f2 = f * f;
    return fused(f2 * f2, fused(f, fused(f, fused(f, bits(0xB9142E40), bits(0x3AAE4F6F)), bits(0xBC08026D)), bits(0x3D2AA0E5)), fused(f, fused(f, fused(f, bits(0xBE2AAA4F), bits(0x3EFFFFFD)), -1.f), 1.f)) * bits((u32)(k + 127) << 23);
}

// ---- what does not change from job to job, made once
struct Known {
    alignas(64) float w[512], w2[256], cosine[264], sine[264]; u16 crc[256]; int tree[4][0x140]; float limit, share, slow, six, fast; // w: 256 steps round half the circle, w2 every other one; cosine, sine: 256 steps round a quarter, as the console's library works them out
    Known(const u8* w_, const u8* crc_, const u8* tree_, const u8* slow_) {
        float one = 1.f; __asm__("" : "+x"(one)); // (nothing here may be worked out by the compiler: it rounds)
        const float quarter = fused(fused(fused(fused(fused(fused(one, bits(0x3B3BD74A), bits(0xBC846E02)), one, bits(0x3D2FC1FE)), one, bits(0xBD9A3174)), one, bits(0x3DDA3D83)), one, 0.f), one, fused(fused(fused(one, bits(0xBE117FC7), bits(0x3E4CBBE5)), one, bits(0xBEAAAA6C)), one, one)); // atan 1
        for (u32 k = 0; k < 264; k++) {
            const float a = quarter * (one * (float)k * 0.0078125f); const int n = (int)(a * bits(0x3F22F983) + 0.5f); const float f = (float)n, r = fused(-f, bits(0x33A22168), fused(-f, bits(0x3FC90FD9), a)), r2 = r * r;
            const float s = fused(fused(fused(r2, bits(0xB94C8C6D), bits(0x3C088342)), r2, bits(0xBE2AAAA1)), r2 * r, r), c = fused(fused(fused(r2, bits(0xBAB24992), bits(0x3D2AA035)), r2, bits(0xBEFFFFDF)), r2, 1.f); sine[k] = n & 1 ? c : s; cosine[k] = n & 1 ? -s : c; } // (n is 0 or 1)
        for (u32 i = 0; i < 512; i++) w[i] = num(w_ + i * 4); for (u32 i = 0; i < 128; i++) { w2[i * 2] = w[i * 4]; w2[i * 2 + 1] = w[i * 4 + 1]; } for (u32 i = 0; i < 256; i++) crc[i] = ld16((u8*)crc_ + i * 2); for (u32 k = 0; k < 4; k++) for (u32 i = 0; i < 0x140; i++) tree[k][i] = (int)word(tree_ + k * 0x500 + i * 4);
        const auto first = [](W v) { return _mm256_cvtss_f32(v); }; limit = power(one * 10.f, 0.5f); share = first(over(all(bits(0x40213FEC)), all(one * 6.f))); six = first(root(all(one * 6.f), guess(all(one * 6.f))));
        const u32 was = _mm_getcsr(); _mm_setcsr(kz::kSpuDpMxcsr); volatile double d = std::bit_cast<double>((u64)word(slow_) << 32 | word(slow_ + 4)), rate = 44100, hop = HOP; d = d / rate; d = d * hop; volatile float g = (float)d; slow = g; _mm_setcsr(was); fast = one - slow;
    }
};

// ---- 512 complex numbers to frequencies: four steps of four (the first one puts its results side by side), one of two. x * the conjugate of w: w as twice its real part, and its other part, once the other way round
W times(W x, W re, W im) { return _mm256_fmadd_ps(_mm256_permute_ps(x, 0xB1), im, _mm256_mul_ps(x, re)); }
const W SIGN = _mm256_castsi256_ps(_mm256_setr_epi32(0, INT32_MIN, 0, INT32_MIN, 0, INT32_MIN, 0, INT32_MIN));
W two(const float* w) { return _mm256_castpd_ps(_mm256_broadcast_sd((const double*)w)); }
void step(const float* s, float* d, u32 n, const float* w) { // n: how many lie side by side; four in a vector
    for (u32 j = 0; j < 128 / n; j++) {
        const float* const a = s + j * n * 2; float* const o = d + j * n * 8; const W w1 = two(w + j * n * 2), w2 = two(w + j * n * 4), r1 = _mm256_moveldup_ps(w1), i1 = _mm256_xor_ps(_mm256_movehdup_ps(w1), SIGN), r2 = _mm256_moveldup_ps(w2), i2 = _mm256_xor_ps(_mm256_movehdup_ps(w2), SIGN), r3 = _mm256_xor_ps(_mm256_moveldup_ps(w1), SIGN), i3 = _mm256_xor_ps(_mm256_movehdup_ps(w1), all(-0.f));
        for (u32 i = 0; i < n * 2; i += 8) {
            const W x0 = _mm256_load_ps(a + i), x1 = _mm256_load_ps(a + 512 + i), x2 = _mm256_load_ps(a + 256 + i), x3 = _mm256_load_ps(a + 768 + i), p = _mm256_add_ps(x0, x1), q = _mm256_add_ps(x2, x3), m = times(_mm256_sub_ps(x0, x1), r1, i1), t = _mm256_sub_ps(x2, x3), l = _mm256_fmadd_ps(r3, _mm256_permute_ps(t, 0xB1), _mm256_mul_ps(t, i3));
            _mm256_store_ps(o + i, _mm256_add_ps(p, q)); _mm256_store_ps(o + n * 2 + i, _mm256_add_ps(m, l)); _mm256_store_ps(o + n * 4 + i, times(_mm256_sub_ps(p, q), r2, i2)); _mm256_store_ps(o + n * 6 + i, times(_mm256_sub_ps(m, l), r2, i2));
        }
    }
}
void fourier(float* x, float* room, const Known& k) {
    for (u32 i = 0; i < 256; i += 8) {
        const W x0 = _mm256_load_ps(x + i), x1 = _mm256_load_ps(x + 512 + i), x2 = _mm256_load_ps(x + 256 + i), x3 = _mm256_load_ps(x + 768 + i), wa = _mm256_load_ps(k.w + i), wb = _mm256_load_ps(k.w + 256 + i), wc = _mm256_load_ps(k.w2 + i); const auto by = [](W v, W w) { return times(v, _mm256_moveldup_ps(w), _mm256_xor_ps(_mm256_movehdup_ps(w), SIGN)); };
        const W p = _mm256_add_ps(x0, x1), q = _mm256_add_ps(x2, x3), m = by(_mm256_sub_ps(x0, x1), wa), l = by(_mm256_sub_ps(x2, x3), wb); const __m256d a = _mm256_castps_pd(_mm256_add_ps(p, q)), b = _mm256_castps_pd(_mm256_add_ps(m, l)), c = _mm256_castps_pd(by(_mm256_sub_ps(p, q), wc)), d = _mm256_castps_pd(by(_mm256_sub_ps(m, l), wc));
        const __m256d e = _mm256_unpacklo_pd(a, b), f = _mm256_unpackhi_pd(a, b), g = _mm256_unpacklo_pd(c, d), h = _mm256_unpackhi_pd(c, d); double* const o = (double*)(room + i * 4);
        _mm256_store_pd(o, _mm256_permute2f128_pd(e, g, 0x20)); _mm256_store_pd(o + 4, _mm256_permute2f128_pd(f, h, 0x20)); _mm256_store_pd(o + 8, _mm256_permute2f128_pd(e, g, 0x31)); _mm256_store_pd(o + 12, _mm256_permute2f128_pd(f, h, 0x31));
    }
    step(room, x, 4, k.w); step(x, room, 16, k.w); step(room, x, 64, k.w); for (u32 i = 0; i < 512; i += 8) { const W a = _mm256_load_ps(x + i), b = _mm256_load_ps(x + 512 + i); _mm256_store_ps(x + i, _mm256_add_ps(a, b)); _mm256_store_ps(x + 512 + i, _mm256_sub_ps(a, b)); }
}
void apart(const float* z, W& re, W& im) { const W a = _mm256_loadu_ps(z), b = _mm256_loadu_ps(z + 8), l = _mm256_permute2f128_ps(a, b, 0x20), h = _mm256_permute2f128_ps(a, b, 0x31); re = _mm256_shuffle_ps(l, h, 0x88); im = _mm256_shuffle_ps(l, h, 0xDD); }
void together(float* z, W re, W im) { const W l = _mm256_unpacklo_ps(re, im), h = _mm256_unpackhi_ps(re, im); _mm256_storeu_ps(z, _mm256_permute2f128_ps(l, h, 0x20)); _mm256_storeu_ps(z + 8, _mm256_permute2f128_ps(l, h, 0x31)); }
W turn(W v) { return _mm256_permutevar8x32_ps(v, BACK); }
// 1024 samples to 513 frequencies, by way of 512 pairs, and back. (Pair i is turned by the angle of i - 1: so the console does it, both times)
void there(const float* x, const float* window, float* re, float* im, float* z, float* room, const Known& k) {
    for (u32 i = 0; i < FFT; i += 8) _mm256_store_ps(z + i, _mm256_mul_ps(_mm256_load_ps(window + i), _mm256_loadu_ps(x + i))); fourier(z, room, k); const W half = all(.5f);
    for (u32 i = 1; i < 256; i += 8) {
        W a, b, c, d; apart(z + i * 2, a, b); apart(z + (505 - i) * 2, c, d); c = turn(c); d = turn(d); const W co = _mm256_load_ps(k.cosine + i - 1), si = _mm256_xor_ps(_mm256_load_ps(k.sine + i - 1), all(-0.f)), m = _mm256_sub_ps(c, a), p = _mm256_add_ps(a, c), q = _mm256_add_ps(b, d), n = _mm256_sub_ps(b, d);
        const W r = _mm256_fmsub_ps(q, co, _mm256_mul_ps(m, si)), t = _mm256_fmadd_ps(m, co, _mm256_mul_ps(q, si)); _mm256_storeu_ps(re + i, zero(_mm256_mul_ps(_mm256_add_ps(p, r), half))); _mm256_storeu_ps(im + i, zero(_mm256_mul_ps(_mm256_add_ps(n, t), half))); back(re + 505 - i, zero(_mm256_mul_ps(_mm256_sub_ps(p, r), half))); back(im + 505 - i, zero(_mm256_mul_ps(_mm256_sub_ps(t, n), half)));
    }
    re[0] = z[0] + z[1] + 0.f; im[0] = 0; re[512] = z[0] - z[1] + 0.f; im[512] = 0; re[256] = z[512] + 0.f; im[256] = 0.f - z[513];
}
void again(const float* re, const float* im, float* z, float* room, const Known& k) {
    for (u32 i = 1; i < 256; i += 8) {
        const W a = _mm256_loadu_ps(re + i), b = _mm256_loadu_ps(im + i), c = back(re + 505 - i), d = back(im + 505 - i), co = _mm256_load_ps(k.cosine + i - 1), si = _mm256_load_ps(k.sine + i - 1), m = _mm256_sub_ps(a, c), q = _mm256_add_ps(d, b), n = _mm256_sub_ps(b, d), p = _mm256_add_ps(c, a);
        const W r = _mm256_fmadd_ps(m, si, _mm256_mul_ps(q, co)), t = _mm256_fmsub_ps(m, co, _mm256_mul_ps(q, si)); together(z + i * 2, _mm256_add_ps(p, r), _mm256_sub_ps(t, n)); together(z + (505 - i) * 2, turn(_mm256_sub_ps(p, r)), turn(_mm256_add_ps(n, t)));
    }
    z[0] = re[0] + re[512]; z[1] = re[0] - re[512]; z[512] = re[256] + re[256]; z[513] = im[256] * -2.f; fourier(z, room, k);
}

// ---- how loud each channel is, from the bytes of the frame. Coarse steps (0 to 8, 4: as loud), as differences to the band before or to the other half (or the last frame), two at a time by a tree of codes; then one bit for each that is
// not 4, for a finer step (0 to 16)
struct Bits { const u8* p; u32 size, at = 0; bool over = false; u32 read(u32 n) { u32 v = 0; if (at + n > size * 8) { over = true; return 0; } for (u32 i = 0; i < n; i++, at++) v = v << 1 | (p[at >> 3] >> (7 - (at & 7)) & 1); return v; } };
bool grouped(Bits& b, u32 levels, u32 n, int* to) { // up to five numbers in one
    static const u8 wide[4][5] = { { 3, 5, 7 }, { 4, 7, 10, 13, 16 }, { 4, 8, 12, 15 }, { 5, 9, 13, 17, 21 } }; const u32 k = (levels - 5) / 4, most = k == 0 ? 3 : k == 2 ? 4 : 5;
    for (u32 i = 0; i < n; i += most) { const u32 m = std::min(most, n - i); u32 v = b.read(wide[k][m - 1]); for (u32 q = m; q--; v /= levels) to[i + q] = (int)(v % levels); } return !b.over;
}
bool pairs(Bits& b, const int* tree, int most, u32 n, u32 by, int (*to)[2]) {
    tree += most == 2 ? 0 : most == 4 ? 0x10 : most == 6 ? 0x40 : 0xA0; u32 late[BANDS], lates = 0; int more[BANDS * 2];
    for (u32 k = 0; k < n; k += by) {
        int at = 0; do at = tree[at * 2 + b.read(1)]; while (at > 0 && !b.over); if (b.over) return false; if (!at) { late[lates++] = k / by; continue; } // (0: does not stand in the tree. It comes after the others)
        const int s = ~at >> 4, d = ~at & 15; int x = s + d, y = s - d; if (x > most) { x = 2 * most - x + 1; y = -y; } if (x + y && b.read(1)) { x = -x; y = -y; } if (x != y && b.read(1)) std::swap(x, y); to[k / by][0] = x; to[k / by][1] = y;
    }
    if (lates) { if (!grouped(b, 2 * most + 1, lates * 2, more)) return false; for (u32 i = 0; i < lates; i++) for (u32 q = 0; q < 2; q++) to[late[i]][q] = more[i * 2 + q] - most; } return !b.over;
}
struct Codes { u32 heard[2][CH]; int now[2][CH - 1][BANDS], last[CH - 1][BANDS]; };
constexpr u32 bands(u32 i) { return i == 2 ? 1 : BANDS; } // the bass has one
bool codes(Bits& b, Codes& c, const Known& known) {
    for (auto& h : c.heard) for (u32& v : h) v = b.read(1); const bool fresh = b.read(1); u32 plain[5], all_plain = 1; for (u32& v : plain) all_plain &= v = b.read(1); const bool backward = !all_plain && b.read(1); u32 time[2][5]; int less[2][5][BANDS];
    for (u32 i = 0; i < 5; i++) {
        const u32 n = bands(i); if (plain[i]) { int v[BANDS * 2]; if (!grouped(b, 9, n * 2, v)) return false; for (u32 k = 0; k < n * 2; k++) c.now[k & 1][i][k >> 1] = v[k]; continue; }
        const u32 t0 = time[0][i] = backward || !fresh ? b.read(1) : 0, t1 = time[1][i] = backward ? 0 : b.read(1); const bool both = n & 1 || b.read(1); const int most = (int)b.read(2) * 2 + 2; int v[2][BANDS][2]; if (b.over) return false;
        if (both) { if (!pairs(b, known.tree[(t0 | t1) * 2 + 1], most, n, 1, v[0])) return false; for (u32 k = 0; k < n; k++) for (u32 s = 0; s < 2; s++) less[s][i][k] = v[0][k][s]; }
        else for (u32 s = 0; s < 2; s++) { if (!pairs(b, known.tree[time[s][i] * 2], most, n, 2, v[s])) return false; for (u32 k = 0; k < n; k++) less[s][i][k] = v[s][k >> 1][k & 1]; }
    }
    for (u32 q = 0; q < 2; q++) for (u32 i = 0; i < 5; i++) if (!plain[i]) {
        const u32 s = q ^ backward; int* const to = c.now[s][i], * const d = less[s][i]; if (!time[s][i]) { int v = 4; for (u32 k = 0; k < bands(i); k++) to[k] = v += d[k]; } else if (backward) for (u32 k = 0; k < bands(i); k++) to[k] = c.now[1][i][k] - d[k]; else { const int* const was = s ? c.now[0][i] : c.last[i]; for (u32 k = 0; k < bands(i); k++) to[k] = was[k] + d[k]; }
    }
    for (u32 i = 0; i < 5; i++) for (u32 k = 0; k < bands(i); k++) c.last[i][k] = c.now[1][i][k];
    for (auto& now : c.now) {
        u32 n[5] = {}, any = 0; for (u32 i = 0; i < 5; i++) { for (u32 k = 0; k < bands(i); k++) n[i] += now[i][k] != 4; any += n[i]; } const bool fine = any && b.read(1);
        for (u32 i = 0; i < 5; i++) { u32 more = fine ? b.read(n[i]) : 0, left = n[i]; for (u32 k = 0; k < bands(i); k++) { int& v = now[i][k]; if (v < 0 || v > 8) return false; v *= 2; if (v != 8) { const int bit = (int)(more >> --left & 1); v += v < 8 ? bit : -bit; } } }
    }
    return !b.over;
}

struct Work {
    alignas(64) float in[2][HOP + FRAME], out[CH][HOP + FRAME], z[FFT + 16], room[FFT], window[FFT], run[1024], re[3][ROOM], im[3][ROOM], was_re[ROOM], was_im[ROOM], mean[4][ROOM], each[ROOM], alike[ROOM], to_re[CH][ROOM], to_im[CH][ROOM]; // frequencies: of left, right, both
    alignas(32) float gain[CH][24], level[CH][24], loud[3][24]; u32 edge[BANDS + 1], start[BANDS], count[BANDS], begin[BANDS]; float table[50], levels[BANDS], heard[CH]; Codes codes;
};
constexpr u8 OF[CH] = { 0, 1, 2, 2, 0, 1 }; // which of the three a channel is made from

// How loud both together are, on the average of the last blocks, and how much alike they are from block to block; the program lets the loudness of a band that stays alike move slowly
void alike(Work& w, float a, float* of) {
    const W by = all(a), rest = all(1.f - a), tiny = all(bits(0x1E3CE508)); float* const re = w.re[2], * const im = w.im[2];
    for (u32 i = 0; i < BINS; i += 8) {
        const W pi = _mm256_load_ps(w.was_im + i), pr = _mm256_load_ps(w.was_re + i), ci = _mm256_load_ps(im + i), cr = _mm256_load_ps(re + i), p = _mm256_fmadd_ps(pr, pr, _mm256_mul_ps(pi, pi)), c = _mm256_fmadd_ps(cr, cr, _mm256_mul_ps(ci, ci)), x = _mm256_fmadd_ps(pr, cr, _mm256_mul_ps(pi, ci)), y = _mm256_fmsub_ps(pi, cr, _mm256_mul_ps(pr, ci));
        const auto mean = [&](u32 k, W v) { v = zero(_mm256_fmadd_ps(rest, _mm256_load_ps(w.mean[k] + i), _mm256_mul_ps(v, by))); _mm256_store_ps(w.mean[k] + i, v); return v; }; const W A = mean(0, p), B = mean(1, c), C = mean(2, x), D = mean(3, y), m = _mm256_add_ps(_mm256_blendv_ps(A, B, _mm256_cmp_ps(B, A, _CMP_GT_OQ)), tiny), s = _mm256_fmadd_ps(D, D, _mm256_fmadd_ps(C, C, tiny));
        _mm256_store_ps(w.each + i, _mm256_add_ps(p, c)); _mm256_store_ps(w.alike + i, over(root(s, guess(s)), m)); _mm256_store_ps(w.was_re + i, cr); _mm256_store_ps(w.was_im + i, ci);
    }
    for (u32 b = 0; b < BANDS; b++) { float sum = 0, part = 0; for (u32 i = w.edge[b]; i < w.edge[b + 1]; i++) { sum = sum + w.each[i]; part = fused(w.alike[i], w.each[i], part); } of[b] = w.edge[b + 1] > w.edge[b] ? _mm256_cvtss_f32(over(all(part + bits(0x1E3CE508)), all(sum + bits(0x1E3CE508)))) : bits(0x3F7FFFFF); }
}
// The translated program works out 1 / root for four numbers at once, by its table if one of them is beyond the host's range, else by a division (spu_ops.h). With each band goes what stands beside it: for the band two further on its number
// there is the largest there is times this band's (2.5 / 0 instead of 2.5 / 6; also for the next one in the very first block). It is within the range only if the band is weak
V beyond(V both, V power) {
    const V t = _mm_add_ps(power, _mm_set1_ps(bits(0x2EDBE6FE))), r = _mm_mul_ps(_mm_min_ps(both, _mm_set1_ps(1.f)), _mm_div_ps(_mm_set1_ps(1.f), t)), sure = _mm_cmp_ps(r, _mm_set1_ps(0.50001f), _CMP_GT_OQ); if (!_mm_movemask_ps(_mm_andnot_ps(sure, _mm_cmp_ps(r, _mm_set1_ps(0.49999f), _CMP_GT_OQ)))) return sure;
    using namespace kz::spu; const kz::SpuVec d = i(t), n = fm(_mm_set1_epi32(0x7FFFFFFF), i(both)), g = recip(d), a = fm(n, g); return f(_mm_cmpgt_epi32(mag(fma(fnms(a, d, n), g, a)), _mm_set1_epi32(0x7F7FFFFF)));
}
void gains(Work& w, const Known& k, u32 slot, bool first, float slowly, const float* same) {
    // the bands' loudness in left, right and both
    { V sum[3]; for (u32 b = 0; b < BANDS; b++) { V a = _mm_setzero_ps(); for (u32 i = w.edge[b]; i < w.edge[b + 1]; i++) { const V x = _mm_setr_ps(w.im[0][i], w.im[1][i], w.im[2][i], 0), y = _mm_setr_ps(w.re[0][i], w.re[1][i], w.re[2][i], 0); a = _mm_fmadd_ps(y, y, _mm_fmadd_ps(x, x, a)); } const u32 n = w.edge[b + 1] - w.edge[b]; const W m = over(_mm256_castps128_ps256(a), all((float)n)); alignas(32) float v[8]; _mm256_store_ps(v, m); for (u32 c = 0; c < 3; c++) w.loud[c][b] = v[c]; } (void)sum; }
    alignas(32) float sum[24] = {};
    for (u32 c = 0; c < CH; c++) for (u32 b = 0; b < BANDS; b++) { // what is written
        const u32 code = !c ? 0 : c == 3 && b ? 17 : (u32)w.codes.now[slot][c - 1][b]; float v = c ? w.levels[code] : 0.f; if (same[b] > 0.8f) v = fused(1.f - slowly, w.level[c][b], slowly * v); w.level[c][b] = v + 0.f; const int at = (int)std::floor(v + .5f); const float g = c && code > 16 ? 0.f : w.table[at + 24]; w.gain[c][b] = g; sum[b] = fused(g, g, sum[b]); }
    for (u32 b = 0; b < BANDS; b += 8) { const W s = _mm256_load_ps(sum + b); _mm256_store_ps(sum + b, over(all(1.f), root(s, guess(s)))); }
    for (u32 c = 0; c < CH; c++) {
        const float is = (float)w.codes.heard[slot][c], t = fused(k.fast, is, k.slow * w.heard[c]), h = t > is ? t : is; w.heard[c] = h + 0.f; const V by = _mm_set1_ps((h > 0.001f ? h : 0.f) * k.six);
        for (u32 b = 0; b < BANDS; b += 4) { // as loud as both were
            const V p = _mm_load_ps(w.loud[OF[c]] + b), both = _mm_add_ps(_mm_load_ps(w.loud[0] + b), _mm_load_ps(w.loud[1] + b)), far = beyond(both, p); V steps = _mm_shuffle_ps(far, far, 0x4E); if (first) steps = _mm_or_ps(steps, _mm_shuffle_ps(far, far, 0x39));
            const V d = _mm_add_ps(p, _mm_set1_ps(bits(0x2EDBE6FE))), n = _mm_mul_ps(_mm_set1_ps(k.share), both), g = _mm_div_ps(_mm_set1_ps(1.f), d), a = _mm_mul_ps(n, g), v = _mm_fmadd_ps(_mm_fnmadd_ps(a, d, n), g, a); V r = _mm_div_ps(_mm_set1_ps(1.f), _mm_sqrt_ps(v)); if (_mm_movemask_ps(steps)) r = _mm_blendv_ps(r, _mm_castsi128_ps(kz::spu::rsqrt_steps(_mm_castps_si128(v))), steps);
            const V e = _mm_mul_ps(r, v), q = _mm_fmadd_ps(_mm_fnmadd_ps(r, e, _mm_set1_ps(ONE)), _mm_mul_ps(e, _mm_set1_ps(.5f)), e), most = _mm_set1_ps(k.limit), more = _mm_and_ps(_mm_blendv_ps(most, q, _mm_cmp_ps(most, q, _CMP_GT_OQ)), _mm_cmp_ps(v, _mm_setzero_ps(), _CMP_NEQ_OQ));
            _mm_store_ps(w.gain[c] + b, _mm_mul_ps(_mm_mul_ps(_mm_mul_ps(_mm_load_ps(w.gain[c] + b), _mm_load_ps(sum + b)), more), by));
        }
    }
}
void block(Work& w, const Known& k, u32 slot, bool first, float a, float slowly) {
    for (u32 c = 0; c < 2; c++) there(w.in[c] + slot * HOP + 2 * HOP - FFT, w.window, w.re[c], w.im[c], w.z, w.room, k);
    for (u32 i = 0; i < BINS; i += 8) { _mm256_store_ps(w.re[2] + i, zero(_mm256_add_ps(_mm256_load_ps(w.re[0] + i), _mm256_load_ps(w.re[1] + i)))); _mm256_store_ps(w.im[2] + i, zero(_mm256_add_ps(_mm256_load_ps(w.im[0] + i), _mm256_load_ps(w.im[1] + i)))); }
    float same[BANDS]; alike(w, a, same); gains(w, k, slot, first, slowly, same); memset(w.to_re, 0, sizeof w.to_re); memset(w.to_im, 0, sizeof w.to_im); static const I ends[8] = { _mm256_set1_epi32(-1), _mm256_setr_epi32(-1, 0, 0, 0, 0, 0, 0, 0), _mm256_setr_epi32(-1, -1, 0, 0, 0, 0, 0, 0), _mm256_setr_epi32(-1, -1, -1, 0, 0, 0, 0, 0), _mm256_setr_epi32(-1, -1, -1, -1, 0, 0, 0, 0), _mm256_setr_epi32(-1, -1, -1, -1, -1, 0, 0, 0), _mm256_setr_epi32(-1, -1, -1, -1, -1, -1, 0, 0), _mm256_setr_epi32(-1, -1, -1, -1, -1, -1, -1, 0) };
    for (u32 c = 0; c < CH; c++) for (u32 b = 0; b < BANDS; b++) { // the bands run into each other
        const float g = w.gain[c][b]; if (g == 0) continue; const float* const run = w.run + w.begin[b], * const xr = w.re[OF[c]] + w.start[b], * const xi = w.im[OF[c]] + w.start[b]; float* const r = w.to_re[c] + w.start[b], * const m = w.to_im[c] + w.start[b]; const W by = all(g); u32 i = 0; const u32 n = w.count[b];
        for (; i + 8 <= n; i += 8) { const W t = _mm256_mul_ps(_mm256_loadu_ps(run + i), by); _mm256_storeu_ps(r + i, _mm256_fmadd_ps(t, _mm256_loadu_ps(xr + i), _mm256_loadu_ps(r + i))); _mm256_storeu_ps(m + i, _mm256_fmadd_ps(t, _mm256_loadu_ps(xi + i), _mm256_loadu_ps(m + i))); }
        if (i < n) { const W t = _mm256_and_ps(_mm256_mul_ps(_mm256_loadu_ps(run + i), by), _mm256_castsi256_ps(ends[n - i])); _mm256_storeu_ps(r + i, _mm256_fmadd_ps(t, _mm256_loadu_ps(xr + i), _mm256_loadu_ps(r + i))); _mm256_storeu_ps(m + i, _mm256_fmadd_ps(t, _mm256_loadu_ps(xi + i), _mm256_loadu_ps(m + i))); } // (times 0 changes nothing)
    }
    for (u32 c = 0; c < CH; c++) {
        again(w.to_re[c], w.to_im[c], w.z, w.room, k); float* const o = w.out[c] + slot * HOP + 2 * HOP - FFT; const W less = all(1.f / FFT); u32 i = 0;
        for (; i < FFT - HOP; i += 8) _mm256_storeu_ps(o + i, _mm256_add_ps(_mm256_loadu_ps(o + i), _mm256_mul_ps(_mm256_mul_ps(_mm256_load_ps(w.z + i), less), _mm256_load_ps(w.window + i)))); for (; i < FFT; i += 8) _mm256_storeu_ps(o + i, _mm256_mul_ps(_mm256_mul_ps(_mm256_load_ps(w.z + i), less), _mm256_load_ps(w.window + i)));
    }
}

bool surround(native::Job& j) {
    // ---- is it a job as we know it? Nothing is written yet, and nothing asked
    const u32 room = j.buffer(1); if (room < 0x4000 || room > kSpuLsSize - SIZE) return false; const u8* const p = j.input(room, SIZE), * const c = p + CONF, * const s = p + STATE, * const t = p + TRAILER, * const m = p + STREAM, * const h = p + HEAP; const auto is = [](const u8* q, std::initializer_list<u32> v) { for (u32 x : v) { if (word(q) != x) return false; q += 4; } return true; };
    if (!is(c + 4, { 0, 1, CH, 0, 3, 5, 0, 44100, 2, HOP, HOP, FFT, FFT, 0, HOP, 1, room + HEAP + 0xFD0, 0, 1, BINS, 0, BANDS }) || word(c + 0x41C) != room + HEAP || word(c + 0x420) != 17 || !is(c + 0x186C, { 2, 0, 2 }) || word(c + 0x1880) != 1 || word(s) != room + HEAP + 0x158A0) return false; // six channels, as always
    if (!is(s + 0x28C, { 0, 0, 1, 5, 17, 2, 6, 6, 44100, 8, 8, 0, HOP, 1, 2, 1, 1, 1, 1, 2, 1 }) || !is(s + 0x300, { 0, 0 }) || !is(s + 0x320, { 1, 3 }) || !is(s + 0x340, { 0, 1 })) return false; // the reader's: nothing new since the last frame
    const u32 n = word(t), ea = word(t + 4), total = word(m + 4), done = word(m + 16), to = word(m + 24); if (n < 5 || n > 0x400 || word(t + 8) != FRAME * 8 || !ea || ea & 15 || !to || to & 15) return false; // (the stream's first and last frames: samples are left out)
    if (word(m + 8) || word(m + 12) || word(m + 20) == 1 || total - 1 >= 0xFFFFFFFCu || !(total > FRAME + done)) return false; const float a = num(c + 0x1878), slowly = num(c + 0x187C); if (!(a >= 0 && a <= 1) || !(slowly >= 0 && slowly <= 1)) return false;
    static thread_local Work& w = *new (_mm_malloc(sizeof(Work), 64)) Work; static const Known known(j.input(0xFD10, 0x800), j.input(0xF6C0, 0x200), j.input(0x10510, 0x1400), j.input(0xF910, 16)); // (constants of the program)

    // ---- the bytes of the frame: CF, 3 and the length (8 bits), a sum (12 bits), then what we want
    const u8* const b = p + BYTES; if (b[0] != 0xCF || b[1] >> 4 != 3 || (u32)((b[1] & 15) << 4 | b[2] >> 4) != n) return false; { u32 sum = 0xFFF; for (u32 i = 4; i < n; i++) sum = (sum << 8 ^ known.crc[(sum >> 4 ^ b[i]) & 255]) & 0xFFF; if (sum != (u32)((b[2] & 15) << 8 | b[3])) return false; }
    Bits bit{ b + 4, n - 4 }; if (bit.read(12) != 0x603) return false; for (u32 i = 0; i < 5; i++) for (u32 k = 0; k < bands(i); k++) w.codes.last[i][k] = (int)word(h + 0x159E0 + i * 0x190 + k * 4); if (!codes(bit, w.codes, known)) return false;

    // ---- bands, tables and state. Numbers beyond ours: the program takes them
    w.edge[0] = 0; for (u32 k = 0; k < BANDS; k++) { w.edge[k + 1] = word(c + 0x5C + k * 4); w.start[k] = word(c + 0x14C + k * 12); w.count[k] = word(c + 0x150 + k * 12); w.begin[k] = word(c + 0x154 + k * 12); if (w.edge[k + 1] < w.edge[k] || w.edge[k + 1] > BINS || w.start[k] > BINS || w.count[k] > BINS - w.start[k] || w.begin[k] > 1012 || w.count[k] > 1012 - w.begin[k]) return false; }
    for (u32 k = 0; k < 50; k++) w.table[k] = num(c + 0x454 + k * 4); for (u32 k = 0; k < 18; k++) { const int v = (int)word(h + 0x16270 + k * 4); if (v < -24 || v > 25) return false; w.levels[k] = (float)v; } for (u32 k = 0; k < CH; k++) w.heard[k] = num(s + 0x1CC + k * 4);
    I most = _mm256_setzero_si256(); const auto take = [&](float* q, const u8* f, u32 n, u32 less) { const I plain = _mm256_set1_epi32(0x7FFFFFFF), off = _mm256_set1_epi32((int)less); for (u32 i = 0; i < n; i += 8) { const W v = eight(f + i * 4); most = _mm256_max_epi32(most, _mm256_sub_epi32(_mm256_and_si256(_mm256_castps_si256(v), plain), off)); _mm256_storeu_ps(q + i, v); } }; // (as whole numbers, so one that is none counts as large)
    constexpr u32 SOUND = 0x47800000, LOUD = 0x5C000000; // 2^16 for samples; the square of what 1024 of them can add up to
    for (u32 q = 0; q < 2; q++) take(w.in[q], h + 0x6100 + q * 0x1200 + HOP * 4, HOP, SOUND); for (u32 q = 0; q < CH; q++) take(w.out[q], h + 0x8500 + q * 0x2310 + HOP * 4, HOP, SOUND + 0x05000000);
    take(w.was_re, h + 0x5090, ROOM - 8, 0x4E000000); take(w.was_im, h + 0x58A0, ROOM - 8, 0x4E000000); w.was_re[512] = num(h + 0x5090 + 2048); w.was_im[512] = num(h + 0x58A0 + 2048); for (u32 q = 0; q < 4; q++) { take(w.mean[q], h + 0x3050 + q * 0x810, 512, LOUD); w.mean[q][512] = num(h + 0x3050 + q * 0x810 + 2048); if (!(std::fabs(w.mean[q][512]) < bits(LOUD))) return false; } if (!(std::fabs(w.was_re[512]) < bits(0x4E000000)) || !(std::fabs(w.was_im[512]) < bits(0x4E000000))) return false;
    for (u32 q = 0; q < CH; q++) { take(w.level[q], h + 0xA770 + q * 0x2310, 16, 0x41C80000); for (u32 k = 16; k < BANDS; k++) w.level[q][k] = num(h + 0xA770 + q * 0x2310 + k * 4); for (u32 k = 16; k < BANDS; k++) if (!(std::fabs(w.level[q][k]) <= 25.f)) return false; if (!(std::fabs(w.heard[q]) < 1e6f)) return false; }
    for (u32 i = 0; i < FRAME; i += 8) { const I x = _mm256_castps_si256(eight(p + PCM + i * 8)), y = _mm256_castps_si256(eight(p + PCM + i * 8 + 32)), plain = _mm256_set1_epi32(0x7FFFFFFF); most = _mm256_max_epi32(most, _mm256_sub_epi32(_mm256_max_epi32(_mm256_and_si256(x, plain), _mm256_and_si256(y, plain)), _mm256_set1_epi32(SOUND)));
        const W l = _mm256_permute2f128_ps(_mm256_castsi256_ps(x), _mm256_castsi256_ps(y), 0x20), r = _mm256_permute2f128_ps(_mm256_castsi256_ps(x), _mm256_castsi256_ps(y), 0x31); _mm256_storeu_ps(w.in[0] + HOP + i, _mm256_shuffle_ps(l, r, 0x88)); _mm256_storeu_ps(w.in[1] + HOP + i, _mm256_shuffle_ps(l, r, 0xDD)); }
    if (_mm256_movemask_epi8(_mm256_cmpgt_epi32(most, _mm256_setzero_si256()))) return false; from(w.window, h + 0xFD0, FFT); from(w.run, h, 1016);

    // ---- it is. What the program asks of the job manager, and the work
    j.manager(0x34, { 0, 1, 0, 1 }); j.manager(0x34, { 0, 2, 0, 1 }); j.manager(0x44, { j.context + 0x44 }); const u32 count = word(c); for (u32 q = 0; q < 2; q++) block(w, known, q, !(count + q), a, slowly);

    // ---- the state, where it lies; what lives only within a job stays as it was
    u8* const o = j.out(ea, SIZE), * const H = o + HEAP, * const S = o + STATE; static const struct { u32 at, size, times, by; } dead[] = { { 0x1FD0, 0x1060, 1, 0 }, { 0x60B0, 0x50, 1, 0 }, { 0x6100, HOP * 4, 2, 0x1200 }, { 0x8500, HOP * 4, 6, 0x2310 }, { 0x9700, 0x1070, 6, 0x2310 }, { 0xA7C0, 0x50, 6, 0x2310 }, { 0x15760, 0x140, 1, 0 }, { 0x158A0, 0x140, 5, 0x190 }, { 0x16090, 0x1E0, 1, 0 }, { 0x16310, 0x1000, 1, 0 } };
    if (o != p) memcpy(o, p, SIZE); for (auto& d : dead) for (u32 k = 0; k < d.times; k++) j.unread(ea + HEAP + d.at + k * d.by, d.size); // (o == p in the game: the job manager leaves it in memory for us)
    memmove(o, b + 4, n - 4); st32(o + CONF, count + 2);
    { const u32 got = (bit.at + 7) / 8; u32 v = 0; for (u32 i = got < 4 ? 0 : got - 4; i < got; i++) v = v << 8 | b[4 + i]; const u32 r[6] = { got, n - 4, v, got * 8 - bit.at, bit.at, bit.at }; for (u32 i = 0; i < 6; i++) st32(S + 0x270 + i * 4, r[i]); }
    for (u32 q = 0; q < CH; q++) { st32(S + 0x8C + q * 4, w.codes.heard[0][q]); st32(S + 0xAC + q * 4, w.codes.heard[1][q]); st32(S + 0x1AC + q * 4, std::bit_cast<u32>((float)w.codes.heard[1][q])); st32(S + 0x1CC + q * 4, std::bit_cast<u32>(w.heard[q])); }
    for (u32 i = 0; i < 5; i++) for (u32 k = 0; k < bands(i); k++) st32(H + 0x159E0 + i * 0x190 + k * 4, (u32)w.codes.last[i][k]);
    for (u32 q = 0; q < 2; q++) into(H + 0x6100 + q * 0x1200 + HOP * 4, w.in[q] + FRAME, HOP); for (u32 q = 0; q < CH; q++) { u8* const k = H + 0x8500 + q * 0x2310; into(k + HOP * 4, w.out[q] + FRAME, HOP); into(k + 0x2270, w.level[q], BANDS); }
    into(H + 0x5090, w.was_re, BINS); into(H + 0x58A0, w.was_im, BINS); for (u32 q = 0; q < 4; q++) into(H + 0x3050 + q * 0x810, w.mean[q], BINS);
    { const u32 v[7] = { FRAME * CH, word(m), total, 0, 0, done + FRAME, word(m + 20) }; for (u32 i = 0; i < 7; i++) st32(o + TRAILER + i * 4, v[i]); } j.wrote(ea, SIZE);

    // ---- the samples: six by six
    u8* d = j.out(to, OUT); for (u32 i = 0; i < FRAME; i += 8) { W r[8]; for (u32 q = 0; q < CH; q++) r[q] = zero(_mm256_loadu_ps(w.out[q] + i)); r[6] = r[7] = _mm256_setzero_ps(); turned(r); if (i + 8 < FRAME) for (u32 q = 0; q < 8; q++, d += 24) eight(d, r[q]); else for (u32 q = 0; q < 8; q++, d += 24) { alignas(32) float v[8]; _mm256_store_ps(v, r[q]); into(d, v, CH); } } j.wrote(to, OUT); return true;
}
__declspec(noinline) bool as_the_console(native::Job& j) { return surround(j); }
bool run(native::Job& j) { const u32 was = _mm_getcsr(); _mm_setcsr(kz::kSpuMxcsr); const bool done = as_the_console(j); _mm_setcsr(was); return done; } // numbers are cut off, not rounded
const native::AddJob mine({ "elf22", 0x99F0, "KZ_MP3_NATIVE", "MP3 surround", run });
}
