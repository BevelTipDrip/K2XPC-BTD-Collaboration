// The particles' vertices: wws01 (Gfx.Particles.VertexJob, some 110 jobs a frame in the second level) as a whole, natively. KZ_VERTICES_NATIVE=1 (native.h; kb, vertices-native).
//
// A job makes the vertices of one system of particles, after its update (particle_update.cpp, which has the formats of system, object and particle at its head). Its arguments are four words: the system, the view, the format.
//   format   a bit for each thing that a vertex has, in this order: place (12 bytes, always), 200 the way since the frame before, 20 the normal (11, 11 and 10 bits each), 10 the colour, 400 four bytes from curves, 1 the place in the
//            texture (2 bytes). A vertex is 18 to 30 bytes, one directly behind the other, and the whole is filled up to 16
//   view     320 bytes: +0 turns a normal for the light, +40, +50, +60 right, forward, up, +70 where the eye is, +80 where the lamp shines to and +90 its colour, +A0 where the eye is for the fading of a whole system, +B0 to the picture,
//            +F0 and back, +134 the lock on which the card waits: {the jump that holds it, how many still write, what takes its place}
//   vertices 144 bytes (system +4): +64 where they go
//   effect   +14 not turned to the eye, +9E4 1: four triangles around the middle (12 vertices) and not a square (4), +9E8 how round the normals are, +9EC lit, +9F0 what dims the lamp (1: the place in the box, +9F4 how fast; 2: a grid),
//            +A04 how much colour the light keeps, +A08 light from above, +A0C fading with distance (1 the system, 2 each particle), +A10 its four distances, +A20 the particles' places are the object's own, +A24 how far they are drawn out
//            along their way since the frame before, +A2C how many of the four bytes, +A30 a table for them {curve, of what: 1 age, 2 time, 3 speed, 4 the number of its own}, +CBC stretched along its speed, +CBD and +CBE turned round at
//            random, +CC0 how far stretched, +CC4 all alike, +CC5 as seen in the picture, +CD8 and +CDC pictures side by side and one below the other in the texture, +CE0 how often through them in a life, +CE4 begins at random, +CE8 first
//   object   +20 its matrix, +170 its light (nine coefficients) under the lock +200, +220 how many of these jobs are to come
//   curve    +84 eight times {from, value, slope}
//
// Eight particles at once, each number of them in a vector of its own; the arithmetic is the program's, step by step, with its rounding: the bytes are the same. The SPU knows numbers that are none for the processor (over 2^128), and what
// it makes of a length of 0 depends on them. So the same steps are here twice (Quick, Exact): where a number is out of bounds, or a direction is wanted of something too short to have one, eight are done again with the SPU's own arithmetic.
// Left to the program: the lamp dimmed by a grid (which the program makes before it has fetched the particles, from what lies at the start of its local store), more than 64 pictures in a texture, and what the whole system has out of bounds.
#include "particle_groups.h"
#include "kz/spu_ops.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstring>
#include <memory>
using namespace kz;

namespace {
using F8 = __m256; using I8 = __m256i;
u32 word(const u8* p) { return ld32((u8*)p); }
float num(const u8* p) { return std::bit_cast<float>(word(p)); }
constexpr float TINY = 0x1p-126f;
I8 swapped(I8 v) { return _mm256_shuffle_epi8(v, _mm256_broadcastsi128_si256(_mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12))); }
I8 bits(F8 v) { return _mm256_castps_si256(v); }
F8 mask(I8 v) { return _mm256_castsi256_ps(v); }

struct Quick { // eight numbers as the processor has them
    static constexpr bool EXACT = false; F8 v; Quick() = default; Quick(F8 v) : v(v) {} static Quick all(float f) { return _mm256_set1_ps(f); } static Quick none() { return _mm256_setzero_ps(); }
};
Quick operator+(Quick a, Quick b) { return _mm256_add_ps(a.v, b.v); }
Quick operator-(Quick a, Quick b) { return _mm256_sub_ps(a.v, b.v); }
Quick operator*(Quick a, Quick b) { return _mm256_mul_ps(a.v, b.v); }
Quick fma(Quick a, Quick b, Quick c) { return _mm256_fmadd_ps(a.v, b.v, c.v); }
Quick less(Quick a, Quick b, Quick c) { return _mm256_fnmadd_ps(a.v, b.v, c.v); } // c - a * b
Quick take(Quick a, Quick b, Quick c) { return _mm256_fmsub_ps(a.v, b.v, c.v); } // a * b - c
Quick above(Quick a, Quick b) { return _mm256_cmp_ps(a.v, b.v, _CMP_GT_OQ); }
Quick both(Quick a, Quick b) { return _mm256_and_ps(a.v, b.v); }
Quick pick(Quick m, Quick a, Quick b) { return _mm256_blendv_ps(b.v, a.v, m.v); }
Quick size_of(Quick a) { return _mm256_andnot_ps(_mm256_set1_ps(-0.f), a.v); }
Quick from_0_to_1(Quick a) { return _mm256_max_ps(_mm256_min_ps(a.v, _mm256_set1_ps(1)), _mm256_setzero_ps()); }
Quick first_root(Quick a) { return _mm256_and_ps(_mm256_div_ps(_mm256_set1_ps(1), _mm256_sqrt_ps(a.v)), _mm256_cmp_ps(a.v, _mm256_set1_ps(TINY), _CMP_GE_OQ)); } // 1 / sqrt(a); of nothing: nothing, which is right for a nothing times that
Quick first_part(Quick a) { return _mm256_and_ps(_mm256_div_ps(_mm256_set1_ps(1), a.v), _mm256_cmp_ps(size_of(a).v, _mm256_set1_ps(TINY), _CMP_GE_OQ)); }      // 1 / a
I8 whole(Quick a) { return _mm256_cvttps_epi32(a.v); }
I8 fraction(Quick a) { const F8 y = _mm256_mul_ps(a.v, _mm256_set1_ps(0x1p31f)); return _mm256_xor_si256(_mm256_cvttps_epi32(y), _mm256_cmpgt_epi32(bits(y), _mm256_set1_epi32(0x4EFFFFFF))); } // 31 bits behind the point
I8 pattern(Quick a) { return bits(a.v); }
I8 raw(Quick a) { return bits(_mm256_add_ps(a.v, _mm256_setzero_ps())); } // (the SPU knows no -0 as a result)

struct Exact { // eight numbers as the SPU has them
    static constexpr bool EXACT = true; using V = __m128i; V a, b; Exact() = default; Exact(V a, V b) : a(a), b(b) {} Exact(F8 v) : a(_mm256_castsi256_si128(bits(v))), b(_mm256_extracti128_si256(bits(v), 1)) {}
    static Exact all(float f) { return Exact(_mm256_set1_ps(f)); } static Exact none() { return Exact(_mm256_setzero_ps()); } I8 joined() const { return _mm256_set_m128i(b, a); }
};
template <class Fn> Exact each(Exact x, Fn f) { return { f(x.a), f(x.b) }; }
template <class Fn> Exact each(Exact x, Exact y, Fn f) { return { f(x.a, y.a), f(x.b, y.b) }; }
template <class Fn> Exact alone(Exact x, Fn f) { alignas(32) int v[8]; _mm256_store_si256((I8*)v, x.joined()); for (int& e : v) e = _mm_cvtsi128_si32(f(_mm_set1_epi32(e))); return Exact(_mm256_castsi256_ps(_mm256_load_si256((const I8*)v))); } // (an estimate of four numbers depends on all four)
Exact operator+(Exact x, Exact y) { return each(x, y, [](auto p, auto q) { return spu::fa(p, q); }); }
Exact operator-(Exact x, Exact y) { return each(x, y, [](auto p, auto q) { return spu::fs(p, q); }); }
Exact operator*(Exact x, Exact y) { return each(x, y, [](auto p, auto q) { return spu::fm(p, q); }); }
Exact fma(Exact x, Exact y, Exact z) { return { spu::fma(x.a, y.a, z.a), spu::fma(x.b, y.b, z.b) }; }
Exact less(Exact x, Exact y, Exact z) { return { spu::fnms(x.a, y.a, z.a), spu::fnms(x.b, y.b, z.b) }; }
Exact take(Exact x, Exact y, Exact z) { return { spu::fms(x.a, y.a, z.a), spu::fms(x.b, y.b, z.b) }; }
Exact above(Exact x, Exact y) { return each(x, y, [](auto p, auto q) { return spu::fcgt(p, q); }); }
Exact both(Exact x, Exact y) { return each(x, y, [](auto p, auto q) { return _mm_and_si128(p, q); }); }
Exact pick(Exact m, Exact x, Exact y) { return { _mm_blendv_epi8(y.a, x.a, m.a), _mm_blendv_epi8(y.b, x.b, m.b) }; }
Exact size_of(Exact x) { return each(x, [](auto p) { return spu::mag(p); }); }
Exact from_0_to_1(Exact x) { const Exact one = Exact::all(1), y = pick(above(x, one), one, x), nothing = Exact::none(); return pick(above(y, nothing), y, nothing); }
Exact first_root(Exact x) { return alone(x, [](auto p) { return spu::rsqrt(p); }); }
Exact first_part(Exact x) { return alone(x, [](auto p) { return spu::recip(p); }); }
I8 whole(Exact x) { return each(x, [](auto p) { return spu::cflts<0>(p); }).joined(); }
I8 fraction(Exact x) { return each(x, [](auto p) { return spu::cflts<31>(p); }).joined(); }
I8 pattern(Exact x) { return x.joined(); }
I8 raw(Exact x) { return x.joined(); }

template <class N> struct Vec { N x, y, z; };
template <class N> Vec<N> operator+(const Vec<N>& a, const Vec<N>& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
template <class N> Vec<N> operator-(const Vec<N>& a, const Vec<N>& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
template <class N> Vec<N> operator*(const Vec<N>& a, N b) { return { a.x * b, a.y * b, a.z * b }; }
template <class N> Vec<N> fma(const Vec<N>& a, N b, const Vec<N>& c) { return { fma(a.x, b, c.x), fma(a.y, b, c.y), fma(a.z, b, c.z) }; }
template <class N> N dot(const Vec<N>& a, const Vec<N>& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
template <class N> Vec<N> cross(const Vec<N>& a, const Vec<N>& b) { return { less(b.y, a.z, a.y * b.z), less(b.z, a.x, a.z * b.x), less(b.x, a.y, a.x * b.y) }; }

struct alignas(16) P3 { float x, y, z, w; }; // (w: what lies behind it)
__m128 quad(const P3& p) { return _mm_load_ps(&p.x); }
P3 point(__m128 v) { P3 p; _mm_store_ps(&p.x, v); return p; }
P3 point(const u8* p) { return point(native::Call::quad(p)); }
P3 operator+(const P3& a, const P3& b) { return point(_mm_add_ps(quad(a), quad(b))); }
P3 operator-(const P3& a, const P3& b) { return point(_mm_sub_ps(quad(a), quad(b))); }
P3 operator*(const P3& a, float b) { return point(_mm_mul_ps(quad(a), _mm_set1_ps(b))); }
struct Within { // so that nothing in between can leave the processor's range
    __m128 bad = _mm_setzero_ps(); template <int LANES> void look(__m128 v, float most) { bad = _mm_or_ps(bad, _mm_blend_ps(_mm_setzero_ps(), _mm_cmpnlt_ps(_mm_andnot_ps(_mm_set1_ps(-0.f), v), _mm_set1_ps(most)), LANES)); } bool ok() const { return !_mm_movemask_ps(bad); }
    float operator()(const u8* p, float most) { const float v = num(p); look<1>(_mm_set_ss(v), most); return v; } P3 three(const u8* p, float most) { const __m128 v = native::Call::quad(p); look<7>(v, most); return point(v); } P3 four(const u8* p, float most) { const __m128 v = native::Call::quad(p); look<15>(v, most); return point(v); }
};

struct Curve { const u8* at; u32 of; float from[8], value[8], slope[8]; };
struct Corners { u16 at[5]; }; // in the texture, two bytes each: of the four corners and of the middle
struct System { // what is the same for all of them
    const u8 *system, *effect, *object, *view, *how, *particles; u32 system_ea, object_ea, view_ea, how_ea, effect_ea, particles_ea, format, count, stride, to, size, vertices;
    bool in_object, flat, lit, lamp, dimmed, stretched, alike, pictured, trail; u32 fades, frames, first; float often; bool random, round_x, round_y;
    P3 m[4], right, up, back, forward, eye, picture[4], from_picture[2]; float drawn, stretch, roundness, fade, far_[4], far_part[2];
    P3 light[9], turn[3], sun, colour, middle, down, above; float dim, keeps, from_above;
    Curve curve[4]; Corners corner[64 * 4];
};
struct Eight { alignas(32) u32 place[3][5][8]; I8 way[5], normal[5], colour[5], bytes; I8 frame, turned; }; // eight particles' corners and middle

F8 quads(const u8* const* p, u32 at, F8& y, F8& z, F8& w) { // four numbers of each of the eight; returns the first
    I8 r[4]; for (u32 k = 0; k < 4; k++) r[k] = swapped(_mm256_inserti128_si256(_mm256_castsi128_si256(_mm_loadu_si128((const __m128i*)(p[k] + at))), _mm_loadu_si128((const __m128i*)(p[k + 4] + at)), 1));
    const I8 a = _mm256_unpacklo_epi32(r[0], r[1]), b = _mm256_unpacklo_epi32(r[2], r[3]), c = _mm256_unpackhi_epi32(r[0], r[1]), d = _mm256_unpackhi_epi32(r[2], r[3]);
    y = mask(_mm256_unpackhi_epi64(a, b)); z = mask(_mm256_unpacklo_epi64(c, d)); w = mask(_mm256_unpackhi_epi64(c, d)); return mask(_mm256_unpacklo_epi64(a, b));
}

template <class N> struct Batch {
    using V3 = Vec<N>; const System& s; F8 odd = _mm256_setzero_ps(); explicit Batch(const System& s) : s(s) {} // odd: something here is only for Exact
    static N k(float f) { return N::all(f); }
    static V3 v3(const P3& p) { return { k(p.x), k(p.y), k(p.z) }; }
    static V3 nothing() { return { N::none(), N::none(), N::none() }; }
    void within(N x, float most) { if constexpr (!N::EXACT) odd = _mm256_or_ps(odd, _mm256_cmp_ps(size_of(x).v, _mm256_set1_ps(most), _CMP_NLT_UQ)); }
    void within(const V3& v, float most) { within(v.x, most); within(v.y, most); within(v.z, most); }
    void has_none(N square, const V3& v) { if constexpr (!N::EXACT) odd = _mm256_or_ps(odd, _mm256_and_ps(_mm256_cmp_ps(square.v, _mm256_set1_ps(TINY), _CMP_NGT_UQ), size_of(Quick(_mm256_or_ps(_mm256_or_ps(v.x.v, v.y.v), v.z.v))).v)); } // no direction, though it is not 0
    N root_over(N d) { const N e = first_root(d); return fma(less(d, e * e, k(1)), e * k(.5f), e); } // an estimate and one step, as the program has it
    N over(N d) { const N e = first_part(d); return fma(less(e, d, k(1)), e, e); }
    N root(N d) { return both(above(d, k(TINY)), root_over(d) * d); }
    V3 unit(const V3& v) { const N d = dot(v, v); has_none(d, v); return v * root_over(d); }
    static V3 through(const P3* m, const V3& v) { auto one = [&](float a, float b, float c) { return fma(k(c), v.z, fma(k(b), v.y, k(a) * v.x)); }; return { one(m[0].x, m[1].x, m[2].x), one(m[0].y, m[1].y, m[2].y), one(m[0].z, m[1].z, m[2].z) }; }
    V3 placed(const V3& v) { const V3 t = s.in_object ? through(s.m, v) : v; return t + v3(s.m[3]); }
    void turn(const u8* const* p, u32 at, V3& a, V3& b, V3* c) { // where the axes of a particle point
        F8 q[4]; q[0] = quads(p, at, q[1], q[2], q[3]); const N x = q[0], y = q[1], z = q[2], w = q[3], xx = x + x, yy = y + y, zz = z + z, ww = w + w, one = k(1); for (const N& e : { x, y, z, w }) within(e, 1.5f);
        auto turned = [&](const V3& v) { if (s.flat) return v; const P3 axes[3] = { s.right, s.up, s.back }; return through(axes, v); };
        a = turned({ less(z, zz, less(y, yy, one)), fma(x, yy, z * ww), less(y, ww, x * zz) }); b = turned({ less(z, ww, y * xx), less(x, xx, less(z, zz, one)), fma(y, zz, x * ww) }); if (c) *c = turned({ fma(z, xx, y * ww), less(x, ww, z * yy), less(y, yy, less(x, xx, one)) });
    }
    static void square(const V3& at, const V3& a, const V3& b, N size, V3* to) { const V3 x = a * size, y = b * size, l = at - x, r = at + x; to[0] = l - y; to[1] = r - y; to[2] = r + y; to[3] = l + y; }
    N faded(N far) { // 0 to 1: comes from +0 to +4, goes from +8 to +C
        const float* d = s.far_; auto part = [&](float from, float to, float first) { const N e = k(first), w = far - k(from), q = w * e; return fma(less(q, k(to - from), w), e, q); };
        const N near_ = from_0_to_1(part(d[0], d[1], s.far_part[0])), away = from_0_to_1(k(1) - part(d[2], d[3], s.far_part[1])), behind = above(far, k(d[1]));
        return pick(both(behind, above(k(d[2]), far)), k(1), pick(above(k(d[0]), far), N::none(), pick(above(far, k(d[3])), N::none(), pick(behind, away, near_))));
    }
    V3 in_picture(const V3& at, const V3& speed) { // the speed as it is seen
        auto seen = [&](const V3& p, V3& t) { t = through(s.picture, p) + v3(s.picture[3]); return fma(k(s.picture[2].w), p.z, fma(k(s.picture[1].w), p.y, k(s.picture[0].w) * p.x)) + k(s.picture[3].w); };
        const N way = pick(above(N::none(), dot(v3(s.forward), speed)), k(-1), k(1)); V3 a, b; const N wa = seen(at, a), wb = seen(fma(speed, way * k(.5f), at), b), e = over(wb); if constexpr (!N::EXACT) odd = _mm256_or_ps(odd, _mm256_cmp_ps(size_of(wb).v, _mm256_set1_ps(0x1p-10f), _CMP_NGT_UQ));
        const N x = take(b.x * e, wa, a.x), y = take(b.z * e, wa, a.z); const P3 &f = s.from_picture[0], &g = s.from_picture[1];
        const V3 r{ fma(k(f.x), x, k(g.x) * y), fma(k(f.y), x, k(g.y) * y), fma(k(f.z), x, k(g.z) * y) }; return r * way;
    }
    V3 lit(const V3& at, const V3& normal, const V3& squares) {
        const V3 n = through(s.turn, normal); const N b6 = take(n.z * k(3), n.z, k(1)), b8 = take(n.x, n.x, n.y * n.y); N lamp;
        if (s.lamp) { lamp = from_0_to_1(fma(dot(n, v3(s.sun)), k(.5f), k(.5f))); if (s.dimmed) { const N in = from_0_to_1(fma(dot(at - v3(s.middle), v3(s.down)) * k(s.dim), k(.5f), k(.5f))); lamp = fma(lamp, k(0.799999952f), k(0.199999988f)) * less(in, in, k(1)); } }
        auto one = [&](float P3::* c) {
            auto h = [&](u32 i) { return k(s.light[i].*c); }; N l = fma(h(3), n.x, fma(h(2), n.z, fma(h(1), n.y, h(0)))); l = fma(h(4) * n.x, n.y, l); l = fma(h(5) * n.y, n.z, l); l = fma(h(6), b6, l); l = fma(h(7) * n.x, n.z, l); l = fma(h(8), b8, l);
            if (s.from_above > 0) { const N u = k(s.above.*c); l = l + fma(normal.y, u, u); } return s.lamp ? fma(k(s.colour.*c), lamp, l) : l; };
        const V3 l{ one(&P3::x), one(&P3::y), one(&P3::z) }; const N grey = l.x * k(0.298999995f) + l.y * k(0.586999953f) + l.z * k(0.113999993f);
        auto end = [&](N v, N square) { const N t = fma(v - grey, k(s.keeps), grey), p = pick(above(t, N::none()), t, N::none()); return root(p * p * square); }; return { end(l.x, squares.x), end(l.y, squares.y), end(l.z, squares.z) };
    }
    static I8 packed(const V3& v) { // 11, 11 and 10 bits
        const I8 x = fraction(v.x * k(0.999511719f)), y = fraction(v.y * k(0.999511719f)), z = fraction(v.z * k(0.999023438f));
        return _mm256_or_si256(_mm256_or_si256(_mm256_srli_epi32(x, 21), _mm256_and_si256(_mm256_srli_epi32(y, 10), _mm256_set1_epi32(0x3FF800))), _mm256_and_si256(z, _mm256_set1_epi32((int)0xFFC00000)));
    }
    static I8 byte(N v) { return whole(from_0_to_1(v) * k(255)); }
    static I8 four(I8 a, I8 b, I8 c, I8 d) { return _mm256_or_si256(_mm256_or_si256(a, _mm256_slli_epi32(b, 8)), _mm256_or_si256(_mm256_slli_epi32(c, 16), _mm256_slli_epi32(d, 24))); } // as they lie in memory
    N on_curve(const Curve& c, N t) { // as far as the time of each key is passed
        N go = above(t, k(c.from[1])), from = pick(go, k(c.from[1]), k(c.from[0])), value = pick(go, k(c.value[1]), k(c.value[0])), slope = pick(go, k(c.slope[1]), k(c.slope[0]));
        for (u32 i = 2; i < 8; i++) { go = both(go, above(t, k(c.from[i]))); from = pick(go, k(c.from[i]), from); value = pick(go, k(c.value[i]), value); slope = pick(go, k(c.slope[i]), slope); } return fma(slope, t - from, value);
    }
    bool make(const u8* const* p, Eight& o) { // false: something is out of bounds
        const u32 format = s.format; F8 y, z, w, x = quads(p, 0, y, z, w); const V3 own{ x, y, z }; within(own, 0x1p20f); V3 at = placed(own); within(at, 0x1p24f); F8 vy, vz; const F8 vx = quads(p, 16, vy, vz, w); const V3 speed{ vx, vy, vz };
        F8 sz, c; const N life = quads(p, 32, y, sz, c); F8 a; const N was = quads(p, 112, a, z, w); const I8 more = bits(a), tint = bits(c); N size = sz; within(size, 0x1p12f); auto part = [&](I8 v) { return N(_mm256_cvtepi32_ps(v)); }; const N unit15 = k(3.05185094e-05f), byte_ = k(0.00392156839f);
        const N number = part(_mm256_srai_epi32(more, 16)) * unit15, age = part(_mm256_srli_epi32(_mm256_slli_epi32(more, 16), 17)) * unit15; const I8 low = _mm256_set1_epi32(255);
        const V3 given{ part(_mm256_and_si256(_mm256_srli_epi32(tint, 8), low)) * byte_, part(_mm256_and_si256(_mm256_srli_epi32(tint, 16), low)) * byte_, part(_mm256_srli_epi32(tint, 24)) * byte_ }; const N alpha = part(_mm256_and_si256(tint, low)) * byte_;
        const V3 off = at - v3(s.eye); const N seen = both(above(dot(v3(s.forward), off), size * k(-2)), k(1)), fade = s.fades == 2 ? faded(root(dot(off, off))) : k(s.fade); size = pick(above(k(0.000999999931f), alpha * size * seen * fade), N::none(), size); const N strength = alpha * fade; // what is not to be seen has no size
        if (s.frames) { I8 f = _mm256_add_epi32(whole(k((float)s.frames) * (age * k(s.often))), _mm256_set1_epi32((int)s.first)); if (s.random) f = _mm256_add_epi32(whole(k((float)s.frames) * size_of(number)), f); // f modulo frames: small numbers, and the division rounds down
            const F8 n = _mm256_set1_ps((float)s.frames); o.frame = _mm256_sub_epi32(f, _mm256_mullo_epi32(_mm256_cvttps_epi32(_mm256_div_ps(_mm256_cvtepi32_ps(f), n)), _mm256_set1_epi32((int)s.frames))); } else o.frame = _mm256_setzero_si256();
        { I8 t = _mm256_setzero_si256(); if (s.round_x) t = _mm256_and_si256(pattern(above(number, k(.5f))), _mm256_set1_epi32(1)); if (s.round_y) t = _mm256_or_si256(t, _mm256_and_si256(_mm256_or_si256(pattern(above(number, k(.75f))), pattern(above(k(.25f), number))), _mm256_set1_epi32(2))); o.turned = t; }
        V3 a0, a1, a2, corner[4]; turn(p, 48, a0, a1, &a2); square(at, a0, a1, size, corner); const bool ways = format & 0x200, normals = s.lit || format & 0x20; const u32 middles = s.vertices == 12;
        if (ways) { // since the frame before
            V3 then; const N far = k(s.drawn); if (s.trail || middles) { const F8 bx = quads(p, 80, y, z, w); const V3 before{ bx, y, z }; within(before, 0x1p20f); then = placed(fma(before - at, far, at)); }
            if (s.trail) { within(was, 0x1p12f); V3 b0, b1, old[4]; turn(p, 96, b0, b1, nullptr); square(then, b0, b1, was, old); for (u32 i = 0; i < 4; i++) o.way[i] = packed((corner[i] - old[i]) * far); } else for (u32 i = 0; i < 4; i++) o.way[i] = _mm256_setzero_si256();
            if (middles) o.way[4] = packed(at - then);
        }
        if (s.stretched) {
            within(speed, 0x1p20f); V3 v = s.in_object ? through(s.m, speed) : speed; if (s.pictured) v = in_picture(at, v); within(v, 0x1p24f); V3 along, side; N length;
            if (s.flat || s.pictured) { const V3 on = fma(a1, dot(v, a1), a0 * dot(v, a0)); const N d = dot(on, on); has_none(d, on); length = root(d); side = cross(on * over(length), a2); along = on; } // in its own plane
            else { along = v * k(.5f); side = unit(cross(unit(v), unit(v3(s.eye) - at))); length = root(dot(along, along)); }
            const N far = k(s.stretch); V3 way; if (s.alike) way = unit(along) * far; else { const N t = length * far, most = pick(above(t, k(1)), k(1), t); way = along * far; has_none(size_of(most), way); way = way * over(most); } within(way, 0x1p20f);
            for (V3& c : corner) { const V3 d = c - at; c = fma(way, dot(d, a1), side * dot(d, a0)) + at; }
        }
        const I8 al = byte(strength); const V3 squares{ given.x * given.x, given.y * given.y, given.z * given.z }; if (!s.lit) o.colour[0] = four(byte(given.x), byte(given.y), byte(given.z), al);
        auto finish = [&](u32 i, const V3& at, const V3& normal) {
            _mm256_store_si256((I8*)o.place[0][i], raw(at.x)); _mm256_store_si256((I8*)o.place[1][i], raw(at.y)); _mm256_store_si256((I8*)o.place[2][i], raw(at.z)); if (format & 0x20) o.normal[i] = packed(normal);
            if (s.lit && format & 0x10) { const V3 c = lit(at, normal, squares); o.colour[i] = four(byte(c.x), byte(c.y), byte(c.z), al); } else o.colour[i] = o.colour[0]; };
        for (u32 i = 0; i < 4; i++) finish(i, corner[i], normals ? unit(fma(unit(corner[i] - at) - a2, k(s.roundness), a2)) : nothing()); if (middles) finish(4, at, a2);
        if (format & 0x400) { o.bytes = _mm256_setzero_si256();
            for (u32 i = 0; i < 4; i++) { const Curve& c = s.curve[i]; N v = N::none(); switch (c.of) { case 1: v = age; break; case 2: within(life, 0x1p20f); v = age * life; break; case 3: within(speed, 0x1p20f); v = root(dot(speed, speed)) * k(0.0333333313f); break; case 4: v = number; break; }
                if (c.of && c.at) v = on_curve(c, v); o.bytes = _mm256_or_si256(o.bytes, _mm256_slli_epi32(byte(v), (int)i * 8)); } }
        return N::EXACT || _mm256_testz_si256(bits(odd), bits(odd));
    }
};

// ---- one behind the other into the card's memory
void across(I8 a, I8 b, I8 c, I8 d, u8* to) { // the four words of each of the eight, 32 bytes apart
    const I8 e = _mm256_unpacklo_epi32(a, b), f = _mm256_unpacklo_epi32(c, d), g = _mm256_unpackhi_epi32(a, b), h = _mm256_unpackhi_epi32(c, d), r[4] = { _mm256_unpacklo_epi64(e, f), _mm256_unpackhi_epi64(e, f), _mm256_unpacklo_epi64(g, h), _mm256_unpackhi_epi64(g, h) };
    for (u32 k = 0; k < 4; k++) { _mm_store_si128((__m128i*)(to + k * 32), _mm256_castsi256_si128(r[k])); _mm_store_si128((__m128i*)(to + 128 + k * 32), _mm256_extracti128_si256(r[k], 1)); }
}
struct Pen { // whole lines, each once and in order, never read again: the memory may be write-combined. Not past the cache: the renderer copies them for its draws soon after
    u8* to; u32 have = 0; alignas(64) u8 kept[64 + 8 * 12 * 30 + 64]; explicit Pen(u8* to) : to(to) {}
    void add(const System& s, const Eight& e, u32 n) {
        alignas(32) u8 row[5][8][32]; bool wide = false; const bool middle = s.vertices == 12; auto load = [](const u32* p) { return swapped(_mm256_load_si256((const I8*)p)); };
        for (u32 i = 0; i < 4u + middle; i++) { I8 w[7]; u32 k = 3; for (u32 c = 0; c < 3; c++) w[c] = load(e.place[c][i]); for (u32 c = 3; c < 7; c++) w[c] = _mm256_setzero_si256(); if (s.format & 0x200) w[k++] = swapped(e.way[i]); if (s.format & 0x20) w[k++] = swapped(e.normal[i]); if (s.format & 0x10) w[k++] = e.colour[i]; if (s.format & 0x400) w[k++] = e.bytes;
            across(w[0], w[1], w[2], w[3], row[i][0]); if (wide = k > 4; wide) across(w[4], w[5], w[6], w[3], row[i][0] + 16); }
        static constexpr u8 SQUARE[4] = { 0, 1, 2, 3 }, FAN[12] = { 4, 0, 1, 4, 1, 2, 4, 2, 3, 4, 3, 0 }; const u8* const order = middle ? FAN : SQUARE; alignas(32) u32 f[8]; _mm256_store_si256((I8*)f, _mm256_add_epi32(_mm256_slli_epi32(e.frame, 2), e.turned)); u8* p = kept + have; const bool picture = (s.format & 7) == 1;
        for (u32 k = 0; k < n; k++) { const u16* const c = s.corner[f[k]].at; for (u32 v = 0; v < s.vertices; v++, p += s.size) { const u32 i = order[v]; const __m128i* const r = (const __m128i*)row[i][k]; _mm_storeu_si128((__m128i*)p, r[0]); if (wide) _mm_storeu_si128((__m128i*)p + 1, r[1]); if (picture) memcpy(p + s.size - 2, c + i, 2); } }
        have = (u32)(p - kept); lines(have & ~63u);
    }
    void lines(u32 n) { if (!n) return; for (u32 i = 0; i < n; i += 32) _mm256_store_si256((I8*)(to + i), _mm256_load_si256((const I8*)(kept + i))); to += n; have -= n; memcpy(kept, kept + n, 64); }
    void end() { const u32 n = have + 15 & ~15u; memset(kept + have, 0, 16); for (u32 i = 0; i < n; i += 16) _mm_store_si128((__m128i*)(to + i), _mm_load_si128((const __m128i*)(kept + i))); }
};

// ---- memory that others change as well
template <class Fn> u32 change(native::Job& j, u32 ea, Fn f) { // returns what was there. f(what is there, what to put there): false leaves it
    u32 was = 0; line_update(ea, [&](u8* l) { std::atomic_ref<u32> a(*(u32*)(l + (ea & 127))); u32 old = a.load(std::memory_order_relaxed); for (;;) { u32 to; if (!f(was = _byteswap_ulong(old), to)) return false; to = _byteswap_ulong(to);
        if (const u32 d = old ^ to; d && j.t.before == before::WRITES) { const u32 from = _tzcnt_u32(d) / 8; before::keep(ea + from, 4 - _lzcnt_u32(d) / 8 - from); } if (a.compare_exchange_weak(old, to)) return true; } }); return was; // (only the bytes that differ are kept: the main thread may write to the others)
}
u32 count(native::Job& j, u32 ea, u32 by) { return change(j, ea, [&](u32 v, u32& to) { to = v + by; return true; }); }
void set(native::Job& j, u32 ea, u32 to) { change(j, ea, [&](u32, u32& v) { v = to; return true; }); }
void enter(native::Job& j, u32 ea) { for (u32 n = 0; !change(j, ea, [](u32 v, u32& to) { to = v - 1; return v != 0; }); n++) { if (j.t.guard) j.t.guard(ea, 4); if (n > 64) res_yield(); else _mm_pause(); } }

// ---- the job
void soon(const u8* p, std::initializer_list<u32> at) { for (const u32 a : at) _mm_prefetch((const char*)p + a, _MM_HINT_T0); } // all at once, not one after another
void corners(System& s, u32 across, u32 down) { // where each picture lies in the texture, also turned round
    auto over = [](float d) { const float r = 1.f / d; return __builtin_fmaf(__builtin_fmaf(-r, d, 1.f), r, r); }; const float w = s.frames ? over((float)(int)across) : 0, h = s.frames ? over((float)(int)down) : 0; const u32 n = std::max(s.frames, 1u), ways = s.round_y ? 4 : s.round_x ? 2 : 1;
    auto bytes = [](__m128 v) { return _mm_and_si128(_mm_cvttps_epi32(_mm_max_ps(_mm_mul_ps(v, _mm_set1_ps(255)), _mm_setzero_ps())), _mm_set1_epi32(255)); };
    for (u32 i = 0; i < n; i++) {
        float x = 0, y = 0, z = 1, v = 1; if (s.frames) { const float t = (float)(int)(i / across) * h; x = w * (float)(int)(i % across); y = 1.f - (t + h); z = w + x; v = 1.f - t; }
        const __m128 q = _mm_setr_ps(x, y, z, v); alignas(16) u32 b[4], m[4]; _mm_store_si128((__m128i*)b, bytes(q)); _mm_store_si128((__m128i*)m, bytes(_mm_mul_ps(_mm_add_ps(q, _mm_movehl_ps(q, q)), _mm_set1_ps(.5f))));
        for (u32 k = 0; k < ways; k++) { const u32 l = b[k & 1 ? 2 : 0], r = b[k & 1 ? 0 : 2], t = b[k & 2 ? 3 : 1] << 8, u = b[k & 2 ? 1 : 3] << 8; s.corner[i * 4 + k] = { { (u16)(l | t), (u16)(r | t), (u16)(r | u), (u16)(l | u), (u16)(m[0] | m[1] << 8) } }; }
    }
}
bool known(native::Job& j, System& s, u32 system, u32 view, u32 format, bool alone) { // is it one that is done here? Nothing is written or asked before that is clear. alone: it is a job of wws01
    s.system_ea = system; s.view_ea = view; s.format = format; const u8 *y = s.system = j.in(s.system_ea), *v = s.view = j.in(s.view_ea); soon(y, { 0, 0x30, 0x90 }); soon(v, { 0, 0x40, 0x80, 0xC0, 0x100, 0x134 });
    s.effect_ea = word(y + 0x10); s.object_ea = word(y + 0x14); s.how_ea = word(y + 4); s.particles_ea = word(y + 0xA4); const u8 *e = s.effect = j.in(s.effect_ea), *o = s.object = j.in(s.object_ea), *m = s.how = j.in(s.how_ea); s.particles = j.in(s.particles_ea);
    soon(e, { 0x14, 0x9E4, 0xA00, 0xA2C, 0xCB8, 0xCC0 }); soon(o, { 0x20, 0x5F, 0x170, 0x1B0, 0x1F0, 0x200 }); soon(m, { 0x64 }); s.count = word(y + 0x98) - word(y + 0x9C); s.stride = word(y + 0x94); for (u32 k = 0; k < 8 && k < s.count; k++) soon(s.particles + k * s.stride, { 0, 64 });
    s.to = word(m + 0x64); s.lit = e[0x9EC]; const u32 dims = word(e + 0x9F0), more = word(e + 0xA2C), across = word(e + 0xCD8), down = word(e + 0xCDC); if ((int)s.count <= 0 || s.count > 0x10000 || s.stride < 128 || s.stride & 15 || !s.to || s.to & 63 || (s.lit && dims > 1) || (int)more < 0 || more > 64) return false;
    s.frames = across && down ? across * down : 0; if (s.frames && (across > 64 || down > 64 || s.frames > 64)) return false; s.first = word(e + 0xCE8); s.random = e[0xCE4]; s.round_x = e[0xCBD]; s.round_y = e[0xCBE]; if (s.first >= 0x100000) return false; if ((s.format & 7) == 1) corners(s, across, down);
    s.size = 12 + 4 * (u32)std::popcount(s.format & 0x630) + ((s.format & 7) == 1) * 2; s.vertices = word(e + 0x9E4) == 1 ? 12 : 4; s.flat = word(e + 0x14); s.in_object = e[0xA20]; s.stretched = e[0xCBC]; s.alike = e[0xCC4]; s.pictured = e[0xCC5];
    Within in; if (s.in_object) { for (u32 i = 0; i < 3; i++) s.m[i] = in.three(o + 0x20 + i * 16, 64); s.m[3] = in.three(o + 0x50, 0x1p20f); } else s.m[3] = {};
    s.right = in.three(v + 0x40, 2); s.forward = in.three(v + 0x50, 2); s.back = { -s.forward.x, -s.forward.y, -s.forward.z }; s.up = in.three(v + 0x60, 2); s.eye = in.three(v + 0x70, 0x1p20f); s.drawn = in(e + 0xA24, 1024); s.trail = s.drawn > 0; s.stretch = in(e + 0xCC0, 1024); s.roundness = in(e + 0x9E8, 16); s.often = in(e + 0xCE0, 1024); if (s.often < 0) return false;
    if (s.stretched && s.pictured) { for (u32 i = 0; i < 4; i++) { s.picture[i] = in.four(v + 0xB0 + i * 16, 65536); } s.from_picture[0] = in.three(v + 0xF0, 65536); s.from_picture[1] = in.three(v + 0x110, 65536); }
    using One = Batch<Quick>; auto first = [](Quick q) { return _mm256_cvtss_f32(q.v); }; One one(s); auto length = [&](P3 d) { const Vec<Quick> q = One::v3(d); return first(one.root(dot(q, q))); }; const P3 lo = in.three(y + 0x30, 0x1p24f), hi = in.three(y + 0x40, 0x1p24f); s.fades = word(e + 0xA0C); s.fade = 1;
    if (s.fades - 1 < 2) { for (u32 i = 0; i < 4; i++) s.far_[i] = in(e + 0xA10 + i * 4, 0x1p24f); for (u32 i = 0; i < 2; i++) { const float d = s.far_[i * 2 + 1] - s.far_[i * 2]; if (d != 0 && std::fabs(d) < 0x1p-20f) return false; s.far_part[i] = d != 0 ? 1.f / d : 0; } if (s.fades == 1) s.fade = first(one.faded(Quick::all(length((lo + hi) * .5f - in.three(v + 0xA0, 0x1p20f))))); }
    if (s.lit) {
        for (u32 i = 0; i < 3; i++) s.turn[i] = in.three(v + i * 16, 2); s.down = in.three(v + 0x80, 2); s.colour = in.three(v + 0x90, 65536); s.keeps = in(e + 0xA04, 1024); s.from_above = in(e + 0xA08, 1024); for (u32 i = 0; i < 9; i++) in.three(o + 0x170 + i * 16, 65536); s.lamp = s.colour.x != 0 || s.colour.y != 0 || s.colour.z != 0; s.dimmed = dims == 1;
        const Vec<Quick> t = One::through(s.turn, One::v3({ -s.down.x, -s.down.y, -s.down.z })); s.sun = { first(t.x), first(t.y), first(t.z) };
        if (s.lamp && s.dimmed) { const float d = length(hi - lo); if (!(d > 0x1p-10f)) return false; s.middle = (lo + hi) * .5f; s.dim = first(one.over(Quick::all(d))) * (in(e + 0x9F4, 1024) * 4.f); }
    }
    if (s.format & 0x400) for (u32 i = 0; i < std::min(more, 4u); i++) if (const u32 c = word(j.in(word(e + 0xA30) + i * 16))) soon(j.in(c), { 0x84, 0xC0, 0xE3 });
    for (u32 i = 0; i < 4; i++) { Curve& c = s.curve[i]; c.of = 0; c.at = nullptr; if (!(s.format & 0x400) || !more) continue; if (i >= more) { c.of = alone ? j.ls32(0x19A84 + i * 16) : 0; continue; } // (behind the last the program reads what an earlier job has left there)
        const u8* t = j.in(word(e + 0xA30) + i * 16); c.of = word(t + 4); if (!word(t)) continue; c.at = j.in(word(t)); for (u32 k = 0; k < 8; k++) { const u8* q = c.at + 0x84 + k * 12; c.from[k] = in(q, 0x1p20f); c.value[k] = in(q + 4, 0x1p20f); c.slope[k] = in(q + 8, 0x1p20f); } }
    return in.ok();
}
void light(native::Job& j, System& s) { // the coefficients, while nobody changes them
    static constexpr float PART[9] = { 0.282094777f, -0.488602489f, 0.488602489f, -0.488602489f, 1.09254837f, -1.09254837f, 0.315391541f, -1.09254837f, 0.546274185f };
    enter(j, s.object_ea + 0x200); const u8* h = j.get(s.object_ea + 0x170, 144); for (u32 i = 0; i < 9; i++) s.light[i] = point(h + i * 16) * (2 * PART[i]); count(j, s.object_ea + 0x200, 1); s.above = (s.light[0] + s.light[1] - s.light[6] - s.light[8]) * s.from_above;
}
__declspec(noinline) void again(const System& s, const u8* const* p, Eight& e) { Batch<Exact>(s).make(p, e); }
__declspec(noinline) void work(native::Job& j, System& s) {
    j.get(s.system_ea, 384); j.get(s.view_ea, 320); j.get(s.effect_ea, 3408); j.get(s.object_ea, 560); if (const u32 more = word(s.effect + 0xA2C)) { const u32 t = word(s.effect + 0xA30); j.get(t, more * 16); for (u32 i = 0; i < std::min(more, 4u); i++) if (const u32 c = word(j.in(t + i * 16))) j.get(c, 256); }
    j.get(s.how_ea, 144); if (s.lit) light(j, s); j.get(s.particles_ea, s.count * s.stride); const u32 all = s.count * s.vertices * s.size, size = all + 15 & ~15u; Pen pen(j.out(s.to, size)); Eight e;
    for (u32 i = 0; i < s.count; i += 8) {
        const u8* p[8]; for (u32 k = 0; k < 8; k++) { p[k] = s.particles + std::min(i + k, s.count - 1) * s.stride; _mm_prefetch((const char*)p[k] + s.stride * 8, _MM_HINT_T0); _mm_prefetch((const char*)p[k] + s.stride * 8 + 64, _MM_HINT_T0); }
        if (!Batch<Quick>(s).make(p, e)) again(s, p, e); pen.add(s, e, std::min(s.count - i, 8u));
    }
    pen.end(); j.wrote(s.to, size); j.unread(s.to + all, size - all); set(j, s.system_ea + 0x20, 0); count(j, s.object_ea + 0x220, ~0u);
    const u32 lock = word(s.view + 0x134); if (count(j, lock + 4, ~0u) == 1) { alignas(64) u8 l[128]; native::Job::look(lock + 8, l); set(j, lock, word(l + (lock + 8 & 127))); } // the last one lets the card go on
}
void tell(const System& s) {
    static std::atomic<u32> told{ 0 }; if (told.load(std::memory_order_relaxed) < 4 && told++ < 4) kz_log("KZ_VERTICES_NATIVE: left to the program: %u particles, effect %08X, format %X, light %u/%u, pictures %u x %u", s.count, s.effect_ea, s.format, s.effect[0x9EC], word(s.effect + 0x9F0), word(s.effect + 0xCD8), word(s.effect + 0xCDC));
}
bool vertices(native::Job& j) {
    const u32 mode = _mm_getcsr(); _mm_setcsr(kSpuMxcsr); struct Back { u32 m; ~Back() { _mm_setcsr(m); } } b{ mode }; System s; const u8* a = j.at(j.ls32(j.context + 0x20) & ~15u); if (known(j, s, word(a), word(a + 4), word(a + 8), true)) { j.manager(0x44, { j.context + 0x44, 0x44 }); work(j, s); return true; }
    tell(s); return false;
}
const native::AddJob mine({ "wws01", 0x30, "KZ_VERTICES_NATIVE", "particle vertices", vertices });
System& kept(u32 k) { static thread_local std::unique_ptr<System[]> all(new System[particle_groups::MOST]); return all[k]; }
}
namespace particle_groups { // (the numbers are handled as on the SPU: the job of wws02 has seen to it)
bool vertices_known(native::Job& j, u32 k, u32 system, u32 view, u32 format) {
    System& s = kept(k); if (!known(j, s, system, view, format, false)) { tell(s); return false; }
    return !s.lit || std::atomic_ref<const u32>(*(const u32*)(g_mem + s.object_ea + 0x200)).load(std::memory_order_acquire); // its light is still to come: an update must not wait for it, or all workers do and nobody is left to make it (the game stood still with KZ_PARTICLE_GROUPS=2)
}
void vertices_make(native::Job& j, u32 k) { work(j, kept(k)); }
}
