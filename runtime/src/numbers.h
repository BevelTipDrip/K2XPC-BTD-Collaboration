// Numbers as the SPU counts, four at a time, for programs written anew whose results have to be the same to the last bit (lights.cpp, schedule.cpp). The largest number is twice as large as here, 1 / 0 is a large number, there is no -0,
// and all is rounded towards zero: Rounding (lists.h) has to be there. quickly(f): f once without those checks, and once more with them if a number was of an unusual size.
#pragma once
#include "lists.h"
#include <kz/spu_ops.h>

namespace numbers {
using namespace lists; namespace spu = kz::spu;
using V = __m128i;
inline V one(float x) { return _mm_castps_si128(_mm_set1_ps(x)); }
inline V bits(u32 x) { return _mm_set1_epi32((int)x); }
inline V four(float x, float y, float z, float w_) { return _mm_castps_si128(_mm_setr_ps(x, y, z, w_)); }
inline V get(const u8* p) { return turned(_mm_loadu_si128((const __m128i*)p)); }
inline V get1(const u8* p) { return bits(w(p)); }
inline void set(u8* p, V v) { _mm_storeu_si128((__m128i*)p, turned(v)); }
inline u32 first(V v) { return (u32)_mm_cvtsi128_si32(v); }
inline void set1(u8* p, V v) { st32(p, first(v)); }
template <int L> inline V all(V v) { return _mm_shuffle_epi32(v, L * 0x55); }
template <int M> inline V mixed_(V a, V b) { return _mm_blend_epi32(a, b, M); } // bit n: number n of b
inline V firsts(V a, V b, V c, V d) { return _mm_unpacklo_epi64(_mm_unpacklo_epi32(a, b), _mm_unpacklo_epi32(c, d)); }
inline V yzx(V v) { return _mm_shuffle_epi32(v, 0x09); } // y z x x
inline V xzyw(V v) { return _mm_shuffle_epi32(v, 0xD8); }
inline V low(V a, V b) { return _mm_unpacklo_epi32(a, b); } inline V high(V a, V b) { return _mm_unpackhi_epi32(a, b); }
inline V neg(V v) { return spu::fneg(v); }
inline V choose_(V c, V yes, V no) { return _mm_blendv_epi8(no, yes, c); }
inline const V ONE = one(1), HALF = one(0.5f), ZERO = _mm_setzero_si128(), X1 = four(1, 0, 0, 0), Y1 = four(0, 1, 0, 0), Z1 = four(0, 0, 1, 0), W1 = four(0, 0, 0, 1), XYZ = _mm_setr_epi32(-1, -1, -1, 0);
struct Rows { V r[4]; };
inline Rows rows(const u8* p) { return { { get(p), get(p + 16), get(p + 32), get(p + 48) } }; }
struct Exact { // as the SPU counts: larger numbers than here, no -0
    static V add(V a, V b) { return spu::fa(a, b); } static V sub(V a, V b) { return spu::fs(a, b); } static V mul(V a, V b) { return spu::fm(a, b); } static V mad(V a, V b, V c) { return spu::fma(a, b, c); } static V nms(V a, V b, V c) { return spu::fnms(a, b, c); } // a * b + c, c - a * b
    static V over(V d) { return spu::recip(d); } static V over_root(V d) { return spu::rsqrt(d); } static V above(V a, V b) { return spu::fcgt(a, b); } static V done(V v) { return v; } static bool good() { return true; }
};
struct Quick { // the same without looking at each number, where all are of a usual size: good() says afterwards whether they were (as in the translated programs, spu_ops.h: beyond). done(): what is kept, or has its sign changed
    __m128 seen = _mm_setzero_ps(); static __m128 f(V v) { return _mm_castsi128_ps(v); } static V i(__m128 v) { return _mm_castps_si128(v); } V look(V v) { seen = _mm_fmadd_ps(f(v), f(v), seen); return v; }
    static V add(V a, V b) { return i(_mm_add_ps(f(a), f(b))); } static V sub(V a, V b) { return i(_mm_sub_ps(f(a), f(b))); } static V mul(V a, V b) { return i(_mm_mul_ps(f(a), f(b))); } static V mad(V a, V b, V c) { return i(_mm_fmadd_ps(f(a), f(b), f(c))); } static V nms(V a, V b, V c) { return i(_mm_fnmadd_ps(f(a), f(b), f(c))); }
    V over(V d) { return look(i(_mm_div_ps(_mm_set1_ps(1), f(look(d))))); } V over_root(V d) { return look(i(_mm_div_ps(_mm_set1_ps(1), _mm_sqrt_ps(f(look(d)))))); } V above(V a, V b) { look(a); look(b); return i(_mm_cmp_ps(f(a), f(b), _CMP_GT_OQ)); }
    V done(V v) { return i(_mm_add_ps(f(look(v)), _mm_setzero_ps())); } bool good() const { return !spu::beyond<31>(seen); }
};
template <class N> struct Sums : N {
    using N::add; using N::sub; using N::mul; using N::mad; using N::nms; using N::above; bool is_above(V a, V b) { return first(above(a, b)) != 0; }
    V sum3(V v) { return all<0>(add(add(v, all<1>(v)), all<2>(v))); } V inverse(V d) { const V r = N::over(d); return mad(nms(r, d, ONE), r, r); } V divided(V a, V b) { const V r = N::over(b), q = mul(a, r); return mad(nms(q, b, a), r, q); }
    V inverse_root(V q) { const V r = N::over_root(q); return mad(nms(q, mul(r, r), ONE), mul(r, HALF), r); } V length(V v) { const V q = sum3(mul(v, v)); return choose_(above(q, bits(0x00800000)), mul(inverse_root(q), q), ZERO); }
    V unit(V v) { return mul(v, inverse_root(sum3(mul(v, v)))); } V cross(V a, V b) { return yzx(nms(b, yzx(a), mul(a, yzx(b)))); } V limited(V v) { const V u = choose_(above(v, ONE), ONE, v); return choose_(above(u, ZERO), u, ZERO); }
    V through(const Rows& m, V v) { return mad(m.r[3], all<3>(v), mad(m.r[2], all<2>(v), mad(m.r[1], all<1>(v), mul(m.r[0], all<0>(v))))); } V turned3(const Rows& m, V p) { return mad(m.r[2], all<2>(p), mad(m.r[1], all<1>(p), mul(m.r[0], all<0>(p)))); } V place(const Rows& m, V p) { return add(turned3(m, p), m.r[3]); }
};
template <class F> auto quickly(F f) { { Sums<Quick> q; const auto r = f(q); if (q.good()) [[likely]] return r; } Sums<Exact> e; return f(e); } // f(sums) changes nothing but what it returns
inline Sums<Exact> exactly;
inline V add(V a, V b) { return spu::fa(a, b); } inline V sub(V a, V b) { return spu::fs(a, b); } inline V mul(V a, V b) { return spu::fm(a, b); } inline V mad(V a, V b, V c) { return spu::fma(a, b, c); } inline V nms(V a, V b, V c) { return spu::fnms(a, b, c); }
inline V above(V a, V b) { return spu::fcgt(a, b); } inline bool is_above(V a, V b) { return first(above(a, b)) != 0; } inline V most(V a, V b) { return choose_(above(a, b), a, b); } inline V least(V a, V b) { return choose_(above(a, b), b, a); }
inline V sum3(V v) { return exactly.sum3(v); } inline V inverse(V d) { return exactly.inverse(d); } inline V divided(V a, V b) { return exactly.divided(a, b); } inline V inverse_root(V q) { return exactly.inverse_root(q); } inline V length(V v) { return exactly.length(v); } inline V unit(V v) { return exactly.unit(v); } inline V cross(V a, V b) { return exactly.cross(a, b); }
inline V plane_unit(V v) { return mul(inverse(length(v)), v); } // by the length of its first three
inline V turned3(const Rows& m, V p) { return exactly.turned3(m, p); } inline V place(const Rows& m, V p) { return exactly.place(m, p); } inline V through(const Rows& m, V v) { return exactly.through(m, v); }
inline Rows through(const Rows& m, const Rows& v) { return quickly([&](auto& n) { return Rows{ { n.done(n.through(m, v.r[0])), n.done(n.through(m, v.r[1])), n.done(n.through(m, v.r[2])), n.done(n.through(m, v.r[3])) } }; }); }
inline Rows across(const Rows& m) { const V a = high(m.r[0], m.r[2]), b = high(m.r[1], m.r[3]), c = low(m.r[0], m.r[2]), d = low(m.r[1], m.r[3]); return { { low(c, d), high(c, d), low(a, b), high(a, b) } }; }
inline void set(u8* p, const Rows& m) { for (u32 i = 0; i < 4; i++) set(p + i * 16, m.r[i]); }
}
