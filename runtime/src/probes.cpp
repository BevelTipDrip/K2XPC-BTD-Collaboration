// The light on each object: wws05 (Gfx.LightProbes), some 550 runs of 5 us a frame in the second level. The level has points where the light was measured, each as nine coefficients (spherical harmonics) in a tree. For an object the program
// finds the four nearest (04178), mixes them by distance and turns the result into the object's own directions (044B0), and for most objects makes a picture of 8 x 8 texels of it, one for each of 64 directions (04C98). Both are done
// here (KZ_LIGHT_PROBES=0: as spu_native.cpp does them).
//
// The object's description: +0 a radius squared and +4 the radius: inside it a point counts alone; +8 how far to look, squared; +C one more than there are points; +10 the 64 directions, 52 bytes each, nine factors from +10 on; +14 the points,
// 96 bytes each from the second on, as a heap: the children of i are 2i and 2i + 1; +18 for each band of coefficients the matrix that turns it, 1, 9 and 25 floats; +1C room for 64 colours.
// A point: +0 where, +C along which axis its children lie on either side, +10 its coefficients, four 16-bit numbers each, 4096 for 1.
#include "native.h"
#include "hle.h"
#include <algorithm>
#include <cmath>
using native::Call;

namespace {
constexpr u32 POINT = 96, DIRECTION = 52;
__m128 all(float f) { return _mm_set1_ps(f); }
float lef(const u8* p) { const u32 w = ld32((u8*)p); float f; memcpy(&f, &w, 4); return f; }
float distance2(__m128 a, __m128 b) { const __m128 d = _mm_sub_ps(a, b), q = _mm_mul_ps(d, d); return _mm_cvtss_f32(_mm_add_ss(_mm_add_ss(q, _mm_shuffle_ps(q, q, 0x55)), _mm_shuffle_ps(q, q, 0xAA))); }

// The points are some 200 KB. When the job manager leaves them in main memory ("loads" in spu.cpp), they are read there: whoever looks for them in the local store finds what was there before, and paints everything in random colours.
const u8* points_of(Call& a, u32 points, u32 count) {
    const u32 from = points & kz::kSpuLsMask, size = count * POINT; for (u32 k = 0; k < a.t.later_n; k++) { const auto& l = a.t.later[k]; if (from >= l.ls + l.size || l.ls >= from + size) continue;
        if (from >= l.ls && from + size <= l.ls + l.size) return g_mem + l.ea + (from - l.ls); spu_settle(a.t); break; }
    return a.at(points);
}
struct Nearest { u32 at[4] = {}; float far_[4]; int n = 0; }; // the nearest first; at: which one, 0: none
void nearest(const u8* points, u32 count, float reach, __m128 pos, Nearest& b) {
    if (count <= 5) { for (u32 i = 1; i < count && b.n < 4; i++) b.at[b.n++] = i; return; } // (all of them, as they come)
    alignas(16) float p[4]; _mm_store_ps(p, pos); for (float& f : b.far_) f = reach; const u32 half = (count - 1) >> 1; struct { u32 child; float d2; } way[32]; int depth = 0;
    auto look = [&](u32 i) { const float d = distance2(pos, Call::quad(points + i * POINT)); if (!(b.far_[3] > d)) return; int k = 3; for (; k && b.far_[k - 1] > d; k--) { b.far_[k] = b.far_[k - 1]; b.at[k] = b.at[k - 1]; } b.far_[k] = d; b.at[k] = i; };
    for (u32 i = 1;;) {
        while (i <= half) { const u8* q = points + i * POINT; const u32 axis = ld32((u8*)q + 12) & 3; const float d = p[axis] - lef(q + axis * 4); i = i * 2 + (d > 0); way[depth++] = { i, d * d }; } // down to where the object is
        if (i < count) look(i);
        for (;;) { // up again, and down the other side where something nearer may be
            const u32 up = i >> 1; const auto& w = way[depth - 1]; if (w.child == i && b.far_[3] > w.d2) { look(up); i = i == up * 2 ? i + 1 : up * 2; break; }
            depth--; i = up; if (!(up >> 1)) { b.n = 0; while (b.n < 4 && b.at[b.n]) b.n++; return; }
        }
    }
}
// The nine coefficients at an object, turned. false: no point near it (the program then works with what lies at address 16).
bool light(Call& a, u32 object, __m128 pos, __m128 (&out)[9]) {
    const u8* o = a.at(object); const u32 where = ld32((u8*)o + 20), count = ld32((u8*)o + 12); if (count < 2 || (where & kz::kSpuLsMask) + count * POINT > kz::kSpuLsSize) { spu_settle(a.t); return false; }
    const u8* points = points_of(a, where, count); Nearest b; nearest(points, count, lef(o + 8), pos, b); if (!b.n) { spu_settle(a.t); return false; }
    const float inner2 = lef(o), inner = lef(o + 4); float weight[4], sum = 0; int alone = -1; for (int i = 0; i < b.n; i++) { const float d2 = distance2(pos, Call::quad(points + b.at[i] * POINT)); if (!(d2 > inner2)) { alone = i; break; } sum += weight[i] = 1 / (std::sqrt(d2) - inner); }
    __m128 c[9]; auto coefficient = [&](int i, int k) { const u8* q = points + b.at[i] * POINT + 16 + k * 8; const __m128i v = _mm_shuffle_epi8(_mm_loadl_epi64((const __m128i*)q), _mm_setr_epi8(-1, -1, 1, 0, -1, -1, 3, 2, -1, -1, 5, 4, -1, -1, 7, 6)); return _mm_mul_ps(_mm_cvtepi32_ps(_mm_srai_epi32(v, 16)), all(1 / 4096.f)); };
    if (alone >= 0) for (int k = 0; k < 9; k++) c[k] = coefficient(alone, k);
    else { __m128 w = all(weight[0] / sum); for (int k = 0; k < 9; k++) c[k] = _mm_mul_ps(coefficient(0, k), w); for (int i = 1; i < b.n; i++) { w = all(weight[i] / sum); for (int k = 0; k < 9; k++) c[k] = _mm_fmadd_ps(coefficient(i, k), w, c[k]); } }
    const u8* turn = a.at(ld32((u8*)o + 24)); out[0] = c[0]; for (int l = 1, first = 1; l < 3; l++) { const int n = 2 * l + 1, from = l * l; const u8* m = turn + first * 4; first += n * n;
        for (int i = 0; i < n; i++) { __m128 v = _mm_mul_ps(c[from], all(lef(m + i * 4))); for (int j = 1; j < n; j++) v = _mm_fmadd_ps(c[from + j], all(lef(m + (j * n + i) * 4)), v); out[from + i] = v; } }
    return true;
}
bool coefficients(Call& a) { // 044B0: (the object, where it is, room for the nine)
    __m128 c[9]; if (!light(a, a.word(3), a.vec(4), c)) return false; u8* to = a.at(a.word(5)); for (int k = 0; k < 9; k++) Call::store(to + k * 16, c[k]); return true;
}
bool picture(Call& a) { // 04C98: (the object, where it is, room for 8 x 8 texels)
    __m128 c[9]; if (!light(a, a.word(3), a.vec(4), c)) return false; __m256 two[9]; for (int k = 0; k < 9; k++) two[k] = _mm256_broadcast_ps(&c[k]);
    const u8* d = a.at(ld32(a.at(a.word(3)) + 16)) + 16; u8* to = a.at(a.word(5)); const __m256 scale = _mm256_set1_ps(256), most = _mm256_set1_ps(255); const __m256i order = _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7);
    static constexpr int TERMS[9] = { 1, 0, 2, 3, 4, 5, 6, 7, 8 }; // (the program's order, for the same rounding)
    for (int i = 0; i < 64; i += 8) {
        __m256i v[4]; for (int q = 0; q < 4; q++, d += 2 * DIRECTION) {
            auto factor = [&](int k) { const int x = (int)ld32((u8*)d + k * 4), y = (int)ld32((u8*)d + DIRECTION + k * 4); return _mm256_castsi256_ps(_mm256_set_m128i(_mm_set1_epi32(y), _mm_set1_epi32(x))); };
            __m256 s = _mm256_mul_ps(two[1], factor(1)); for (int k = 1; k < 9; k++) s = _mm256_fmadd_ps(two[TERMS[k]], factor(TERMS[k]), s);
            v[q] = _mm256_cvttps_epi32(_mm256_min_ps(_mm256_max_ps(_mm256_mul_ps(s, scale), _mm256_setzero_ps()), most));
        }
        _mm256_storeu_si256((__m256i*)(to + i * 4), _mm256_permutevar8x32_epi32(_mm256_packus_epi16(_mm256_packus_epi32(v[0], v[1]), _mm256_packus_epi32(v[2], v[3])), order));
    }
    return true;
}
const native::Add one({ "wws05", 0x44B0, "KZ_LIGHT_PROBES", "light coefficients", coefficients, [](Call& a, native::Parts& p) { p.push_back({ native::Part::FLOATS, a.word(5) & kz::kSpuLsMask, 144, 1e-5f }); } }),
    two({ "wws05", 0x4C98, "KZ_LIGHT_PROBES", "light picture", picture, [](Call& a, native::Parts& p) { p.push_back({ native::Part::BYTES, a.word(5) & kz::kSpuLsMask, 256, 1 }); } });
}
