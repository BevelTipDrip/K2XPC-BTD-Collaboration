// SPU functions written for the PC, in place of their translation (Ash01Live). spurecomp.py (NATIVE) puts them in by the program's hash and the function's address; the translated function stays
// behind them under the name f_X_steps and does the work whenever a native one says no. tests/native compares the two.
#pragma once
#include "spu_ops.h"

namespace kz::native {
using F8 = __m256; using F4 = __m128;
SPUOP F8 mat2(const uint8_t* p) { // two columns of a matrix, word 0 in lane 0
    const __m256i m = _mm256_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
    return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)p), m)); }
SPUOP F4 vec(const uint8_t* p) { return _mm_castsi128_ps(_mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)p), _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12))); }

// Anim.Skinning (wws23), 054c0: $9 vertices with three bones each, by this frame's and by last frame's bones: position, how far it moved, and three directions (normal, tangent and one more).
// $3 result, 32 bytes a vertex; $4 positions and $5 directions, 16 bytes each; $6 + 6: 20 bytes each: two weights, the bones' numbers at 5, two directions in signed bytes at 8 and 11; $7 and $8 the bones, 64 bytes each.
// The translation moves every number through all three bones and mixes the results; this mixes the bones first, which is the same but for the last bit or two of a number, and works on two columns or two directions at once.
SPUOP bool skin3(SpuContext& c, uint8_t* ls) {
    const uint32_t n = spu_word0(c.r[9]), out = spu_word0(c.r[3]), pos = spu_word0(c.r[4]), dir = spu_word0(c.r[5]), in = spu_word0(c.r[6]) + 6, now = spu_word0(c.r[7]), old = spu_word0(c.r[8]);
    if (!n || n > 2048 || (out | pos | dir | now | old) & 15 || out > kSpuLsSize - n * 32 || pos > kSpuLsSize - n * 16 || dir > kSpuLsSize - n * 16 || in > kSpuLsSize - n * 20 || now > kSpuLsSize - 256 * 64 || old > kSpuLsSize - 256 * 64) return false;
    const F4 r255 = _mm_castsi128_ps(_mm_set1_epi32(0x3b808081)), r127 = _mm_castsi128_ps(_mm_set1_epi32(0x3c010204)), one = _mm_set1_ps(1.f), to16 = _mm_castsi128_ps(_mm_set1_epi32(0x4f000000)), max = _mm_castsi128_ps(_mm_set1_epi32(0x4f000000));
    const F4 nearly = _mm_castsi128_ps(_mm_setr_epi32(0x3f7fe000, 0x3f7fe000, 0x3f7fc000, 0)); F4 over = _mm_setzero_ps();
    const __m128i down = _mm_setr_epi32(21, 10, 0, 32), at = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
    auto fixed = [&](F4 v) { const F4 y = _mm_mul_ps(v, to16); return _mm_xor_si128(_mm_cvttps_epi32(y), _mm_castps_si128(_mm_cmp_ps(y, max, _CMP_GE_OQ))); }; // 2^31 = 1, held at the largest
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t* s = ls + in + i * 20; const uint8_t* m[3] = { ls + now + s[5] * 64u, ls + now + s[6] * 64u, ls + now + s[7] * 64u }, * o[3] = { ls + old + s[5] * 64u, ls + old + s[6] * 64u, ls + old + s[7] * 64u };
        const F4 w = _mm_mul_ps(_mm_cvtepi32_ps(_mm_setr_epi32(s[0], s[1], 0, 0)), r255); const F8 w0 = _mm256_broadcastss_ps(w), w1 = _mm256_broadcastss_ps(_mm_movehdup_ps(w)), w2 = _mm256_broadcastss_ps(_mm_sub_ss(one, _mm_add_ss(w, _mm_movehdup_ps(w))));
        auto mix = [&](const uint8_t* const* b, uint32_t k) { return _mm256_fmadd_ps(mat2(b[2] + k), w2, _mm256_fmadd_ps(mat2(b[1] + k), w1, _mm256_mul_ps(mat2(b[0] + k), w0))); };
        const F8 a01 = mix(m, 0), a23 = mix(m, 32), b01 = mix(o, 0), b23 = mix(o, 32);
        const F4 p = vec(ls + pos + i * 16), d0 = vec(ls + dir + i * 16);
        // position, by both sets of bones: lane 0 now, lane 1 before
        const F8 x = _mm256_broadcastss_ps(p), y = _mm256_broadcastss_ps(_mm_movehdup_ps(p)), z = _mm256_broadcastss_ps(_mm_movehl_ps(p, p));
        const F8 both = _mm256_add_ps(_mm256_fmadd_ps(_mm256_permute2f128_ps(a23, b23, 0x20), z, _mm256_fmadd_ps(_mm256_permute2f128_ps(a01, b01, 0x31), y, _mm256_mul_ps(_mm256_permute2f128_ps(a01, b01, 0x20), x))), _mm256_permute2f128_ps(a23, b23, 0x31));
        const F4 here = _mm256_castps256_ps128(both), moved = _mm_sub_ps(here, _mm256_extractf128_ps(both, 1));
        // the three directions: e lane 0 and 1 the two in bytes, f the one in floats
        const F4 c0 = _mm256_castps256_ps128(a01), c1 = _mm256_extractf128_ps(a01, 1), c2 = _mm256_castps256_ps128(a23);
        const __m128i sb = _mm_loadl_epi64((const __m128i*)(s + 6)); // bytes 8 to 13 of the vertex are 2 to 7 here
        const F8 e = _mm256_mul_ps(_mm256_cvtepi32_ps(_mm256_cvtepi8_epi32(_mm_shuffle_epi8(sb, _mm_setr_epi8(2, 3, 4, -1, 5, 6, 7, -1, -1, -1, -1, -1, -1, -1, -1, -1)))), _mm256_set_m128(r127, r127));
        const F8 ed = _mm256_fmadd_ps(_mm256_set_m128(c2, c2), _mm256_permute_ps(e, 0xaa), _mm256_fmadd_ps(_mm256_set_m128(c1, c1), _mm256_permute_ps(e, 0x55), _mm256_mul_ps(_mm256_set_m128(c0, c0), _mm256_permute_ps(e, 0))));
        const F4 e0 = _mm256_castps256_ps128(ed), e1 = _mm256_extractf128_ps(ed, 1), f = _mm_fmadd_ps(c2, _mm_permute_ps(d0, 0xaa), _mm_fmadd_ps(c1, _mm_permute_ps(d0, 0x55), _mm_mul_ps(c0, _mm_permute_ps(d0, 0))));
        // 1 / length of all three at once
        const F4 q0 = _mm_mul_ps(e0, e0), q1 = _mm_mul_ps(e1, e1), q2 = _mm_mul_ps(f, f), u = _mm_unpacklo_ps(q0, q1), v = _mm_unpackhi_ps(q0, q1);
        const F4 sum = _mm_add_ps(_mm_add_ps(_mm_shuffle_ps(u, q2, 0x44), _mm_shuffle_ps(u, _mm_permute_ps(q2, 0x55), 0x0e)), _mm_shuffle_ps(v, _mm_permute_ps(q2, 0xaa), 0x44)); // e0, e1, f, (rubbish)
        const F4 none = _mm_cmp_ps(sum, _mm_castsi128_ps(_mm_set1_epi32(0x00800000)), _CMP_LT_OQ), inv = _mm_blendv_ps(_mm_div_ps(one, _mm_sqrt_ps(_mm_blendv_ps(sum, one, none))), _mm_setzero_ps(), none); // a direction of no length stays none
        over = _mm_fmadd_ps(here, here, _mm_fmadd_ps(moved, moved, over)); over = _mm_add_ps(over, _mm_mul_ps(sum, sum));
        const __m128i i0 = fixed(_mm_mul_ps(_mm_mul_ps(e0, _mm_permute_ps(inv, 0)), nearly)), i1 = fixed(_mm_mul_ps(_mm_mul_ps(e1, _mm_permute_ps(inv, 0x55)), nearly)), i2 = fixed(_mm_mul_ps(f, _mm_permute_ps(inv, 0xaa))), im = fixed(moved);
        // position and the high halves of the distance's x and y; its z, the third direction, then the two others in 11, 11 and 10 bits
        const __m128i part = _mm_setr_epi32(0x7ff, 0x3ff800, (int)0xffc00000, 0), t0 = _mm_and_si128(_mm_srlv_epi32(i0, down), part), t1 = _mm_and_si128(_mm_srlv_epi32(i1, down), part), lo = _mm_unpacklo_epi32(t0, t1), hi = _mm_unpackhi_epi32(t0, t1);
        const __m128i two = _mm_or_si128(_mm_or_si128(lo, _mm_unpackhi_epi64(lo, lo)), hi); // the two directions packed, in lanes 0 and 1
        const __m128i first = _mm_blend_epi32(_mm_castps_si128(_mm_add_ps(here, _mm_setzero_ps())), _mm_shuffle_epi8(im, _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 6, 7, 2, 3)), 8);
        const __m128i halves = _mm_blend_epi16(_mm_shuffle_epi8(i2, _mm_setr_epi8(2, 3, -1, -1, 10, 11, 6, 7, -1, -1, -1, -1, -1, -1, -1, -1)), _mm_shuffle_epi8(im, _mm_setr_epi8(-1, -1, 10, 11, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1)), 2), second = _mm_unpacklo_epi64(halves, two);
        uint8_t* d = ls + out + i * 32;
        _mm_store_si128((__m128i*)d, _mm_shuffle_epi8(first, at)); _mm_store_si128((__m128i*)(d + 16), _mm_shuffle_epi8(second, at));
    }
    return _mm_movemask_ps(_mm_cmp_ps(_mm_shuffle_ps(over, over, 0xa4), _mm_set1_ps(1e30f), _CMP_NLT_UQ)) == 0; // something beyond the host's numbers: the translation does it over, exactly as the SPU
}
// What the functions below share: numbers and vectors out of local store, the SPU's arithmetic in host registers (MXCSR truncates, as it does), and calls of the program's own functions.
struct Host {
    using V = spu::V; SpuContext& c; uint8_t* ls; uint32_t vm; V top; // vm: the object it works for; top: $1 as it came
    static __forceinline F4 swap(__m128i v) { return _mm_castsi128_ps(_mm_shuffle_epi8(v, _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12))); }
    __forceinline F4 get(uint32_t a) const { return swap(_mm_load_si128((const __m128i*)(ls + (a & 0x3fff0)))); }
    __forceinline uint32_t w(uint32_t a) const { return spu::word(ls, a & 0x3fffc); }
    __forceinline float fl(uint32_t a) const { return _mm_cvtss_f32(_mm_castsi128_ps(_mm_cvtsi32_si128((int)w(a)))); }
    static __forceinline float sub(float a, float b) { return _mm_cvtss_f32(_mm_sub_ss(_mm_set_ss(a), _mm_set_ss(b))); }
    static __forceinline float add(float a, float b) { return _mm_cvtss_f32(_mm_add_ss(_mm_set_ss(a), _mm_set_ss(b))); }
    static __forceinline float mul(float a, float b) { return _mm_cvtss_f32(_mm_mul_ss(_mm_set_ss(a), _mm_set_ss(b))); }
    static __forceinline float num(int32_t v) { return _mm_cvtss_f32(_mm_cvtsi32_ss(_mm_setzero_ps(), v)); }
    static __forceinline bool over(float a, float b) { return _mm_comigt_ss(_mm_set_ss(a), _mm_set_ss(b)); }
    static float share(float a, float b) { // a / (a - b): where between the ends the ray meets the plane
        const V d = _mm_castps_si128(_mm_set1_ps(sub(a, b))); const F4 x = _mm_castsi128_ps(spu::recip(d)), n = _mm_set_ss(a), q = _mm_mul_ss(n, x), e = _mm_fnmadd_ss(q, _mm_castsi128_ps(d), n); return _mm_cvtss_f32(_mm_fmadd_ss(e, x, q)); }
    static __forceinline F4 between(float s, F4 a, F4 b) { return _mm_fmadd_ps(_mm_set1_ps(s), b, _mm_mul_ps(_mm_set1_ps(sub(1.f, s)), a)); }
    static __forceinline F4 splat(uint32_t v) { return _mm_castsi128_ps(_mm_set1_epi32((int)v)); }
    uint32_t reg(int n) const { return spu_word0(c.r[n]); }
    template <class... T> void args(uint32_t sp, T... v) { int n = 3; c.r[1] = _mm_add_epi32(top, _mm_set1_epi32((int)(sp - spu_word0(top)))); ((c.r[n++] = v), ...); }
    static __forceinline V one(uint32_t v) { return spu_pref(v); }
    void call(uint32_t fn, uint32_t ret) { c.r[0] = one(ret); if (spu_call_indirect(c, ls, fn, ret) != ret) [[unlikely]] spu_fatal(c, ret, "a function came back elsewhere (spu_native.h)"); }
    template <SpuFn F> void call(uint32_t fn, uint32_t ret) { c.r[0] = one(ret); if (spu_call_flow(c, ls, F, fn, ret) != ret) [[unlikely]] spu_fatal(c, ret, "a function came back elsewhere (spu_native.h)"); }

    // Where the program has the piece of a level that starts at `key`: through its own cache of 4 ways (Havok's), which loads it if need be. $6 is what the program passes on.
    template <SpuFn Load> uint32_t find(uint32_t sp, uint32_t key, uint32_t cache, uint32_t ones, uint32_t size, uint32_t kind, uint32_t load, uint32_t ret) {
        const uint32_t obj = w(cache), set = w(obj + 80) + (key >> 3 & w(obj + 32)); __m128i* const s = (__m128i*)(ls + (set & 0x3fff0));
        const __m128i eq = _mm_cmpeq_epi32(_mm_load_si128(s + 1), _mm_set1_epi32((int)__builtin_bswap32(key))), at = _mm_and_si128(eq, _mm_load_si128(s));
        const V age = _mm_add_epi32(spu::rev(_mm_load_si128(s + 2)), spu::ld(ls, ones)); _mm_store_si128(s + 2, _mm_andnot_si128(eq, spu::rev(age)));
        const uint64_t two = (uint64_t)_mm_cvtsi128_si64(at) | (uint64_t)_mm_extract_epi64(at, 1); if (const uint32_t r = __builtin_bswap32((uint32_t)two | (uint32_t)(two >> 32))) [[likely]] return r;
        args(sp, spu::ld(ls, cache), one(key), one(size), one(kind), one(set), one(1)); call<Load>(load, ret); return reg(3);
    }
    // Numbers up to 1e12 in, and nothing in here comes near what the host's floats lack
    static bool fine(F4 v) { return _mm_movemask_ps(_mm_cmp_ps(_mm_and_ps(v, _mm_castsi128_ps(_mm_set1_epi32(0x7fffffff))), _mm_set1_ps(1e12f), _CMP_LT_OQ)) == 15; }
};

// The walk through a level's collision tree (Havok's MOPP: a tree written as byte code) along a ray, or along a moving shape's path. The same function is in two programs, some 42 % of wws04 (raycasts) and half of elf04
// (physics). Translated, it saved and loaded some 30 registers for each of its splits and took each byte of the code out of a vector; here the state is a few numbers and the splits are plain recursion.
// The arithmetic is the SPU's, operation by operation, so the results are the same to the last bit; the ends of the tree call the program's own functions (translated) with the registers they expect.
struct MoppAddresses { uint32_t self, ones, cache, types, filter, load; }; // self: the function's own address; the others: constants and functions it uses
template <MoppAddresses A, SpuFn Filter, SpuFn Load> struct Mopp : Host {
    struct Ray { F4 p[2]; }; // both ends, word 0 in lane 0
    struct Node { F4 off; uint32_t shift; float scale; uint32_t add, prop; }; // where the ray's numbers stand against the level's
    using H = Host; using H::c; using H::ls; using H::vm; using H::top; using H::get; using H::w; using H::fl; using H::sub; using H::add; using H::mul; using H::num; using H::over; using H::share; using H::between; using H::reg; using H::args; using H::one; using H::call;
    // The part of the code numbered `chunk` (512 bytes)
    uint32_t part_of(uint32_t sp, uint32_t chunk) { return H::template find<Load>(sp, (chunk << 9) + w(vm + 240), A.cache, A.ones, 512, 5, A.load, A.self + (0xe000 - 0xc9c8)); }
    // An end of the tree: key names what is there
    void leaf(uint32_t sp, uint32_t key) {
        uint32_t child = w(vm + 208); args(sp, spu::ld(ls, vm + 208), one(key), one(sp + 128)); call(w(A.types + (w(child + 12) << 6) + 36), A.self + (0xcd08 - 0xc9c8)); child = reg(3); const V shape = c.r[3];
        const uint32_t filter = w(vm + 116);
        if (filter) { args(sp, one(filter - 16), one(vm + 80), shape, spu::ld(ls, vm + 208), one(key)); call<Filter>(A.filter, A.self + (0xcd40 - 0xc9c8)); if (!(reg(3) >> 24)) return; }
        const uint32_t hits = w(vm + 160); auto depth = [&](uint32_t a, int n) { spu::st(ls, a + 64, _mm_add_epi32(spu::ld(ls, a + 64), _mm_set1_epi32(n))); };
        if (hits) {
            depth(hits, 1); args(sp, shape, one(vm + 80), spu::ld(ls, vm + 160)); call(w(A.types + (w(child + 12) << 6) + 28), A.self + (0xcdb0 - 0xc9c8)); depth(w(vm + 160), -1); if (!(reg(3) >> 24)) return;
            const uint32_t h = w(vm + 160); spu::st(ls, vm + 128, _mm_set1_epi32(1)); spu::st(ls, vm + 144, spu::ld(ls, h + 16)); const uint32_t k = __builtin_bswap32(key); __builtin_memcpy(ls + ((h + w(h + 64) * 4 + 80) & 0x3fffc), &k, 4); return;
        }
        const uint32_t from = w(vm + 192); spu::st(ls, sp + 64, shape); spu::st(ls, sp + 80, one(key)); spu::st(ls, sp + 96, spu::ld(ls, from + 32)); spu::st(ls, sp + 112, spu::ld(ls, vm + 192));
        args(sp, shape, one(vm + 80), one(sp + 64), spu::ld(ls, vm + 176)); call(w(w(child) + 12), A.self + (0xe118 - 0xc9c8)); const uint32_t r = w(vm + 176) + 4; spu::st(ls, vm + 144, spu::rotqby(spu::ld(ls, r), one(r)));
    }
    // Something was hit at this share of the ray: what lies behind it is of no interest
    void shorten(float hit, Ray& ray, const Node& n) { ray.p[1] = _mm_sub_ps(_mm_mul_ps(_mm_sub_ps(between(hit, get(vm + 80), get(vm + 96)), get(w(vm + 48) + 16)), _mm_set1_ps(n.scale)), n.off); }

    void walk(uint32_t sp, uint32_t pc, Ray& ray, Node node, uint32_t chunk) {
        for (;;) {
            const uint8_t* const b = ls + (pc & kSpuLsMask); const uint32_t op = b[0]; const auto at = [](const F4& v, uint32_t axis) { return ((const float*)&v)[axis]; };
            float lo, hi, a, z; uint32_t axis = 999, next, left = 0, right; // hi: up to here the first child reaches, lo: from here on the second
            const auto two = [&](F4 p, F4 q, auto&& f) { a = f(at(p, 0), at(p, 1), at(p, 2)); z = f(at(q, 0), at(q, 1), at(q, 2)); next = pc + 4; right = b[3]; };
            switch (op) {
            case 0: return;
            case 1: case 2: case 3: case 4: { // smaller numbers from here on
                const float s = num(1 << op); const F4 by = _mm_set1_ps(s), v = _mm_setr_ps((float)b[1], (float)b[2], (float)b[3], 0.f); ray.p[0] = _mm_mul_ps(_mm_sub_ps(ray.p[0], v), by); ray.p[1] = _mm_mul_ps(_mm_sub_ps(ray.p[1], v), by);
                node.off = _mm_mul_ps(_mm_add_ps(node.off, v), by); node.shift += op; node.scale = mul(s, node.scale); pc += 4; continue; }
            case 5: pc += 2 + b[1]; continue;
            case 6: pc += 3 + (b[1] << 8 | b[2]); continue;
            case 7: pc += 4 + (b[1] << 16 | b[2] << 8 | b[3]); continue;
            case 9: node.add += b[1]; pc += 2; continue;
            case 10: node.add += b[1] << 8 | b[2]; pc += 3; continue;
            case 11: node.add = (uint32_t)b[1] << 24 | b[2] << 16 | b[3] << 8 | b[4]; pc += 5; continue;
            case 12: chunk = b[1] << 8 | b[2]; pc = part_of(sp, chunk); continue;
            case 13: pc += 5; continue;
            case 0x10: case 0x11: case 0x12: axis = op - 0x10; lo = b[1]; hi = b[2]; a = at(ray.p[0], axis); z = at(ray.p[1], axis); next = pc + 4; right = b[3]; break;
            case 0x13: lo = num(2 * b[1]); hi = num(2 * b[2]); two(ray.p[0], ray.p[1], [](float, float y, float w) { return add(y, w); }); break;
            case 0x14: lo = num(2 * b[1] - 255); hi = num(2 * b[2] - 255); two(ray.p[0], ray.p[1], [](float, float y, float w) { return sub(y, w); }); break;
            case 0x15: lo = num(2 * b[1]); hi = num(2 * b[2]); two(ray.p[0], ray.p[1], [](float x, float, float w) { return add(x, w); }); break;
            case 0x16: lo = num(2 * b[1] - 255); hi = num(2 * b[2] - 255); two(ray.p[0], ray.p[1], [](float x, float, float w) { return sub(x, w); }); break;
            case 0x17: lo = num(2 * b[1]); hi = num(2 * b[2]); two(ray.p[0], ray.p[1], [](float x, float y, float) { return add(x, y); }); break;
            case 0x18: lo = num(2 * b[1] - 255); hi = num(2 * b[2] - 255); two(ray.p[0], ray.p[1], [](float x, float y, float) { return sub(x, y); }); break;
            case 0x19: lo = num(3 * b[1]); hi = num(3 * b[2]); two(ray.p[0], ray.p[1], [](float x, float y, float w) { return add(add(x, y), w); }); break;
            case 0x1a: lo = num(3 * b[1] - 255); hi = num(3 * b[2] - 255); two(ray.p[0], ray.p[1], [](float x, float y, float w) { return sub(add(x, y), w); }); break;
            case 0x1b: lo = num(3 * b[1] - 255); hi = num(3 * b[2] - 255); two(ray.p[0], ray.p[1], [](float x, float y, float w) { return add(sub(x, y), w); }); break;
            case 0x1c: lo = num(3 * b[1] - 510); hi = num(3 * b[2] - 510); two(ray.p[0], ray.p[1], [](float x, float y, float w) { return sub(sub(x, y), w); }); break;
            case 0x20: case 0x21: case 0x22: axis = op - 0x20; hi = b[1]; lo = add(hi, 1.f); a = at(ray.p[0], axis); z = at(ray.p[1], axis); next = pc + 3; right = b[2]; break;
            case 0x23: case 0x24: case 0x25: axis = op - 0x23; lo = b[1]; hi = b[2]; a = at(ray.p[0], axis); z = at(ray.p[1], axis); next = pc + 7; left = b[3] << 8 | b[4]; right = b[5] << 8 | b[6]; break;
            case 0x26: case 0x27: case 0x28: case 0x29: case 0x2a: case 0x2b: { // nothing outside [l, h] on this axis
                float l, h; if (op < 0x29) { axis = op - 0x26; l = b[1]; h = b[2]; pc += 3; }
                else { axis = op - 0x29; const float s = fl(vm + 64), o = at(node.off, axis); auto place = [&](uint32_t v) { return _mm_cvtss_f32(_mm_fmsub_ss(_mm_set_ss(mul(num((int)v), s)), _mm_set_ss(node.scale), _mm_set_ss(o))); };
                    l = place(b[1] << 16 | b[2] << 8 | b[3]); h = place(b[4] << 16 | b[5] << 8 | b[6]); pc += 7; }
                a = at(ray.p[0], axis); z = at(ray.p[1], axis); const bool up = over(z, a); if (up ? over(l, z) || over(a, h) : over(l, a) || over(z, h)) return;
                const F4 p = ray.p[0], q = ray.p[1]; const float a1 = sub(a, h), z1 = sub(z, h), a0 = sub(a, l), z0 = sub(z, l); if (over(0.f, mul(a1, z1))) ray.p[up] = between(share(a1, z1), p, q); if (over(0.f, mul(a0, z0))) ray.p[!up] = between(share(a0, z0), p, q); continue; }
            case 0x50: return leaf(sp, (b[1] + node.add) | (chunk << 8 & w(vm + 224)));
            case 0x51: return leaf(sp, ((b[1] << 8 | b[2]) + node.add) | (chunk << 8 & w(vm + 224)));
            case 0x52: return leaf(sp, ((b[1] << 16 | b[2] << 8 | b[3]) + node.add) | (chunk << 8 & w(vm + 224)));
            case 0x53: return leaf(sp, (((uint32_t)b[1] << 24 | b[2] << 16 | b[3] << 8 | b[4]) + node.add) | (chunk << 8 & w(vm + 224)));
            case 0x60: node.prop = b[1]; [[fallthrough]]; case 0x61: case 0x62: case 0x63: pc += 2; continue; // the game's levels have one property at most, and nobody reads it here
            case 0x64: node.prop = b[1] << 8 | b[2]; [[fallthrough]]; case 0x65: case 0x66: case 0x67: pc += 3; continue;
            case 0x68: node.prop = (uint32_t)b[1] << 24 | b[2] << 16 | b[3] << 8 | b[4]; [[fallthrough]]; case 0x69: case 0x6a: case 0x6b: pc += 5; continue;
            default: if (op >= 0x30 && op < 0x50) return leaf(sp, (op - 0x30 + node.add) | (chunk << 8 & w(vm + 224))); spu_fatal(c, pc, "an unknown instruction (mopp)");
            }
            if (over(hi, a) && over(hi, z)) { pc = next + left; continue; }
            if (over(a, lo) && over(z, lo)) { pc = next + right; continue; }
            // both children: the nearer one first, with the part of the ray that is in it
            const float al = sub(a, lo), zl = sub(z, lo), ah = sub(a, hi), zh = sub(z, hi); const F4 p = ray.p[0], q = ray.p[1]; Ray part = ray; const bool up = over(zl, al), low = over(0.f, mul(al, zl)), high = over(0.f, mul(ah, zh));
            const bool cut = up ? low : high; const uint32_t first = up ? left : right, second = up ? right : left; if (cut) part.p[1] = between(up ? share(al, zl) : share(ah, zh), p, q);
            walk(sp - 672, next + first, part, node, chunk); const uint32_t base = part_of(sp, chunk); pc = ((next + right & 511) | base) - right + second; // the code may have moved
            if (up ? high : low) ray.p[0] = between(up ? share(ah, zh) : share(al, zl), p, q);
            if (const float hit = fl(vm + 144); over(1.f, hit)) { shorten(hit, ray, node); if (axis <= 2 && (up ? over(hi, at(ray.p[1], axis)) : over(at(ray.p[1], axis), lo))) return; }
        }
    }
};
template <MoppAddresses A, SpuFn Filter, SpuFn Load> bool mopp(SpuContext& c, uint8_t* ls) {
    Mopp<A, Filter, Load> m{ { c, ls, spu_word0(c.r[3]), c.r[1] } }; const uint32_t node = spu_word0(c.r[4]), at = spu_word0(c.r[6]) & 0x3fff0, sp = spu_word0(c.r[1]) - 672; const spu::V link = c.r[0];
    typename Mopp<A, Filter, Load>::Ray ray{ { m.get(at), m.get(at + 16) } }; typename Mopp<A, Filter, Load>::Node n{ m.get(node), m.w(node + 16), m.fl(node + 20), m.w(node + 24), m.w(node + 28) };
    const auto fine = Host::fine; // else the translation does it
    if (!fine(ray.p[0]) || !fine(ray.p[1]) || !fine(n.off) || !fine(m.get(m.vm + 80)) || !fine(m.get(m.vm + 96)) || !fine(_mm_set_ps(n.scale, m.fl(m.vm + 64), m.fl(m.vm + 144), 0.f)) || !fine(m.get(m.w(m.vm + 48) + 16))) return false;
    m.walk(sp, spu_word0(c.r[5]), ray, n, spu_word0(c.r[7])); c.r[0] = link; c.r[1] = m.top;
    for (int i = 0; i < 2; i++) _mm_store_si128((__m128i*)(ls + at + i * 16), _mm_castps_si128(m.swap(_mm_castps_si128(_mm_add_ps(ray.p[i], _mm_setzero_ps()))))); return true;
}
// The other tree, the game's own (a k-d tree in pages of 256 bytes; 8 bytes a node): which of the boxes in it a line from one point to another goes through, the nearest first. In the same two programs, a quarter of what
// was left of them. A node is a plane (its two sides as 16-bit parts of the level's size) or a box to look at; the object it works for is asked how much of the line is still of interest, and told of each box that is hit.
struct TreeAddresses { uint32_t self, ones, cache, stack, load; };
template <TreeAddresses A, SpuFn Load> bool tree(SpuContext& c, uint8_t* ls) {
    using spu::V; Host h{ c, ls, spu_word0(c.r[8]), c.r[1] }; const V who = c.r[8], link = c.r[0]; const uint32_t sp = spu_word0(c.r[1]) - 496, many = spu_word0(c.r[9]);
    struct Later { uint32_t node; float near, far; } later[256]; uint32_t n = 0; if (many > 256) return false;
    auto set = [](uint32_t v) { return _mm_castsi128_ps(_mm_set1_epi32((int)v)); }; const F4 none = _mm_setzero_ps(), ones = _mm_set1_ps(1.f);
    const F4 size = h.get(spu_word0(c.r[4])), low = h.get(spu_word0(c.r[5])), from = h.get(spu_word0(c.r[6])), to = h.get(spu_word0(c.r[7])); if (!h.fine(size) || !h.fine(low) || !h.fine(from) || !h.fine(to)) return false;
    F4 dir = _mm_sub_ps(to, from); const F4 q = _mm_mul_ps(dir, dir); const float len2 = h.add(h.add(_mm_cvtss_f32(q), _mm_cvtss_f32(_mm_movehl_ps(q, q))), _mm_cvtss_f32(_mm_movehdup_ps(q))); float len = 0;
    if (len2 != 0) { const F4 l = _mm_set1_ps(len2), x = _mm_castsi128_ps(spu::rsqrt(_mm_castps_si128(l))), k = _mm_fmadd_ps(_mm_fnmadd_ps(l, _mm_mul_ps(x, x), ones), _mm_mul_ps(x, _mm_set1_ps(.5f)), x); len = _mm_cvtss_f32(_mm_mul_ss(l, k)); dir = _mm_mul_ps(dir, k); }
    const F4 flat = _mm_cmpeq_ps(dir, none), d = _mm_blend_ps(dir, ones, 8), x = _mm_castsi128_ps(spu::recip(_mm_castps_si128(d)));
    const F4 inv = _mm_andnot_ps(flat, _mm_blend_ps(_mm_fmadd_ps(_mm_fnmadd_ps(x, d, ones), x, x), none, 8)), slope = _mm_mul_ps(size, inv), base = _mm_mul_ps(_mm_sub_ps(low, from), inv), step = _mm_mul_ps(slope, set(0x37800080)); // 1 / 65535
    { const F4 a = set(0x7fffffff), m = _mm_max_ps(_mm_and_ps(slope, a), _mm_and_ps(base, a)); if (_mm_movemask_ps(_mm_cmp_ps(m, _mm_set1_ps(1e30f), _CMP_LT_OQ)) != 15) return false; } // so nearly along an axis: the translation
    const F4 stand = _mm_cmpeq_ps(inv, none), back = _mm_cmp_ps(none, inv, _CMP_GT_OQ), sized = _mm_mul_ps(size, set(0x37800080)); const int along = _mm_movemask_ps(flat), up = _mm_movemask_ps(_mm_cmp_ps(dir, none, _CMP_GT_OQ));
    const float whole = _mm_cvtss_f32(set(0x477fff00)), part = _mm_cvtss_f32(_mm_castsi128_ps(spu::recip(_mm_castps_si128(_mm_set1_ps(whole))))), little = _mm_cvtss_f32(set(0x38d1b717));
    const auto at = [](const F4& v, uint32_t i) { return ((const float*)&v)[i]; };
    const auto page = [&](uint32_t a) { return h.template find<Load>(sp, a & ~255u, A.cache, A.ones, 256, 0, A.load, A.self + (0x7478 - 0x6c58)) + (a & 255); };
    const auto ask = [&](uint32_t fn, uint32_t ret) { h.args(sp, who); h.call(h.w(h.w(h.vm) + fn), A.self + ret); };
    const auto rest = [&] { ask(16, 0x6e68 - 0x6c58); return h.mul(len, _mm_cvtss_f32(_mm_castsi128_ps(_mm_shuffle_epi32(c.r[3], 0xff)))); };
    uint32_t cur = spu_word0(c.r[3]), a = page(cur); const V kept = spu::ld(ls, A.stack); spu::st(ls, A.stack, _mm_add_epi32(kept, _mm_set1_epi32((int)((many * 16 + 127) & ~127u)))); // the room for `later`, which others must find taken
    uint32_t n0 = h.w(a), n1 = h.w(a + 4); float near = 0, far = len, cut = rest(); if (!h.over(len, cut)) cut = len;
    for (;;) {
        if (n0 >> 31) { // a plane
            const uint32_t axis = n0 & 3, left = cur + (n0 & 0x7ffffffc), right = left + 8; const float hi = h.num((int)(n1 >> 16)), lo = h.num((int)(n1 & 0xffff));
            if (along >> axis & 1) { // the line stays at one place on this axis
                const auto place = [&](float v) { const float s = h.mul(v, part); return _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(at(size, axis)), _mm_fmadd_ss(_mm_fnmadd_ss(_mm_set_ss(s), _mm_set_ss(whole), _mm_set_ss(v)), _mm_set_ss(part), _mm_set_ss(s)), _mm_set_ss(at(low, axis)))); };
                const float p = at(from, axis); const bool r = !h.over(h.sub(place(hi), little), p), l = !h.over(p, h.add(place(lo), little));
                if (l && r) later[n++] = { right, near, far }; else if (!l && !r) goto next; cur = l ? left : right;
            } else {
                const F4 s = _mm_set_ss(at(step, axis)), b = _mm_set_ss(at(base, axis)); const float th = _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(hi), s, b)), tl = _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(lo), s, b)); const bool pos = up >> axis & 1;
                const uint32_t first = pos ? left : right, second = pos ? right : left; const float ends = pos ? tl : th, starts = pos ? th : tl; cur = first;
                if (h.over(near, ends)) cur = second;
                else if (!h.over(starts, cut)) { later[n++] = { second, h.over(starts, near) ? starts : near, far }; if (h.over(far, ends)) far = ends; cut = rest(); if (!h.over(far, cut)) cut = far; }
            }
            if (n > 255) [[unlikely]] spu_fatal(c, A.self, "more planes than it has room for (spu_native.h)");
            a = page(cur); n0 = h.w(a); n1 = h.w(a + 4); continue;
        }
        if (n0 != 0x7fffffff) { // a box: its six sides
            const __m128i v = _mm_load_si128((const __m128i*)(ls + (page(cur + n1) & 0x3fff0)));
            const F4 bl = _mm_fmadd_ps(sized, _mm_cvtepi32_ps(_mm_shuffle_epi8(v, _mm_setr_epi8(1, 0, -1, -1, 3, 2, -1, -1, 5, 4, -1, -1, 7, 6, -1, -1))), low), bh = _mm_fmadd_ps(sized, _mm_cvtepi32_ps(_mm_shuffle_epi8(v, _mm_setr_epi8(9, 8, -1, -1, 11, 10, -1, -1, 13, 12, -1, -1, 15, 14, -1, -1))), low);
            const F4 th = _mm_mul_ps(_mm_sub_ps(bh, from), inv), tl = _mm_mul_ps(_mm_sub_ps(bl, from), inv), outside = _mm_or_ps(_mm_cmp_ps(from, bh, _CMP_GT_OQ), _mm_cmp_ps(bl, from, _CMP_GT_OQ));
            const F4 out = _mm_blendv_ps(_mm_blendv_ps(th, tl, back), set(0x7f7fffed), stand), in = _mm_blendv_ps(_mm_blendv_ps(tl, th, back), set(0xff7fffed), stand);
            const auto low3 = [](F4 v) { const F4 m = _mm_min_ss(v, _mm_movehdup_ps(v)); return _mm_min_ss(m, _mm_movehl_ps(v, v)); }; const auto high3 = [](F4 v) { const F4 m = _mm_max_ss(v, _mm_movehdup_ps(v)); return _mm_max_ss(m, _mm_movehl_ps(v, v)); };
            const F4 e = _mm_min_ss(low3(out), _mm_set_ss(cut)), s = _mm_max_ss(high3(in), _mm_set_ss(near));
            if (_mm_comigt_ss(e, s) ? !(_mm_movemask_ps(_mm_and_ps(stand, outside)) & 7) : (_mm_movemask_ps(_mm_andnot_ps(outside, stand)) & 7) == 7) { h.args(sp, who, spu::pref(n0)); h.call(h.w(h.w(h.vm) + 8), A.self + (0x73a8 - 0x6c58)); }
        }
    next:
        for (;;) { // what was put off
            if (!n) { spu::st(ls, A.stack, kept); ask(12, 0x7178 - 0x6c58); const uint32_t yes = spu_word0(c.r[3]) >> 24 != 0; c.r[3] = _mm_set1_epi32((int)yes); c.r[0] = link; c.r[1] = h.top; return true; }
            const Later l = later[--n]; cur = l.node; a = page(cur); n0 = h.w(a); n1 = h.w(a + 4); near = l.near; far = l.far; cut = rest(); if (!h.over(far, cut)) cut = far; if (h.over(cut, near)) break;
        }
    }
}

// The tasks that write a frame's drawing commands start each other: visible surfaces (elf13) -> geometry (elf08) -> lights (elf09) -> for each lamp its visible surfaces (elf13) -> its shadow map (elf06). The main thread waits
// for the last. Geometry takes 2 to 3 ms, in which hardly anything else has work, and the lights need nothing from it: at its very end it hands on the list of visible lights, which elf13 had made for both, and starts
// them (0c94c to 0ca64). Here that happens first, so that lights and shadows are done beside the geometry. This stands in front of the first function it calls once its own data has arrived (from 0c914), with the same
// stack. The word that says there are lights to start is cleared, so the end leaves it out. Registers and channels are as before. False always: the function itself follows.
template <SpuFn Transfer, SpuFn Create> bool lights_first(SpuContext& c, uint8_t* ls) {
    if (!c.lights_first || spu_word0(c.r[0]) != 0xc918 || c.busy) return false; Host h{ c, ls, 0, c.r[1] }; const uint32_t sp = spu_word0(c.r[1]);
    if (!h.w(0x1bcdc) || h.w(sp) != sp + 176) return false;                // nothing to start; or not the stack it should be
    alignas(64) spu::V regs[128]; __builtin_memcpy(regs, c.r, sizeof regs); const SpuMfcParams mfc = c.mfc; const uint32_t mask = c.tag_mask, update = c.tag_update, asked = c.tag_requested; const spu::V a = spu::ld(ls, sp + 32), b = spu::ld(ls, sp + 48);
    const auto four = [](uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3) { return _mm_set_epi32((int)w0, (int)w1, (int)w2, (int)w3); };
    const auto put = [&](uint32_t v, uint32_t ea, uint32_t ret) { spu::st(ls, sp + 48, _mm_set1_epi32((int)v)); h.args(sp, spu_pref(sp + 48 + (ea & 15)), four(0, ea, 0, 0), spu_pref(4), _mm_setzero_si128(), spu_pref(0x20)); h.template call<Transfer>(0xd098, ret); };
    put(h.w(0x1bd10), h.w(0x1bce0) + 0xa0c, 0xc9b0); put(h.w(0x1bd0c), h.w(0x1bce0) + 0xa10, 0xc9e4); // where the lights are, and how many
    do { h.args(sp, four(0, h.w(0x1bce8), 0, 0), spu_pref(sp + 48), four(0, h.w(0x1bcf0), h.w(0x1bcf4), h.w(0x1bcf8)), _mm_setzero_si128(), _mm_setzero_si128(), _mm_setzero_si128());
        c.r[9] = four(h.w(0x1bce0), h.w(0x1bce4), h.w(0x1bcf4), h.w(0x1bcec)); h.template call<Create>(0x11c50, 0xca60); } while (spu_word0(c.r[3]) == 0x80410901); // no room among the tasks yet
    __builtin_memset(ls + 0x1bcdc, 0, 4); spu::st(ls, sp + 32, a); spu::st(ls, sp + 48, b); __builtin_memcpy((void*)c.r, regs, sizeof regs); c.mfc = mfc; c.tag_mask = mask; c.tag_update = update; c.tag_requested = asked; return false;
}

// Gfx.LightProbes (wws05), 044b0: the light at a place, some 860 times a frame in a fight. $3 {two weights, the farthest a point may be (squared), how many points, -, the points, a turn}, $4 the place, $5 the result: nine
// vectors. It looks for the four nearest of some 1900 points in a tree, mixes them by distance and turns the mix as the camera is turned (35 numbers, the same for all objects of a frame). For an object that stands still the
// mix is as it was in the last frame, so mixes are kept, by everything they depend on: the place, the weights and the four points themselves; of the other points only the number and the first one, for they come with the
// level. The turn is made here each time, in the order of the translation. Steps: the translation, which does the work for whatever is new. One table for all workers; an entry is only read and written whole (its number is
// odd while somebody writes).
struct Light { uint32_t turn, next; uint16_t point[4]; uint64_t key, points; __m128i mix[9]; }; // the numbers' bytes as in local store
SPUOP uint64_t stir(uint64_t a, uint64_t b) { const unsigned __int128 m = (unsigned __int128)(a ^ 0xA0761D6478BD642Full) * (b ^ 0xE7037ED1A0B428DBull); return (uint64_t)m ^ (uint64_t)(m >> 64); }
SPUOP uint64_t stir(uint64_t h, const uint8_t* p, uint32_t n) { uint64_t g = h ^ 0x9E3779B97F4A7C15ull; for (; n >= 32; n -= 32, p += 32) { uint64_t v[4]; __builtin_memcpy(v, p, 32); h = stir(h ^ v[0], v[1]); g = stir(g ^ v[2], v[3]); } if (n) { uint64_t v[2]; __builtin_memcpy(v, p, 16); h = stir(h ^ v[0], v[1]); } return stir(h, g); }
template <SpuFn Steps> bool light(SpuContext& c, uint8_t* ls) {
    alignas(64) static Light table[2048][2]; const uint32_t self = spu_word0(c.r[3]) & 0x3ffff, out = spu_word0(c.r[5]) & 0x3fff0, sp = spu_word0(c.r[1]) & 0x3fff0; if (self & 15 || sp < 2400 || out > kSpuLsSize - 144) return false;
    const uint32_t n = spu::word(ls, self + 12), points = spu::word(ls, self + 20), turned = spu::word(ls, self + 24), link = spu_word0(c.r[0]) & 0x3fffc;
    if (n < 6 || n > 2600 || (points | turned) & 15 || points > kSpuLsSize - (n + 1) * 96 || turned > kSpuLsSize - 144) return false;
    alignas(16) uint8_t what[32]; _mm_store_si128((__m128i*)what, c.r[4]); _mm_store_si128((__m128i*)(what + 16), _mm_load_si128((const __m128i*)(ls + self)));
    uint64_t key = stir(n, what, 32); key = stir(key, ls + points + 96, 96); key |= 1;
    Light* const e = table[key >> 53]; const auto four = [&](const uint16_t* p) { uint64_t h = 1; for (int i = 0; i < 4; i++) h = stir(h + p[i], ls + points + p[i] * 96u, 96); return h; };
    for (int k = 0; k < 2; k++) {
        const uint32_t turn = __atomic_load_n(&e[k].turn, __ATOMIC_ACQUIRE); if (turn & 1 || e[k].key != key) continue;
        uint16_t p[4]; __m128i m[9]; __builtin_memcpy(p, e[k].point, sizeof p); const uint64_t was = e[k].points; for (int i = 0; i < 9; i++) m[i] = _mm_load_si128(&e[k].mix[i]);
        __atomic_thread_fence(__ATOMIC_ACQUIRE); if (__atomic_load_n(&e[k].turn, __ATOMIC_RELAXED) != turn || p[0] > n || p[1] > n || p[2] > n || p[3] > n || four(p) != was) continue;
        F4 v[9]; for (int i = 0; i < 9; i++) v[i] = Host::swap(m[i]); const uint8_t* const t = ls + turned; const auto put = [&](int i, F4 x) { _mm_store_si128((__m128i*)(ls + out + i * 16), _mm_castps_si128(Host::swap(_mm_castps_si128(x)))); };
        const auto by = [&](int i) { return Host::splat(spu::word(t, (uint32_t)i * 4)); }; _mm_store_si128((__m128i*)(ls + out), m[0]);
        for (int i = 0; i < 3; i++) { F4 x = _mm_mul_ps(v[1], by(1 + i)); for (int j = 1; j < 3; j++) x = _mm_fmadd_ps(v[1 + j], by(1 + i + j * 3), x); put(1 + i, _mm_add_ps(x, _mm_setzero_ps())); }
        for (int i = 0; i < 5; i++) { F4 x = _mm_mul_ps(v[4], by(10 + i)); for (int j = 1; j < 5; j++) x = _mm_fmadd_ps(v[4 + j], by(10 + i + j * 5), x); put(4 + i, _mm_add_ps(x, _mm_setzero_ps())); }
        return true;
    }
    const __m128i back = c.r[0]; const uint32_t came = Steps(c, ls, 0x44b0); c.r[0] = back; // the translation returns the address and leaves the register as its last call had it
    if (came != link) [[unlikely]] spu_fatal(c, link, "a function came back elsewhere (spu_native.h)");
    uint16_t p[4]; for (int i = 0; i < 4; i++) { const uint32_t a = spu::word(ls, sp - 2128 + 32 + i * 4) - points; if (a % 96 || a / 96 > n || !a) return true; p[i] = (uint16_t)(a / 96); } // the four and the mix are still on its stack; fewer than four: not kept
    Light& to = e[e[0].key == key ? 0 : e[1].key == key ? 1 : __atomic_fetch_add(&e[0].next, 1, __ATOMIC_RELAXED) & 1]; uint32_t turn = __atomic_load_n(&to.turn, __ATOMIC_RELAXED);
    if (turn & 1 || !__atomic_compare_exchange_n(&to.turn, &turn, turn + 1, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) return true;
    __atomic_thread_fence(__ATOMIC_RELEASE); to.key = key; to.points = four(p); __builtin_memcpy(to.point, p, sizeof p); for (int i = 0; i < 9; i++) _mm_store_si128(&to.mix[i], _mm_load_si128((const __m128i*)(ls + sp - 2128 + 208 + i * 16)));
    __atomic_store_n(&to.turn, turn + 2, __ATOMIC_RELEASE); return true;
}

// elf13, what is in view: does the box (its least and its greatest corner) lie wholly behind one of `n` planes? 1, 0, or -1 if the host cannot say (numbers of 2^62 and more). The sums are in the program's order.
SPUOP int behind(const uint8_t* ls, uint32_t planes, uint32_t n, spu::V least, spu::V most) {
    if (planes & 15 || planes > kSpuLsSize - 192 || n - 1 > 11) return -1;
    const F4 lo = _mm_castsi128_ps(least), hi = _mm_castsi128_ps(most), zero = _mm_setzero_ps(), corners = spu::look(spu::look(spu::none(), least), most);
    for (uint32_t i = 0; i < n; i += 4, planes += 64) {
        F4 w = _mm_castsi128_ps(spu::ld(ls, planes)), z = _mm_castsi128_ps(spu::ld(ls, planes + 16)), y = _mm_castsi128_ps(spu::ld(ls, planes + 32)), x = _mm_castsi128_ps(spu::ld(ls, planes + 48)); _MM_TRANSPOSE4_PS(w, z, y, x); // the first number is in the last lane
        if (spu::beyond<62>(_mm_add_ps(_mm_fmadd_ps(x, x, _mm_mul_ps(y, y)), _mm_fmadd_ps(z, z, _mm_fmadd_ps(w, w, corners))))) [[unlikely]] return -1;
        const auto part = [&](F4 p, F4 a, F4 b) { return _mm_mul_ps(p, _mm_blendv_ps(b, a, _mm_cmplt_ps(p, zero))); };
        const F4 at = _mm_add_ps(_mm_add_ps(_mm_add_ps(part(x, _mm_permute_ps(lo, 0xff), _mm_permute_ps(hi, 0xff)), part(y, _mm_permute_ps(lo, 0xaa), _mm_permute_ps(hi, 0xaa))), part(z, _mm_permute_ps(lo, 0x55), _mm_permute_ps(hi, 0x55))), w);
        const uint32_t out = (uint32_t)_mm_movemask_ps(_mm_cmplt_ps(at, zero)); if (n - i >= 4 ? out : out & ((1u << (n - i)) - 1)) return 1;
    }
    return 0;
}

// wws01, sprites, 06918: from the middle of a sprite to each of its four corners, as a direction (length 1), mixed with the direction `ahead` by the third number at frame + 2528, and brought to length 1 again: to $1 + 128.
// The program does one corner after the other; here the four go together, each through the same steps in the same order. The places in the picture (the halves of `uv`) go to $1 + 192. last, square: registers it leaves.
SPUOP bool corners(uint8_t* ls, uint32_t sp, uint32_t frame, spu::V a, spu::V b, spu::V c, spu::V d, spu::V middle, spu::V ahead, spu::V uv, spu::V& last, spu::V& square) {
    const auto f = [](spu::V v) { return _mm_castsi128_ps(v); }; const auto i = [](F4 v) { return _mm_castps_si128(v); }; if (sp > kSpuLsSize - 256) return false;
    F4 w = _mm_sub_ps(f(a), f(middle)), z = _mm_sub_ps(f(b), f(middle)), y = _mm_sub_ps(f(c), f(middle)), x = _mm_sub_ps(f(d), f(middle)); _MM_TRANSPOSE4_PS(w, z, y, x); // the first number is in the last lane
    const F4 one = _mm_set1_ps(1.f), half = _mm_set1_ps(.5f), zero = _mm_setzero_ps(), ax = _mm_permute_ps(f(ahead), 0xff), ay = _mm_permute_ps(f(ahead), 0xaa), az = _mm_permute_ps(f(ahead), 0x55), share = Host::splat(spu::word(ls, (frame + 2528 & 0x3fff0) + 8));
    F4 far = spu::look(spu::look(spu::look(spu::look(spu::look(spu::none(), i(x)), i(y)), i(z)), ahead), i(share));
    const auto unit = [&] {
        const F4 length = _mm_add_ps(_mm_add_ps(_mm_mul_ps(x, x), _mm_mul_ps(y, y)), _mm_mul_ps(z, z)), e = f(spu::rsqrt(i(length))); far = spu::look(far, i(e));
        const F4 r = _mm_fmadd_ps(_mm_fnmadd_ps(length, _mm_mul_ps(e, e), one), _mm_mul_ps(e, half), e); x = _mm_add_ps(_mm_mul_ps(x, r), zero); y = _mm_add_ps(_mm_mul_ps(y, r), zero); z = _mm_add_ps(_mm_mul_ps(z, r), zero); };
    unit(); x = _mm_fmadd_ps(_mm_sub_ps(x, ax), share, ax); y = _mm_fmadd_ps(_mm_sub_ps(y, ay), share, ay); z = _mm_fmadd_ps(_mm_sub_ps(z, az), share, az);
    const F4 xx = _mm_add_ps(_mm_mul_ps(x, x), zero), yy = _mm_add_ps(_mm_mul_ps(y, y), zero), zz = _mm_add_ps(_mm_mul_ps(z, z), zero); // of the third corner, for the registers
    const F4 aw = _mm_permute_ps(f(ahead), 0), bw = _mm_fmadd_ps(_mm_sub_ps(zero, aw), share, aw), ww = _mm_add_ps(_mm_mul_ps(bw, bw), zero);
    unit(); if (spu::beyond<30>(far)) [[unlikely]] return false; // nothing is written yet: the program does it
    w = zero; F4 n0 = w, n1 = z, n2 = y, n3 = x; _MM_TRANSPOSE4_PS(n0, n1, n2, n3); const F4 n[4] = { n0, n1, n2, n3 }; for (uint32_t k = 0; k < 4; k++) spu::st(ls, sp + 128 + k * 16, i(n[k]));
    const auto put = [&](uint32_t at, spu::V two) { spu::st(ls, sp + at, _mm_unpackhi_epi64(_mm_setzero_si128(), two)); }; // {u, v, 0, 0}
    put(192, _mm_shuffle_epi32(uv, _MM_SHUFFLE(3, 2, 0, 0))); put(208, _mm_shuffle_epi32(uv, _MM_SHUFFLE(1, 2, 0, 0))); put(224, _mm_shuffle_epi32(uv, _MM_SHUFFLE(1, 0, 0, 0))); put(240, _mm_shuffle_epi32(uv, _MM_SHUFFLE(3, 0, 0, 0)));
    square = i(_mm_setr_ps(ww[2], zz[2], yy[2], xx[2])); last = _mm_shuffle_epi32(square, 0x4e); return true;
}

// elf19, the sound mixer, 04800: a voice at another pitch. $3 {the step from sample to sample, the place between two samples, -, -}, $4 the samples (32-bit numbers), $5 where to, $6 how many (a multiple of 8): each from the
// four around it, by the weights for its 256th (4 a row, from 104f0). The program looks for the samples and turns them into place four rows at a time; the host reads them where they are. The order of the sums is the program's.
SPUOP bool resample(SpuContext& c, uint8_t* ls) {
    const uint32_t state = spu_word0(c.r[3]) & 0x3fff0, from = spu_word0(c.r[4]) - 12, count = spu_word0(c.r[6]); uint32_t to = spu_word0(c.r[5]) & 0x3fff0;
    if (from & 3 || from > kSpuLsSize || !count || count & 7 || count > 4096 || to > kSpuLsSize - count * 4) return false;
    const F4 st = Host::swap(_mm_load_si128((const __m128i*)(ls + state))), step = _mm_permute_ps(st, 0), place = _mm_permute_ps(st, 0x55), four = _mm_mul_ps(_mm_set1_ps(4.f), step), end = _mm_fmadd_ps(step, _mm_set1_ps((float)count), place);
    if (!(_mm_movemask_ps(_mm_and_ps(_mm_cmpge_ps(step, _mm_setzero_ps()), _mm_and_ps(_mm_cmpge_ps(place, _mm_setzero_ps()), _mm_cmplt_ps(end, _mm_set1_ps(65536.f))))) & 1)) return false;
    if (from + ((uint32_t)_mm_cvttss_si32(end) + 8) * 4 > kSpuLsSize || to < from + ((uint32_t)_mm_cvttss_si32(end) + 8) * 4 && from < to + count * 4) return false;
    F4 at = _mm_fmadd_ps(_mm_setr_ps(0, 1, 2, 3), step, place), most = _mm_setzero_ps();
    for (uint32_t i = 0; i < count; i += 4, to += 16, at = _mm_add_ps(at, four)) {
        alignas(16) uint32_t n[4], w[4]; const __m128i fine = _mm_cvttps_epi32(_mm_mul_ps(at, _mm_set1_ps(4096.f))); _mm_store_si128((__m128i*)n, _mm_srli_epi32(fine, 12)); _mm_store_si128((__m128i*)w, _mm_and_si128(fine, _mm_set1_epi32(0xff0)));
        F4 v[4]; for (int k = 0; k < 4; k++) { v[k] = _mm_mul_ps(Host::swap(_mm_load_si128((const __m128i*)(ls + 0x104f0 + w[k]))), Host::swap(_mm_loadu_si128((const __m128i*)(ls + from + n[k] * 4)))); }
        _MM_TRANSPOSE4_PS(v[0], v[1], v[2], v[3]); const F4 sum = _mm_add_ps(_mm_add_ps(_mm_add_ps(v[2], v[0]), _mm_add_ps(v[1], v[3])), _mm_setzero_ps()); most = _mm_fmadd_ps(sum, sum, most);
        _mm_store_si128((__m128i*)(ls + to), _mm_castps_si128(Host::swap(_mm_castps_si128(sum))));
    }
    if (_mm_movemask_ps(_mm_cmp_ps(most, _mm_set1_ps(0x1p100f), _CMP_NLT_UQ))) return false; // beyond the host's numbers: the program does it all again, for nothing it reads has changed
    const F4 rest = _mm_sub_ps(end, _mm_cvtepi32_ps(_mm_cvttps_epi32(end))); const uint32_t r = __builtin_bswap32((uint32_t)_mm_cvtsi128_si32(_mm_castps_si128(rest))); __builtin_memcpy(ls + state + 4, &r, 4); return true;
}
// Geometry on two or three threads. It goes through the frame's list of things to draw, some 850 in a fight, once and in order, and writes their commands: nine tenths of its time, for which the main thread waits. This cuts the list.
// What makes that safe is the program's own: the commands go into blocks of memory, each ends with a jump to the next, and at the start of each stands a gate that whoever reads the commands waits at until the block is
// complete. The first thing geometry does in a frame is to write down every state of the graphics chip that it keeps track of. So each part after the first begins in a block of its own with all of that once more, as if it were the
// beginning, and the one before it ends with a jump there, as it otherwise does to what comes after geometry. All take their blocks from the same store, as other tasks do beside them; the numbers by which the graphics chip
// gives them back are divided too: the earlier a part, the lower. Everything is done by the program's own functions. In front of the function that goes through the list (0abc8, called from 0cbf4: $3 the writer, $4 the list).
template <SpuFn Loop, SpuFn NewBlock, SpuFn Reset, SpuFn Finish> struct Halves {
    enum : uint32_t { GATE = 0x40, NEXT = 0x44, BLOCK = 0x54, NUMBER = 0x5c, LAST = 0x64, /* of the writer */ FROM = 8, TO = 12, /* of the list */ RETURN = 0xcbf8 };
    static __forceinline void set(uint8_t* ls, uint32_t a, uint32_t v) { *(uint32_t*)(ls + (a & 0x3fffc)) = __builtin_bswap32(v); }
    static uint32_t first(SpuContext& c, uint8_t* ls, uint32_t) { // on another thread
        Host h{ c, ls, 0, c.r[1] }; const uint32_t writer = h.reg(3), sp = h.reg(1); h.template call<Loop>(0xabc8, RETURN); h.args(sp, spu_pref(writer)); h.template call<Finish>(0x6c60, 0xc940); return 0;
    }
    static uint32_t between(SpuContext& c, uint8_t* ls, uint32_t) { // on a third one: it begins like the last part and ends like the first
        alignas(64) spu::V regs[128]; __builtin_memcpy(regs, (const void*)c.r, sizeof regs); Host h{ c, ls, 0, c.r[1] }; h.args(h.reg(1), spu_pref(h.reg(3))); h.template call<Reset>(0x5310, 0xc898); __builtin_memcpy((void*)c.r, regs, sizeof regs); return first(c, ls, 0);
    }
    static bool run(SpuContext& c, uint8_t* ls) {
        SpuBeside* const b = c.beside; if (!b || c.busy || spu_word0(c.r[0]) != RETURN) return false; Host h{ c, ls, 0, c.r[1] };
        const uint32_t writer = h.reg(3), list = h.reg(4), sp = h.reg(1), from = h.w(list + FROM), to = h.w(list + TO); if (to < from || to - from < 128 || h.w(writer + LAST) < h.w(writer + NUMBER) + 256 || !h.w(writer + GATE) || !h.w(writer + NEXT)) return false;
        const uint32_t last = h.w(writer + LAST); SpuBeside* const d = to - from >= 256 && last - h.w(writer + NUMBER) >= 384 ? b->next : nullptr; b->items = to - from;
        const auto place = [&](uint32_t share) { return from + 32 + (uint32_t)((uint64_t)(to - from - 64) * (share > 1024 ? 1024 : share) >> 10); }; const uint32_t one = place(d || !b->next ? b->share : 512), two = d ? place(b->share + d->share) : one;
        alignas(64) spu::V regs[128]; __builtin_memcpy(regs, (const void*)c.r, sizeof regs); const auto back = [&] { __builtin_memcpy((void*)c.r, regs, sizeof regs); }; const auto block = [&](uint32_t ret) { h.args(sp, spu_pref(writer), spu_pref(0x40000000)); h.template call<NewBlock>(0x8f38, ret); back(); };
        const auto give = [&](SpuBeside& x, uint32_t end, uint32_t numbers, SpuFn work) { // the part that begins in this block and at this place of the list, up to `end`, to another thread
            SpuContext& o = *x.c; void* const user = o.user; __builtin_memcpy((void*)&o, (const void*)&c, sizeof o); o.user = user; o.ls = x.ls; o.beside = nullptr; __builtin_memcpy(x.ls, ls, kSpuLsSize); set(x.ls, list + TO, end); set(x.ls, writer + LAST, numbers);
            set(ls, writer + GATE, 0); set(ls, writer + NUMBER, numbers); block(0x8ff4); // the first block of the next part. It leaves a jump in the one before, which that part writes over, and as it knows of no gate, that stays closed
            set(x.ls, writer + NEXT, h.w(writer + BLOCK)); set(ls, list + FROM, end); x.start(x, work); };
        block(0x8ff4); // what there is so far is complete; from here on for the first part
        const uint32_t number = h.w(writer + NUMBER); give(*b, one, d ? number + (last - number) / 3 : number + (last - number) / 2, &first); if (d) give(*d, two, number + (last - number) / 3 * 2, &between);
        h.args(sp, spu_pref(writer)); h.template call<Reset>(0x5310, 0xc898); back(); h.template call<Loop>(0xabc8, RETURN);
        b->wait(*b); back(); return true;
    }
};

// The corners of a convex body in elf01 (Havok's collisions, steps of the physics). In a long step one task has a single pair, one body against a piece of the level: a hundred triangles, 35 us each, while the other five tasks wait
// (recorded on 29 December: 2.4 to 4.9 ms). For each triangle it asks 9 times which corner is the farthest in some direction (Support), 3,700 times in one piece and a third of its time, most of that spent on calls and on keeping
// registers. The corners lie in main memory, four at a time as x x x x y y y y z z z z, and come 5 such blocks at a time through the program's own cache. Same arithmetic, same order, same loads; tests/tape runs the recorded pieces.
template <SpuFn Load> struct Hull : Host {
    enum : uint32_t { CACHE = 0x26e80, ONES = 0x25580, MISS = 0x10c10, KIND = 14, BLOCK = 48, PART = 5 * BLOCK };
    __forceinline uint32_t part(uint32_t sp, uint32_t ea, uint32_t size, uint32_t ret) { return this->template find<Load>(sp, ea, CACHE, ONES, size, KIND, MISS, ret); }
    // Corner v: x, y, z and its number, marked
    __forceinline V corner(uint32_t sp, uint32_t base, uint32_t blocks, uint32_t v, uint32_t mark, uint32_t ret) {
        const uint32_t b = v >> 2, p = b / 5, left = blocks - 5 * p, a = part(sp, base + p * PART, ((int32_t)left < 5 ? left : 5) * BLOCK, ret) + (b - 5 * p) * BLOCK + (v & 3) * 4;
        const auto raw = [&](uint32_t at) { uint32_t x; __builtin_memcpy(&x, ls + (at & 0x3fffc), 4); return (int)x; }; return _mm_setr_epi32(raw(a), raw(a + 16), raw(a + 32), (int)__builtin_bswap32(mark | v)); // as it lies in the local store
    }
    // (body, direction, where the corner goes)
    bool support() {
        const uint32_t body = reg(3), out = reg(5) & 0x3fff0, sp = reg(1) - 272, base = w(body + 64), blocks = w(body + 68); const F4 d = _mm_castsi128_ps(c.r[4]); if (!blocks || blocks > 256 || !fine(_mm_blend_ps(d, _mm_setzero_ps(), 1))) return false; const V link = c.r[0];
        const F4 x = _mm_shuffle_ps(d, d, 0xff), y = _mm_shuffle_ps(d, d, 0xaa), z = _mm_shuffle_ps(d, d, 0x55); // word 0 is in the last lane
        F4 best = _mm_castsi128_ps(_mm_set1_epi32((int)0xff7fffed)), over = _mm_setzero_ps(); __m128i which = _mm_setzero_si128(), n = _mm_setr_epi32(0, 1, 2, 3); const F4 much = _mm_set1_ps(1e30f), sign = _mm_set1_ps(-0.f);
        for (uint32_t at = base, left = blocks; left;) {
            const uint32_t k = left > 4 ? 5 : left; const uint8_t* p = ls + (part(sp, at, k * BLOCK, left > 4 ? 0xd110 : 0xce88) & 0x3fff0); at += k * BLOCK; left -= k;
            for (const uint8_t* const end = p + k * BLOCK; p != end; p += BLOCK) {
                const F4 v = _mm_fmadd_ps(z, swap(_mm_load_si128((const __m128i*)p + 2)), _mm_fmadd_ps(x, swap(_mm_load_si128((const __m128i*)p)), _mm_mul_ps(y, swap(_mm_load_si128((const __m128i*)p + 1))))), more = _mm_cmpgt_ps(v, best);
                over = _mm_or_ps(over, _mm_cmp_ps(_mm_andnot_ps(sign, v), much, _CMP_NLT_UQ)); which = _mm_blendv_epi8(which, n, _mm_castps_si128(more)); best = _mm_blendv_ps(best, v, more); n = _mm_add_epi32(n, _mm_set1_epi32(4));
            }
        }
        if (_mm_movemask_ps(over)) return false; // numbers that the host's floats lack: the translation does it
        alignas(16) float b[4]; alignas(16) uint32_t i[4]; _mm_store_ps(b, best); _mm_store_si128((__m128i*)i, which); const int l = b[0] > b[1] ? 0 : 1, r = b[2] > b[3] ? 2 : 3, m = b[l] > b[r] ? l : r;
        const V v = corner(sp, base, blocks, i[m], 0x3f000000, 0xd040); _mm_store_si128((__m128i*)(ls + out), v); c.r[0] = link; c.r[1] = top; return true;
    }
    // (body, numbers of corners, how many, where they go)
    bool corners() {
        const uint32_t body = reg(3), from = reg(4), k = reg(5), out = reg(6) & 0x3fff0, sp = reg(1) - 336, base = w(body + 64), blocks = w(body + 68); if (!k || k > 8 || from & 1) return false; const V link = c.r[0];
        for (uint32_t i = 0; i < k; i++) { const uint32_t a = (from + 2 * i) & 0x3ffff, v = (uint32_t)ls[a] << 8 | ls[a + 1]; const V u = corner(sp, base, blocks, v, 0x3f000000, 0xd278); _mm_store_si128((__m128i*)(ls + out + 16 * i), u); }
        c.r[0] = link; c.r[1] = top; return true;
    }
};
template <SpuFn Load> bool hull_support(SpuContext& c, uint8_t* ls) { return Hull<Load>{ { c, ls, 0, c.r[1] } }.support(); }
template <SpuFn Load> bool hull_corners(SpuContext& c, uint8_t* ls) { return Hull<Load>{ { c, ls, 0, c.r[1] } }.corners(); }

// elf13 (PortalZonesSPU: what a view shows), 08fd0: the loop over the things of the scene (1,900 in a fight, 32 bytes each: a box, flags, where the rest is). Each box is tested against the view, against what hides things behind it, and against the
// volumes of the portals (12 to 36, six planes each); then the zones behind the portals that let it through are listed, and tested too. That was seven tenths of the program, 87,000 tests of one plane after another, and every frame waits for it
// before geometry can start. The volumes are the same for all things of a view: Portals::Set keeps their planes side by side for a call of the function, so that eight volumes are tested at once.
// Everything else is tested four planes at a time (two without AVX-512). The operations and their order are the program's, so the results are the same to the bit. Whatever has a transfer
// stays in the translation: the macros below stand at the heads of its loops (NATIVE_AT in spurecomp.py) and go on where it would be with the same registers. Numbers near the end of the SPU's range, and lists longer than any the game has:
// the translation does them (STEPS).
struct Portals {
    enum { END, TAKEN, FETCH, TESTS, STEPS, NEXT }; enum : uint32_t { VOLUMES = 64, ZONES = 64 }; struct Set;
    uint8_t* ls; uint32_t sp, set, item, at, end, outer; Set& known; // $1, $83, $87, $98, $99, $109 (0: not to be tested)
    uint32_t count = 0, kind = 0; bool sure = false; // $97 and $96: the zones listed at sp + 256, and whether the box is in one of them as a whole. sure: known holds for this visit
#if defined(__AVX512BW__)
    using P = __m512; enum : uint32_t { K = 4, FIRST = 0x1111 };
    static __forceinline P wide(F4 v) { return _mm512_broadcast_f32x4(v); }
    __forceinline P planes(uint32_t a) const { return _mm512_castsi512_ps(_mm512_shuffle_epi8(_mm512_loadu_si512(ls + (a & 0x3fff0)), _mm512_set4_epi32(0x0c0d0e0f, 0x08090a0b, 0x04050607, 0x00010203))); }
    static __forceinline uint32_t huge(P n) { const __m512i i = _mm512_castps_si512(n); return _mm512_cmpge_epu32_mask(_mm512_add_epi32(i, i), _mm512_set1_epi32((int)0xbd000000)); } // 2^62 and more
    static __forceinline uint32_t behind(P n, P down, P up) { // of each plane: is the corner that lies furthest along it (or, with the two exchanged, the nearest) behind it
        const P v = _mm512_mul_ps(n, _mm512_mask_blend_ps(_mm512_cmp_ps_mask(n, _mm512_setzero_ps(), _CMP_LT_OQ), up, down)), s = _mm512_add_ps(_mm512_add_ps(v, _mm512_permute_ps(v, 0x55)), _mm512_permute_ps(v, 0xaa));
        return _mm512_cmp_ps_mask(_mm512_add_ps(s, _mm512_permute_ps(n, 0xff)), _mm512_setzero_ps(), _CMP_LT_OQ); }
#else
    using P = __m256; enum : uint32_t { K = 2, FIRST = 0x11 };
    static __forceinline P wide(F4 v) { return _mm256_set_m128(v, v); }
    __forceinline P planes(uint32_t a) const { return mat2(ls + (a & 0x3fff0)); }
    static __forceinline uint32_t huge(P n) { return (uint32_t)_mm256_movemask_ps(_mm256_cmp_ps(_mm256_andnot_ps(_mm256_set1_ps(-0.f), n), _mm256_castsi256_ps(_mm256_set1_epi32(0x5e800000)), _CMP_NLT_UQ)); }
    static __forceinline uint32_t behind(P n, P down, P up) {
        const P v = _mm256_mul_ps(n, _mm256_blendv_ps(up, down, n)), s = _mm256_add_ps(_mm256_add_ps(v, _mm256_permute_ps(v, 0x55)), _mm256_permute_ps(v, 0xaa));
        return (uint32_t)_mm256_movemask_ps(_mm256_cmp_ps(_mm256_add_ps(s, _mm256_permute_ps(n, 0xff)), _mm256_setzero_ps(), _CMP_LT_OQ)); }
#endif
    P lo, hi; F4 low, high, small; uint32_t odd = 0; // the box; small: where its end lies before its start: there is none
    __forceinline uint32_t w(uint32_t a) const { return spu::word(ls, a & 0x3fffc); }
    __forceinline F4 get(uint32_t a) const { return Host::swap(_mm_load_si128((const __m128i*)(ls + (a & 0x3fff0)))); }
    __forceinline uint32_t raw(uint32_t a) const { uint32_t v; __builtin_memcpy(&v, ls + (a & 0x3fffc), 4); return v; }
    __forceinline void put(uint32_t a, uint32_t v) const { v = __builtin_bswap32(v); __builtin_memcpy(ls + (a & 0x3fffc), &v, 4); }
    __forceinline void box() {
        low = _mm_blend_ps(get(item), _mm_setzero_ps(), 8); high = _mm_blend_ps(get(item + 16), _mm_setzero_ps(), 8);
        small = _mm_cmp_ps(high, low, _CMP_LT_OQ); bounds(); }
    __forceinline void bounds() { const F4 big = _mm_castsi128_ps(_mm_set1_epi32(0x5e800000)), sign = _mm_set1_ps(-0.f); lo = wide(low); hi = wide(high);
        odd = (uint32_t)_mm_movemask_ps(_mm_or_ps(_mm_cmp_ps(_mm_andnot_ps(sign, low), big, _CMP_NLT_UQ), _mm_cmp_ps(_mm_andnot_ps(sign, high), big, _CMP_NLT_UQ))); }
    // The box and n planes: 0 behind one of them, 1 cut by one, 2 before them all
    __forceinline uint32_t side(uint32_t a, uint32_t n) {
        uint32_t r = 2;
        for (uint32_t i = 0; i < n; i += K) { const P p = planes(a + 16 * i); const uint32_t in = n - i >= K ? FIRST : FIRST >> 4 * (K - (n - i)); odd |= huge(p) & in * 15; if (behind(p, lo, hi) & in) return 0; if (behind(p, hi, lo) & in) r = 1; }
        return r; }
    __forceinline bool outside(uint32_t a, uint32_t n) {
        for (uint32_t i = 0; i < n; i += K) { const P p = planes(a + 16 * i); const uint32_t in = n - i >= K ? FIRST : FIRST >> 4 * (K - (n - i)); odd |= huge(p) & in * 15; if (behind(p, lo, hi) & in) return true; }
        return false; }
    __forceinline bool within(uint32_t a, uint32_t n) {
        for (uint32_t i = 0; i < n; i += K) { const P p = planes(a + 16 * i); const uint32_t in = n - i >= K ? FIRST : FIRST >> 4 * (K - (n - i)); odd |= huge(p) & in * 15; if (behind(p, hi, lo) & in) return false; }
        return true; }
    struct Set {
        uint32_t n, refused; __m128i head; uint32_t table[VOLUMES]; int32_t rank[VOLUMES]; uint8_t stop[VOLUMES]; uint64_t zones[VOLUMES]; // stop: once the box is in this volume as a whole, those from there on do not matter
        alignas(32) float plane[6][4][VOLUMES];
        static __forceinline __m128i lists(const Portals& z) { return _mm_loadu_si128((const __m128i*)(z.ls + (z.set & 0x3fffc) + 8)); } // how many volumes, their addresses, how many zones, where
        // The volumes and zones lie at fixed addresses (1b8a0, 11080), their list in the caller's frame; the function and those it calls write to their own frames, to the queues (0e800 to 10c90) and to what they fetch (2fa80 on).
        __forceinline bool holds(const Portals& z) const { return n && _mm_testc_si128(_mm_cmpeq_epi32(head, lists(z)), _mm_set1_epi32(-1)); }
        bool learn(const Portals& z) { // false: the volumes one by one, as the program does them
            n = 0; if (refused) return false; refused = 1; const uint32_t m = z.w(z.set + 8), all = z.w(z.set + 16), t = z.w(z.set + 12), b = z.w(z.set + 20); if (m - 1 >= VOLUMES || all > ZONES || t > kSpuLsSize - 4 * m || b > kSpuLsSize - 224 * all || (t | b) & 3) return false;
            for (uint32_t k = 0; k < m; k++) { const uint32_t p = z.w(t + 4 * k); if (p & 15 || p > 0x3ff00 || z.w(p + 112) != 6) return false; if (z.raw(p + 136)) { refused = 0; return false; } /* the first time: the program finds what was left there, and clears it */ table[k] = p; rank[k] = (int32_t)z.w(p + 128); zones[k] = 0; }
            uint32_t twice = 0; for (uint32_t k = 1; k < m; k++) for (uint32_t i = 0; i < k; i++) twice |= table[i] == table[k]; if (twice) return false;
            for (uint32_t j = 0; j < all; j++) { const uint32_t p = z.w(b + 224 * j + 208) & 0x3fff0; uint32_t k = 0; while (k < m && table[k] != p) k++; if (k == m) return false; zones[k] |= 1ull << j; }
            for (uint32_t k = m, e = m; k--;) { stop[k] = (uint8_t)e; if (k && rank[k - 1] > rank[k]) e = k; }
            const uint32_t full = m + 7 & ~7u; const F4 none = _mm_setr_ps(0, 0, 0, 1); F4 most = _mm_setzero_ps();
            for (uint32_t k = 0; k < full; k += 4) for (uint32_t q = 0; q < 6; q++) { F4 v[4]; for (uint32_t i = 0; i < 4; i++) { v[i] = k + i < m ? z.get(table[k + i] + 16 + 16 * q) : none; most = _mm_or_ps(most, _mm_cmp_ps(_mm_andnot_ps(_mm_set1_ps(-0.f), v[i]), _mm_castsi128_ps(_mm_set1_epi32(0x5e800000)), _CMP_NLT_UQ)); }
                _MM_TRANSPOSE4_PS(v[0], v[1], v[2], v[3]); for (uint32_t i = 0; i < 4; i++) _mm_store_ps(plane[q][i] + k, v[i]); }
            if (_mm_movemask_ps(most)) return false; head = lists(z); n = m; refused = 0; return true; }
        // Bit k: the box is not behind any plane of volume k
        __forceinline uint64_t reached(const Portals& z) const {
            const F8 lx = _mm256_broadcastss_ps(z.low), ly = _mm256_broadcastss_ps(_mm_permute_ps(z.low, 0x55)), lz = _mm256_broadcastss_ps(_mm_permute_ps(z.low, 0xaa)), hx = _mm256_broadcastss_ps(z.high), hy = _mm256_broadcastss_ps(_mm_permute_ps(z.high, 0x55)), hz = _mm256_broadcastss_ps(_mm_permute_ps(z.high, 0xaa)); uint64_t r = 0;
            for (uint32_t k = 0; k < n; k += 8) { F8 least = _mm256_setzero_ps();
                for (uint32_t q = 0; q < 6; q++) { const F8 x = _mm256_load_ps(plane[q][0] + k), y = _mm256_load_ps(plane[q][1] + k), t = _mm256_load_ps(plane[q][2] + k);
                    least = _mm256_min_ps(least, _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(_mm256_mul_ps(x, _mm256_blendv_ps(hx, lx, x)), _mm256_mul_ps(y, _mm256_blendv_ps(hy, ly, y))), _mm256_mul_ps(t, _mm256_blendv_ps(hz, lz, t))), _mm256_load_ps(plane[q][3] + k))); }
                r |= (uint64_t)(uint8_t)~_mm256_movemask_ps(_mm256_cmp_ps(least, _mm256_setzero_ps(), _CMP_LT_OQ)) << k; }
            return n == 64 ? r : r & (1ull << n) - 1; }
    };
    // From 09368: the volumes, the zones behind them, and whether the box is in one of the zones
    int zones() {
        if (!sure) sure = known.holds(*this) || known.learn(*this); if (!sure) return one_by_one(); const uint32_t list = sp + 256; uint64_t cut = 0, whole = 0, behind = 0; count = 0;
        for (uint64_t m = known.reached(*this); m; m &= m - 1) { const uint32_t k = (uint32_t)__builtin_ctzll(m); (within(known.table[k] + 16, 6) ? whole : cut) |= 1ull << k; }
        if (whole) { // in the order of a rank: once the box is in one as a whole, those of a lower rank do not matter
            const uint32_t e = known.stop[__builtin_ctzll(whole)]; const int32_t last = known.rank[e - 1]; const uint64_t seen = e == 64 ? ~0ull : (1ull << e) - 1; whole &= seen; for (uint64_t m = cut & seen; m; m &= m - 1) { const uint32_t k = (uint32_t)__builtin_ctzll(m); if (known.rank[k] > last) whole |= 1ull << k; } }
        for (uint64_t m = whole ? whole : cut; m; m &= m - 1) behind |= known.zones[__builtin_ctzll(m)];
        for (; behind; behind &= behind - 1) put(list + 4 * count++, (uint32_t)__builtin_ctzll(behind));
        return listed(); }
    int one_by_one() {
        const int32_t n = (int32_t)w(set + 8), all = (int32_t)w(set + 16); const uint32_t table = w(set + 12), base = w(set + 20), list = sp + 256; uint32_t vol[64], last = 0x80000000; uint8_t how[64]; int32_t k = 0; bool inside = false; if (n > 64 || all > 240) return STEPS;
        for (; k < n; k++) {
            const uint32_t p = w(table + 4 * k), rank = w((p & ~15u) + 128); if (inside && (int32_t)last > (int32_t)rank) break; const uint32_t c = w(p + 112); if (c > 6 || p > 0x3ff00) return STEPS;
            const uint32_t s = side(p + 16, c); last = rank; vol[k] = p; how[k] = (uint8_t)s; inside |= s == 2; }
        if (odd) return STEPS;
        for (int32_t i = 0; i < k; i++) put((vol[i] & ~15u) + 136, how[i]);
        count = 0; for (int32_t j = 0; j < all; j++) { const uint32_t p = w(base + 224 * j + 208) & ~15u, s = w(p + 136); if (s && (!inside || s == 2 || (int32_t)w(p + 128) > (int32_t)last)) put(list + 4 * count++, (uint32_t)j); }
        for (int32_t i = 0; i < n; i++) put(w(table + 4 * i) + 136, 0);
        return listed(); }
    int listed() {
        const uint32_t base = w(set + 20), list = sp + 256; if (!count) return NEXT;
        if (w(w(set + 24)) == 1) { // the zones in their order
            for (; count; ) { const uint32_t p = base + 224 * w(list), c = w((p & ~15u) + 192); if (c > 12) return TESTS; const uint32_t s = side(p, c); if (odd) return TESTS; if (s) { kind = s; if (s == 2) count = 0; return TAKEN; } count--; for (uint32_t i = 0; i < count; i++) put(list + 4 * i, w(list + 4 * i + 4)); }
            return NEXT; }
        kind = 1; for (; count; put(list, w(list + 4 * --count))) { const uint32_t p = base + 224 * w(list), c = w(p + 192); if (c > 12) return TESTS; const uint32_t s = side(p, c); if (odd) return TESTS; if (s) return TAKEN; }
        return NEXT; }
    // From 0a238: a part of a thing (its box as the program has turned it into the world) against the n zones listed: 1 in one of them, 0 in none
    int part(spu::V least, spu::V most, uint32_t list, uint32_t n, uint32_t base) {
        low = _mm_blend_ps(_mm_castsi128_ps(_mm_shuffle_epi32(least, 0x1b)), _mm_setzero_ps(), 8); high = _mm_blend_ps(_mm_castsi128_ps(_mm_shuffle_epi32(most, 0x1b)), _mm_setzero_ps(), 8); bounds(); if (odd) return STEPS;
        for (uint32_t i = 0; i < n; i++) { const uint32_t p = base + 224 * w(list + 4 * i), c = w(p + 192); if (c > 12) return STEPS; const bool in = !outside(p, c); if (odd) return STEPS; if (in) return 1; }
        return 0; }
    int run() {
        for (; at < end; at++, item += 32) {
            const uint32_t flags = w(item + 28), mask = w(set); if ((flags & mask) != mask) continue;
            box(); if (odd) return STEPS; if (_mm_movemask_ps(small)) continue;
            if (outer) if (const uint32_t c = w(outer + 192)) { if (c > 12) return STEPS; const uint32_t s = side(outer, c); if (odd) return STEPS; if (!s) continue; }
            const int32_t n = (int32_t)w(set + 32); uint32_t a = w(set + 36); bool hidden = false;
            for (int32_t i = 0; i < n && !hidden; i++, a += 208) { const uint32_t c = w(a + 192); if (c > 12) return STEPS; hidden = within(a, c); if (odd) return STEPS; }
            if (hidden) continue; if (flags >> 28 == 1 && flags >> 16 & 1) return FETCH;
            if (const int e = zones(); e != NEXT) return e; }
        return END; }
};
#define KZ_PORTALS_HEAD kz::native::Portals::Set portals; portals.n = portals.refused = 0;
#define KZ_PORTALS_REGS { r84 = ld(ls, s87 + 16 & 0x3fff0); s84 = w0(r84); r85 = ld(ls, s87 & 0x3fff0); s85 = w0(r85); r81 = rotmi(rotqbyi(r84, 12), 100); s81 = w0(r81); const V x = rotqbyi(r85, 12); r90 = andc(ai(x, -4), ceqi(x, 0)); s90 = w0(r90); }
#define KZ_PORTALS_GO(e) if (e == kz::native::Portals::TAKEN) { r96 = pref(z.kind); s96 = z.kind; r97 = pref(z.count); s97 = z.count; r108 = ai(r1, 256); s108 = s1 + 256; goto L_09824; } if (e == kz::native::Portals::TESTS) { r12 = pref(z.count); s12 = z.count; r108 = ai(r1, 256); s108 = s1 + 256; goto L_095d0; }
#define KZ_PORTALS_ITEMS { kz::native::Portals z{ ls, s1, s83, s87, s98, s99, s100 & 255 ? 0 : s109, portals }; const int e = z.run(); if (e == kz::native::Portals::END) goto L_09240; s87 = z.item; r87 = pref(s87); s98 = z.at; r98 = pref(s98); \
    if (e != kz::native::Portals::STEPS) { KZ_PORTALS_REGS if (e == kz::native::Portals::FETCH) goto L_09e78; KZ_PORTALS_GO(e) } }
#define KZ_PORTALS_ZONES { kz::native::Portals z{ ls, s1, s83, s87, s98, s99, 0, portals }; z.box(); const int e = z.odd ? (int)kz::native::Portals::STEPS : z.zones(); if (e == kz::native::Portals::NEXT) goto L_09230; KZ_PORTALS_GO(e) }
#define KZ_PORTALS_PART if (s13 == 0 && s97 <= 64) { kz::native::Portals z{ ls, s1, s83, 0, 0, 0, 0, portals }; const int e = z.part(r7, r14, s108, s97, s88); if (e == 1) goto L_0a2e0; if (e == 0) goto L_0a3a8; }
#define KZ_PORTALS_CLEAR if (const uint32_t from = s5 & 0x3ffff, to = s112 & 0x3ffff; from < to) { __builtin_memset(ls + from, 0, to - from); s5 = s112; r5 = pref(s5); goto L_09b00; }

// wws03 (Particles.Manager), the program that every frame waits for after the camera, 1.1 to 1.4 ms: one loop over the particle systems (357 of them in a fight), each by itself. Cut in two like geometry. What goes from one system to
// the next is little: the place in the list, the next free byte of the buffer for this frame's states (2 MB, 1.1 of them used), the entries for the main thread and the number of jobs. Everything else is in main memory behind the
// engine's own locks and atomic counters. So the second thread enters the program anew with a copy of the local store taken after its preparations (Begin) and the first part of the list, and gets the first part of the buffer; the
// own thread goes on in the middle of the list with the rest of the buffer. How much each gets follows from what each took in the run before (a half each was too little for one of them in the heaviest fights: log of build 143, 460 of
// 600 runs not cut). The program compares with the buffer's end itself, and leaves a system out where there is no room: a part that is full does no harm, and after a run that used more than 85 % the next one is not cut: each part then has 150 KB more than it took the last time, some 50 systems, before one of them would be left out for a frame (94 % left it 60 KB). The entries keep their order: before the own thread hands over any, it waits for the other to be done (Hand). The end (End) counts the jobs of both.
template <SpuFn Loop, SpuFn Begin> struct ParticleHalves {
    enum : uint32_t { ENTRY = 0xa838, BACK = 0xb3c8, BEGUN = 0xa8c8, FRAME = 0x4c0 /* the loop's own stack */, LIST = 0x600, TAGS = 0x800, COUNT = 0x808, WHICH = 0x810, POS = 0x814, NEXT = 0x818, LEFT = 0x81c, /* of the list, which is read 256 at a time into two places */
        START = 0x14c28, FREE = 0x14c2c, JOBS = 0x14c40, ROOM = 0x200000, ALL = 0x4001 /* what the engine's count of open jobs starts from */ };
    static __forceinline void set(uint8_t* ls, uint32_t a, uint32_t v) { *(uint32_t*)(ls + (a & 0x3fffc)) = __builtin_bswap32(v); }
    static uint32_t first(SpuContext& c, uint8_t* ls, uint32_t) { Host h{ c, ls, 0, c.r[1] }; h.template call<Loop>(ENTRY, BACK); return 0; } // on the other thread
    static bool begin(SpuContext& c, uint8_t* ls) {
        SpuBeside* const b = c.beside; if (!b) return false; if (b->c == &c) return true; // the other one: all is there already
        Host h{ c, ls, 0, c.r[1] }; const uint32_t me = h.reg(3), list = me + LIST; if (spu_word0(c.r[0]) != BEGUN) return false; h.template call<Begin>(0x6fb8, BEGUN);
        const uint32_t which = h.w(list + WHICH) & 1, here = h.w(list + COUNT + 4 * which), left = h.w(list + LEFT), start = h.w(me + START); b->items = here + left;
        if (c.busy || here < 64 || h.w(list + POS) || h.w(me + FREE) != start || h.w(me + JOBS) || b->full > (b->cut ? ROOM / 100 * 85 : ROOM / 2)) return true;
        const uint32_t at = (uint32_t)((uint64_t)b->items * b->share >> 10), middle = at < 16 ? 16 : at > here - 16 ? here - 16 : at, cut = (middle << 10) / b->items, need = b->cut ? (uint32_t)((uint64_t)b->full * b->lean / b->cut * cut >> 10) : ROOM / 2; // what the first part will take, by the run before; what nobody took then is for both alike
        const uint32_t room = b->cut ? (need < b->full ? need : b->full) + (ROOM - b->full) / 2 & ~127u : need; /* never cut before: half the buffer each, enough for either whatever it needs */ b->cut = cut; // the first part's
        SpuContext& o = *b->c; void* const user = o.user; __builtin_memcpy((void*)&o, (const void*)&c, sizeof o); o.user = user; o.ls = b->ls; o.beside = b; o.int_pending = 0; __builtin_memcpy(b->ls, ls, kSpuLsSize);
        o.r[1] = _mm_add_epi32(c.r[1], _mm_set1_epi32(FRAME)); o.r[3] = spu_pref(me); o.r[0] = spu_pref(BACK);
        set(b->ls, list + COUNT + 4 * which, middle); set(b->ls, list + LEFT, 0); set(b->ls, me + START, start + room - ROOM); // its end, as the program works it out, is where the second part begins
        set(ls, list + POS, middle); set(ls, me + FREE, start + room); b->part = room;
        if (left) { // the program reads on when it is at the first of a place, and the own thread never is
            const uint32_t n = left > 255 ? 256 : left, size = left > 255 ? 1024 : (4 * n + 15) & ~15u, from = h.w(list + NEXT), to = list + ((which ^ 1) << 10);
            spu::wrch(c, 16, spu_pref(to)); spu::wrch(c, 18, spu_pref(from)); spu::wrch(c, 19, spu_pref(size)); spu::wrch(c, 20, spu_pref(h.w(list + TAGS + 4 * (which ^ 1)))); spu::wrch(c, 21, spu_pref(0x40));
            set(ls, list + NEXT, from + size); set(ls, list + LEFT, left - n); set(ls, list + COUNT + 4 * (which ^ 1), n); }
        b->away = true; b->start(*b, &first); return true;
    }
    static bool hand(SpuContext& c, uint8_t*) { SpuBeside* const b = c.beside; if (b && b->c != &c && b->away) b->peek(*b); return false; }
    static bool end(SpuContext& c, uint8_t* ls) {
        SpuBeside* const b = c.beside; if (!b) return false; Host h{ c, ls, 0, c.r[1] }; const uint32_t me = h.reg(3);
        if (b->c == &c) { b->jobs = h.w(me + JOBS); set(ls, me + JOBS, ALL); const uint32_t start = h.w(me + START) + ROOM - b->part; b->used = h.w(me + FREE) - start; set(ls, me + START, start); return false; } // it takes nothing off the engine's count
        uint32_t used = h.w(me + FREE) - h.w(me + START); if (b->away) { b->wait(*b); b->away = false; set(ls, me + JOBS, h.w(me + JOBS) + b->jobs); used -= b->part; used += b->used; b->lean = used ? (uint32_t)((uint64_t)b->used * 1024 / used) : 512; } b->full = used; return false;
    }
};

// The function that takes lists of rays through the level is in two programs: wws04 (Physics.Raycast), the engine's lines of sight and bullets, and elf04, the casts of a physics step. The slowest frames of build 147 waited for a single
// wws04, 1.7 to 3.2 ms long, when all the others of its kind took 0.2 and geometry was long done. And in every physics step one of the six tasks went through 40 rays, 0.65 ms, while the five others waited for it. It has two lists, rays
// against the engine's own tree of boxes (64 bytes each) and rays against the level (224 bytes each), and takes them one by one: it looks for the hit and writes the result to that item's own place in main memory; what goes from one to
// the next is only what its caches of the level hold. So when a job is still at it after a while (soon), others without work begin the same function with a copy of its local store, taken between two items; only the end of the memory
// given out so far has to be the one that the function found when it began (HEAP), and its return address, stack and argument ($0, $1, $3). From then on whoever is free takes the next item.
// Havok notes in every program how long its parts take: a name and the time, 12 bytes each, into a small buffer that goes to main memory when it is full. For those who take part in somebody else's work it is empty and has no room, so they note
// nothing. $timer: where the address of its description stands (+0 the beginning, +16 the next place, +48 the end)
static inline void no_notes(uint8_t* ls, uint32_t timer) { const uint32_t at = spu::word(ls, timer) & 0x3fff0; if (!at || at + 64 > kSpuLsSize) return; __builtin_memcpy(ls + at + 16, ls + at, 4); __builtin_memset(ls + at + 48, 0, 4); }
struct Rays {
    enum : uint32_t { FIRST = 0x18, SECOND = 0x20 /* how many, in the job's description */, LEAST = 3 /* items worth asking others for */ };
    template <SpuFn F, uint32_t ENTRY, uint32_t BACK, uint32_t HEAP> static uint32_t join(SpuContext& c, uint8_t* ls, uint32_t) { SpuShare& s = *c.share; c.r[0] = s.regs[0]; c.r[1] = s.regs[1]; c.r[3] = s.regs[2]; *(SpuVec*)(ls + HEAP) = s.heap; no_notes(ls, HEAP + 0x30); Host h{ c, ls, 0, c.r[1] }; h.template call<F>(ENTRY, BACK); return 0; }
    template <SpuFn F, uint32_t ENTRY, uint32_t BACK, uint32_t HEAP, uint32_t LOW> static __forceinline void head(SpuContext& c, uint8_t* ls) {
        SpuShare* const s = c.share; if (!s || c.leave) return; const uint32_t me = spu_word0(c.r[3]); const int a = (int)spu::word(ls, me + FIRST & 0x3fffc), b = (int)spu::word(ls, me + SECOND & 0x3fffc);
        s->next[0] = s->next[1] = 0; s->items[0] = a > 0 ? a : 0; s->items[1] = b > 0 ? b : 0; s->regs[0] = c.r[0]; s->regs[1] = c.r[1]; s->regs[2] = c.r[3]; s->heap = *(const SpuVec*)(ls + HEAP); s->work = spu_word0(c.r[0]) == BACK ? &join<F, ENTRY, BACK, HEAP> : nullptr; s->due = __rdtsc() + s->soon; s->low = LOW; s->opened = false;
    }
    static __forceinline uint32_t take(SpuContext& c, uint8_t* ls, int list) {
        SpuShare& s = *c.share; if (c.leave) { if (c.leave(c)) return ~0u; }
        else if (__rdtsc() > s.due) { s.due = ~0ull; if (s.work && !c.busy && s.items[0] + s.items[1] >= s.next[0] + s.next[1] + LEAST) s.open(s, c, ls); }
        return __atomic_fetch_add(&s.next[list], 1, __ATOMIC_RELAXED);
    }
    static __forceinline void end(SpuContext& c) { if (SpuShare* const s = c.share; s && !c.leave && s->opened) s->close(*s); }
};
#define KZ_RAYS_HEAD(f, entry, back, heap, low) if (pc == entry) kz::native::Rays::head<&f, entry, back, heap, low>(c, ls);
#define KZ_RAYS_FIRST(done) if (c.share) { const uint32_t i = kz::native::Rays::take(c, ls, 0); if (i >= s86) goto done; const uint32_t n = i - s83; r83 = a(r83, _mm_set1_epi32((int)n)); s83 = i; r80 = a(r80, _mm_set1_epi32((int)(n * 64))); s80 += n * 64; r82 = a(r82, _mm_set1_epi32((int)(n * 64))); s82 += n * 64; }
#define KZ_RAYS_SECOND(done) if (c.share) { const uint32_t i = kz::native::Rays::take(c, ls, 1); if (i >= s94) goto done; const uint32_t n = i - s90; r90 = a(r90, _mm_set1_epi32((int)n)); s90 = i; r85 = a(r85, _mm_set1_epi32((int)(n * 224))); s85 += n * 224; r88 = a(r88, _mm_set1_epi32((int)(n * 224))); s88 += n * 224; }
#define KZ_RAYS_END kz::native::Rays::end(c);

// elf01 (the physics' collisions), 0x15688: one body against a piece of a level, triangle by triangle (Havok's agent machine for one to many). For each it has some 48 bytes from the step before, or makes them, and works out the distance,
// 2 to 10 us; whoever is near enough gets contact points. One body can have 300 to 800 triangles near it, and then this one call takes 1.5 to 5 ms, while the five other tasks of the physics wait for it: the longest frames of build 149.
// But nine in ten triangles touch nothing. All that working on one of them leaves behind are its own bytes (6598 calls recorded in a fight: 5880 so, 77 % of the time; what it reads besides is the same for all or never changes). So
// those who wait go through the same list with a copy of the local store, take one here and one there and put the bytes where the job finds them when it comes to that triangle. The job itself still does everything in its order: a triangle
// that nobody has done, or one that leaves anything else behind, it does as before. The others must not write to main memory: whatever wants to is broken off there (guard), and left to the job. The list lies in pieces of 512 bytes in main
// memory, and the job writes the new one over the old; so the others read a copy (shares.cpp).
// Of the triangles that do touch, the others get as far as the first thing in main memory that they would have to change: a place for a contact. By then the greater part is done, how far the two are apart, and how to get them out of each
// other: 24 us a triangle, 5 ms of the longest list of build 155 (598 triangles, 217 of them like that). It is one function, 0x1af38 (Havok's GSK, and its expanding polytope), and it goes by what it is given: r3, its notes, 1D0 bytes; r4,
// the body, the same for the whole list; r5, the triangle; r6, how one stands to the other. It leaves its notes and 16 bytes at r7. So the others write both down for each call, and where the job comes to one that is the same in every bit it
// takes the results from there. The notes hold up to four corners of the body from 60 on and of the triangle from A0 on, as many as their first two words say, and results; whatever stands in the places not in use is what others have left on the
// stack there, different each time. The function never goes by it, but it does push it from one place to another. So the others put marks there (MARK and where it is), and where one of these comes out the job puts what it has at that place
// itself: then every byte is as if it had done it alone. (All of 11,726 calls recorded in fights: the same.)
template <SpuFn F> __attribute__((noinline)) bool known_call(SpuContext& c, uint8_t* ls, uint32_t& n) {
    enum : uint32_t { NOTES = 0x1d0, POSE = 0x40, SHAPE = 0x60, TRIANGLE = 5, DEPTH = 0x27230, MARK = 0x5a0000 /* as a number: 0 */ }; SpuCalls& k = *c.calls; SpuMemo& m = *k.m; if (k.job && !k.first) return false;
    const uint32_t a[7] = { spu_word0(c.r[0]), spu_word0(c.r[1]), spu_word0(c.r[3]), spu_word0(c.r[4]), spu_word0(c.r[5]), spu_word0(c.r[6]), spu_word0(c.r[7]) }; const uint32_t notes = a[2] & 0x3fff0, body = a[3] & 0x3fff0, shape = a[4] & 0x3fff0, pose = a[5] & 0x3fff0, out = a[6] & 0x3fff0;
    if (notes + NOTES > kSpuLsSize || shape + SHAPE > kSpuLsSize || pose + POSE > kSpuLsSize || (out < notes + NOTES && out + 16 > notes) || spu::word(ls, shape + 12) != TRIANGLE) return false;
    const auto unused = [bodys = spu::word(ls, notes), its = spu::word(ls, notes + 16)](uint32_t at) { return at == 0x70 ? bodys < 2 : at == 0x80 ? bodys < 3 : at == 0x130 || at == 0x150 ? its < 2 : at == 0x140 ? its < 3 : (at >= 0x90 && at < 0x120) || at >= 0x160; };
    if (k.job) {
        for (uint32_t i = k.first; i;) { const SpuMemo::Call& x = m.call[i]; i = x.next; bool same = !__builtin_memcmp(x.a, a, sizeof a) && !__builtin_memcmp(x.pose, ls + pose, POSE) && !__builtin_memcmp(x.body, ls + body, 16) && !__builtin_memcmp(x.shape, ls + shape, 0x20) && !__builtin_memcmp(x.shape + 0x50, ls + shape + 0x50, 16);
            for (uint32_t at = 0x20; same && at < 0x50; at += 16) same = !__builtin_memcmp(x.shape + at, ls + shape + at, 12); // three corners, and behind each something that nobody reads
            for (uint32_t at = 0; same && at < NOTES; at += 16) same = unused(at) || !__builtin_memcmp(x.notes + at, ls + notes + at, 16); if (!same) continue;
            alignas(16) uint8_t had[NOTES]; __builtin_memcpy(had, ls + notes, NOTES); __builtin_memcpy(ls + notes, x.left, NOTES); __builtin_memcpy(ls + out, x.out, 16); for (uint32_t w = 0; w < x.marks; w++) __builtin_memcpy(ls + notes + 4 * x.mark[w][0], had + 4 * x.mark[w][1], 4);
#ifdef KZ_CLEAN // tests: nonsense where a corner would be that is not in use now. In F0 to 11F these are what the function makes of places not in use before, so not what the job itself would have there; nobody may look at them
            { const uint32_t bodys = spu::word(ls, notes), its = spu::word(ls, notes + 16); const auto idle = [&](uint32_t at) { return (at >= 0x60 && at < 0xa0 && (at - 0x60) / 16 >= bodys) || (at >= 0xa0 && at < 0xe0) || (at >= 0xe0 && at < 0x120 && (at - 0xe0) / 16 >= its) || (at >= 0x120 && at < 0x160 && its < 2 && at > 0x120); };
            for (uint32_t at = 0; at < NOTES; at += 16) if (idle(at)) for (uint32_t w = 0; w < 16; w += 4) { const uint32_t v = 0x79e9f6c2u + at * 65536 + w; __builtin_memcpy(ls + notes + at + w, &v, 4); } }
#endif
            for (int w = 0; w < 2; w++) for (uint64_t b = x.which[w]; b; b &= b - 1) { const int r = w * 64 + __builtin_ctzll(b); c.r[r] = x.r[r]; } k.first = i; m.known++; n = a[0] & 0x3fffc; return true; }
        return false;
    }
    uint32_t i = k.spare; if (i) k.spare = m.call[i].next; else if (i = __atomic_add_fetch(&m.calls, 1, __ATOMIC_RELAXED); i >= SpuMemo::CALLS) return false;
    SpuMemo::Call& x = m.call[i]; __builtin_memcpy(x.a, a, sizeof a); __builtin_memcpy(x.notes, ls + notes, NOTES); __builtin_memcpy(x.pose, ls + pose, POSE); __builtin_memcpy(x.shape, ls + shape, SHAPE); __builtin_memcpy(x.body, ls + body, 16); __builtin_memcpy((void*)x.r, (const void*)c.r, sizeof x.r);
    uint8_t depth[16]; __builtin_memcpy(depth, ls + DEPTH, 16); x.next = 0; if (k.last) m.call[k.last].next = i; else k.first = i; k.last = i; x.a[0] = ~0u; // nobody's, until it is done: it may be broken off in there
    for (uint32_t at = 0; at < NOTES; at += 16) if (unused(at)) for (uint32_t w = at; w < at + 16; w += 4) { const uint32_t v = __builtin_bswap32(MARK + w / 4); __builtin_memcpy(ls + notes + w, &v, 4); }
    c.calls = nullptr; n = F(c, ls, 0x1af38); c.calls = &k; const auto marked = [](uint32_t v) { return v - MARK < NOTES / 4; }; bool good = n == (a[0] & 0x3fffc) && !__builtin_memcmp(depth, ls + DEPTH, 16); x.marks = 0;
    for (uint32_t w = 0; w < NOTES / 4; w++) if (const uint32_t v = spu::word(ls, notes + 4 * w); marked(v)) { __builtin_memcpy(ls + notes + 4 * w, x.notes + 4 * (v - MARK), 4); x.mark[x.marks][0] = (uint8_t)w; x.mark[x.marks++][1] = (uint8_t)(v - MARK); }
    for (uint32_t w = 0; w < 4; w++) good = good && !marked(spu::word(ls, out + 4 * w)) && !marked(((const uint32_t*)&c.r[3])[w]);
    x.which[0] = x.which[1] = 0; for (int r = 2; r < 80; r++) if (__builtin_memcmp(&x.r[r], &c.r[r], 16)) x.which[r >> 6] |= 1ull << (r & 63), x.r[r] = c.r[r];
    __builtin_memcpy(x.left, ls + notes, NOTES); __builtin_memcpy(x.out, ls + out, 16); if (good) x.a[0] = a[0]; return true;
}
struct Triangles {
    enum : uint32_t { ENTRY = 0x15688, TIMER = 0x27260, LOW = 0x3000 /* its tables of jumps stand in the code */, LEAST = 40 /* triangles worth asking others for */, KEPT = 0x27200, KEPT_END = 0x31300 /* what is neither code nor scratch nor cache: contacts, results, lists of free memory */ };
    enum : int { ALONE, JOB, OTHER }; enum : int { DO, SKIP, STOP };
    int mode = ALONE; bool begun = false, lost = false; int cur = -1; uint32_t n = 0, start = 0, back = 0, top = 0, hit = 0 /* where the list of new ones goes on */; SpuMemo* m = nullptr; SpuContext* c = nullptr; uint8_t* kept = nullptr; SpuCalls calls{};
    ~Triangles() { if (c && c->calls == &calls) c->calls = nullptr; }
    template <SpuFn F> static uint32_t join(SpuContext& c, uint8_t* ls, uint32_t) { spu_call_flow(c, ls, F, ENTRY, spu_word0(c.r[0]) & 0x3fffc); return 0; }
    template <SpuFn F> __forceinline void head(SpuContext& x, uint8_t* ls, uint32_t pc) { if (x.share && pc == ENTRY) begin(x, ls, &join<F>); }
    __attribute__((noinline)) void begin(SpuContext& x, uint8_t* ls, SpuFn work) {
        SpuShare& s = *x.share; if (!s.memo) return; const uint32_t me = spu_word0(x.r[3]), list = spu_word0(x.r[7]); back = spu_word0(x.r[0]) & 0x3fffc; top = spu_word0(x.r[1]) & 0x3fff0; c = &x;
        if (x.leave) { mode = OTHER; m = s.memo; no_notes(ls, TIMER); SpuTrial& trial = *(SpuTrial*)(x.kept + SpuTrial::AT); trial.lines = trial.looks = 0; if (m->call) calls = { m, false, 0, 0, 0 }, x.calls = &calls; return; }
        uint32_t hits = 0; while (hits < SpuMemo::ITEMS && spu::word(ls, list + 4 * hits & 0x3fffc) != ~0u) hits++; // the triangles near it, in the order of their numbers
        const uint32_t far = spu::word(ls, me & 0x3fffc), sectors = spu::word(ls, me + 4 & 0x3fffc); const bool here = (int)spu::word(ls, me + 8 & 0x3fffc) < 0; if (x.busy || hits < LEAST || !sectors || sectors > SpuMemo::SECTORS) return;
        for (const uint64_t t = __rdtsc(); __atomic_load_n(s.inside, __ATOMIC_ACQUIRE);) { 
#ifndef KZ_CLEAN // tests: wait as long as it takes, a list by itself would not be cleaned
            if (__rdtsc() - t > 84000) return;
#endif
            _mm_pause(); } // 0.02 ms: it has to be done with one triangle first, and then all this is ours
        for (uint32_t i = 0; i < sectors; i++) { // where the pieces are: that stands behind its description, or in main memory
            const uint32_t ea = here ? spu::word(ls, me + 12 + 4 * i & 0x3fffc) : __builtin_bswap32(*(const uint32_t*)(s.mem + far + 4 * i)); if (ea & 15 || ea < 0x10000 || ea > 0xD0000000) return; s.memo->ea[i] = ea; }
        s.memo->sectors = sectors; s.memo->at = s.memo->over = s.memo->took = s.memo->mine = 0; s.memo->waited = 0; s.memo->calls = s.memo->known = 0; s.items[0] = hits; s.items[1] = 0; s.next[0] = s.next[1] = 0; s.low = LOW; s.work = work; s.open(s, x, ls); if (s.opened) { mode = JOB, m = s.memo; if (m->call) calls = { m, true, 0, 0, 0 }, x.calls = &calls; }
    }
    // At a triangle's first step: DO it, or go on behind it (SKIP) with the end of its bytes in `to`. For the others: STOP when there is nothing left to do for them
#ifdef KZ_CLEAN // tests: the program reads parts of its stack that it has not written (whole registers of which it means three quarters), and the last bit of a contact can hang on what somebody left there. Without that both ways must agree in every bit
    int one(uint8_t* ls, uint32_t& to, uint32_t first) { const int e = one_(ls, to, first); if (e == DO) { __builtin_memset(ls + top - 2000 - 0x2000, 0, 0x2000); __builtin_memset(ls + 0x34d00, 0, 0x1300); } return e; }
    __attribute__((noinline)) int one_(uint8_t* ls, uint32_t& to, uint32_t first) {
#else
    __attribute__((noinline)) int one(uint8_t* ls, uint32_t& to, uint32_t first) {
#endif
        const uint32_t k = n++; if (k >= SpuMemo::ITEMS) return mode == JOB ? DO : STOP; uint32_t& w = m->state[k]; const uint32_t list = m->list << 2;
        if (mode == JOB) {
            __atomic_store_n(&m->at, n, __ATOMIC_RELEASE); c->share->next[0] = n; calls.first = 0; uint32_t v = __atomic_load_n(&w, __ATOMIC_ACQUIRE);
            if ((v ^ list) >> 2) { if (__atomic_compare_exchange_n(&w, &v, list | SpuMemo::OWN, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) { m->mine++; return DO; } }
            if (v == (list | SpuMemo::BUSY)) { const uint64_t t = __rdtsc(); while ((v = __atomic_load_n(&w, __ATOMIC_ACQUIRE)) == (list | SpuMemo::BUSY) && __rdtsc() - t < 60000) _mm_pause(); m->waited += __rdtsc() - t; } // 14 us: whoever does it may have lost its processor
            if (v != (list | SpuMemo::READY)) { m->mine++; if (v == (list | SpuMemo::OWN)) calls.first = m->item[k].calls; return DO; } m->took++;
            const SpuMemo::Item& r = m->item[k]; __builtin_memcpy(ls + (to & 0x3fff0), r.data, r.size); to += r.size; return SKIP;
        }
        if (__atomic_load_n(&m->over, __ATOMIC_ACQUIRE) || (k & 7) == 0 && c->leave(*c)) return STOP;
        if (!kept) keep(ls); uint32_t v = __atomic_load_n(&w, __ATOMIC_RELAXED);
        if (k < __atomic_load_n(&m->at, __ATOMIC_ACQUIRE) + 2 || !((v ^ list) >> 2) || !__atomic_compare_exchange_n(&w, &v, list | SpuMemo::BUSY, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED)) { to = first; return SKIP; }
        cur = (int)k; start = to; return DO;
    }
    // Behind a triangle. The others keep its bytes, if it has left nothing else, and begin the next one at the same place: they never fill a piece
    __attribute__((noinline)) void done(uint8_t* ls, uint32_t end) {
        SpuTrial& trial = *(SpuTrial*)(c->kept + SpuTrial::AT); const bool whole = !lost && !trial.lines && !trial.looks; trial.lines = trial.looks = 0; begun = lost = false; hit = 0; if (cur < 0) return; const uint32_t size = end - start, list = m->list << 2; bool good = whole && size && size <= SpuMemo::ROOM && !(size & 15) && !(start & 15) && same(ls + KEPT, kept, KEPT_END - KEPT) && same(ls + top, kept + (KEPT_END - KEPT), kSpuLsSize - top);
        if (good) { SpuMemo::Item& r = m->item[cur]; r.size = size; __builtin_memcpy(r.data, ls + (start & 0x3fff0), size); if (calls.last) m->call[calls.last].next = calls.spare, calls.spare = calls.first; } else { m->item[cur].calls = calls.first; __builtin_memcpy(ls + KEPT, kept, KEPT_END - KEPT); __builtin_memcpy(ls + top, kept + (KEPT_END - KEPT), kSpuLsSize - top); }
        __atomic_store_n(&m->state[cur], list | (good ? SpuMemo::READY : SpuMemo::OWN), __ATOMIC_RELEASE); cur = -1; calls.first = calls.last = 0;
    }
    void keep(const uint8_t* ls) { kept = c->kept; if (kSpuLsSize - top > 0x4000) top = kSpuLsSize - 0x4000; __builtin_memcpy(kept, ls + KEPT, KEPT_END - KEPT); __builtin_memcpy(kept + (KEPT_END - KEPT), ls + top, kSpuLsSize - top); }
    static bool same(const uint8_t* a, const uint8_t* b, uint32_t n) { for (uint32_t i = 0; i < n; i += 128) { __m256i x = _mm256_setzero_si256(); for (uint32_t j = i; j < i + 128 && j < n; j += 16) x = _mm256_or_si256(x, _mm256_castsi128_si256(_mm_xor_si128(_mm_load_si128((const __m128i*)(a + j)), _mm_load_si128((const __m128i*)(b + j))))); if (!_mm256_testz_si256(x, x)) return false; } return true; }
    // A call out of the loop, by one of the others. Not at all: memory given back (10128), a triangle that has gone (163d4)
    template <class T> __forceinline uint32_t call(uint32_t ret, T go) { return mode == OTHER ? other(ret, [](void* p) { return (*(T*)p)(); }, &go) : go(); }
    __attribute__((noinline)) uint32_t other(uint32_t ret, uint32_t (*go)(void*), void* arg) { return ret == 0x15ce0 || ret == 0x163d8 ? ret : ret == 0x15b78 || ret == 0x16b14 ? ~0u : m->guard(*c, go, arg); }
#ifdef KZ_CLEAN // and what it leaves behind there for whatever comes next
    __forceinline void end(SpuContext& x) { if (mode == JOB) { __builtin_memset(x.ls + top - 2000 - 0x2000, 0, 0x2000); __builtin_memset(x.ls + top - 2000 + 0x200, 0, 2000 - 0x400); __builtin_memset(x.ls + 0x34d00, 0, 0x1300); } end_(x); }
    __forceinline void end_(SpuContext& x) { if (mode == JOB) {
#else
    __forceinline void end(SpuContext& x) { if (mode == JOB) {
#endif
        __atomic_store_n(&m->over, 1, __ATOMIC_RELEASE); x.calls = nullptr; x.share->close(*x.share); mode = ALONE; } }
};
#define KZ_KNOWN_CALL if (c.calls && pc == 0x1af38) [[unlikely]] { uint32_t n; if (kz::native::known_call<&f_1af38>(c, ls, n)) return n; }
#define KZ_TRIANGLES_HEAD kz::native::Triangles tri; tri.head<&f_15688>(c, ls, pc);
#define KZ_TRIANGLES_ONE(fresh) { uint32_t to = w0(r83); const int e = tri.one(ls, to, w0(r92)); if (e == kz::native::Triangles::STOP) return tri.back; if (fresh) tri.hit = w0(r85) + 4; if (e == kz::native::Triangles::SKIP) { if (fresh) r85 = pref(tri.hit); r83 = r81 = pref(to); goto L_15ab0; } if (fresh) tri.begun = true; }
#define KZ_TRIANGLES_NEW if (tri.mode) KZ_TRIANGLES_ONE(true)
#define KZ_TRIANGLES_NEXT if (tri.mode) { if (tri.begun) tri.begun = false; else KZ_TRIANGLES_ONE(false) }
#define KZ_TRIANGLES_DONE if (tri.mode == kz::native::Triangles::OTHER) { if (tri.lost && tri.hit) r85 = pref(tri.hit); tri.done(ls, w0(r83)); r83 = r81 = r92; }
#define KZ_TRIANGLES_END if (tri.mode == kz::native::Triangles::OTHER) return tri.back; tri.end(c);
#define KZ_TRIANGLES_CALL(ret, what) tri.call(ret, [&] { return what; }); if (n == ~0u) [[unlikely]] { if (tri.cur < 0) return tri.back; tri.lost = true; goto L_15ab0; }
}
