// What the two halves of the MP3 decoder (mp3.cpp, mp3_surround.cpp) have in common: big-endian memory, and the numbers that the console's library works out in steps. To be run while numbers are cut off (kSpuMxcsr).
#pragma once
#include "native.h"
#include <kz/spu_ops.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace mp3 {
using W = __m256; using I = __m256i;
inline const I TURN = _mm256_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12), BACK = _mm256_setr_epi32(7, 6, 5, 4, 3, 2, 1, 0);
constexpr float bits(u32 v) { return std::bit_cast<float>(v); }
inline float fused(float a, float b, float c) { return _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(a), _mm_set_ss(b), _mm_set_ss(c))); } // a b + c, cut off once
inline u32 word(const u8* p) { return ld32((u8*)p); }
inline float num(const u8* p) { return bits(word(p)); }
inline W all(float v) { return _mm256_set1_ps(v); }
inline W eight(const u8* p) { return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_loadu_si256((const I*)p), TURN)); }
inline W zero(W v) { return _mm256_add_ps(v, _mm256_setzero_ps()); }                                   // the console knows no -0
inline void eight(u8* p, W v) { _mm256_storeu_si256((I*)p, _mm256_shuffle_epi8(_mm256_castps_si256(v), TURN)); }
inline void from(float* to, const u8* p, u32 n) { for (u32 i = 0; i < n; i += 8) _mm256_storeu_ps(to + i, eight(p + i * 4)); }
inline void into(u8* p, const float* v, u32 n) { u32 i = 0; for (; i + 8 <= n; i += 8) eight(p + i * 4, _mm256_loadu_ps(v + i)); for (; i < n; i++) st32(p + i * 4, std::bit_cast<u32>(v[i])); }
inline W back(const float* p) { return _mm256_permutevar8x32_ps(_mm256_loadu_ps(p), BACK); }           // eight numbers, the last one first
inline void back(float* p, W v) { _mm256_storeu_ps(p, _mm256_permutevar8x32_ps(v, BACK)); }
inline void turned(W* r) { // 8 x 8
    const W a0 = _mm256_unpacklo_ps(r[0], r[1]), a1 = _mm256_unpackhi_ps(r[0], r[1]), a2 = _mm256_unpacklo_ps(r[2], r[3]), a3 = _mm256_unpackhi_ps(r[2], r[3]), a4 = _mm256_unpacklo_ps(r[4], r[5]), a5 = _mm256_unpackhi_ps(r[4], r[5]), a6 = _mm256_unpacklo_ps(r[6], r[7]), a7 = _mm256_unpackhi_ps(r[6], r[7]);
    const W b0 = _mm256_shuffle_ps(a0, a2, 0x44), b1 = _mm256_shuffle_ps(a0, a2, 0xEE), b2 = _mm256_shuffle_ps(a1, a3, 0x44), b3 = _mm256_shuffle_ps(a1, a3, 0xEE), b4 = _mm256_shuffle_ps(a4, a6, 0x44), b5 = _mm256_shuffle_ps(a4, a6, 0xEE), b6 = _mm256_shuffle_ps(a5, a7, 0x44), b7 = _mm256_shuffle_ps(a5, a7, 0xEE);
    r[0] = _mm256_permute2f128_ps(b0, b4, 0x20); r[1] = _mm256_permute2f128_ps(b1, b5, 0x20); r[2] = _mm256_permute2f128_ps(b2, b6, 0x20); r[3] = _mm256_permute2f128_ps(b3, b7, 0x20); r[4] = _mm256_permute2f128_ps(b0, b4, 0x31); r[5] = _mm256_permute2f128_ps(b1, b5, 0x31); r[6] = _mm256_permute2f128_ps(b2, b6, 0x31); r[7] = _mm256_permute2f128_ps(b3, b7, 0x31);
}
// numbers that the console's library works out in steps: 1 / x and n / x (a guess, one step nearer), the root (r: a guess at 1 / root)
constexpr float ONE = bits(0x3F800001);
inline W over(W n, W d) { const W r = _mm256_div_ps(all(1.f), d), a = _mm256_mul_ps(n, r); return _mm256_fmadd_ps(_mm256_fnmadd_ps(a, d, n), r, a); }
inline W root(W v, W r) { const W a = _mm256_mul_ps(r, v); return _mm256_fmadd_ps(_mm256_fnmadd_ps(r, a, all(ONE)), _mm256_mul_ps(a, all(.5f)), a); }
inline W guess(W v) { return _mm256_div_ps(all(1.f), _mm256_sqrt_ps(v)); }
inline float power(float x, float y) { // x ^ y, x > 0: 2 ^ (y log x)
    const u32 u = std::bit_cast<u32>(x); const float m = bits((u & 0x7FFFFF) | 0x3F000000); const bool low = bits(0x3F3504F3) > m; const float a = low ? m + m : m, d = a + 1.f, n = a - 1.f, r = 1.f / d, q = n * r, t = fused(fused(-d, r, ONE), q, q), t2 = t * t;
    const float p = fused(fused(t2, bits(0x3E990214), bits(0x3ECCAE10)), t2, bits(0x3F2AAABF)), l = fused(n, bits(0x3FB8AA3A), (float)((int)(u >> 23) - 126 - low)) + fused(n, bits(0x32A5705F), t * fused(p, t2, -n) * bits(0x3FB8AA3B));
    const float z = y * l; const int k = (int)(z + (z < 0 ? 0.f : bits(0x3F7FFFFF))); const float f = ((float)k - z) * bits(0x3F317217), f2 = f * f;
    return fused(f2 * f2, fused(f, fused(f, fused(f, bits(0xB9142E40), bits(0x3AAE4F6F)), bits(0xBC08026D)), bits(0x3D2AA0E5)), fused(f, fused(f, fused(f, bits(0xBE2AAA4F), bits(0x3EFFFFFD)), -1.f), 1.f)) * bits((u32)(k + 127) << 23);
}
}
