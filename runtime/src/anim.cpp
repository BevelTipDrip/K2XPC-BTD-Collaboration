// The animation jobs (wws24, "Anim.EdgeAnim"), done natively: KZ_ANIM_NATIVE=1. The program was made with Sony's EDGE library.
//
// What a job has: {address of its list, joints, further values} (+20 of the context; 0: as the skeleton says). The list (120 bytes): +0 flags (1: a pose that has moved keeps its root), +4 how many commands, +C their address, 8 bytes each (what,
// an address that the program fills in), +10 the figure's matrix, +8C the skeleton, +110 the address of the parameters, 16 bytes for each command. They work on a stack of poses. A pose: 48 bytes a joint (rotation, place, scale; to its
// parent), the further values (faces and the like: one number each), and for both how much they count, a byte each, where it is not all.
//
// There are two kinds of lists. Long ones go through many figures: two poses that are in memory, one between them, that and its matrices back to memory. Short ones make the pose of one figure from clips.
// Everything is read where it lies and written where it goes; between, poses are in here. Rounding is as on the SPU (toward zero, no tiny numbers) and so is the order in which things are added, so the results are the same to the last bit:
// keep it so, then kz2 --play-tapes can tell right from wrong. The program keeps poses that do not fit into its local store in main memory, by the number of the SPU; here they all fit, and nobody else reads them.
// Left to the program, as no job on tape had them: clips with scales or with numbers that are not packed, clips that leave the root alone, a foot that is held where it is, commands 7, A, 10, 15 and 16.
#include "native.h"
#include "hle.h"
#include <algorithm>
#include <cstring>
#include <vector>
using native::Job; using F8 = __m256; using F4 = __m128;

namespace {
constexpr u32 JOINTS = 512, VALUES = 512, DEEP = 8; // more than these do not fit into the console's local store either
const __m256i SWAP = _mm256_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12), SAME = _mm256_setr_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15);
const __m256i FIRST[9] = { _mm256_setr_epi32(0, 0, 0, 0, 0, 0, 0, 0), _mm256_setr_epi32(-1, 0, 0, 0, 0, 0, 0, 0), _mm256_setr_epi32(-1, -1, 0, 0, 0, 0, 0, 0), _mm256_setr_epi32(-1, -1, -1, 0, 0, 0, 0, 0), _mm256_setr_epi32(-1, -1, -1, -1, 0, 0, 0, 0), _mm256_setr_epi32(-1, -1, -1, -1, -1, 0, 0, 0), _mm256_setr_epi32(-1, -1, -1, -1, -1, -1, 0, 0), _mm256_setr_epi32(-1, -1, -1, -1, -1, -1, -1, 0), _mm256_set1_epi32(-1) };
u32 be32(const u8* p) { u32 v; memcpy(&v, p, 4); return _byteswap_ulong(v); }
u32 be16(const u8* p) { return (u32)p[0] << 8 | p[1]; }
float bef(const u8* p) { const u32 v = be32(p); float f; memcpy(&f, &v, 4); return f; }

struct Skeleton { const u8* p; u32 joints, values, sets; const u8* clamp; void read(const u8* s) { p = s; joints = be16(s + 12); values = be16(s + 14); sets = be16(s + 16); const u32 c = be32(s + 40); clamp = c ? s + 40 + c : nullptr; } // clamp: which values stay between 0 and 1
    const u8* links() const { return p + 48; } }; // {joint, its parent}, by fours, parents first; parent 4000 and more: the figure itself, bit 15: without its scale
struct alignas(32) Pose {
    float joint[JOINTS][12]; float value[VALUES]; u8 weight[JOINTS], value_weight[VALUES]; // in the host's byte order
    const u8 *in, *values_in;      // not here yet, but in the game's memory
    bool weights, value_weights;   // if not: all count in full
    u32 moved;                     // 4: its root holds how far it has moved
};

F8 set(float f) { return _mm256_set1_ps(f); }
F8 more(F8 a, F8 b) { return _mm256_cmp_ps(a, b, _CMP_GT_OQ); }
struct Four { F8 x, y, z, w; };
void turn(Four& q) { // four columns of two rows each, or back
    const F8 a = _mm256_unpacklo_ps(q.x, q.y), b = _mm256_unpackhi_ps(q.x, q.y), c = _mm256_unpacklo_ps(q.z, q.w), d = _mm256_unpackhi_ps(q.z, q.w);
    q.x = _mm256_shuffle_ps(a, c, 0x44); q.y = _mm256_shuffle_ps(a, c, 0xEE); q.z = _mm256_shuffle_ps(b, d, 0x44); q.w = _mm256_shuffle_ps(b, d, 0xEE);
}
Four rotations(const u8* p, __m256i order) { // of eight joints
    auto two = [&](u32 i) { return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_inserti128_si256(_mm256_castsi128_si256(_mm_loadu_si128((const __m128i*)(p + i * 48))), _mm_loadu_si128((const __m128i*)(p + i * 48 + 192)), 1), order)); };
    Four q{ two(0), two(1), two(2), two(3) }; turn(q); return q;
}
void rotations_to(u8* p, Four q, __m256i order) {
    turn(q); u32 i = 0; for (F8 v : { q.x, q.y, q.z, q.w }) { const __m256i s = _mm256_shuffle_epi8(_mm256_castps_si256(v), order); _mm_storeu_si128((__m128i*)(p + i * 48), _mm256_castsi256_si128(s)); _mm_storeu_si128((__m128i*)(p + i * 48 + 192), _mm256_extracti128_si256(s, 1)); i++; }
}
F8 rsqrt(F8 v) { return _mm256_div_ps(set(1), _mm256_sqrt_ps(_mm256_andnot_ps(set(-0.f), v))); }
F8 rest(const u8* p, __m256i order) { return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)(p + 16)), order)); } // place and scale

struct From { const u8* p; __m256i order; };
From joints_of(const Pose& p) { return p.in ? From{ p.in, SWAP } : From{ (const u8*)p.joint, SAME }; }
From values_of(const Pose& p) { return p.values_in ? From{ p.values_in, SWAP } : From{ (const u8*)p.value, SAME }; }
void bring(Pose& p, const Skeleton& s) { // what is still in memory
    if (p.in) { u32 i = 0; const u32 n = s.joints * 48; for (; i + 32 <= n; i += 32) _mm256_store_si256((__m256i*)((u8*)p.joint + i), _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)(p.in + i)), SWAP)); if (i < n) _mm_store_si128((__m128i*)((u8*)p.joint + i), _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)(p.in + i)), _mm256_castsi256_si128(SWAP))); p.in = nullptr; }
    if (p.values_in) { const u32 n = s.values; for (u32 i = 0; i < n; i++) p.value[i] = bef(p.values_in + i * 4); p.values_in = nullptr; }
}

// A long list goes through a few hundred KB that nobody has touched for a while. While one figure is worked out, what the next one needs is fetched, and where this one goes.
void fetch(const u8* p, u32 size) { for (u32 i = 0; i < size; i += 64) _mm_prefetch((const char*)p + i, _MM_HINT_T0); if (size) _mm_prefetch((const char*)p + size - 1, _MM_HINT_T0); }
void fetch_to(u8* p, u32 size) { for (u32 i = 0; i < size; i += 64) __asm__ volatile("prefetchw %0" : : "m"(p[i])); }
struct Ahead { const u8* in[2]; u8* out; void operator()(u32 at, u32 size, u32 out_at, u32 out_size) const { for (const u8* p : in) if (p && size) fetch(p + at, size); if (out) fetch_to(out + out_at, out_size); } };

// ---- two poses, and one between them
struct Share { F8 t; __m256i weight; F8 only_a, only_b; }; // how much of the second
Share share(const u8* wa, const u8* wb, F8 alpha) { // where they do not count in full
    auto w = [](const u8* p) { return _mm256_mul_ps(_mm256_mul_ps(_mm256_cvtepi32_ps(_mm256_cvtepu8_epi32(_mm_loadl_epi64((const __m128i*)p))), set(1.f / 256)), set(1.00392163f)); };
    const F8 a = w(wa), b = w(wb), zero = _mm256_setzero_ps(), one = set(1), second = more(b, a), most = _mm256_blendv_ps(a, b, second), m = _mm256_blendv_ps(one, most, more(most, zero)), r = _mm256_div_ps(one, m);
    const F8 part = _mm256_blendv_ps(_mm256_mul_ps(alpha, b), _mm256_sub_ps(_mm256_fmadd_ps(alpha, a, b), a), second); Share s; s.t = _mm256_mul_ps(part, _mm256_fmadd_ps(_mm256_fnmadd_ps(m, r, one), r, r));
    const F8 v = _mm256_fmadd_ps(_mm256_fnmadd_ps(a, s.t, _mm256_fmadd_ps(b, s.t, a)), set(0.99609375f), set(0.001953125f));
    s.weight = _mm256_max_epi32(_mm256_min_epi32(_mm256_cvttps_epi32(_mm256_mul_ps(v, set(256))), _mm256_set1_epi32(255)), _mm256_setzero_si256()); s.only_a = _mm256_cmp_ps(b, zero, _CMP_EQ_OQ); s.only_b = _mm256_cmp_ps(a, zero, _CMP_EQ_OQ); return s;
}
void bytes_to(u8* p, __m256i v) { const __m128i h = _mm_packus_epi32(_mm256_castsi256_si128(v), _mm256_extracti128_si256(v, 1)); _mm_storel_epi64((__m128i*)p, _mm_packus_epi16(h, h)); }
F8 between(F8 a, F8 b, F8 t) { return _mm256_fnmadd_ps(a, t, _mm256_fmadd_ps(b, t, a)); }
Four between(const Four& a, const Four& b, F8 t) { // along the arc
    const F8 one = set(1), d = _mm256_fmadd_ps(a.w, b.w, _mm256_fmadd_ps(a.z, b.z, _mm256_fmadd_ps(a.y, b.y, _mm256_mul_ps(a.x, b.x)))), sign = _mm256_blendv_ps(one, set(-1), more(_mm256_setzero_ps(), d)), c = _mm256_mul_ps(d, sign), r = rsqrt(_mm256_sub_ps(one, c));
    const F8 angle = _mm256_mul_ps(_mm256_fnmadd_ps(c, _mm256_fnmadd_ps(c, _mm256_fnmadd_ps(c, _mm256_mul_ps(c, set(0.0501743034f)), set(0.0889789909f)), set(0.214598805f)), set(1.57079625f)), _mm256_fnmadd_ps(r, c, r));
    auto sine = [&](F8 x) { const F8 q = _mm256_mul_ps(x, x); return _mm256_mul_ps(_mm256_fmadd_ps(_mm256_fmadd_ps(_mm256_fmadd_ps(_mm256_fmadd_ps(set(2.75260004e-06f), q, set(-0.000198409005f)), q, set(0.00833333191f)), q, set(-0.166666672f)), q, one), x); };
    const F8 u = _mm256_sub_ps(one, t), s = _mm256_div_ps(one, sine(angle)), near_ = more(c, set(0.999000013f)), y = _mm256_blendv_ps(_mm256_mul_ps(sine(_mm256_mul_ps(t, angle)), s), t, near_), x = _mm256_blendv_ps(_mm256_mul_ps(sine(_mm256_mul_ps(u, angle)), s), u, near_);
    auto mix = [&](F8 p, F8 q) { return _mm256_fmadd_ps(_mm256_mul_ps(q, sign), y, _mm256_mul_ps(p, x)); }; return { mix(a.x, b.x), mix(a.y, b.y), mix(a.z, b.z), mix(a.w, b.w) };
}
template <bool WEIGHTS> void eight(float* o, const u8* a, __m256i ao, const u8* b, __m256i bo, F8 t, const Share* s) {
    const Four p = rotations(a, ao), q = rotations(b, bo); Four m = between(p, q, t);
    if constexpr (WEIGHTS) { auto one = [&](F8 v, F8 x, F8 y) { return _mm256_blendv_ps(_mm256_blendv_ps(v, x, s->only_a), y, s->only_b); }; m = { one(m.x, p.x, q.x), one(m.y, p.y, q.y), one(m.z, p.z, q.z), one(m.w, p.w, q.w) }; }
    alignas(32) float ts[8], xs[8], ys[8]; if constexpr (WEIGHTS) { _mm256_store_ps(ts, t); _mm256_store_ps(xs, s->only_a); _mm256_store_ps(ys, s->only_b); }
    for (u32 i = 0; i < 8; i++) { const F8 x = rest(a + i * 48, ao), y = rest(b + i * 48, bo); F8 v; if constexpr (WEIGHTS) { v = _mm256_blendv_ps(_mm256_blendv_ps(between(x, y, _mm256_broadcast_ss(ts + i)), x, _mm256_broadcast_ss(xs + i)), y, _mm256_broadcast_ss(ys + i)); } else v = between(x, y, t); _mm256_storeu_ps(o + i * 12 + 4, v); }
    rotations_to((u8*)o, m, SAME);
}
F8 clamped(F8 v, const Skeleton& s, u32 i) { // the values that stay between 0 and 1
    if (!s.clamp) return v; const F8 one = set(1), zero = _mm256_setzero_ps(), k = _mm256_blendv_ps(v, one, more(v, one));
    return _mm256_blendv_ps(v, _mm256_blendv_ps(k, zero, more(zero, k)), _mm256_castsi256_ps(_mm256_cmpgt_epi32(_mm256_and_si256(_mm256_cvtepu8_epi32(_mm_loadl_epi64((const __m128i*)(s.clamp + i))), _mm256_set1_epi32(1)), _mm256_setzero_si256())));
}
void blend(Pose& to, const Pose& a, const Pose& b, float alpha, const Skeleton& s, const Ahead& ahead) { // to may be one of them
    const F8 al = set(alpha); const From x = joints_of(a), y = joints_of(b), v = values_of(a), w = values_of(b); alignas(32) u8 full[8]; memset(full, 255, 8); if (a.values_in) fetch(a.values_in, s.values * 4); if (b.values_in) fetch(b.values_in, s.values * 4);
    const bool weights = a.weights || b.weights, value_weights = a.value_weights || b.value_weights;
    for (u32 i = 0; i < s.joints; i += 8) {
        const u32 n = std::min(s.joints - i, 8u); const u8 *p = x.p + i * 48, *q = y.p + i * 48; alignas(32) u8 pt[384], qt[384]; float* const o = to.joint[i];
        if (n < 8) { memcpy(pt, p, n * 48); memset(pt + n * 48, 0, 384 - n * 48); memcpy(qt, q, n * 48); memset(qt + n * 48, 0, 384 - n * 48); p = pt; q = qt; } // nothing behind the last joint is read
        ahead(i * 48, 384, i * 48, 384); if (weights) { const Share h = share(a.weights ? a.weight + i : full, b.weights ? b.weight + i : full, al); eight<true>(o, p, x.order, q, y.order, h.t, &h); bytes_to(to.weight + i, h.weight); } else eight<false>(o, p, x.order, q, y.order, al, nullptr);
    }
    for (u32 i = 0; i < s.values; i += 8) {
        const u32 n = std::min((s.values + 3 & ~3u) - i, 8u); const __m256i some = FIRST[n]; const F8 p = _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_maskload_epi32((const int*)(v.p + i * 4), some), v.order)), q = _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_maskload_epi32((const int*)(w.p + i * 4), some), w.order)); F8 r;
        if (value_weights) { const Share h = share(a.value_weights ? a.value_weight + i : full, b.value_weights ? b.value_weight + i : full, al); r = _mm256_blendv_ps(_mm256_blendv_ps(between(p, q, h.t), p, h.only_a), q, h.only_b); bytes_to(to.value_weight + i, h.weight); } else r = between(p, q, al);
        _mm256_store_ps(to.value + i, clamped(r, s, i));
    }
    to.in = to.values_in = nullptr; to.weights = weights; to.value_weights = value_weights; to.moved |= (a.moved | b.moved) & 4;
}

void add(Pose& to, const Pose& a, const Pose& b, float alpha, u32 kind, const Skeleton& s) { // b on top of a; kind 1: taken off again; 2: in full, not only a part of it
    const bool minus = kind & 1, full = kind & 2, weights = a.weights || b.weights, value_weights = a.value_weights || b.value_weights; const From x = joints_of(a), y = joints_of(b), v = values_of(a), w = values_of(b); const F8 one = set(1), zero = _mm256_setzero_ps(), al = set(alpha), flip = set(minus ? -0.f : 0.f), side = set(minus ? -1.f : 1.f), most = set(3.40282347e+38f), endless = _mm256_castsi256_ps(_mm256_set1_epi32(0x7FFFFFFF)); // (a scale of 0, taken off: the fourth number of one, which nobody uses)
    struct Counts { F8 t, no_a, no_b; __m256i sum; }; auto counts = [&](const u8* wa, const u8* wb) { auto get = [](const u8* p) { return p ? _mm256_cvtepu8_epi32(_mm_loadl_epi64((const __m128i*)p)) : _mm256_set1_epi32(255); }; const __m256i p = get(wa), q = get(wb), none = _mm256_setzero_si256(), no = _mm256_cmpeq_epi32(p, none); Counts c;
        c.t = full ? one : _mm256_mul_ps(al, _mm256_mul_ps(_mm256_mul_ps(_mm256_cvtepi32_ps(q), set(1.f / 256)), set(1.00392163f))); c.no_a = _mm256_castsi256_ps(no); c.no_b = _mm256_castsi256_ps(_mm256_cmpeq_epi32(q, none)); c.sum = _mm256_min_epi32(_mm256_add_epi32(p, q), _mm256_set1_epi32(255)); if (!full) c.sum = _mm256_andnot_si256(no, c.sum); return c; };
    for (u32 i = 0; i < s.joints; i += 8) {
        const u32 n = std::min(s.joints - i, 8u); const u8 *p = x.p + i * 48, *q = y.p + i * 48; alignas(32) u8 pt[384], qt[384]; float* const o = to.joint[i]; if (n < 8) { memcpy(pt, p, n * 48); memset(pt + n * 48, 0, 384 - n * 48); memcpy(qt, q, n * 48); memset(qt + n * 48, 0, 384 - n * 48); p = pt; q = qt; }
        const Counts c = counts(a.weights ? a.weight + i : nullptr, b.weights ? b.weight + i : nullptr); const Four qa = rotations(p, x.order); Four qb = rotations(q, y.order); qb.x = _mm256_xor_ps(qb.x, flip); qb.y = _mm256_xor_ps(qb.y, flip); qb.z = _mm256_xor_ps(qb.z, flip); const Four &f = minus ? qa : qb, &g = minus ? qb : qa;
        const Four both{ _mm256_fnmadd_ps(f.y, g.z, _mm256_fmadd_ps(f.z, g.y, _mm256_fmadd_ps(f.w, g.x, _mm256_mul_ps(f.x, g.w)))), _mm256_fmadd_ps(f.x, g.z, _mm256_fmadd_ps(f.w, g.y, _mm256_fnmadd_ps(f.z, g.x, _mm256_mul_ps(f.y, g.w)))), _mm256_fmadd_ps(f.w, g.z, _mm256_fnmadd_ps(f.x, g.y, _mm256_fmadd_ps(f.y, g.x, _mm256_mul_ps(f.z, g.w)))), _mm256_fnmadd_ps(f.z, g.z, _mm256_fnmadd_ps(f.y, g.y, _mm256_fnmadd_ps(f.x, g.x, _mm256_mul_ps(f.w, g.w)))) };
        const Four m = between(qa, both, c.t); auto pick = [&](F8 r, F8 ra, F8 rb) { r = _mm256_blendv_ps(r, ra, c.no_b); return full ? _mm256_blendv_ps(r, rb, c.no_a) : r; }; const Four r{ pick(m.x, qa.x, qb.x), pick(m.y, qa.y, qb.y), pick(m.z, qa.z, qb.z), pick(m.w, qa.w, qb.w) };
        alignas(32) float ts[8], xs[8], ys[8]; _mm256_store_ps(ts, c.t); _mm256_store_ps(xs, c.no_a); _mm256_store_ps(ys, c.no_b); const F8 moves_ = _mm256_blend_ps(side, zero, 0x08);
        for (u32 k = 0; k < 8; k++) {
            const F8 ja = rest(p + k * 48, x.order), jb = rest(q + k * 48, y.order), rc = _mm256_div_ps(one, jb), size = minus ? _mm256_blendv_ps(most, _mm256_fmadd_ps(_mm256_fnmadd_ps(jb, rc, one), rc, rc), _mm256_cmp_ps(jb, zero, _CMP_NEQ_OQ)) : jb, alone = _mm256_blend_ps(_mm256_mul_ps(jb, moves_), size, 0xF0), sum = _mm256_blend_ps(_mm256_add_ps(alone, ja), _mm256_mul_ps(size, ja), 0xF0);
            F8 e = _mm256_blendv_ps(between(ja, sum, _mm256_broadcast_ss(ts + k)), ja, _mm256_broadcast_ss(ys + k)); if (full) e = _mm256_blendv_ps(e, alone, _mm256_broadcast_ss(xs + k)); if (minus) e = _mm256_or_ps(e, _mm256_and_ps(_mm256_cmp_ps(_mm256_andnot_ps(set(-0.f), e), most, _CMP_GE_OQ), endless)); _mm256_storeu_ps(o + k * 12 + 4, e);
        }
        rotations_to((u8*)o, r, SAME); if (weights) bytes_to(to.weight + i, c.sum);
    }
    for (u32 i = 0; i < s.values; i += 8) {
        const __m256i some = FIRST[std::min((s.values + 3 & ~3u) - i, 8u)]; const F8 p = _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_maskload_epi32((const int*)(v.p + i * 4), some), v.order)), q = _mm256_xor_ps(_mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_maskload_epi32((const int*)(w.p + i * 4), some), w.order)), flip);
        const Counts c = counts(a.value_weights ? a.value_weight + i : nullptr, b.value_weights ? b.value_weight + i : nullptr); F8 r = _mm256_blendv_ps(_mm256_fmadd_ps(q, c.t, p), p, c.no_b); if (full) r = _mm256_blendv_ps(r, q, c.no_a); _mm256_store_ps(to.value + i, clamped(r, s, i)); if (value_weights) bytes_to(to.value_weight + i, c.sum);
    }
    to.in = to.values_in = nullptr; to.weights = weights; to.value_weights = value_weights; to.moved |= (a.moved | b.moved) & 4;
}

// ---- back to memory
void joints_to(u8* out, const Pose& p, u32 n, bool still, const Ahead& ahead) { // rotations of length 1; still: without what the root has moved
    const From x = joints_of(p); const __m256i back = SWAP, copy = p.in ? SAME : SWAP;
    for (u32 i = 0; i < n; i += 8) {
        const u32 k = std::min(n - i, 8u); const u8* s = x.p + i * 48; u8* o = out + i * 48; alignas(32) u8 st[384], ot[384]; if (k < 8) { memcpy(st, s, k * 48); memset(st + k * 48, 0, 384 - k * 48); s = st; o = ot; }
        ahead(0, 0, i * 64, 512); const Four q = rotations(s, x.order); const F8 zz = _mm256_mul_ps(q.z, q.z), xx = _mm256_mul_ps(q.x, q.x), yy = _mm256_mul_ps(q.y, q.y), ww = _mm256_mul_ps(q.w, q.w); // x and z, y and w: the same sum, but rounded in another order
        const F8 a = _mm256_add_ps(_mm256_fmadd_ps(q.y, q.y, xx), _mm256_fmadd_ps(q.w, q.w, zz)), b = _mm256_add_ps(_mm256_fmadd_ps(q.z, q.z, yy), _mm256_fmadd_ps(q.x, q.x, ww)); auto length = [](F8 s) { const F8 r = rsqrt(s); return _mm256_fmadd_ps(_mm256_fnmadd_ps(r, _mm256_mul_ps(r, s), set(1.00000012f)), _mm256_mul_ps(r, set(.5f)), r); };
        const F8 u = length(a), v = length(b), zero = _mm256_setzero_ps(); auto plus = [&](F8 f) { return _mm256_add_ps(f, zero); }; // the SPU has no -0
        for (u32 j = 0; j < 8; j++) _mm256_storeu_si256((__m256i*)(o + j * 48 + 16), _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)(s + j * 48 + 16)), copy));
        rotations_to(o, { plus(_mm256_mul_ps(q.x, u)), plus(_mm256_mul_ps(q.y, v)), plus(_mm256_mul_ps(q.z, u)), plus(_mm256_mul_ps(q.w, v)) }, back); if (k < 8) memcpy(out + i * 48, ot, k * 48);
    }
    if (still && n) { memset(out, 0, 32); out[12] = 0x3F; out[13] = 0x80; }
}
void values_to(u8* out, const Pose& p, u32 n, const u8* behind) { // whole vectors; behind: what is in the last one after the last value
    const From x = values_of(p); const u32 whole = n & ~3u; if (p.values_in) memcpy(out, x.p, n * 4); else { u32 i = 0; for (; i + 8 <= n; i += 8) _mm256_storeu_si256((__m256i*)(out + i * 4), _mm256_shuffle_epi8(_mm256_load_si256((const __m256i*)(x.p + i * 4)), SWAP)); for (; i < n; i++) { u32 v; memcpy(&v, x.p + i * 4, 4); v = _byteswap_ulong(v); memcpy(out + i * 4, &v, 4); } }
    if (n & 3) memcpy(out + n * 4, behind + (n - whole) * 4, (4 - (n & 3)) * 4);
}

// ---- where the joints are, and their matrices
struct Joint { F4 q, t, s; };
struct Columns { Four x, y, z; }; // of eight matrices; the fourth column is the place
F4 set4(float f) { return _mm_set1_ps(f); }
struct Order { // The skeleton names its joints by fours, parents first. Here they are done by eights, as many at a time as have their parents: what a joint gets does not depend on who is done with it. Made once for a skeleton.
    std::vector<u8> links; u32 n = 0; struct alignas(32) Eight { u32 bare[8]; u16 joint[8], parent[8]; u32 count; }; std::vector<Eight> eights; // bare: without the parent's scale; count: how many are different ones; parent JOINTS: the figure itself
    void make(const Skeleton& s) {
        const u32 size = s.sets * 16; links.assign(s.links(), s.links() + size); eights.clear(); struct One { u32 joint, parent, bare, deep; bool done; }; std::vector<One> all; std::vector<int> at(JOINTS + 1, -1);
        for (u32 i = 0; i < s.sets * 4; i++) { const u32 j = be16(links.data() + i * 4), q = be16(links.data() + i * 4 + 2), p = q & 0x7FFF; if (j >= JOINTS || at[j] >= 0) continue; at[j] = (int)all.size(); all.push_back({ j, p > 0x3FFF ? JOINTS : std::min(p, JOINTS - 1), q >> 15 ? ~0u : 0u, 1, false }); }
        for (u32 i = (u32)all.size(); i--;) if (const int p = at[all[i].parent]; p >= 0 && p < (int)i) all[p].deep = std::max(all[p].deep, all[i].deep + 1); // how many come after it, one from another: the longest first
        for (u32 left = (u32)all.size(); left;) {
            u32 pick[8], n = 0; std::vector<u32> can; for (u32 i = 0; i < all.size(); i++) if (!all[i].done) { const int p = at[all[i].parent]; if (p < 0 || p >= (int)i || all[p].done) can.push_back(i); } std::stable_sort(can.begin(), can.end(), [&](u32 a, u32 b) { return all[a].deep > all[b].deep; });
            for (u32 i : can) if (n < 8) pick[n++] = i; Eight e; e.count = n; for (u32 i = 0; i < 8; i++) { const One& o = all[pick[i < n ? i : 0]]; e.joint[i] = (u16)o.joint; e.parent[i] = (u16)o.parent; e.bare[i] = o.bare; } for (u32 i = 0; i < n; i++) all[pick[i]].done = true; left -= n; eights.push_back(e);
        }
        n = (u32)eights.size();
    }
    static const Order& get(const Skeleton& s) { static thread_local Order* kept; if (!kept) kept = new Order[16]; const u32 size = s.sets * 16; u64 h = size; for (u32 i = 0; i < size; i += 32) { u64 v; memcpy(&v, s.links() + i, 8); h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
        Order& o = kept[h >> 60]; if (o.links.size() != size || memcmp(o.links.data(), s.links(), size)) o.make(s); return o; } // (figures of one build share it)
};
struct World { // of a pose, in the figure's place: joints one by one, matrices by eights in the order above
    alignas(32) float joint[JOINTS + 1][12]; Columns m[JOINTS]; const Order* order; const Pose* of; bool still; // still: without what the root has moved
};
Columns columns(const Four& q, const Four& s) {
    const F8 two = set(2), half = set(.5f), zero = _mm256_setzero_ps(), sx = _mm256_mul_ps(s.x, two), sy = _mm256_mul_ps(s.y, two), sz = _mm256_mul_ps(s.z, two), xy = _mm256_mul_ps(q.x, q.y), xz = _mm256_mul_ps(q.x, q.z), yz = _mm256_mul_ps(q.y, q.z), hx = _mm256_fnmadd_ps(q.x, q.x, half);
    auto plus = [&](F8 a, F8 b) { return _mm256_fmadd_ps(a, b, zero); }; // the SPU has no -0
    return { { plus(_mm256_fnmadd_ps(q.z, q.z, _mm256_fnmadd_ps(q.y, q.y, half)), sx), plus(_mm256_fmadd_ps(q.w, q.z, xy), sx), plus(_mm256_fnmadd_ps(q.w, q.y, xz), sx), zero },
             { plus(_mm256_fnmadd_ps(q.w, q.z, xy), sy), plus(_mm256_fnmadd_ps(q.z, q.z, hx), sy), plus(_mm256_fmadd_ps(q.w, q.x, yz), sy), zero },
             { plus(_mm256_fmadd_ps(q.w, q.y, xz), sz), plus(_mm256_fnmadd_ps(q.w, q.x, yz), sz), plus(_mm256_fnmadd_ps(q.y, q.y, hx), sz), zero } };
}
Four gathered(const float (*from)[12], const u16* at, u32 what) { auto two = [&](u32 i) { return _mm256_insertf128_ps(_mm256_castps128_ps256(_mm_load_ps(from[at[i]] + what)), _mm_load_ps(from[at[i + 4]] + what), 1); }; Four r{ two(0), two(1), two(2), two(3) }; turn(r); return r; }
void scattered(float (*to)[12], const u16* at, u32 what, Four v) { turn(v); const F8* q = &v.x; for (u32 i = 0; i < 4; i++) { _mm_store_ps(to[at[i]] + what, _mm256_castps256_ps128(q[i])); _mm_store_ps(to[at[i + 4]] + what, _mm256_extractf128_ps(q[i], 1)); } }
void place(World& to, const Pose& p, const Joint& figure, const Skeleton& s) {
    float (*world)[12] = to.joint; _mm_store_ps(world[JOINTS], figure.q); _mm_store_ps(world[JOINTS] + 4, figure.t); _mm_store_ps(world[JOINTS] + 8, figure.s); const Order& order = Order::get(s); to.order = &order; const F8 one = set(1), two = set(2), half = set(.5f), zero = _mm256_setzero_ps();
    for (u32 k = 0; k < order.n; k++) {
        const Order::Eight& e = order.eights[k]; const Four a = gathered(world, e.parent, 0), at = gathered(world, e.parent, 4), as = gathered(world, e.parent, 8), l = gathered(p.joint, e.joint, 0), lt = gathered(p.joint, e.joint, 4), ls = gathered(p.joint, e.joint, 8);
        const F8 x = _mm256_fnmadd_ps(a.z, l.y, _mm256_fmadd_ps(a.y, l.z, _mm256_fmadd_ps(a.x, l.w, _mm256_mul_ps(a.w, l.x)))), w = _mm256_fnmadd_ps(a.z, l.z, _mm256_fnmadd_ps(a.y, l.y, _mm256_fnmadd_ps(a.x, l.x, _mm256_mul_ps(a.w, l.w))));
        const F8 z = _mm256_fmadd_ps(a.z, l.w, _mm256_fnmadd_ps(a.y, l.x, _mm256_fmadd_ps(a.x, l.y, _mm256_mul_ps(a.w, l.z)))), y = _mm256_fmadd_ps(a.z, l.x, _mm256_fmadd_ps(a.y, l.w, _mm256_fnmadd_ps(a.x, l.z, _mm256_mul_ps(a.w, l.y))));
        const F8 d = _mm256_fmadd_ps(w, w, _mm256_fmadd_ps(z, z, _mm256_fmadd_ps(y, y, _mm256_mul_ps(x, x)))), r = _mm256_div_ps(one, _mm256_sqrt_ps(d)), u = _mm256_fmadd_ps(_mm256_mul_ps(r, half), _mm256_fnmadd_ps(_mm256_mul_ps(d, r), r, one), r);
        const F8 ty = _mm256_mul_ps(lt.y, as.y), tz = _mm256_mul_ps(lt.z, as.z), tx = _mm256_mul_ps(lt.x, as.x);
        const F8 cx = _mm256_fmadd_ps(a.w, tx, _mm256_fnmadd_ps(a.z, ty, _mm256_mul_ps(a.y, tz))), cy = _mm256_fmadd_ps(a.w, ty, _mm256_fnmadd_ps(a.x, tz, _mm256_mul_ps(a.z, tx))), cz = _mm256_fmadd_ps(a.w, tz, _mm256_fnmadd_ps(a.y, tx, _mm256_mul_ps(a.x, ty)));
        const Four q{ _mm256_mul_ps(x, u), _mm256_mul_ps(y, u), _mm256_mul_ps(z, u), _mm256_mul_ps(w, u) }; auto moved = [&](F8 v, F8 t, F8 o) { return _mm256_add_ps(_mm256_add_ps(_mm256_fmadd_ps(two, v, t), o), zero); };
        const Four t{ moved(_mm256_fnmadd_ps(a.z, cy, _mm256_mul_ps(a.y, cz)), tx, at.x), moved(_mm256_fnmadd_ps(a.x, cz, _mm256_mul_ps(a.z, cx)), ty, at.y), moved(_mm256_fnmadd_ps(a.y, cx, _mm256_mul_ps(a.x, cy)), tz, at.z), one };
        const F8 bare = _mm256_load_ps((const float*)e.bare); auto scale = [&](F8 mine, F8 its) { return _mm256_mul_ps(mine, _mm256_blendv_ps(its, one, bare)); }; const Four c{ scale(ls.x, as.x), scale(ls.y, as.y), scale(ls.z, as.z), one };
        scattered(world, e.joint, 0, q); scattered(world, e.joint, 4, t); scattered(world, e.joint, 8, c); to.m[k] = columns(q, c);
    }
}
void put4(u8* o, F4 v) { _mm_storeu_si128((__m128i*)o, _mm_shuffle_epi8(_mm_castps_si128(v), _mm256_castsi256_si128(SWAP))); }
void matrices_to(u8* out, const World& w, u32 n) {
    for (u32 k = 0; k < w.order->n; k++) {
        const Order::Eight& e = w.order->eights[k]; Columns c = w.m[k]; turn(c.x); turn(c.y); turn(c.z); const Four* a = &c.x;
        for (u32 i = 0; i < e.count; i++) if (e.joint[i] < n) put4(out + e.joint[i] * 64 + 48, _mm_load_ps(w.joint[e.joint[i]] + 4));
        for (u32 r = 0; r < 3; r++) { const F8* q = &a[r].x; for (u32 i = 0; i < 4; i++) { const __m256i v = _mm256_shuffle_epi8(_mm256_castps_si256(q[i]), SWAP); if (e.joint[i] < n) _mm_storeu_si128((__m128i*)(out + e.joint[i] * 64 + r * 16), _mm256_castsi256_si128(v)); if (e.joint[i + 4] < n) _mm_storeu_si128((__m128i*)(out + e.joint[i + 4] * 64 + r * 16), _mm256_extracti128_si256(v, 1)); } }
    }
}
void matrix_of(F4* m, const float* j) { auto all = [&](u32 o) { return Four{ set(j[o]), set(j[o + 1]), set(j[o + 2]), set(j[o + 3]) }; }; Columns c = columns(all(0), all(8)); turn(c.x); turn(c.y); turn(c.z); m[0] = _mm256_castps256_ps128(c.x.x); m[1] = _mm256_castps256_ps128(c.y.x); m[2] = _mm256_castps256_ps128(c.z.x); m[3] = _mm_blend_ps(_mm_load_ps(j + 4), set4(1), 8); }
void bounds_to(u8* out, const World& w, const u8* boxes, u32 n) { // the smallest box around the boxes of all joints (24 bytes each: least, most; least over most, or the same: none)
    F8 least[3], most[3]; for (u32 i = 0; i < 3; i++) { least[i] = _mm256_castsi256_ps(_mm256_set1_epi32(0x7F7FFFFE)); most[i] = _mm256_castsi256_ps(_mm256_set1_epi32((int)0xFF7FFFFE)); }
    for (u32 k = 0; k < w.order->n; k++) {
        const Order::Eight& e = w.order->eights[k]; alignas(32) u32 some[8]; F4 l[8], h[8]; for (u32 i = 0; i < 8; i++) { const u32 j = e.joint[i]; some[i] = j < n ? ~0u : 0; const u8* b = boxes + std::min(j, n - 1) * 24; l[i] = _mm_loadu_ps((const float*)b); h[i] = _mm_loadu_ps((const float*)(b + 8)); }
        auto two = [](const F4* v, u32 i) { return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_castps_si256(_mm256_insertf128_ps(_mm256_castps128_ps256(v[i]), v[i + 4], 1)), SWAP)); }; Four lo{ two(l, 0), two(l, 1), two(l, 2), two(l, 3) }, hi{ two(h, 0), two(h, 1), two(h, 2), two(h, 3) }; turn(lo); turn(hi); hi = { hi.y, hi.z, hi.w, hi.x }; // (read from 8 bytes further on: least.z, most)
        const Four at = gathered(w.joint, e.joint, 4); const F8 *t = &at.x, over = _mm256_or_ps(_mm256_or_ps(more(lo.x, hi.x), more(lo.y, hi.y)), more(lo.z, hi.z)); auto same_ = [](F8 a, F8 b) { return _mm256_cmp_ps(a, b, _CMP_EQ_OQ); }; const F8 same = _mm256_and_ps(_mm256_and_ps(same_(lo.x, hi.x), same_(lo.y, hi.y)), same_(lo.z, hi.z)), use = _mm256_andnot_ps(_mm256_or_ps(over, same), _mm256_load_ps((const float*)some));
        const Columns& c = w.m[k]; const F8 *x = &c.x.x, *y = &c.y.x, *z = &c.z.x;
        for (u32 i = 0; i < 3; i++) {
            const F8 a = _mm256_mul_ps(x[i], lo.x), b = _mm256_mul_ps(x[i], hi.x), d = _mm256_mul_ps(y[i], lo.y), f = _mm256_mul_ps(y[i], hi.y), g = _mm256_mul_ps(z[i], lo.z), q = _mm256_mul_ps(z[i], hi.z), near_ = _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(_mm256_min_ps(a, b), _mm256_min_ps(d, f)), _mm256_min_ps(g, q)), t[i]), far_ = _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(_mm256_max_ps(a, b), _mm256_max_ps(d, f)), _mm256_max_ps(g, q)), t[i]);
            least[i] = _mm256_min_ps(least[i], _mm256_blendv_ps(least[i], near_, use)); most[i] = _mm256_max_ps(most[i], _mm256_blendv_ps(most[i], far_, use));
        }
    }
    auto one = [](F8 v8, bool up) { auto m = [&](F4 x, F4 y) { return up ? _mm_max_ps(x, y) : _mm_min_ps(x, y); }; const F4 v = m(_mm256_castps256_ps128(v8), _mm256_extractf128_ps(v8, 1)), b = m(v, _mm_movehl_ps(v, v)); return _mm_cvtss_f32(_mm_add_ss(m(b, _mm_permute_ps(b, 0x55)), _mm_setzero_ps())); };
    put4(out, _mm_setr_ps(one(least[0], false), one(least[1], false), one(least[2], false), one(most[0], true))); put4(out + 16, _mm_setr_ps(one(most[1], true), one(most[2], true), 0, 0));
}

// a * b + c and c - a * b, rounded once
float with(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
float less(float a, float b, float c) { return __builtin_fmaf(-a, b, c); }
float root_of(float v) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v))); }
Joint joint_of(const F4* c) { // a matrix as a joint
    float m[3][3], size[3];
    for (u32 i = 0; i < 3; i++) {
        alignas(16) float v[4]; _mm_store_ps(v, c[i]); const float d = v[0] * v[0] + v[1] * v[1] + v[2] * v[2], r = d > 0 ? 1 / root_of(d) : 0, u = with(less(d, r * r, 1), r * .5f, r);
        m[i][0] = v[0] * u; m[i][1] = v[1] * u; m[i][2] = v[2] * u; size[i] = d > 1.17549435e-38f ? u * d : 0;
    }
    auto cross = [](float* o, const float* a, const float* b) { const float x = less(a[2], b[1], a[1] * b[2]), y = less(a[0], b[2], a[2] * b[0]), z = less(a[1], b[0], a[0] * b[1]); o[0] = x; o[1] = y; o[2] = z; }; cross(m[2], m[0], m[1]); cross(m[1], m[2], m[0]);
    const float sum = m[0][0] + m[1][1] + m[2][2]; u32 i = 3; float d = sum + 1; if (!(sum > 0)) { i = m[1][1] > m[0][0]; if (m[2][2] > m[i][i]) i = 2; d = m[i][i] - (m[(i + 1) % 3][(i + 1) % 3] + m[(i + 2) % 3][(i + 2) % 3]) + 1; }
    const float r = d != 0 ? 1 / root_of(__builtin_fabsf(d)) : 0, a = r * d, l = with(less(r, a, 1.00000012f), a * .5f, a), o = l != 0 ? 1 / l : 0, h = .5f * o, k = l != 0 ? with(less(h, l, .5f), o, h) : l; float q[4];
    if (i == 3) { q[0] = (m[1][2] - m[2][1]) * k; q[1] = (m[2][0] - m[0][2]) * k; q[2] = (m[0][1] - m[1][0]) * k; q[3] = l * .5f; }
    else { const u32 j = (i + 1) % 3, n = (i + 2) % 3; q[i] = l * .5f; q[j] = (m[i][j] + m[j][i]) * k; q[n] = (m[i][n] + m[n][i]) * k; q[3] = (m[j][n] - m[n][j]) * k; }
    return { _mm_loadu_ps(q), c[3], _mm_setr_ps(size[0], size[1], size[2], 1) };
}
void matrix_from(F4* m, const u8* p) { for (u32 i = 0; i < 4; i++) m[i] = native::Call::quad(p + i * 16); }
void into(float* m, const Joint& j) { const F4 zero = _mm_setzero_ps(); _mm_store_ps(m, _mm_add_ps(j.q, zero)); _mm_store_ps(m + 4, j.t); _mm_store_ps(m + 8, j.s); }
void seen_from(F4* m, const F4* p) { // the matrix m, from where p is (p only turns and moves)
    F4 r[3] = { p[0], p[1], p[2] }, w = _mm_setzero_ps(); _MM_TRANSPOSE4_PS(r[0], r[1], r[2], w); const F4 xyz = _mm_castsi128_ps(_mm_setr_epi32(-1, -1, -1, 0)); for (F4& v : r) v = _mm_and_ps(v, xyz);
    auto turned = [&](F4 v) { return _mm_fmadd_ps(r[2], _mm_permute_ps(v, 0xAA), _mm_fmadd_ps(r[1], _mm_permute_ps(v, 0x55), _mm_mul_ps(r[0], _mm_permute_ps(v, 0)))); };
    const F4 moved = _mm_add_ps(turned(m[3]), turned(_mm_xor_ps(p[3], set4(-0.f)))); for (u32 i = 0; i < 3; i++) m[i] = turned(m[i]); m[3] = _mm_blend_ps(moved, set4(1), 8);
}

// ---- clips
// A clip: +0 its mark, +8 pictures a second, +12 how many parts it has, +16 how many channels: rotations, places, scales, values that stay, then those that move; +28 how many bytes of weights and +30 where, +34 the parts (size, where), +38 the first
// picture of each part and how many come after it, +50 how numbers are packed; +60 the joints of the channels, for each kind. Where: from the place that says it, but for the weights and the parts: from the start of the clip.
// A number has a sign or not, 0 to 15 bits of exponent, 0 to 31 of mantissa; no exponent: a whole number, of the largest one that fits. A rotation: three of its four, and which one is left out. All that stays is packed in one way for each kind;
// each channel that moves has its own.
// A part: the sizes of what follows; every channel at the first picture; for each channel a bit for each further picture, whether there is something new; the new ones; the first picture of the next part.
constexpr u32 MARK = 0x45413032; // EA02
struct Clip { const u8* p; u32 count(u32 k) const { return be16(p + 0x16 + k * 2); } const u8* at(u32 o) const { return p + o + be32(p + o); } };
const struct Scales { float s[32]; Scales() { const u32 was = _mm_getcsr(); _mm_setcsr(kz::kSpuMxcsr); s[0] = 0; for (u32 m = 1; m < 32; m++) { volatile float d = (float)((1u << m) - 1), one = 1; const float r = one / d; s[m] = with(less(d, r, one), r, r); } _mm_setcsr(was); } } scales; // 1 / the largest
struct Packing { __m256i sign, exponent, mantissa, bits; F8 scale; // of one number each, eight of them
    static Packing of(__m256i spec, u32 place) { // place: 0, 10, 20
        const __m256i v = _mm256_sll_epi32(spec, _mm_cvtsi32_si128((int)place)); Packing p; p.sign = _mm256_srli_epi32(v, 31); p.exponent = _mm256_and_si256(_mm256_srli_epi32(v, 27), _mm256_set1_epi32(15)); p.mantissa = _mm256_and_si256(_mm256_srli_epi32(v, 22), _mm256_set1_epi32(31)); p.bits = _mm256_add_epi32(_mm256_add_epi32(p.sign, p.exponent), p.mantissa);
        alignas(32) u32 m[8]; alignas(32) float s[8]; _mm256_store_si256((__m256i*)m, p.mantissa); for (u32 i = 0; i < 8; i++) s[i] = scales.s[m[i]]; p.scale = _mm256_load_ps(s); return p;
    }
    F8 read(__m256i top) const { // the number is at the upper end
        const __m256i c31 = _mm256_set1_epi32(31), c32 = _mm256_set1_epi32(32), one = _mm256_set1_epi32(1), none = _mm256_setzero_si256(), minus = _mm256_cmpgt_epi32(sign, none), whole = _mm256_cmpeq_epi32(exponent, none);
        const F8 a = _mm256_mul_ps(_mm256_cvtepi32_ps(_mm256_blendv_epi8(_mm256_srlv_epi32(top, _mm256_sub_epi32(c32, mantissa)), _mm256_srav_epi32(top, _mm256_sub_epi32(c31, mantissa)), minus)), scale); if (_mm256_movemask_epi8(whole) == -1) return a;
        const __m256i after = _mm256_sllv_epi32(top, sign), e = _mm256_srlv_epi32(after, _mm256_sub_epi32(c32, exponent)), m = _mm256_srlv_epi32(_mm256_sllv_epi32(after, exponent), _mm256_sub_epi32(c32, mantissa)), bias = _mm256_sub_epi32(_mm256_set1_epi32(128), _mm256_sllv_epi32(one, _mm256_sub_epi32(exponent, one)));
        const __m256i b = _mm256_or_si256(_mm256_or_si256(_mm256_and_si256(_mm256_slli_epi32(_mm256_srli_epi32(top, 31), 31), minus), _mm256_slli_epi32(_mm256_add_epi32(e, bias), 23)), _mm256_sllv_epi32(m, _mm256_sub_epi32(_mm256_set1_epi32(23), mantissa)));
        return _mm256_blendv_ps(_mm256_castsi256_ps(b), a, _mm256_castsi256_ps(whole));
    }
};
struct Bits { const u8 *p, *end; u64 at; // numbers one after another; behind the end is nothing that may be read
    u64 top64(u64 more) const { const u64 b = at + more; const u8* q = p + (b >> 3); u64 v; if (q + 8 <= end) [[likely]] { memcpy(&v, q, 8); v = _byteswap_uint64(v); } else if (q < end) { memcpy(&v, end - 8, 8); v = _byteswap_uint64(v) << (q + 8 - end) * 8; } else v = 0; return v << (b & 7); } // 57 bits of it hold
    u32 top(u64 more) const { return (u32)(top64(more) >> 32); }
};
struct Three { Packing a, b, c; __m256i left_out, second, third, all; static Three of(__m256i spec) { Three t{ Packing::of(spec, 0), Packing::of(spec, 10), Packing::of(spec, 20) }; t.left_out = _mm256_and_si256(spec, _mm256_set1_epi32(3)); t.second = t.a.bits; t.third = _mm256_add_epi32(t.a.bits, t.b.bits); t.all = _mm256_add_epi32(t.third, t.c.bits); return t; } };
Four complete(F8 a, F8 b, F8 c, __m256i left_out) { // the one that was left out makes the length 1
    const F8 one = set(1), zero = _mm256_setzero_ps(), d = _mm256_fnmadd_ps(c, c, _mm256_fnmadd_ps(b, b, _mm256_fnmadd_ps(a, a, one))), some = more(d, zero), e = _mm256_blendv_ps(one, d, some), r = _mm256_div_ps(one, _mm256_sqrt_ps(e)), w = _mm256_and_ps(some, _mm256_mul_ps(_mm256_fmadd_ps(_mm256_mul_ps(r, set(.5f)), _mm256_fnmadd_ps(_mm256_mul_ps(e, r), r, one), r), e));
    auto over = [&](int k) { return _mm256_castsi256_ps(_mm256_cmpgt_epi32(left_out, _mm256_set1_epi32(k))); }; const F8 m0 = over(0), m1 = over(1), m2 = over(2), x = _mm256_blendv_ps(w, a, m0), k0 = _mm256_blendv_ps(a, w, m0), y = _mm256_blendv_ps(k0, b, m1), k1 = _mm256_blendv_ps(b, k0, m1); return { x, y, _mm256_blendv_ps(k1, c, m2), _mm256_blendv_ps(c, k1, m2) };
}
void four_to(float (*joint)[12], u32 what, const u8* names, u32 n, Four v) { // what: 0 the rotation, 4 the place, 8 the scale
    turn(v); const F8* q = &v.x; for (u32 i = 0; i < n; i++) { const u32 j = be16(names + i * 2); if (j < JOINTS) _mm_store_ps(joint[j] + what, i < 4 ? _mm256_castps256_ps128(q[i]) : _mm256_extractf128_ps(q[i - 4], 1)); }
}
void stays(float (*joint)[12], u32 what, const u8* names, u32 n, const u8* data, const u8* end, u32 spec) {
    if (!n) return; const Three t = Three::of(_mm256_set1_epi32((int)spec)); const u32 b = (u32)_mm256_extract_epi32(t.second, 0), c = (u32)_mm256_extract_epi32(t.third, 0), all = (u32)_mm256_extract_epi32(t.all, 0); Bits at{ data, end, 0 };
    for (u32 i = 0; i < n; i += 8, names += 16) { const u32 k = std::min(n - i, 8u); alignas(32) u32 v[3][8] = {}; for (u32 j = 0; j < k; j++, at.at += all) { v[0][j] = at.top(0); v[1][j] = at.top(b); v[2][j] = at.top(c); } auto g = [&](u32 r) { return _mm256_load_si256((const __m256i*)v[r]); }; four_to(joint, what, names, k, complete(t.a.read(g(0)), t.b.read(g(1)), t.c.read(g(2)), t.left_out)); }
}
void stays(float* value, const u8* names, u32 n, const u8* data, const u8* end, u32 spec) {
    if (!n) return; const Packing p = Packing::of(_mm256_set1_epi32((int)spec), 0); const u32 all = (u32)_mm256_extract_epi32(p.bits, 0); Bits at{ data, end, 0 };
    for (u32 i = 0; i < n; i += 8, names += 16) { const u32 k = std::min(n - i, 8u); alignas(32) u32 v[8] = {}; for (u32 j = 0; j < k; j++, at.at += all) v[j] = at.top(0); alignas(32) float f[8]; _mm256_store_ps(f, p.read(_mm256_load_si256((const __m256i*)v))); for (u32 j = 0; j < k; j++) { const u32 t = be16(names + j * 2); if (t < VALUES) value[t] = f[j]; } }
}
struct When { u32 pictures, now; float part; Bits news; // the bits of the channels; pictures: after the first one of this part
    Bits first, further, next; // where the numbers are: of the first picture, those after it, of the next part's first one
    struct Keys { alignas(32) float t[8]; alignas(32) u32 a[3][8], b[3][8]; };
    void find(Keys& k, u32 n, const u32* all, const u32* second, const u32* third) { // the pictures before and after now, for n channels
        alignas(32) int since[8] = {}, until[8] = {}; memset(k.a, 0, sizeof k.a); memset(k.b, 0, sizeof k.b);
        auto low = [](u64 v, u32 n) { return n >= 64 ? v : n ? v & ~0ull << (64 - n) : 0; }; // its first n
        for (u32 i = 0; i < n; i++, news.at += pictures) {
            u64 h, l = 0; if (pictures <= 56) h = low(news.top64(0), pictures); else { h = (news.top64(0) & ~255ull) | news.top64(56) >> 56; if (pictures > 64) l = low((news.top64(64) & ~255ull) | news.top64(120) >> 56, pictures - 64); else h = low(h, pictures); }
            const u64 hb = low(h, now), lb = now > 64 ? low(l, now - 64) : 0, ha = h & ~hb, la = l & ~lb; const u32 before = (u32)(_mm_popcnt_u64(hb) + _mm_popcnt_u64(lb)), total = (u32)(_mm_popcnt_u64(h) + _mm_popcnt_u64(l));
            const u32 last = lb ? 128 - (u32)_tzcnt_u64(lb) : hb ? 64 - (u32)_tzcnt_u64(hb) : 0, coming = ha ? (u32)_lzcnt_u64(ha) : la ? 64 + (u32)_lzcnt_u64(la) : pictures; since[i] = (int)(now - last); until[i] = (int)(coming + 1 - now);
            Bits a = first, b = next; if (before) { a = further; a.at += (before - 1) * all[i]; } if (before != total) { b = further; b.at += before * all[i]; } first.at += all[i]; next.at += all[i]; further.at += total * all[i];
            k.a[0][i] = a.top(0); k.b[0][i] = b.top(0); if (second) { k.a[1][i] = a.top(second[i]); k.a[2][i] = a.top(third[i]); k.b[1][i] = b.top(second[i]); k.b[2][i] = b.top(third[i]); }
        }
        for (u32 i = n; i < 8; i++) until[i] = 1;
        const F8 s = _mm256_cvtepi32_ps(_mm256_load_si256((const __m256i*)since)), u = _mm256_cvtepi32_ps(_mm256_load_si256((const __m256i*)until)), d = _mm256_add_ps(s, u), one = set(1), r = _mm256_div_ps(one, d); _mm256_store_ps(k.t, _mm256_mul_ps(_mm256_add_ps(set(part), s), _mm256_fmadd_ps(_mm256_fnmadd_ps(d, r, one), r, r)));
    }
};
__m256i specs(const u8* p, u32 n) { return _mm256_shuffle_epi8(_mm256_maskload_epi32((const int*)p, FIRST[n]), SWAP); }
__m256i keys(const u32* v) { return _mm256_load_si256((const __m256i*)v); }
void moves(float (*joint)[12], u32 what, const u8* names, u32 n, const u8* spec, When w) {
    for (u32 i = 0; i < n; i += 8, names += 16, spec += 32) {
        const u32 k = std::min(n - i, 8u); const Three t = Three::of(specs(spec, k)); alignas(32) u32 all[8], b[8], c[8]; _mm256_store_si256((__m256i*)all, t.all); _mm256_store_si256((__m256i*)b, t.second); _mm256_store_si256((__m256i*)c, t.third);
        When::Keys q; w.find(q, k, all, b, c); const F8 a0 = t.a.read(keys(q.a[0])), a1 = t.b.read(keys(q.a[1])), a2 = t.c.read(keys(q.a[2])), b0 = t.a.read(keys(q.b[0])), b1 = t.b.read(keys(q.b[1])), b2 = t.c.read(keys(q.b[2])), s = _mm256_load_ps(q.t);
        four_to(joint, what, names, k, what ? Four{ between(a0, b0, s), between(a1, b1, s), between(a2, b2, s), set(1) } : between(complete(a0, a1, a2, t.left_out), complete(b0, b1, b2, t.left_out), s));
    }
}
void moves(float* value, const u8* names, u32 n, const u8* spec, When w) {
    for (u32 i = 0; i < n; i += 8, names += 16, spec += 32) {
        const u32 k = std::min(n - i, 8u); const Packing p = Packing::of(specs(spec, k), 0); alignas(32) u32 all[8]; _mm256_store_si256((__m256i*)all, p.bits); When::Keys q; w.find(q, k, all, nullptr, nullptr);
        alignas(32) float f[8]; _mm256_store_ps(f, between(p.read(keys(q.a[0])), p.read(keys(q.b[0])), _mm256_load_ps(q.t))); for (u32 j = 0; j < k; j++) { const u32 v = be16(names + j * 2); if (v < VALUES) value[v] = f[j]; }
    }
}
bool plays(const u8* p, u32 size) { // a clip as it is known here
    if (size < 0x60 || be32(p) != MARK || !be32(p + 0x50) || !be32(p + 0x34) || !be32(p + 0x38) || !be16(p + 0x12)) return false; const Clip c{ p }; if (c.count(2) || c.count(6)) return false; // (scales: none was ever seen)
    return !be32(p + 0x28) || (!be32(p + 0x2C) && be32(p + 0x30));
}
u32 part_at(const Clip& c, float seconds, float& past) { // which part the time is in; past: how many pictures from the start
    const float t = seconds * bef(c.p + 8); past = t > 0 ? t : 0; const u32 picture = (u32)_mm_cvttss_si64(_mm_set_ss(past)) & 0xFFFF; const u8* starts = c.at(0x38); u32 part = 0, end = be16(c.p + 0x12) - 1;
    while (end > part + 1) { const u32 m = (part + end) >> 1; if (be16(starts + m * 4) > picture) end = m; else part = m; } return part;
}
void play(Pose& to, const u8* args, const Skeleton& s) { // the pose of a clip at a time
    const Clip c{ g_mem + be32(args) }; const u8* p = c.p; const u32 size = be16(args + 4); float past; const u32 part = part_at(c, bef(args + 8), past); const u8* starts = c.at(0x38);
    const float in = past - (float)be16(starts + part * 4); u32 now = in > 0 ? (u32)_mm_cvttss_si64(_mm_set_ss(in)) : 0; float rest = in - (float)now; const u32 pictures = be16(starts + part * 4 + 2); if (now > pictures) { now = pictures; rest = 1; }
    { const u8* b = s.p + 20 + be32(s.p + 20); const u32 n = s.joints * 48; for (u32 i = 0; i < n; i += 16) _mm_store_si128((__m128i*)((u8*)to.joint + i), _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)(b + i)), _mm256_castsi256_si128(SWAP))); memset(to.value, 0, (s.values + 3 & ~3u) * 4); } // as the skeleton stands
    u32 n[8]; for (u32 k = 0; k < 8; k++) n[k] = c.count(k); const u8* names[8]; { const u8* q = p + 0x60; for (u32 k = 0; k < 8; k++) { names[k] = q; q += (k ? n[k] + 3 & ~3u : n[k] + 7 & ~7u) * 2; } }
    const u8 *how = c.at(0x50), *each[4]; { const u8* q = how + 16; for (u32 k = 0; k < 4; k++) { each[k] = q; q += n[4 + k] * 4; } }
    for (u32 k = 0; k < 3; k++) stays(to.joint, k * 4, names[k], n[k], c.at(0x3C + k * 4), p + size, be32(how + k * 4)); stays(to.value, names[3], n[3], c.at(0x48), p + size, be32(how + 12));
    const u32 channels = n[4] + n[5] + n[6] + n[7]; if (channels) {
        const u8 *where = c.at(0x34) + part * 8, *f = p + be32(where + 4), *end = f + (be32(where) & 0x7FFF); auto up = [](const u8* q, u32 a) { return g_mem + ((u32)(q - g_mem) + a - 1 & ~(a - 1)); }; const u8 *first[4], *further[4], *next[4]; first[0] = f + 16; for (u32 k = 0; k < 3; k++) first[k + 1] = first[k] + be16(f + k * 2);
        const u8* news = first[3] + be16(f + 6); further[0] = news + (((u64)channels * pictures + 7) / 8); further[1] = further[0] + be16(f + 8); further[2] = further[1] + be16(f + 10); further[3] = up(further[2] + be16(f + 12), 4);
        const u8* e = up(further[3] + be16(f + 14), 16); next[0] = e + 16; for (u32 k = 0; k < 3; k++) next[k + 1] = next[k] + be16(e + k * 2);
        u64 bit = 0; for (u32 k = 0; k < 4; k++) { const When w{ pictures, now, rest, { news, end, bit }, { first[k], end, 0 }, { further[k], end, 0 }, { next[k], end, 0 } }; if (k < 3) moves(to.joint, k * 4, names[4 + k], n[4 + k], each[k], w); else moves(to.value, names[7], n[7], each[3], w); bit += (u64)n[4 + k] * pictures; }
    }
    to.in = to.values_in = nullptr; to.weights = to.value_weights = be32(p + 0x28) != 0; if (to.weights) { const u8* w = p + be32(p + 0x30); memcpy(to.weight, w, s.joints); memcpy(to.value_weight, w + (s.joints + 3 & ~3u), s.values); }
}
F4 times(F4 p, F4 c) { // rotations, one after another
    const F4 minus = set4(-0.f), a = _mm_mul_ps(p, _mm_permute_ps(c, 0xFF)), wzyx = _mm_permute_ps(p, 0x1B), zwxy = _mm_permute_ps(p, 0x4E), yxwz = _mm_permute_ps(p, 0xB1); auto sign = [&](F4 v, int x, int y, int z, int w) { return _mm_xor_ps(v, _mm_and_ps(minus, _mm_castsi128_ps(_mm_setr_epi32(x, y, z, w)))); };
    return _mm_fmadd_ps(_mm_permute_ps(c, 0xAA), sign(yxwz, 0, -1, 0, -1), _mm_fmadd_ps(_mm_permute_ps(c, 0x55), sign(zwxy, -1, 0, 0, -1), _mm_fmadd_ps(_mm_permute_ps(c, 0), sign(wzyx, 0, 0, -1, -1), a)));
}
F4 turned(F4 q_, F4 v_) { alignas(16) float q[4], v[4]; _mm_store_ps(q, q_); _mm_store_ps(v, v_); const float x = q[0], y = q[1], z = q[2], w = q[3], x2 = x + x, y2 = y + y, z2 = z + z, w2 = w + w;
    return _mm_setr_ps(with(with(z, x2, y * w2), v[2], with(less(z, w2, y * x2), v[1], less(z, z2, less(y, y2, 1)) * v[0])), with(less(x, w2, z * y2), v[2], with(less(x, x2, less(z, z2, 1)), v[1], with(x, y2, z * w2) * v[0])), with(less(y, y2, less(x, x2, 1)), v[2], with(with(y, z2, x * w2), v[1], less(y, w2, x * z2) * v[0])), 0); }
F4 other_way(F4 q) { return _mm_xor_ps(q, _mm_setr_ps(-0.f, -0.f, -0.f, 0)); }
void root_moves(Pose& p, u8* kept, int rounds, bool begins) { // where the root was the last time, and how far a round of the clip goes, are kept; the pose gets what it has moved since
    const F4 q0 = native::Call::quad(kept), t0 = native::Call::quad(kept + 16), lq = native::Call::quad(kept + 32), lt = native::Call::quad(kept + 48); F4 q = _mm_load_ps(p.joint[0]), t = _mm_load_ps(p.joint[0] + 4); put4(kept, q); put4(kept + 16, t); p.moved = 4;
    if (begins) { _mm_store_ps(p.joint[0], _mm_setr_ps(0, 0, 0, 1)); _mm_store_ps(p.joint[0] + 4, _mm_setzero_ps()); return; }
    for (; rounds > 0; rounds--) { t = _mm_add_ps(turned(lq, t), lt); q = times(q, lq); } const F4 back = other_way(lq); for (; rounds < 0; rounds++) { t = turned(back, _mm_sub_ps(t, lt)); q = times(back, q); }
    const F4 from = other_way(q0), d = times(from, q), m = _mm_mul_ps(d, d), n = _mm_add_ss(_mm_add_ss(_mm_add_ss(m, _mm_permute_ps(m, 0x55)), _mm_permute_ps(m, 0xAA)), _mm_permute_ps(m, 0xFF)), one = _mm_set_ss(1), r = _mm_div_ss(one, _mm_sqrt_ss(n)), u = _mm_fmadd_ss(_mm_fnmadd_ss(n, _mm_mul_ss(r, r), one), _mm_mul_ss(r, _mm_set_ss(.5f)), r);
    const F4 zero = _mm_setzero_ps(); _mm_store_ps(p.joint[0], _mm_add_ps(_mm_mul_ps(d, _mm_shuffle_ps(u, u, 0)), zero)); _mm_store_ps(p.joint[0] + 4, _mm_add_ps(turned(from, _mm_sub_ps(t, t0)), zero));
}

// ---- two bones that reach for something
constexpr float PI = 3.1415925f, HALF_PI = 1.57079625f, ONE_UP = 1.00000012f; // as the program has them
struct V3 { float x, y, z; };
V3 minus(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
V3 by(V3 a, float f) { return { a.x * f, a.y * f, a.z * f }; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 at3(const float* p) { return { p[0], p[1], p[2] }; }
float inverse_root(float v) { v = __builtin_fabsf(v); return v > 0 ? 1 / root_of(v) : 0; }
float better(float d) { const float r = inverse_root(d); return with(less(d, r * r, 1), r * .5f, r); }              // 1 / root
float better_root(float d) { const float r = inverse_root(d), m = r * d; return with(less(r, m, ONE_UP), m * .5f, m); }
float length(float squares) { return squares > 1.17549435e-38f ? better(squares) * squares : 0; }
float over(float a, float b) { const float r = 1 / b, q = a * r; return with(less(q, b, a), r, q); }
float arc_cosine(float v) {
    const float c = __builtin_fabsf(v), c2 = c * c, p = with(with(with(with(c, -0.0012624911f, 0.0066700899f), c, -0.0170881264f), c, 0.0308918804f), c2 * c2, with(with(with(c, -0.0501743034f, 0.0889789909f), c, -0.214598805f), c, HALF_PI)), r = better_root(1 - c); return __builtin_signbit(v) ? less(r, p, PI) : r * p;
}
float arc_sine(float s) { // 0 to 1
    const bool big = s > .5f; const float t = big ? with(s, -.5f, .5f) : s * s, g = big ? better_root(t) * -2 : s, d = with(t + -5.54846716f, t, 5.60360289f), r = 1 / d, n = g * t * with(t, -0.504400551f, 0.933933198f) * r, v = g + with(less(d, r, ONE_UP), n, n); return big ? v + HALF_PI : v;
}
void sine_cosine(float a, float& s, float& c) {
    const float t = a * 0.636619747f; const int n = (int)(t + __builtin_copysignf(.5f, t)); const float k = (float)n, r = less(k, 7.54978942e-08f, less(k, 1.57079613f, a)), q = r * r, C = with(with(with(q, -0.00136022479f, 0.0416566916f), q, -0.499999017f), q, 1), S = with(with(with(q, -0.000195072687f, 0.00833207555f), q, -0.166666523f), q * r, r);
    auto of = [&](int i) { const float v = i & 1 ? C : S; return i & 2 ? -v : v; }; s = of(n); c = of(n + 1);
}
F4 around(V3 axis, float half) { float s, c; sine_cosine(half, s, c); const V3 v = by(axis, s); const float u = better(dot(v, v) + c * c); return _mm_setr_ps(v.x * u, v.y * u, v.z * u, c * u); }
F4 from_to(V3 a, V3 b, float part) { // the rotation from one direction to the other, or a part of it
    const V3 c{ less(a.z, b.y, a.y * b.z), less(a.x, b.z, a.z * b.x), less(a.y, b.x, a.x * b.y) }; const float d = dot(c, c); const bool behind = dot(a, b) < 0;
    if (!(d > 1e-30f)) { if (!behind) return _mm_setr_ps(0, 0, 0, 1); const V3 side = __builtin_fabsf(a.x) > __builtin_fabsf(a.y) ? V3{ a.z, 0, -a.x } : V3{ 0, a.z, -a.y }; return around(by(side, better(dot(side, side))), part * .5f * PI); }
    const float l = better_root(d), r = 1 / l, angle = arc_sine(std::min(over(l, better_root(dot(a, a) * dot(b, b))), 1.f)); return around(by(c, with(less(r, l, 1), r, r)), part * .5f * (behind ? PI - angle : angle));
}
struct Turned { float m[3][3]; V3 back(V3 v) const { auto r = [&](const float* k) { return with(k[2], v.z, with(k[1], v.y, k[0] * v.x)); }; return { r(m[0]), r(m[1]), r(m[2]) }; } }; // back: as seen from a joint
Turned seen(const float* q) {
    const float x = q[0], y = q[1], z = q[2], w = q[3], x2 = x + x, y2 = y + y, z2 = z + z, w2 = w + w, a = less(z, z2, less(y, y2, 1)), b = less(x, x2, less(z, z2, 1)), c = less(y, y2, less(x, x2, 1)), xy = with(x, y2, z * w2), xz = less(y, w2, x * z2), yx = less(z, w2, y * x2), yz = with(y, z2, x * w2), zx = with(z, x2, y * w2), zy = less(x, w2, z * y2);
    const float k0 = less(xz, b, xy * yz), k1 = less(a, yz, xz * yx), k2 = less(xy, yx, a * b), d = k0 * zx + k1 * zy + k2 * c, r = 1 / d, k = with(less(r, d, 1), r, r);
    return { { { less(yz, zy, b * c) * k, less(yx, c, yz * zx) * k, less(b, zx, yx * zy) * k }, { less(c, xy, zy * xz) * k, less(zx, xz, c * a) * k, less(zy, a, zx * xy) * k }, { k0 * k, k1 * k, k2 * k } } };
}
struct Reach { u32 a, b, c; int to; V3 place, axis; int value; float part; bool turn; // three joints, one after another; the joint that the third goes to, or a place; the axis of the middle one; how much: one of the further values, or a number; whether the third is turned like the one it goes to
    void read(const u8* p) { a = be32(p); b = be32(p + 4); c = be32(p + 8); to = (int)be32(p + 12); place = { bef(p + 16), bef(p + 20), bef(p + 24) }; axis = { bef(p + 32), bef(p + 36), bef(p + 40) }; value = (int)be32(p + 48); part = bef(p + 52); turn = be32(p + 56) != 0; }
    bool fine() const { return a < JOINTS && b < JOINTS && c < JOINTS && to < (int)JOINTS && value < (int)VALUES; } };
void rotate(float* q, F4 by_) { _mm_store_ps(q, _mm_add_ps(times(_mm_load_ps(q), by_), _mm_setzero_ps())); }
template <class P> void reach(Pose& p, World& w, const Reach& r, P&& place_again) { // w: where the joints are now
    const V3 A = at3(w.joint[r.a] + 4), B = at3(w.joint[r.b] + 4), C = at3(w.joint[r.c] + 4), to = minus(r.to >= 0 ? at3(w.joint[r.to] + 4) : r.place, A), upper = minus(B, A), lower = minus(C, B); const float part = r.value >= 0 ? p.value[r.value] : r.part;
    const float ll = dot(lower, lower), uu = dot(upper, upper), l = length(ll), d = length(dot(to, to)), u = length(uu), n = less(l, l, __builtin_fmaf(d, d, -(u * u))), m = l * (u + u); const float c = m > 0 ? over(n, m) : n > 0 ? 1.f : n < 0 ? -1.f : 0.f, now = dot(by(upper, better(uu)), by(lower, better(ll)));
    const float bent = now >= 1 ? 0 : now > -1 ? arc_cosine(now) : PI; rotate(p.joint[r.b], around(r.axis, (arc_cosine(std::min(std::max(c, -1.f), 1.f)) - bent) * (part * .5f)));
    place_again(); const Turned s = seen(w.joint[r.a]); rotate(p.joint[r.a], from_to(s.back(minus(at3(w.joint[r.c] + 4), A)), s.back(to), part)); if (r.turn && r.to >= 0) memcpy(p.joint[r.c], p.joint[r.to], 16);
}

// Both feet on the ground, and the hips no higher than the legs reach. What the engine keeps for it, 160 bytes: +0 height of the ground, from and to which height of a foot it counts less and less, how fast a foot goes up; +10 and down; +20 up; +30 up for
// the figure; +40 on, how much by now, how fast that changes, whether the hips move; +50 how far the hips go, where they are. For each foot, 80 bytes from +60: its three joints; +10 the axis of the knee; +20 a value or a flag that holds it
// where it is, +28 the ground under it; +30 how the ground lies; +40 the ground that it has got to; +50 where it goes, +60 how it lies there; +70 how far that is from the figure's ground.
struct Feet { static bool fine(const u8* f) { for (u32 k = 0; k < 2; k++) { const u8* l = f + 0x60 + k * 0x80; if (be32(l + 0x24) != ~0u || (int)be32(l + 0x20) >= 0) return false; for (u32 i = 0; i < 3; i++) if (be32(l + i * 4) >= JOINTS) return false; } return true; } }; // (held where it is: never seen)
void bef_to(u8* p, float f) { f += 0.f; u32 v; memcpy(&v, &f, 4); v = _byteswap_ulong(v); memcpy(p, &v, 4); }
F4 arc(F4 a, F4 b_, float t) { // between two rotations, another way than in "between"
    const F4 m = _mm_mul_ps(a, b_); const float d = _mm_cvtss_f32(_mm_add_ss(_mm_add_ss(_mm_add_ss(m, _mm_permute_ps(m, 0x55)), _mm_permute_ps(m, 0xAA)), _mm_permute_ps(m, 0xFF))), c = __builtin_fabsf(d), u = 1 - t; const F4 b = d < 0 ? _mm_xor_ps(b_, set4(-0.f)) : b_; float x = u, y = t;
    if (0.998999953f > c) { const float w = arc_cosine(c); float s, k, e; sine_cosine(w, s, k); const float r = 1 / s, more_ = less(s, r, ONE_UP); sine_cosine(u * w, e, k); x = e * r; x = with(more_, x, x); sine_cosine(t * w, e, k); y = e * r; y = with(more_, y, y); }
    return _mm_fmadd_ps(a, set4(x), _mm_mul_ps(b, set4(y)));
}
void stand(Pose& p, World& w, u8* f, const u8* figure, const Skeleton& s) {
    const float want = be32(f + 0x40) ? 1.f : 0.f, had = bef(f + 0x44); if (want == 0 && had == 0) return; float part = with(want - had, bef(f + 0x48), had); if (.01f > part) part = 0; bef_to(f + 0x44, part);
    const Joint none{ _mm_setr_ps(0, 0, 0, 1), _mm_setzero_ps(), set4(1) }; auto again = [&] { place(w, p, none, s); }; again(); F4 m[4]; matrix_from(m, figure); const F4 up4 = native::Call::quad(f + 0x20); auto v3 = [](const u8* q) { return V3{ bef(q), bef(q + 4), bef(q + 8) }; };
    const V3 up = v3(f + 0x20), up_here = v3(f + 0x30); const float ground = bef(f), from = bef(f + 4), to = bef(f + 8), under = dot(v3(figure + 48), up) + ground; float counts[2], away[2];
    for (u32 k = 0; k < 2; k++) {
        u8* l = f + 0x60 + k * 0x80; const V3 at = at3(w.joint[be32(l + 8)] + 4); const float high = dot(at, up_here), h = std::max(std::min(high, to), from) - from, x = over(h, to - from), floor = bef(l + 0x28), was = bef(l + 0x40); counts[k] = less(with(x, -2, 3), x * x, 1);
        const float now = with(counts[k], (floor > was ? bef(f + 12) : bef(f + 16)) * (floor - was), was); away[k] = now - under; bef_to(l + 0x40, now); const float lift = high + now - ground;
        const F4 place_ = _mm_add_ps(_mm_fmadd_ps(m[2], set4(at.z), _mm_fmadd_ps(m[1], set4(at.y), _mm_mul_ps(m[0], set4(at.x)))), m[3]); put4(l + 0x50, _mm_add_ps(_mm_fmadd_ps(set4(lift), up4, _mm_fnmadd_ps(place_, _mm_blend_ps(up4, _mm_setzero_ps(), 8), place_)), _mm_setzero_ps()));
        memcpy(l + 0x60, l + 0x30, 16); st32(l + 0x70, 1); bef_to(l + 0x74, away[k]);
    }
    if (be32(f + 0x4C)) { const float hips = with(std::min(away[0], away[1]), bef(f + 0x50) * part, bef(f + 0x54)) * .5f; bef_to(f + 0x54, hips); p.joint[2][6] += hips; } else bef_to(f + 0x54, 0); // joint 2: the hips
    auto here = [&](V3 v) { auto r = [&](const F4& c) { alignas(16) float q[4]; _mm_store_ps(q, c); return with(q[2], v.z, with(q[1], v.y, q[0] * v.x)); }; return V3{ r(m[0]), r(m[1]), r(m[2]) }; }; const u8* parents = s.p + 24 + be32(s.p + 24);
    for (u32 k = 0; k < 2; k++) {
        const u8* l = f + 0x60 + k * 0x80; Reach r; r.a = be32(l); r.b = be32(l + 4); r.c = be32(l + 8); r.to = -1; r.place = v3(l + 0x50); r.axis = v3(l + 0x10); r.value = -1; r.part = part; r.turn = false; const F4 lay = _mm_load_ps(w.joint[r.c]);
        again(); reach(p, w, r, again); again(); const F4 lies = times(other_way(_mm_load_ps(w.joint[std::min(be16(parents + r.c * 2), JOINTS - 1)])), times(from_to(here(up), here(v3(l + 0x60)), 1), lay)); float* q = p.joint[r.c]; _mm_store_ps(q, _mm_add_ps(arc(_mm_load_ps(q), lies, part * counts[k]), _mm_setzero_ps()));
    }
}

// ---- the job
enum What : u32 { END, PLAY_HERE, PLAY, BLEND, MATRICES, PUT_VALUES, PUT_JOINTS, GET_JOINTS = 8, GET_VALUES, ROOT = 0xB, WEIGHTS, SKELETON, REACH, STAND, BOUNDS = 0x11, DONE, PLACE_JOINT, GET_JOINT, TURN_JOINT = 0x17, MOVE_JOINT, MOVE_JOINT_ALONG };
struct List {
    alignas(16) u8 head[0x120], what[128 * 8], with[128 * 16]; u32 n; bool own; // copied: it is small, and who made it may use the place again. own: with a skeleton of its own; if not, the skeletons are in the commands
    u32 op(u32 i) const { return be32(what + i * 8); }
    const u8* args(u32 i) const { return with + i * 16; }
};
bool knows(List& l, const Job& j) { // can all of this list be done here?
    const u32 given = j.ls32(j.context + 0x20) & kz::kSpuLsMask, ea = j.ls32(given), joints = j.ls32(given + 4), values = j.ls32(given + 8); l.own = !joints && !values;
    memcpy(l.head, j.in(ea), 0x120); l.n = be32(l.head + 4); if (!l.n || l.n > 128) return false;
    memcpy(l.what, j.in(be32(l.head + 12)), l.n * 8); memcpy(l.with, j.in(be32(l.head + 0x110)), l.n * 16);
    for (u32 i = 0; i < (l.own ? l.n : std::min(l.n, 5u)); i++) { // what the first ones need, while the job manager is asked
        const u8 *a = l.args(i), *in = g_mem + be32(a); const u32 op = l.op(i), second = be32(a + 4); if (op == PLAY || op == PLAY_HERE) { fetch(in, second >> 16); fetch_to(g_mem + be32(a + 12), 0x50); } else if (op == GET_JOINTS) fetch(in, std::min(second, JOINTS) * 48); else if (op == GET_VALUES) fetch(in, std::min(second, VALUES) * 4); else if (op == WEIGHTS || op == BOUNDS) fetch(in, 64); else if (op == STAND) fetch_to(g_mem + be32(a), 0x160); }
    u32 deep = 0; Skeleton s{}; bool has = l.own;
    for (u32 i = 0; i < l.n; i++) {
        const u8* a = l.args(i); const u32 op = l.op(i), first = be32(a), second = be32(a + 4), joint = be16(a); if (op != SKELETON && op != END && !has) return false;
        if (op == SKELETON) { if (l.own) return false; s.read(j.in(first)); has = true; if (s.joints > std::min(joints, JOINTS) || s.values > std::min(values, VALUES)) return false; continue; }
        if (op == END) { if (i + 1 != l.n) return false; break; } if (op == GET_JOINTS || op == PLAY) { if (++deep > DEEP) return false; } else if (!deep && op != DONE) return false;
        switch (op) {
            case PLAY: case PLAY_HERE: if (a[7] & 1 || !plays(j.in(first), second >> 16)) return false; { const Clip c{ j.in(first) }; float t; const u8* w = c.at(0x34) + part_at(c, bef(a + 8), t) * 8; fetch(c.p + be32(w + 4), std::min(be32(w) & 0x7FFF, 0x800u)); } break; // (1: the root stays as it is)
            case GET_JOINTS: if (l.own ? second > JOINTS : second != s.joints) return false; break;
            case GET_VALUES: if (l.own ? second > VALUES : second != s.values) return false; break;
            case BLEND: if (joint > 8 || deep < 2) return false; deep--; break;
            case MATRICES: if (second) deep--; break;
            case PLACE_JOINT: case GET_JOINT: case TURN_JOINT: case MOVE_JOINT: if (joint >= JOINTS) return false; break;
            case MOVE_JOINT_ALONG: if (joint >= JOINTS || second > 3) return false; break;
            case WEIGHTS: if (second > JOINTS) return false; break;
            case REACH: { Reach r; r.read(j.in(first)); if (!r.fine()) return false; break; }
            case STAND: if (!Feet::fine(j.in(first))) return false; break;
            case PUT_VALUES: case PUT_JOINTS: case ROOT: case BOUNDS: case DONE: break;
            default: return false;
        }
    }
    return true;
}
struct Stack { Pose p[DEEP + 1]; World world; u32 n = 0; Pose& top(u32 k = 0) { return p[n - 1 - k]; } };
__declspec(noinline) void work(Job& j, List& l, Skeleton s, u32 list) {
    Stack& st = *[] { static thread_local Stack* s; if (!s) s = new Stack; return s; }(); st.n = 0; Joint figure; { F4 m[4]; matrix_from(m, l.head + 16); figure = joint_of(m); } u8* const h = l.head; const bool keeps_root = h[3] & 1;
    // What the program's three buffers hold where the last vector of the further values ends: it sends whole vectors, and what comes after the last value is what was there before.
    alignas(16) u8 left[3][16] = {}; auto leave = [&](u32 i, const u8* p, u32 size) { const u32 at = s.values * 4 & ~15u; if (s.values & 3 && size >= at + 16) memcpy(left[i % 32 % 3], p + at, 16); };
    auto written = [&](u32 ea, u32 size) { for (u32 k = 0; k < st.n; k++) { Pose& p = st.p[k]; auto in = [&](const u8* q, u32 n) { return q && q < g_mem + ea + size && g_mem + ea < q + n; }; if (in(p.in, s.joints * 48) || in(p.values_in, s.values * 4)) bring(p, s); } return j.out(ea, size); };
    World& w = st.world; w.of = nullptr; auto placed = [&](Pose& p, bool still) -> World& { // still: without what the root has moved
        still = still && p.moved & 4; if (w.of == &p && w.still == still) return w; bring(p, s); alignas(16) float root[8]; if (still) { memcpy(root, p.joint[0], 32); memset(p.joint[0], 0, 32); p.joint[0][3] = 1; } place(w, p, figure, s); if (still) memcpy(p.joint[0], root, 32); w.of = &p; w.still = still; return w; };
    auto after = [&](u32 i, bool poses) { Ahead h{}; u32 n = 0; for (u32 k = i + 1; k < l.n && k < i + 9 && n < 2; k++) { const u32 op = l.op(k), ea = be32(l.args(k)); if (op == GET_JOINTS && poses) h.in[n++] = g_mem + ea; if (op == (poses ? PUT_JOINTS : MATRICES) && !h.out && !n) h.out = g_mem + ea; } return h; };
    for (u32 i = 0; i < l.n; i++) {
        const u8* a = l.args(i); const u32 op = l.op(i), ea = be32(a), second = be32(a + 4), joint = be16(a); auto changed = [&]() -> Pose& { Pose& p = st.top(); if (w.of == &p) w.of = nullptr; bring(p, s); if (!joint) p.moved = 0; return p; };
        switch (op) {
            case SKELETON: s.read(j.in(ea)); w.of = nullptr; break;
            case GET_JOINTS: { Pose& p = st.p[st.n++]; if (w.of == &p) w.of = nullptr; p.in = j.in(ea); p.values_in = nullptr; p.weights = p.value_weights = false; p.moved = 0; leave(i, p.in, second * 48); if (second < s.joints) { const Skeleton some{ s.p, second, 0, 0, nullptr }; bring(p, some); } break; }
            case GET_VALUES: { Pose& p = st.top(); p.values_in = j.in(ea); p.weights = p.value_weights = false; p.moved = 0; leave(i, p.values_in, second * 4 + 15 & ~15u); if (second < s.values) { const Skeleton some{ s.p, 0, second, 0, nullptr }; const u8* in = p.in; p.in = nullptr; bring(p, some); p.in = in; } break; }
            case PLAY: st.n++; [[fallthrough]];
            case PLAY_HERE: { Pose& p = st.top(); if (w.of == &p) w.of = nullptr; play(p, a, s); const u32 root = be32(a + 12); root_moves(p, j.out(root, 0x50), (s8)a[6], a[7] & 2); j.wrote(root, 0x50); leave(i, j.in(root), 0x50); break; }
            case BLEND: { const u32 how = joint; Pose &to = st.top(1), &other = st.top(); const bool turned_ = how && !(how & 1); if (w.of == &to || w.of == &other) w.of = nullptr; if (!how) blend(to, to, other, bef(a + 8), s, after(i, true)); else add(to, turned_ ? other : to, turned_ ? to : other, bef(a + 8), (how - 1) >> 1, s); st.n--; break; }
            case PUT_JOINTS: { const u32 size = s.joints * 48; u8* o = written(ea, size); joints_to(o, st.top(), s.joints, st.top().moved & 4 && !second, after(i, false)); j.wrote(ea, size); leave(i, o, size); break; }
            case PUT_VALUES: { const u32 size = s.values * 4 + 15 & ~15u; if (!size) break; u8* o = written(ea, size); values_to(o, st.top(), s.values, left[i % 32 % 3]); j.wrote(ea, size); leave(i, o, size); break; }
            case MATRICES: { const u32 size = s.joints * 64; u8* o = written(ea, size); matrices_to(o, placed(st.top(), !keeps_root), s.joints); j.wrote(ea, size); leave(i, o, size); if (second) st.n--; break; }
            case ROOT: { Pose& p = st.top(); if (!(p.moved & 4)) break; bring(p, s); u8* o = j.out(list, 0x80); h[3] |= 2; memcpy(o, h, 4); put4(o + 0x50, _mm_load_ps(p.joint[0])); put4(o + 0x60, _mm_load_ps(p.joint[0] + 4)); j.wrote(list, 0x80); break; } // what the root has moved, for whoever sent the list
            case WEIGHTS: { Pose& p = st.top(); const u8* in = j.in(ea); memset(p.weight, 0, s.joints); memcpy(p.weight, in, std::min(s.joints, second + 3 & ~3u)); p.weights = true; leave(i, in, second); if (const int k = (s16)be16(a + 10); k != -1) { const u32 n = std::min((u32)std::max(k, 0), s.values); memset(p.value_weight, 255, n); memset(p.value_weight + n, 0, s.values - n); p.value_weights = true; } break; }
            case REACH: { Pose& p = st.top(); Reach r; r.read(j.in(ea)); leave(i, j.in(ea), 0x40); placed(p, false); reach(p, w, r, [&] { w.of = nullptr; placed(p, false); }); w.of = nullptr; bring(p, s); break; }
            case STAND: { Pose& p = st.top(); bring(p, s); w.of = nullptr; u8* f = j.out(ea, 0x160); stand(p, w, f, h + 16, s); j.wrote(ea, 0x160); leave(i, f, 0x160); break; }
            case BOUNDS: { const u8* boxes = j.in(ea); const u32 size = s.joints * 24 + 15 & ~15u; leave(i, boxes, size); bounds_to(j.out(second, 32), placed(st.top(), false), boxes, s.joints); j.wrote(second, 32); break; }
            case DONE: line_update(ea & ~127u, [&](u8* c) { st32(c + (ea & 124), ld32(c + (ea & 124)) + 1); return true; }); break;
            case PLACE_JOINT: { // where it is, as a matrix; second half 1: in the figure's space, else to its parent
                F4 m[4]; matrix_from(m, j.in(second)); leave(i, j.in(second), 0x40); if (joint && be16(a + 2) == 1) { const u8* up = s.p + 24 + be32(s.p + 24); F4 p[4]; matrix_of(p, placed(st.top(), false).joint[std::min(be16(up + joint * 2), JOINTS - 1)]); seen_from(m, p); }
                into(changed().joint[joint], joint_of(m)); break; }
            case GET_JOINT: { const float* from; if (be16(a + 2) == 1) from = placed(st.top(), false).joint[joint]; else { bring(st.top(), s); from = st.top().joint[joint]; } F4 m[4]; matrix_of(m, from); u8* o = j.out(second, 64); for (u32 k = 0; k < 4; k++) put4(o + k * 16, m[k]); j.wrote(second, 64); leave(i, o, 64); break; }
            case TURN_JOINT: case MOVE_JOINT: _mm_store_ps(changed().joint[joint] + (op == MOVE_JOINT ? 4 : 0), native::Call::quad(j.in(second))); leave(i, j.in(second), 16); break;
            case MOVE_JOINT_ALONG: changed().joint[joint][4 + second] = bef(a + 8); break;
        }
    }
}
bool animate(Job& j) {
    List l; if (!knows(l, j)) return false; const u32 list = j.ls32(j.ls32(j.context + 0x20) & kz::kSpuLsMask);
    // as the program asks: nothing may come in between while the job manager is at it, and what came is dealt with after each call
    auto ask = [&](u32 slot, std::initializer_list<u32> args) { auto& c = j.c; c.int_enabled = 0; j.manager(slot, args); c.int_enabled = 1; if (c.int_pending) { c.r[0] = kz::spu_pref(Job::HERE); kz::spu_interrupts_enabled(c, Job::HERE); } };
    ask(0x34, { 0, 1, 0, 0 }); ask(0x34, { 0, 2, 0, 0 }); const u32 room = (u32)_mm_extract_epi32(j.c.r[3], 2) >> 16 << 2; ask(0x34, { 0, 3, 0, 0 });
    Skeleton s{}; if (l.own) { s.read(j.input(room + 48, 48)); s.read(j.input(room + 48, be32(s.p + 8))); if (s.joints > JOINTS || s.values > VALUES) spu_die(j.t, "animation: a skeleton of %u joints, %u values", s.joints, s.values); }
    ask(0x44, {}); const u32 was = _mm_getcsr(); _mm_setcsr(kz::kSpuMxcsr); work(j, l, s, list); _mm_setcsr(was); return true;
}
const native::AddJob mine({ "wws24", 0x30, "KZ_ANIM_NATIVE", "animation", animate });
}
