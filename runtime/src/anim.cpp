// The animation jobs (wws24, "Anim.EdgeAnim"), done natively: KZ_ANIM_NATIVE=1. The program was made with Sony's EDGE library.
//
// What a job has: {address of its list, joints, further values} (+20 of the context; 0: as the skeleton says). The list (120 bytes): +0 flags (1: a pose that has moved keeps its root), +4 how many commands, +C their address, 8 bytes each (what,
// an address that the program fills in), +10 the figure's matrix, +8C the skeleton, +110 the address of the parameters, 16 bytes for each command. They work on a stack of poses. A pose: 48 bytes a joint (rotation, place, scale; to its
// parent), the further values (faces and the like: one number each), and for both how much they count, a byte each, where it is not all.
//
// There are two kinds of lists. Long ones go through many figures: two poses that are in memory, one between them, that and its matrices back to memory. Short ones make the pose of one figure from clips.
// Everything is read where it lies and written where it goes; between, poses are in here. Rounding is as on the SPU (toward zero, no tiny numbers) and so is the order in which things are added, so the results are the same to the last bit.
#include "native.h"
#include "hle.h"
#include <algorithm>
#include <cstring>
using native::Job; using F8 = __m256; using F4 = __m128;

namespace {
constexpr u32 JOINTS = 160, VALUES = 128, DEEP = 6; // more than these: left to the program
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
void blend(Pose& to, const Pose& a, const Pose& b, float alpha, const Skeleton& s) { // to may be one of them
    const F8 al = set(alpha); const From x = joints_of(a), y = joints_of(b), v = values_of(a), w = values_of(b); alignas(32) u8 full[8]; memset(full, 255, 8);
    const bool weights = a.weights || b.weights, value_weights = a.value_weights || b.value_weights;
    for (u32 i = 0; i < s.joints; i += 8) {
        const u32 n = std::min(s.joints - i, 8u); const u8 *p = x.p + i * 48, *q = y.p + i * 48; alignas(32) u8 pt[384], qt[384]; float* const o = to.joint[i];
        if (n < 8) { memcpy(pt, p, n * 48); memset(pt + n * 48, 0, 384 - n * 48); memcpy(qt, q, n * 48); memset(qt + n * 48, 0, 384 - n * 48); p = pt; q = qt; } // nothing behind the last joint is read
        if (weights) { const Share h = share(a.weights ? a.weight + i : full, b.weights ? b.weight + i : full, al); eight<true>(o, p, x.order, q, y.order, h.t, &h); bytes_to(to.weight + i, h.weight); } else eight<false>(o, p, x.order, q, y.order, al, nullptr);
    }
    for (u32 i = 0; i < s.values; i += 8) {
        const u32 n = std::min((s.values + 3 & ~3u) - i, 8u); const __m256i some = FIRST[n]; const F8 p = _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_maskload_epi32((const int*)(v.p + i * 4), some), v.order)), q = _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_maskload_epi32((const int*)(w.p + i * 4), some), w.order)); F8 r;
        if (value_weights) { const Share h = share(a.value_weights ? a.value_weight + i : full, b.value_weights ? b.value_weight + i : full, al); r = _mm256_blendv_ps(_mm256_blendv_ps(between(p, q, h.t), p, h.only_a), q, h.only_b); bytes_to(to.value_weight + i, h.weight); } else r = between(p, q, al);
        if (s.clamp) { const F8 c = _mm256_castsi256_ps(_mm256_cmpgt_epi32(_mm256_and_si256(_mm256_cvtepu8_epi32(_mm_loadl_epi64((const __m128i*)(s.clamp + i))), _mm256_set1_epi32(1)), _mm256_setzero_si256())), one = set(1); const F8 k = _mm256_blendv_ps(r, one, more(r, one)); r = _mm256_blendv_ps(r, _mm256_blendv_ps(k, _mm256_setzero_ps(), more(_mm256_setzero_ps(), k)), c); }
        _mm256_store_ps(to.value + i, r);
    }
    to.in = to.values_in = nullptr; to.weights = weights; to.value_weights = value_weights; to.moved |= (a.moved | b.moved) & 4;
}

// ---- back to memory
void joints_to(u8* out, const Pose& p, u32 n, bool still) { // rotations of length 1; still: without what the root has moved
    const From x = joints_of(p); const __m256i back = SWAP, copy = p.in ? SAME : SWAP;
    for (u32 i = 0; i < n; i += 8) {
        const u32 k = std::min(n - i, 8u); const u8* s = x.p + i * 48; u8* o = out + i * 48; alignas(32) u8 st[384], ot[384]; if (k < 8) { memcpy(st, s, k * 48); memset(st + k * 48, 0, 384 - k * 48); s = st; o = ot; }
        const Four q = rotations(s, x.order); const F8 zz = _mm256_mul_ps(q.z, q.z), xx = _mm256_mul_ps(q.x, q.x), yy = _mm256_mul_ps(q.y, q.y), ww = _mm256_mul_ps(q.w, q.w); // x and z, y and w: the same sum, but rounded in another order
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
struct Four4 { F4 x, y, z, w; void turn() { _MM_TRANSPOSE4_PS(x, y, z, w); } };
F4 set4(float f) { return _mm_set1_ps(f); }
void matrices_to(u8* out, const Pose& p, const Joint& figure, const Skeleton& s) {
    alignas(32) static thread_local float world[256][12]; const float (*local)[12] = p.joint; alignas(16) float root[12]; _mm_store_ps(root, figure.q); _mm_store_ps(root + 4, figure.t); _mm_store_ps(root + 8, figure.s);
    const u8* link = s.links(); const F4 one = set4(1), two = set4(2), half = set4(.5f), zero = _mm_setzero_ps(); const __m128i swap = _mm256_castsi256_si128(SWAP);
    for (u32 k = 0; k < s.sets; k++, link += 16) {
        const float *pa[4], *ch[4]; float* to[4]; u32 at[4]; alignas(16) u32 bare[4];
        for (u32 i = 0; i < 4; i++) { const u32 j = be16(link + i * 4) & 255, q = be16(link + i * 4 + 2), par = q & 0x7FFF; at[i] = j; to[i] = world[j]; ch[i] = local[std::min(j, JOINTS - 1)]; pa[i] = par > 0x3FFF ? root : world[par & 255]; bare[i] = q >> 15 ? ~0u : 0; }
        auto get = [](const float* const* v, u32 o) { Four4 r{ _mm_load_ps(v[0] + o), _mm_load_ps(v[1] + o), _mm_load_ps(v[2] + o), _mm_load_ps(v[3] + o) }; r.turn(); return r; };
        const Four4 a = get(pa, 0), at_ = get(pa, 4), as = get(pa, 8), l = get(ch, 0), lt = get(ch, 4), ls = get(ch, 8);
        const F4 x = _mm_fnmadd_ps(a.z, l.y, _mm_fmadd_ps(a.y, l.z, _mm_fmadd_ps(a.x, l.w, _mm_mul_ps(a.w, l.x)))), w = _mm_fnmadd_ps(a.z, l.z, _mm_fnmadd_ps(a.y, l.y, _mm_fnmadd_ps(a.x, l.x, _mm_mul_ps(a.w, l.w))));
        const F4 z = _mm_fmadd_ps(a.z, l.w, _mm_fnmadd_ps(a.y, l.x, _mm_fmadd_ps(a.x, l.y, _mm_mul_ps(a.w, l.z)))), y = _mm_fmadd_ps(a.z, l.x, _mm_fmadd_ps(a.y, l.w, _mm_fnmadd_ps(a.x, l.z, _mm_mul_ps(a.w, l.y))));
        const F4 d = _mm_fmadd_ps(w, w, _mm_fmadd_ps(z, z, _mm_fmadd_ps(y, y, _mm_mul_ps(x, x)))), r = _mm_div_ps(one, _mm_sqrt_ps(d)), u = _mm_fmadd_ps(_mm_mul_ps(r, half), _mm_fnmadd_ps(_mm_mul_ps(d, r), r, one), r);
        const F4 ty = _mm_mul_ps(lt.y, as.y), tz = _mm_mul_ps(lt.z, as.z), tx = _mm_mul_ps(lt.x, as.x);
        const F4 cx = _mm_fmadd_ps(a.w, tx, _mm_fnmadd_ps(a.z, ty, _mm_mul_ps(a.y, tz))), cy = _mm_fmadd_ps(a.w, ty, _mm_fnmadd_ps(a.x, tz, _mm_mul_ps(a.z, tx))), cz = _mm_fmadd_ps(a.w, tz, _mm_fnmadd_ps(a.y, tx, _mm_mul_ps(a.x, ty)));
        Four4 q{ _mm_mul_ps(x, u), _mm_mul_ps(y, u), _mm_mul_ps(z, u), _mm_mul_ps(w, u) };
        Four4 t{ _mm_add_ps(_mm_fmadd_ps(two, _mm_fnmadd_ps(a.z, cy, _mm_mul_ps(a.y, cz)), tx), at_.x), _mm_add_ps(_mm_fmadd_ps(two, _mm_fnmadd_ps(a.x, cz, _mm_mul_ps(a.z, cx)), ty), at_.y), _mm_add_ps(_mm_fmadd_ps(two, _mm_fnmadd_ps(a.y, cx, _mm_mul_ps(a.x, cy)), tz), at_.z), one };
        const F4 no = _mm_castsi128_ps(_mm_load_si128((const __m128i*)bare)); auto scale = [&](F4 mine, F4 its) { return _mm_mul_ps(mine, _mm_blendv_ps(its, one, no)); }; Four4 c{ scale(ls.x, as.x), scale(ls.y, as.y), scale(ls.z, as.z), one };
        const F4 sx = _mm_mul_ps(c.x, two), sy = _mm_mul_ps(c.y, two), sz = _mm_mul_ps(c.z, two), xy = _mm_mul_ps(q.x, q.y), xz = _mm_mul_ps(q.x, q.z), yz = _mm_mul_ps(q.y, q.z), hx = _mm_fnmadd_ps(q.x, q.x, half);
        auto plus = [&](F4 f) { return _mm_add_ps(f, zero); };
        Four4 m0{ plus(_mm_mul_ps(_mm_fnmadd_ps(q.z, q.z, _mm_fnmadd_ps(q.y, q.y, half)), sx)), plus(_mm_mul_ps(_mm_fmadd_ps(q.w, q.z, xy), sx)), plus(_mm_mul_ps(_mm_fnmadd_ps(q.w, q.y, xz), sx)), zero };
        Four4 m1{ plus(_mm_mul_ps(_mm_fnmadd_ps(q.w, q.z, xy), sy)), plus(_mm_mul_ps(_mm_fnmadd_ps(q.z, q.z, hx), sy)), plus(_mm_mul_ps(_mm_fmadd_ps(q.w, q.x, yz), sy)), zero };
        Four4 m2{ plus(_mm_mul_ps(_mm_fmadd_ps(q.w, q.y, xz), sz)), plus(_mm_mul_ps(_mm_fnmadd_ps(q.w, q.x, yz), sz)), plus(_mm_mul_ps(_mm_fnmadd_ps(q.y, q.y, hx), sz)), zero };
        q.turn(); t.turn(); c.turn(); m0.turn(); m1.turn(); m2.turn(); const F4 *qs = &q.x, *t_ = &t.x, *cs = &c.x, *a0 = &m0.x, *a1 = &m1.x, *a2 = &m2.x;
        for (u32 i = 0; i < 4; i++) { _mm_store_ps(to[i], qs[i]); _mm_store_ps(to[i] + 4, t_[i]); _mm_store_ps(to[i] + 8, cs[i]); if (at[i] >= s.joints) continue; __m128i* const o = (__m128i*)(out + at[i] * 64); auto put = [&](u32 n, F4 v) { _mm_storeu_si128(o + n, _mm_shuffle_epi8(_mm_castps_si128(v), swap)); }; put(0, a0[i]); put(1, a1[i]); put(2, a2[i]); put(3, plus(t_[i])); }
    }
}
// a * b + c and c - a * b, rounded once
float with(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
float less(float a, float b, float c) { return __builtin_fmaf(-a, b, c); }
Joint joint_of(const u8* p) { // the figure's matrix as a joint
    float m[3][3], size[3];
    for (u32 i = 0; i < 3; i++) {
        const float x = bef(p + i * 16), y = bef(p + i * 16 + 4), z = bef(p + i * 16 + 8), d = x * x + y * y + z * z, r = d > 0 ? 1 / _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(d))) : 0, u = with(less(d, r * r, 1), r * .5f, r);
        m[i][0] = x * u; m[i][1] = y * u; m[i][2] = z * u; size[i] = d > 1.17549435e-38f ? u * d : 0;
    }
    auto cross = [](float* o, const float* a, const float* b) { const float x = less(a[2], b[1], a[1] * b[2]), y = less(a[0], b[2], a[2] * b[0]), z = less(a[1], b[0], a[0] * b[1]); o[0] = x; o[1] = y; o[2] = z; }; cross(m[2], m[0], m[1]); cross(m[1], m[2], m[0]);
    const float sum = m[0][0] + m[1][1] + m[2][2]; u32 i = 3; float d = sum + 1; if (!(sum > 0)) { i = m[1][1] > m[0][0]; if (m[2][2] > m[i][i]) i = 2; d = m[i][i] - (m[(i + 1) % 3][(i + 1) % 3] + m[(i + 2) % 3][(i + 2) % 3]) + 1; }
    const float r = d != 0 ? 1 / _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(__builtin_fabsf(d)))) : 0, a = r * d, l = with(less(r, a, 1.00000012f), a * .5f, a), o = l != 0 ? 1 / l : 0, h = .5f * o, k = l != 0 ? with(less(h, l, .5f), o, h) : l; float q[4];
    if (i == 3) { q[0] = (m[1][2] - m[2][1]) * k; q[1] = (m[2][0] - m[0][2]) * k; q[2] = (m[0][1] - m[1][0]) * k; q[3] = l * .5f; }
    else { const u32 j = (i + 1) % 3, n = (i + 2) % 3; q[i] = l * .5f; q[j] = (m[i][j] + m[j][i]) * k; q[n] = (m[i][n] + m[n][i]) * k; q[3] = (m[j][n] - m[n][j]) * k; }
    return { _mm_loadu_ps(q), native::Call::quad(p + 48), _mm_setr_ps(size[0], size[1], size[2], 1) };
}

// ---- the job
enum What : u32 { END = 0, EVALUATE_HERE = 1, EVALUATE = 2, BLEND = 3, MATRICES = 4, PUT_VALUES = 5, PUT_JOINTS = 6, GET_JOINTS = 8, GET_VALUES = 9, SKELETON = 0xD };
struct List {
    alignas(16) u8 head[0x120], what[128 * 8], with[128 * 16]; u32 n, joints, values; // copied: it is small, and who made it may use the place again
    u32 op(u32 i) const { return be32(what + i * 8); }
    const u8* args(u32 i) const { return with + i * 16; }
};
bool knows(List& l, const Job& j) { // can all of this list be done here?
    const u32 given = j.ls32(j.context + 0x20) & kz::kSpuLsMask, ea = j.ls32(given); l.joints = j.ls32(given + 4); l.values = j.ls32(given + 8); if (!l.joints && !l.values) return false; // (the figures from clips)
    memcpy(l.head, j.in(ea), 0x120); l.n = be32(l.head + 4); if (!l.n || l.n > 128) return false;
    memcpy(l.what, j.in(be32(l.head + 12)), l.n * 8); memcpy(l.with, j.in(be32(l.head + 0x110)), l.n * 16);
    u32 deep = 0; Skeleton s{}; bool has = false;
    for (u32 i = 0; i < l.n; i++) {
        const u8* a = l.args(i); const u32 op = l.op(i); if (op != SKELETON && op != END && !has) return false;
        switch (op) {
            case END: if (i + 1 != l.n) return false; break;
            case SKELETON: s.read(j.in(be32(a))); has = true; if (s.joints > std::min(l.joints, JOINTS) || s.values > std::min(l.values, VALUES)) return false; break;
            case GET_JOINTS: if (++deep > DEEP || be32(a + 4) != s.joints) return false; break;
            case GET_VALUES: if (!deep || be32(a + 4) != s.values) return false; break;
            case BLEND: if (be16(a) || deep < 2) return false; deep--; break;
            case PUT_JOINTS: case PUT_VALUES: if (!deep) return false; break;
            case MATRICES: if (!deep) return false; if (be32(a + 4)) deep--; break;
            default: return false;
        }
    }
    return true;
}
struct Stack { Pose p[DEEP + 1]; u32 n = 0; Pose& top(u32 k = 0) { return p[n - 1 - k]; } };
__declspec(noinline) void work(Job& j, const List& l) {
    Stack& st = *[] { static thread_local Stack* s; if (!s) s = new Stack; return s; }(); st.n = 0; Skeleton s{}; const Joint figure = joint_of(l.head + 16);
    // What the program's three buffers hold where the last vector of the further values ends: it sends whole vectors, and what comes after the last value is what was there before.
    alignas(16) u8 left[3][16] = {}; auto leave = [&](u32 i, const u8* p, u32 size) { const u32 at = s.values * 4 & ~15u; if (s.values & 3 && size >= at + 16) memcpy(left[i % 32 % 3], p + at, 16); };
    auto written = [&](u32 ea, u32 size) { for (u32 k = 0; k < st.n; k++) { Pose& p = st.p[k]; auto in = [&](const u8* q, u32 n) { return q && q < g_mem + ea + size && g_mem + ea < q + n; }; if (in(p.in, s.joints * 48) || in(p.values_in, s.values * 4)) bring(p, s); } return j.out(ea, size); };
    for (u32 i = 0; i < l.n; i++) {
        const u8* a = l.args(i); const u32 ea = be32(a), second = be32(a + 4);
        switch (l.op(i)) {
            case SKELETON: s.read(j.in(ea)); break;
            case GET_JOINTS: { Pose& p = st.p[st.n++]; p.in = j.in(ea); p.values_in = nullptr; p.weights = p.value_weights = false; p.moved = 0; leave(i, p.in, s.joints * 48); break; }
            case GET_VALUES: { Pose& p = st.top(); p.values_in = j.in(ea); p.value_weights = false; p.moved = 0; leave(i, p.values_in, s.values * 4 + 15 & ~15u); break; }
            case BLEND: blend(st.top(1), st.top(1), st.top(), bef(a + 8), s); st.n--; break;
            case PUT_JOINTS: { const u32 size = s.joints * 48; u8* o = written(ea, size); joints_to(o, st.top(), s.joints, st.top().moved & 4 && !second); j.wrote(ea, size); leave(i, o, size); break; }
            case PUT_VALUES: { const u32 size = s.values * 4 + 15 & ~15u; if (!size) break; u8* o = written(ea, size); values_to(o, st.top(), s.values, left[i % 32 % 3]); j.wrote(ea, size); leave(i, o, size); break; }
            case MATRICES: { const u32 size = s.joints * 64; Pose& p = st.top(); u8* o = written(ea, size); bring(p, s); matrices_to(o, p, figure, s); j.wrote(ea, size); leave(i, o, size); if (second) st.n--; break; }
        }
    }
}
bool animate(Job& j) {
    List l; if (!knows(l, j)) return false;
    auto ask = [&](u32 slot, std::initializer_list<u32> args) { auto& c = j.c; c.int_enabled = 0; j.manager(slot, args); c.int_enabled = 1; if (c.int_pending) { c.r[0] = kz::spu_pref(Job::HERE); kz::spu_interrupts_enabled(c, Job::HERE); } };
    ask(0x34, { 0, 1, 0, 0 }); ask(0x34, { 0, 2, 0, 0 }); ask(0x34, { 0, 3, 0, 0 }); ask(0x44, {});
    const u32 was = _mm_getcsr(); _mm_setcsr(kz::kSpuMxcsr); work(j, l); _mm_setcsr(was); return true;
}
const native::AddJob mine({ "wws24", 0x30, "KZ_ANIM_NATIVE", "animation", animate });
}
