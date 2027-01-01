// The synthesiser of the game's sound (elf19, "Snd.NextSynth"), a whole job done natively (native.h): KZ_SYNTH_NATIVE=1. A job plays up to 8 voices for 256 samples (5.3 ms) and adds them to the mix.
//
// What becomes of a voice: its samples are unpacked (ADPCM, 28 samples in 16 bytes, or 16-bit numbers), brought to the pitch it is played at (each sample from four neighbours, by a table of 256 positions between two samples), made louder and
// softer by its envelope, bent by a curve if it has one, and sent through up to four filters. Then it goes to the buses it is sent to (for the reverb), through one more filter, and to the channels of the mix, each with its loudness.
//
// Samples are read where they lie, a voice's state is changed where it lies. All 8 go through the filters side by side. The arithmetic is the console's: cut off instead of rounded, in the program's order, so the result is the same to the last bit.
//
// The job's parameters (context + 20): .., .., how many voices, flags (1: the mix and the buses are empty before; 4: another kind of job, the one that ends a mix: "last" below). Buffers of the job: 1 the mix, eight channels of
// 256 numbers; 2 the buses, likewise; 3 the voices' settings, 8 of 200, and from 1000 on their states, 300 each; 5 the block of the synthesiser: which channels there are.
//
// Settings of a voice: 0 kind (0 ADPCM, 1 16-bit), 4 pitch, 14 where its loop begins (-1: none), 18 where it ends, 1C where its samples are, 20 where those of the loop are, 80 flags (1 begin, 2 let go, 4 stop), 90 how loud in each channel,
//   B0 in each bus, D0 the envelope: 8 pieces {to where, how bent, seconds, the next one; 8: the end}, 7 is for when it is let go; 150 four filters and 190 the last one {kind, gain, Hz, Q}, 1A0 the curve
// State: 0 pitch, 4 place between two samples, 8 samples needed, C samples passed, 10 place, 14 the same in memory, 18 1: the end was reached, 24 samples left over from the last time, 28 how many of them are used, 2C samples unpacked, 40 the
//   samples left over, the last at BC, 100 its own address, 104 it plays, 110 loudness in each channel and by how much it changes, 150 the same for the buses, 190 the envelope, 1C0 four filters and 280 the last one
#include "native.h"
#include <kz/spu_ops.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
using kz::kSpuLsSize;

namespace {
using V = __m128; using W = __m256;
constexpr u32 N = 256, VOICES = 8, PART = N * 4, STATE = 0x300, MOST = 1024;       // samples a job, .., bytes, .., samples of a voice that may be needed for them
constexpr u32 BIG = 0x53800000;                                                    // 2^40: from here on the original runs, whose numbers go further than ours
const __m256i TURN = _mm256_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
constexpr float bits(u32 v) { return std::bit_cast<float>(v); }
float fused(float a, float b, float c) { return _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(a), _mm_set_ss(b), _mm_set_ss(c))); } // a b + c, cut off once, on every system
u32 word(const u8* p) { return ld32((u8*)p); }
float num(const u8* p) { return bits(word(p)); }
void set(u8* p, u32 v) { st32(p, v); }
void set(u8* p, float v) { st32(p, std::bit_cast<u32>(v + 0.f)); }                  // (+ 0: the console knows no -0)
W eight(const u8* p) { return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)p), TURN)); }
void eight(u8* p, W v) { _mm256_storeu_si256((__m256i*)p, _mm256_shuffle_epi8(_mm256_castps_si256(_mm256_add_ps(v, _mm256_setzero_ps())), TURN)); }
W all(float v) { return _mm256_set1_ps(v); }
bool small(float v) { return std::fabs(v) < 1e9f; }
void turned(W* r) { // 8 x 8
    const W a0 = _mm256_unpacklo_ps(r[0], r[1]), a1 = _mm256_unpackhi_ps(r[0], r[1]), a2 = _mm256_unpacklo_ps(r[2], r[3]), a3 = _mm256_unpackhi_ps(r[2], r[3]), a4 = _mm256_unpacklo_ps(r[4], r[5]), a5 = _mm256_unpackhi_ps(r[4], r[5]), a6 = _mm256_unpacklo_ps(r[6], r[7]), a7 = _mm256_unpackhi_ps(r[6], r[7]);
    const W b0 = _mm256_shuffle_ps(a0, a2, 0x44), b1 = _mm256_shuffle_ps(a0, a2, 0xEE), b2 = _mm256_shuffle_ps(a1, a3, 0x44), b3 = _mm256_shuffle_ps(a1, a3, 0xEE), b4 = _mm256_shuffle_ps(a4, a6, 0x44), b5 = _mm256_shuffle_ps(a4, a6, 0xEE), b6 = _mm256_shuffle_ps(a5, a7, 0x44), b7 = _mm256_shuffle_ps(a5, a7, 0xEE);
    r[0] = _mm256_permute2f128_ps(b0, b4, 0x20); r[1] = _mm256_permute2f128_ps(b1, b5, 0x20); r[2] = _mm256_permute2f128_ps(b2, b6, 0x20); r[3] = _mm256_permute2f128_ps(b3, b7, 0x20); r[4] = _mm256_permute2f128_ps(b0, b4, 0x31); r[5] = _mm256_permute2f128_ps(b1, b5, 0x31); r[6] = _mm256_permute2f128_ps(b2, b6, 0x31); r[7] = _mm256_permute2f128_ps(b3, b7, 0x31);
}
float over(float d) { const float r = 1.f / d, e = fused(-r, d, 1.f); return fused(e, r, r); } // 1 / d, as the program gets it: an estimate, and one step nearer
float over(float n, float d) { const float r = 1.f / d, a = n * r, e = fused(-a, d, n); return fused(e, r, a); }
float root(float v, float r) { const float a = r * v, e = fused(-r, a, bits(0x3F800001)), h = a * 0.5f; return fused(e, h, a); } // r: 1 / root of v, nearly
float root(float v) { return root(v, 1.f / _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v)))); }

// ---- what the program knows by heart: how four neighbours are weighed, 256 sets, and how ADPCM guesses the next sample from the last two, 16 ways
struct Known { alignas(64) float weigh[256][4], one[16], two[16]; Known(const u8* w, const u8* a) { for (u32 i = 0; i < 1024; i++) weigh[0][i] = num(w + i * 4); for (u32 i = 0; i < 16; i++) { one[i] = num(a + i * 16); two[i] = num(a + i * 16 + 4); } } };

// ---- filters. y = b0 x + b1 x1 + b2 x2 - a2 y2 - a1 y1, in this order. In the state: a1 a2 b0 b1 b2 x2 x1 y2 y1
struct Angle { float w, sine, cosine; }; // the frequency as an angle; sine and cosine as the console's library works them out
Angle angle(float hertz) {
        const float w = std::max(std::min(hertz * bits(0x3909421D), bits(0x40490FB0)), bits(0x32A501AC)), k = w * bits(0x3F22F983), k5 = k + 0.5f; const int q = (int)k5; const float n = (float)q;
        const float x = fused(-n, bits(0x33A22168), fused(-n, bits(0x3FC90FD9), w)), x2 = x * x, x3 = x2 * x;
        const float c = fused(fused(fused(x2, bits(0xBAB24992), bits(0x3D2AA035)), x2, bits(0xBEFFFFDF)), x2, 1.f), s = fused(fused(fused(x2, bits(0xB94C8C6D), bits(0x3C088342)), x2, bits(0xBE2AAAA1)), x3, x);
        float sine = q & 1 ? c : s; if (q & 2) sine = -sine; const int o = (q & 3) + 1; float cosine = o & 1 ? c : s; if (o & 2) cosine = -cosine; return { w, sine, cosine };
}
constexpr float WIDE = bits(0x3F0C9F53); float wide(const Angle& a, float Q) { return over(a.w * (Q * bits(0x3EB17217)), a.sine == 0 ? bits(0x32A501AC) : a.sine); } // 4 to 6: Q is how wide it is, in octaves
float hyperbolic_sine(float x) { // of numbers below WIDE. The last division is done in double precision, and rounded
    if (bits(0x39800000) > x) return x; const float x2 = x * x, n = fused(x * x2, bits(0x3DD854EC), x), d = fused(x2, fused(x2, bits(0x3AF12B62), -bits(0x3D7A00DB)), 1.f);
    const u32 was = _mm_getcsr(); _mm_setcsr(kz::kSpuDpMxcsr); __m128d a = _mm_cvtps_pd(_mm_set_ss(n)), b = _mm_cvtps_pd(_mm_set_ss(d)); __asm__ volatile("" : "+x"(a), "+x"(b)); __m128 q = _mm_cvtpd_ps(_mm_div_sd(a, b)); __asm__ volatile("" : "+x"(q)); _mm_setcsr(was); return _mm_cvtss_f32(q);
}
bool filter_known(const u8* p) {
    const u32 kind = word(p); const float gain = num(p + 4), hertz = num(p + 8), Q = num(p + 12); if (!kind) return true; if (kind > 8) return native::no("a filter of another kind"); if (!small(gain) || !small(hertz) || !small(Q) || !(hertz >= 0) || !(Q > 1e-6f) || (kind > 5 && !(gain > 1e-6f))) return native::no("a filter's numbers");
    return kind < 4 || (kind > 6 ? fused(gain + 1.f, over(Q) - 1.f, 2 * root(gain)) > 1e-3f : wide(angle(hertz), Q) < WIDE) || native::no("a filter that is too wide"); // (below 0: it would not be a filter but swing by itself)
}
struct Pass { float a1 = 0, a2 = 0, b0 = 1.f, b1 = 0, b2 = 0; };
Pass pass(const u8* p) { // 0 none, 1 low pass, 2 high pass, 3 all pass, 4 band pass, 5 without a band, 6 a band, 7 the lows, 8 the highs louder or softer: the usual ones
    const u32 kind = word(p); if (!kind) return {}; float b0, b1, b2, a1, a2, by; {
        const float gain = num(p + 4), Q = num(p + 12); const Angle g = angle(num(p + 8)); const float sine = g.sine, cosine = g.cosine;
        if (kind <= 3) { const float a = over(sine, Q + Q); a1 = cosine * -2.f; a2 = 1.f - a; by = over(a + 1.f); if (kind == 3) { b0 = a2; b1 = a1; b2 = a + 1.f; } else { const float t = (kind == 2 ? -1.f : 1.f) - cosine; b0 = b2 = t * (kind == 2 ? -0.5f : 0.5f); b1 = t; } }
        else if (kind <= 6) {
            const float a = (sine == 0 ? bits(0x32A501AC) : sine) * hyperbolic_sine(wide(g, Q)); a1 = cosine * -2.f; a2 = 1.f - a; if (kind == 4) { b0 = a; b1 = 0; b2 = -a; } else { b0 = b2 = 1.f; b1 = a1; } float d = a + 1.f;
            if (kind == 6) { const float A = root(gain), more = A * a, less = over(a, A); b0 = more + 1.f; b2 = 1.f - more; a2 = 1.f - less; d = less + 1.f; } by = over(d);
        } else {
            const float steep = over(Q), A = root(gain), A2 = A + A, up = A + 1.f, down = A - 1.f, less = steep - 1.f, more = gain + 1.f, cu = cosine * up, cd = cosine * down, y = fused(more, less, A2), z = sine * root(y, std::bit_cast<float>(kz::spu_word0(kz::spu::rsqrt_steps(kz::spu_pref(std::bit_cast<u32>(y)))))); // (the translated program takes the console's estimate here and a division everywhere else, spu_ops.h: another number in this vector is beyond ours)
            if (kind == 8) { const float t = up + cd, u = up - cd, v = down + cu, r = down - cu, i0 = z + t, i2 = t - z; b1 = v * (A * -2.f); a1 = r + r; b0 = A * i0; b2 = A * i2; a2 = u - z; by = over(z + u); }
            else { const float t = up - cd, u = up + cd, v = down - cu, r = down + cu, i0 = z + t, i2 = t - z; b1 = A2 * v; a1 = r * -2.f; b0 = A * i0; b2 = A * i2; a2 = u - z; by = over(z + u); }
        }
    }
    return { a1 * by, a2 * by, b0 * by, b1 * by, b2 * by };
}
void filter(u8* f, const u8* p) { const Pass a = pass(p); set(f, a.a1); set(f + 4, a.a2); set(f + 8, a.b0); set(f + 12, a.b1); set(f + 16, a.b2); }
struct Filter { W a1, a2, b0, b1, b2, x2, x1, y2, y1; };
template <u32 K> void filters(W* x, Filter* given) { // one after the other, all in one go: each waits for its own last result, so they do not wait for each other
    Filter f[K]; memcpy(f, given, sizeof f);
    for (u32 i = 0; i < N; i++) { W v = x[i]; for (u32 k = 0; k < K; k++) { Filter& s = f[k]; W y = _mm256_mul_ps(s.b0, v); y = _mm256_fmadd_ps(s.b1, s.x1, y); y = _mm256_fmadd_ps(s.b2, s.x2, y); y = _mm256_fnmadd_ps(s.a2, s.y2, y); y = _mm256_fnmadd_ps(s.a1, s.y1, y); s.x2 = s.x1; s.x1 = v; s.y2 = s.y1; s.y1 = y; v = y; } x[i] = v; }
    memcpy(given, f, sizeof f);
}

// ---- the envelope. In the state: samples left in this piece, which piece, .. | what four samples add, what they multiply by, .., where it goes | its last four values
float power(float x) { // e ^ x, as the console's library works it out
    const int n = (int)fused(x, bits(0x3FB8AA3B), x < 0 ? -0.5f : 0.5f); const float f = (float)n, r = fused(f, bits(0xB3FBE8E7), fused(f, bits(0xBF317216), x)), r2 = r * r, a = fused(r2, bits(0x3C085412), bits(0x3EFFFFFF)), b = r2 * bits(0x3DCCBF9E), c = r * a;
    const float low = b - c, high = b + c, d = low + 1.f, by = 1.f / d, e = fused(-d, by, bits(0x3F800001)), v = fused(high, by, by), y = fused(e, v, v); const u32 u = std::bit_cast<u32>(y); const int p = (int)(u >> 23 & 255) + n;
    return n < -255 || p < 0 || y == 0 ? 0.f : bits((u & 0x807FFFFF) | (u32)p << 23);
}
bool envelope_known(const u8* e, const u8* p, bool let_go) { // (what comes next has to be a piece there is; the original takes what it finds)
    u32 k = word(e + 4); if (k > 7 && !let_go) return native::no("an envelope that is over"); for (u32 i = 0; i < 8; i++) if (word(p + i * 16 + 12) > 8 || !small(num(p + i * 16)) || !(std::fabs(num(p + i * 16 + 4)) < 60.f) || !(num(p + i * 16 + 8) >= 0) || !(num(p + i * 16 + 8) < 10000.f)) return native::no("an envelope's numbers");
    for (u32 n = 0; !let_go && n < 20; n++) { k = word(p + k * 16 + 12); if (k == 8 || num(p + k * 16 + 8) != 0) return true; } return let_go || native::no("an envelope without an end");
}
void envelope_next(u8* e, const u8* p, bool begin, bool let_go) { // the piece is over
    if (let_go && word(e + 4) != 7) { set(e, 0u); set(e + 4, 7u); } if (word(e)) return;
    const float is = num(e + 0x2C); u32 k = word(e + 4); if (!let_go) do { if (begin) for (u32 i = 0; i < 16; i += 4) set(e + 0x20 + i, word(p + k * 16)); k = word(p + k * 16 + 12); } while (k != 8 && num(p + k * 16 + 8) == 0);
    float to = 0, add = 0, times = 1.f, back = -0.f, over_ = 1.f; u32 left = 0x400;
    if (k != 8) {
        const u8* const q = p + k * 16; to = num(q); const float bent = num(q + 4), long_ = 48000.f * num(q + 8), n = 16.f > long_ ? 16.f : long_, each = 16.f > long_ ? 0.0625f : over(long_); left = (u32)n;
        if (bent == 0) { const float d = each * (to - is); add = d * 4.f; back = -d; }
        else { const float m = power(each * bent), t = power(bent), all_ = 1.f - t, way = fused(-is, t, to), one = 1.f - m, m2 = m * m, d = over(way * one, all_), sum = fused(m2, m, (m2 + m) + 1.f); times = m2 * m2; over_ = over(m); add = sum * d; back = -d; }
    }
    set(e, left); set(e + 4, k); set(e + 0x10, add); set(e + 0x14, times); set(e + 0x1C, to); float v = is; for (u32 i = 0; i < 4; i++) { const float t = v + back; v = t * over_; set(e + 0x2C - i * 4, v); }
}
void envelope(float* x, u8* e) {
    alignas(16) float is[4]; for (u32 i = 0; i < 4; i++) is[i] = num(e + 0x20 + i * 4); const float a = num(e + 0x10), m = num(e + 0x14), to = num(e + 0x1C); const bool up = to - is[3] > 0; int left = (int)(word(e) - N); if (left < 0) left = 0;
    const float a1 = fused(a, m, a), m2 = m * m, a3 = fused(m2, a1, a1), m4 = m2 * m2; const V v = _mm_load_ps(is), v1 = _mm_fmadd_ps(v, _mm_set1_ps(m), _mm_set1_ps(a)), v2 = _mm_fmadd_ps(v, _mm_set1_ps(m2), _mm_set1_ps(a1)), v3 = _mm_fmadd_ps(_mm_set1_ps(m2), v1, _mm_set1_ps(a1)), v4 = _mm_fmadd_ps(_mm_set1_ps(m2), v2, _mm_set1_ps(a1));
    W p = _mm256_set_m128(v2, v1), q = _mm256_set_m128(v4, v3); const W t = all(to), M = all(m4), A = all(a3);
    for (u32 i = 0; i < N; i += 16) {
        const W o = _mm256_cmp_ps(up ? q : t, up ? t : q, _CMP_GT_OQ); p = _mm256_blendv_ps(p, t, _mm256_cmp_ps(up ? p : t, up ? t : p, _CMP_GT_OQ)); q = _mm256_blendv_ps(q, t, o); if (_mm256_movemask_ps(o) & 0x80) left = 0; // it is there
        _mm256_store_ps(x + i, _mm256_mul_ps(_mm256_load_ps(x + i), p)); _mm256_store_ps(x + i + 8, _mm256_mul_ps(_mm256_load_ps(x + i + 8), q)); _mm_store_ps(is, _mm256_extractf128_ps(q, 1)); p = _mm256_fmadd_ps(p, M, A); q = _mm256_fmadd_ps(q, M, A);
    }
    set(e, (u32)left); for (u32 i = 0; i < 4; i++) set(e + 0x20 + i * 4, is[i]);
}
void bend(float* x, const u8* p) { // {on, gain, .., ..}, {above this, below that: these, ..}, {two straight lines, multiplied with each other and with the sample}
    const W g = all(num(p + 4)), high = all(num(p + 0x10)), low = all(num(p + 0x14)), top = all(num(p + 0x18)), bottom = all(num(p + 0x1C)), a = all(num(p + 0x20)), b = all(num(p + 0x24)), c = all(num(p + 0x28)), d = all(num(p + 0x2C));
    for (u32 i = 0; i < N; i += 8) { const W v = _mm256_mul_ps(_mm256_load_ps(x + i), g), y = _mm256_mul_ps(_mm256_mul_ps(_mm256_fmadd_ps(v, c, d), _mm256_fmadd_ps(v, a, b)), v); _mm256_store_ps(x + i, _mm256_blendv_ps(_mm256_blendv_ps(y, top, _mm256_cmp_ps(v, high, _CMP_GT_OQ)), bottom, _mm256_cmp_ps(low, v, _CMP_GT_OQ))); }
}

// ---- loudness: 8 values and what each changes by in a sample
void loudness(u8* g, const u8* p, bool begin) { if (begin) { memcpy(g, p, 32); memset(g + 32, 0, 32); } else eight(g + 32, _mm256_mul_ps(_mm256_sub_ps(eight(p), eight(g)), all(1.f / N))); }
void add(float* to, const float* x, u8* g) {
    const float is = num(g), by = num(g + 32); const W more = all(16.f * by); W p = _mm256_fmadd_ps(_mm256_setr_ps(0, 1, 2, 3, 4, 5, 6, 7), all(by), all(is)), q = _mm256_fmadd_ps(_mm256_setr_ps(8, 9, 10, 11, 12, 13, 14, 15), all(by), all(is));
    for (u32 i = 0; i < N; i += 16) { _mm256_store_ps(to + i, _mm256_fmadd_ps(_mm256_load_ps(x + i), p, _mm256_load_ps(to + i))); _mm256_store_ps(to + i + 8, _mm256_fmadd_ps(_mm256_load_ps(x + i + 8), q, _mm256_load_ps(to + i + 8))); p = _mm256_add_ps(p, more); q = _mm256_add_ps(q, more); } set(g, _mm256_cvtss_f32(p));
}

struct Piece { u32 ea, blocks; };
struct Voice {
    const u8* p; u8* s; bool plays = false, begin = false, let_go = false, pcm = false, end = false; u32 needed = 0, passed = 0, kept = 0, used = 0, unpacked = 0, place = 0, at = 0, pieces = 0; Piece piece[8]; // (at: as an address)
    bool look(); float* samples; // samples: the first new one; before it those left over
};
bool Voice::look() { // what has to be unpacked this time, and whether that is something we know
    const u32 kind = word(p), loop = word(p + 0x14), end_ = word(p + 0x18); if (kind > 1) return native::no("a voice of kind 2 to 4"); if (word(p + 0x2C) && word(p + 0x34)) return native::no("samples that arrive in pieces"); pcm = kind == 1; const u32 in_block = pcm ? 16 : 28, block = pcm ? 32 : 16; // (2C and 34: samples that come in pieces from somewhere)
    const float pitch = num(p + 4), between = begin ? 0.f : num(s + 4); if (!(pitch >= 0) || !(pitch < 4.f) || !(between >= 0) || !(between < 4.f)) return native::no("its pitch");
    const float to = fused(256.f, pitch, between); passed = (u32)(int)to; needed = passed + (to - (float)(int)to > pitch); kept = begin ? 0 : word(s + 0x24); place = begin ? 0 : word(s + 0x10); at = begin ? word(p + 0x1C) : word(s + 0x14); if (needed + 40 > MOST || kept > 28) return native::no("more samples than we have room for");
    used = std::min(needed, kept); int more = (int)(needed - used); end = loop == ~0u && end_ <= place + used; if (more <= 0 || end) return true;
    for (bool last = false;;) {
        u32 n = (u32)more; if (end_ <= place + n) { n = end_ - place; if ((int)n <= 0) { end = true; break; } last = true; }
        const u32 k = (n + in_block - 1) / in_block; if (pieces == std::size(piece) || !at || at & 15) return native::no("where its samples are"); piece[pieces++] = { at, k }; place += k * in_block; more -= (int)(k * in_block); unpacked += k * in_block; at += k * block;
        if (loop != ~0u && end_ <= place) { place = loop; at = word(p + 0x20); last = false; } if (more <= 0 || last) { end = last; break; }
    }
    return unpacked + 32 <= MOST || native::no("more samples than we have room for");
}

struct Work {
    alignas(64) float raw[VOICES][64 + MOST + 32], x[VOICES][N], mixed[16][N]; alignas(64) W frame[MOST + 32], side[N]; // raw: samples as they are, those left over first
};

Work& work() { static thread_local Work* const w = new (_mm_malloc(sizeof(Work), 64)) Work; return *w; } // (not in every thread's own memory from its start: 130 KB)

// ADPCM: a byte that says how to guess and how far to shift, one we do not need, 28 numbers of 4 bits. All voices side by side
void unpack(Voice** v, u32 count, const Known& k, Work& w) {
    static const u8 nothing[16] = {}; u32 blocks = 0; const u8* b[VOICES]; u32 have[VOICES], piece[VOICES] = {}, done[VOICES] = {}; for (u32 i = 0; i < count; i++) { have[i] = v[i]->unpacked / 28; blocks = std::max(blocks, have[i]); b[i] = g_mem + v[i]->piece[0].ea; }
    alignas(32) float last[2][8] = {}; for (u32 i = 0; i < count; i++) { last[0][i] = v[i]->samples[-2]; last[1][i] = v[i]->samples[-1]; } W y2 = _mm256_load_ps(last[0]), y1 = _mm256_load_ps(last[1]);
    for (u32 n = 0; n < blocks; n++) {
        alignas(32) float c1[8] = {}, c2[8] = {}; W s[4][8]; if (count < 8) for (auto& r : s) for (u32 q = count; q < 8; q++) r[q] = _mm256_setzero_ps();
        for (u32 i = 0; i < count; i++) {
            const u8* p = nothing; if (n < have[i]) { p = b[i]; if (++done[i] == v[i]->piece[piece[i]].blocks) { if (++piece[i] < v[i]->pieces) b[i] = g_mem + v[i]->piece[piece[i]].ea; done[i] = 0; } else b[i] += 16; }
            c1[i] = k.one[p[0] >> 4]; c2[i] = k.two[p[0] >> 4]; const __m128i a = _mm_srli_si128(_mm_loadu_si128((const __m128i*)p), 2), high = _mm_and_si128(a, _mm_set1_epi8((char)0xF0)), low = _mm_and_si128(_mm_slli_epi16(a, 4), _mm_set1_epi8((char)0xF0)), shift = _mm_cvtsi32_si128(p[0] & 15), zero = _mm_setzero_si128();
            const __m128i m = _mm_unpacklo_epi8(low, high), o = _mm_unpackhi_epi8(low, high), h[4] = { _mm_unpacklo_epi8(zero, m), _mm_unpackhi_epi8(zero, m), _mm_unpacklo_epi8(zero, o), _mm_unpackhi_epi8(zero, o) }; // each number at the top of 16 bits
            for (u32 q = 0; q < 4; q++) s[q][i] = _mm256_mul_ps(_mm256_cvtepi32_ps(_mm256_cvtepi16_epi32(_mm_sra_epi16(h[q], shift))), all(1.f / 32768));
        }
        for (auto& r : s) turned(r); const W one = _mm256_load_ps(c1), two = _mm256_load_ps(c2); W* const to = w.frame + n * 28;
        for (u32 i = 0; i < 28; i++) { const W y = _mm256_fmadd_ps(one, y1, _mm256_fmadd_ps(two, y2, s[i >> 3][i & 7])); to[i] = y; y2 = y1; y1 = y; }
    }
    for (u32 i = 0; i < blocks * 28; i += 8) { W r[8]; memcpy(r, w.frame + i, sizeof r); turned(r); for (u32 q = 0; q < count; q++) _mm256_storeu_ps(v[q]->samples + i, r[q]); }
}
void unpack(const Voice& v) { float* to = v.samples; for (u32 i = 0; i < v.pieces; i++) { const u8* p = g_mem + v.piece[i].ea; for (u32 n = v.piece[i].blocks * 2; n--; p += 16, to += 8) _mm256_storeu_ps(to, _mm256_mul_ps(_mm256_cvtepi32_ps(_mm256_cvtepi16_epi32(_mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)p), _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14)))), all(1.f / 32768))); } }

void pitch(float* to, const float* s, float step, u8* state, const Known& k) { // (upstream's resampler, spu_native.cpp, on numbers that are turned already)
    const float from = num(state + 4), end = fused(step, 256.f, from); const V steps = _mm_set1_ps(4.f * step); V at = _mm_fmadd_ps(_mm_setr_ps(0, 1, 2, 3), _mm_set1_ps(step), _mm_set1_ps(from));
    for (u32 i = 0; i < N; i += 8) {
        const V next = _mm_add_ps(at, steps); const W both = _mm256_set_m128(next, at); at = _mm_add_ps(next, steps);
        alignas(32) u32 a[8], n[8]; _mm256_store_si256((__m256i*)a, _mm256_cvttps_epi32(both)); _mm256_store_si256((__m256i*)n, _mm256_and_si256(_mm256_srli_epi32(_mm256_cvttps_epi32(_mm256_mul_ps(both, all(4096))), 4), _mm256_set1_epi32(255)));
        auto tap = [&](u32 q) { return _mm256_mul_ps(_mm256_set_m128(_mm_load_ps(k.weigh[n[q + 4]]), _mm_load_ps(k.weigh[n[q]])), _mm256_set_m128(_mm_loadu_ps(s + a[q + 4]), _mm_loadu_ps(s + a[q]))); };
        auto half = [](W x, W y) { return _mm256_add_ps(_mm256_shuffle_ps(x, y, 0x44), _mm256_shuffle_ps(x, y, 0xEE)); }; const W a0 = half(tap(0), tap(1)), a1 = half(tap(2), tap(3)); // the first and the third, the second and the fourth; then those two
        _mm256_store_ps(to + i, _mm256_add_ps(_mm256_shuffle_ps(a0, a1, 0xDD), _mm256_shuffle_ps(a0, a1, 0x88)));
    }
    set(state + 4, end - (float)(int)end);
}

// ---- the job that ends a mix: the channels side by side, 8 numbers a sample, through four filters (one channel, the deep one, has one of its own) and out. And how loud it was. Its settings: 8 flags, 10 the filters, 50 that of the deep channel.
// Its state, behind them from 80 on: 0 its own address, 30 the largest number of each channel (its root), the same in dB, the mean, the same in dB; B0 the filters, 180 each. Only stereo: how it lays out more channels was not seen
W decibel(W v) { // 10 log10, as the console's library works it out
    auto c = [](u32 b) { return all(bits(b)); }; const __m256i i = _mm256_castps_si256(v), e = _mm256_sub_epi32(_mm256_and_si256(_mm256_srli_epi32(i, 23), _mm256_set1_epi32(255)), _mm256_set1_epi32(127)); const W t = _mm256_sub_ps(_mm256_castsi256_ps(_mm256_sub_epi32(i, _mm256_slli_epi32(e, 23))), all(1.f)), t2 = _mm256_mul_ps(t, t);
    const W a = _mm256_fmadd_ps(t, _mm256_fmadd_ps(t, _mm256_fmadd_ps(t, _mm256_fmadd_ps(t, c(0xBC188B0D), c(0x3D5541C9)), c(0xBE0CD4FD)), c(0x3E77ADBD)), c(0xBEB1D206)), b = _mm256_mul_ps(t, _mm256_fmadd_ps(t, _mm256_fmadd_ps(t, c(0x3EF5162D), c(0xBF389E54)), c(0x3FB8AA10)));
    return _mm256_mul_ps(_mm256_mul_ps(_mm256_add_ps(_mm256_fmadd_ps(_mm256_mul_ps(t2, t2), a, b), _mm256_cvtepi32_ps(e)), c(0x3E9A209A)), all(10.f));
}
W root(W v) { const W r = _mm256_div_ps(all(1.f), _mm256_sqrt_ps(v)), e = _mm256_fnmadd_ps(v, _mm256_mul_ps(r, r), all(1.f)); return _mm256_and_ps(_mm256_mul_ps(_mm256_fmadd_ps(e, _mm256_mul_ps(r, all(0.5f)), r), v), _mm256_cmp_ps(v, _mm256_setzero_ps(), _CMP_GT_OQ)); }
bool last(native::Job& j, u32 user) {
    const u32 to = j.ls32(user), mix = j.buffer(1), settings = j.buffer(3), block = j.buffer(5); if (!to || to & 127 || std::max(mix, settings) > kSpuLsSize - 0x2000 || std::min({ mix, settings, block }) < 0x4000) return native::no("the end of a mix: buffers"); if ((word(j.input(block, 0x100) + 0x20) & 0xFF) != 0x42) return native::no("the end of a mix that is not stereo");
    const u8 *const p = j.input(settings, 0x80), *const kept = j.input(settings + 0x80, 0x700), *const in = j.input(mix, 2 * PART); const u32 ea = word(kept); if (!ea || ea & 127 || word(p + 8) & 1) return native::no("the end of a mix: settings"); for (u32 k = 1; k < 6; k++) if (!filter_known(p + k * 16)) return false;
    const __m256i plain = _mm256_set1_epi32(0x7FFFFFFF); __m256i most = _mm256_setzero_si256(); auto see = [&](W v) { most = _mm256_max_epi32(most, _mm256_and_si256(_mm256_castps_si256(v), plain)); }; for (u32 k = 0; k < 4; k++) for (u32 i = 0xA0; i < 0x120; i += 32) see(eight(kept + 0xB0 + k * 0x180 + i));
    W* const x = work().side; const W none = _mm256_setzero_ps(); for (u32 i = 0; i < N; i += 8) { W r[8] = { eight(in + i * 4), eight(in + PART + i * 4), none, none, none, none, none, none }; see(r[0]); see(r[1]); turned(r); memcpy(x + i, r, sizeof r); } if (_mm256_movemask_epi8(_mm256_cmpgt_epi32(most, _mm256_set1_epi32(BIG)))) return native::no("the end of a mix: numbers too large");
    j.manager(0x44, {}); j.manager(0x34, { 0, 5, 0, 0 }); j.manager(0x34, { 0, 3, 0, 1 }); j.manager(0x34, { 0, 1, 0, 1 }); j.manager(0x34, { 0, 4, 0, 1 });
    u8* const s = j.out(ea, 0x700); if (s != kept) memcpy(s, kept, 0x700); const Pass deep = pass(p + 0x50); Filter f[4]; u8* where[4]; bool upper[4]; u32 n = 0;
    for (u32 k = 0; k < 4; k++) {
        u8* const q = s + 0xB0 + k * 0x180; const Pass a = pass(p + 0x10 + k * 16); auto both = [&](u32 at, float v, float d) { const W r = _mm256_setr_ps(v, v, v, d, v, v, v, v); eight(q + at, r); return r; };
        const Filter c = { both(0, a.a1, deep.a1), both(0x20, a.a2, deep.a2), both(0x40, a.b0, deep.b0), both(0x60, a.b1, deep.b1), both(0x80, a.b2, deep.b2), eight(q + 0xA0), eight(q + 0xC0), eight(q + 0xE0), eight(q + 0x100) }; upper[n] = word(p + 0x10 + k * 16) != 0; if (upper[n] || word(p + 0x50)) { where[n] = q; f[n++] = c; } // (the original leaves four channels out, state and all, when none of them has a filter)
    }
    switch (n) { case 1: filters<1>(x, f); break; case 2: filters<2>(x, f); break; case 3: filters<3>(x, f); break; case 4: filters<4>(x, f); break; }
    for (u32 k = 0; k < n; k++) { const W v[4] = { f[k].x2, f[k].x1, f[k].y2, f[k].y1 }; for (u32 i = 0; i < 4; i++) { u8* q = where[k] + 0xA0 + i * 32; eight(q, upper[k] ? v[i] : _mm256_blend_ps(v[i], eight(q), 0xF0)); } }
    u8* const out = j.out(to, N * 32); W sum[2] = { none, none }, peak[2] = { none, none }; for (u32 i = 0; i < N; i++) { eight(out + i * 32, x[i]); const W v = _mm256_and_ps(x[i], _mm256_castsi256_ps(plain)); sum[i & 1] = _mm256_fmadd_ps(v, v, sum[i & 1]); peak[i & 1] = _mm256_max_ps(peak[i & 1], v); }
    const W loudest = _mm256_max_ps(peak[0], peak[1]), mean = _mm256_mul_ps(_mm256_add_ps(sum[0], sum[1]), all(1.f / N)); eight(s + 0x30, root(loudest)); eight(s + 0x50, decibel(loudest)); eight(s + 0x70, root(mean)); eight(s + 0x90, decibel(mean)); j.wrote(to, N * 32); j.wrote(ea, 0x700); return true;
}

bool synth(native::Job& j) {
    // ---- is it a job as we know it? Nothing is written yet, and nothing asked
    const u32 user = j.ls32(j.context + 0x20) & (kSpuLsSize - 1), count = j.ls32(user + 8), flags = j.ls32(user + 12); if (flags & 4) return last(j, user); if (count > VOICES) return native::no("more than eight voices");
    const u32 mix = j.buffer(1), buses = j.buffer(2), voices = j.buffer(3), block = j.buffer(5); if (std::max({ mix, buses, voices }) > kSpuLsSize - 0x2800 || std::min({ mix, buses, voices, block }) < 0x4000) return native::no("buffers"); const u32 speakers = word(j.input(block, 0x100) + 0x20) & 0xFF;
    Voice voice[VOICES]; const u8* kept[VOICES]; __m256i most = _mm256_setzero_si256(), loud = most;
    for (u32 i = 0; i < count; i++) {
        Voice& v = voice[i]; v.p = j.input(voices + i * 0x200, 0x200); const u8* s = kept[i] = j.input(voices + 0x1000 + i * STATE, STATE); v.s = const_cast<u8*>(s); const u32 f = word(v.p + 0x80), ea = word(s + 0x100); if (!ea || ea & 127) return native::no("a voice without a place");
        v.begin = f & 1; v.let_go = f & 2; v.plays = v.begin || (word(s + 0x104) && !(f & 4)); if (!v.plays) continue; if (!v.look()) return false;
        for (u32 k = i & ~3u; k < i; k++) if (voice[k].plays && voice[k].pcm != v.pcm) return native::no("two formats within four voices"); // (the original unpacks four at a time, all alike)
        if (word(v.p + 0xA8) == 0xE4969569) return native::no("loudness from an angle");                                          // (that number: how loud it is in each channel is to be worked out from an angle. Not seen)
        for (u32 k = 0; k < 5; k++) if (!filter_known(v.p + 0x150 + k * 16)) return false;
        for (u32 k = 0x90; k < 0xD0; k += 32) loud = _mm256_max_epi32(loud, _mm256_and_si256(_mm256_castps_si256(eight(v.p + k)), _mm256_set1_epi32(0x7FFFFFFF))); if (word(v.p + 0x1A0)) for (u32 k = 4; k < 0x30; k += 4) if (!small(num(v.p + 0x1A0 + k))) return native::no("a curve's numbers");
        static const u8 fresh[0x30] = {}; const u8* e = v.begin ? fresh : s + 0x190; if ((!word(e) || v.let_go) && !envelope_known(e, v.p + 0xD0, v.let_go)) return false; if (!v.begin) for (u32 k = 0x40; k < STATE; k += 32) if (k != 0x100) most = _mm256_max_epi32(most, _mm256_and_si256(_mm256_castps_si256(eight(s + k)), _mm256_set1_epi32(0x7FFFFFFF)));
    }
    if (_mm256_movemask_epi8(_mm256_or_si256(_mm256_cmpgt_epi32(most, _mm256_set1_epi32(BIG)), _mm256_cmpgt_epi32(loud, _mm256_set1_epi32(0x4E000000))))) return native::no("numbers too large");
    static const Known known(j.input(0x104F0, 4096), j.input(0x11970, 256)); Work& w = work(); u8 *const out = j.inout(mix, 8 * PART), *const send = j.inout(buses, 8 * PART);

    // ---- it is. What the program asks of the job manager, in its order
    j.manager(0x44, {}); j.manager(0x34, { 0, 5, 0, 0 }); j.manager(0x34, { 0, 3, 0, 1 }); j.manager(0x34, { 0, 1, 0, 0 }); j.manager(0x34, { 0, 2, 0, 0 }); j.manager(0x34, { 0, 4, 0, 1 });
    u8* place[16]; bool have[16] = {}; { u8* c = out; for (u32 k = 0; k < 8; k++) { place[k] = speakers >> k & 1 ? c : nullptr; if (place[k]) c += PART; place[k + 8] = send + k * PART; } } // the channels of the mix lie one behind the other, those that there are
    if (flags & 1) for (u32 k = 0; k < 16; k++) if (place[k]) { have[k] = true; memset(w.mixed[k], 0, PART); }
    auto channel = [&](u32 k) { if (!have[k]) { have[k] = true; for (u32 i = 0; i < N; i += 8) _mm256_store_ps(w.mixed[k] + i, eight(place[k] + i * 4)); } return w.mixed[k]; };

    // the samples
    Voice* packed[VOICES]; u32 packs = 0;
    for (u32 i = 0; i < count; i++) {
        Voice& v = voice[i]; u8* const s = v.s = j.out(word(kept[i] + 0x100), STATE); if (s != kept[i]) memcpy(s, kept[i], STATE); if (word(v.p + 0x80) & 4) set(s + 0x104, 0u); if (!v.plays) continue; // from here on in the state itself, in main memory
        if (v.begin) { const u32 ea = word(s + 0x100), name = word(s + 0x108); memset(s, 0, STATE); set(s + 0x100, ea); set(s + 0x104, 1u); set(s + 0x108, name); }
        v.samples = w.raw[i] + 64; for (u32 k = 0; k < v.used + 4; k += 8) _mm256_storeu_ps(v.samples - v.used - 4 + k, eight(s + 0xB0 - v.kept * 4 + k * 4)); if (!v.unpacked) continue; if (v.pcm) unpack(v); else packed[packs++] = &v;
    }
    if (packs) unpack(packed, packs, known, w);
    for (u32 i = 0; i < count; i++) {
        Voice& v = voice[i]; if (!v.plays) continue; u8* const s = v.s; const int none = (int)(v.needed - v.unpacked - v.used); // it ends before: silence
        if (none > 0) { memset(v.samples + v.unpacked, 0, (none + 8) * 4); memset(v.samples + v.unpacked / 4, 0, none * 4); } // (at a quarter of the way: the original takes a number of samples for one of bytes, and cuts off what is left of the sound)
        u32 left = v.used; const u32 loop = word(v.p + 0x14); if ((int)v.used > 0 && v.needed <= v.kept) { if (v.needed > v.passed) left--; if (loop != ~0u && loop <= v.place && !((int)(word(v.p + 0x18) - loop) > (v.pcm ? 16 : 28))) left = 0; } left = v.kept - left;
        set(s, word(v.p + 4)); set(s + 8, v.needed); set(s + 0xC, v.passed); set(s + 0x10, v.place); set(s + 0x14, v.at); if (v.end) set(s + 0x18, word(s + 0x18) | 1); set(s + 0x1C, 0u); set(s + 0x20, 0u); set(s + 0x28, v.used); set(s + 0x2C, v.unpacked);
        if (v.unpacked && !(word(s + 0x18) & 1)) { left = v.unpacked - (v.passed - v.used); set(s + 0x28, 0u); const float* f = v.samples + v.unpacked - left - 4; u8* t = s + 0xC0 - (left + 4) * 4; u32 k = 0; for (; k + 8 <= left + 4; k += 8) eight(t + k * 4, _mm256_loadu_ps(f + k)); for (; k < left + 4; k++) set(t + k * 4, f[k]); } set(s + 0x24, left);
        float* const x = w.x[i]; pitch(x, v.samples - v.used - 3, num(s), s, known); envelope_next(s + 0x190, v.p + 0xD0, v.begin, v.let_go); envelope(x, s + 0x190); if (word(s + 0x194) == 8) v.end = true; if (word(v.p + 0x1A0)) bend(x, v.p + 0x1A0);
        for (u32 k = 0; k < 5; k++) filter(s + 0x1C0 + k * 0x30, v.p + 0x150 + k * 16); loudness(s + 0x110, v.p + 0x90, v.begin); loudness(s + 0x150, v.p + 0xB0, v.begin);
    }

    // the filters. The original does four voices together, and none of them if none has a filter there; else all four have their state moved on
    u8 used[5] = {}; for (u32 k = 0; k < 5; k++) for (u32 g = 0; g < count; g += 4) { u8 here = 0; bool any = false; for (u32 i = g; i < std::min(g + 4, count); i++) if (voice[i].plays) { here |= 1 << i; any |= word(voice[i].p + 0x150 + k * 16) != 0; } if (any) used[k] |= here; }
    bool side = false, moved = false; auto across = [&] { if (!side) for (u32 i = 0; i < N; i += 8) { W r[8]; for (u32 k = 0; k < 8; k++) r[k] = k < count && voice[k].plays ? _mm256_load_ps(w.x[k] + i) : _mm256_setzero_ps(); turned(r); memcpy(w.side + i, r, sizeof r); } side = true; };
    auto along = [&] { if (moved) for (u32 i = 0; i < N; i += 8) { W r[8]; memcpy(r, w.side + i, sizeof r); turned(r); for (u32 k = 0; k < count; k++) if (voice[k].plays) _mm256_store_ps(w.x[k] + i, r[k]); } moved = false; };
    auto run = [&](u32 from, u32 to) {
        Filter f[4]; u32 which[4], n = 0; for (u32 k = from; k < to; k++) if (used[k]) which[n++] = k; if (!n) return; across(); moved = true;
        for (u32 q = 0; q < n; q++) { W r[8]; alignas(32) float y1[8] = {}; for (u32 i = 0; i < 8; i++) if (used[which[q]] >> i & 1) { const u8* s = voice[i].s + 0x1C0 + which[q] * 0x30; r[i] = eight(s); y1[i] = num(s + 32); } else r[i] = _mm256_setr_ps(0, 0, 1, 0, 0, 0, 0, 0); turned(r); f[q] = { r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], _mm256_load_ps(y1) }; }
        switch (n) { case 1: filters<1>(w.side, f); break; case 2: filters<2>(w.side, f); break; case 3: filters<3>(w.side, f); break; case 4: filters<4>(w.side, f); break; }
        for (u32 q = 0; q < n; q++) { alignas(32) float r[4][8]; _mm256_store_ps(r[0], f[q].x2); _mm256_store_ps(r[1], f[q].x1); _mm256_store_ps(r[2], f[q].y2); _mm256_store_ps(r[3], f[q].y1); for (u32 i = 0; i < 8; i++) if (used[which[q]] >> i & 1) for (u32 k = 0; k < 4; k++) set(voice[i].s + 0x1C0 + which[q] * 0x30 + 20 + k * 4, r[k][i]); }
    };
    auto heard = [&](u32 gains, u32 first) { for (u32 i = 0; i < count; i++) if (voice[i].plays) for (u32 k = 0; k < 8; k++) { u8* g = voice[i].s + gains + k * 4; if (place[first + k] && (num(g) != 0 || num(g + 32) != 0)) add(channel(first + k), w.x[i], g); } };
    bool sent = false; for (u32 i = 0; i < count; i++) if (voice[i].plays) for (u32 k = 0; k < 64; k += 4) sent |= num(voice[i].s + 0x150 + k) != 0;
    run(0, 4); if (sent) { along(); heard(0x150, 8); } run(4, 5); along(); heard(0x110, 0);

    for (u32 i = 0; i < count; i++) if (voice[i].plays && voice[i].end) set(voice[i].s + 0x104, 0u);
    for (u32 k = 0; k < 16; k++) if (have[k]) for (u32 i = 0; i < N; i += 8) eight(place[k] + i * 4, _mm256_load_ps(w.mixed[k] + i));
    for (u32 i = 0; i < count; i++) j.wrote(word(voice[i].s + 0x100), STATE); return true;
}
__declspec(noinline) bool as_the_console(native::Job& j) { return synth(j); }
constinit native::Reasons given_back{ "KZ_SYNTH_NATIVE" };
bool run(native::Job& j) { const u32 was = _mm_getcsr(); _mm_setcsr(kz::kSpuMxcsr); const bool done = as_the_console(j); _mm_setcsr(was); return given_back.done(done); } // numbers are cut off, not rounded
const native::AddJob mine({ "elf19", 0x80, "KZ_SYNTH_NATIVE", "synthesiser", run });
}
