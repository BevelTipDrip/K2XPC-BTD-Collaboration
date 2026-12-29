// The ray casts of the particles: wws04 (Physics.Raycast, Havok's ray cast on an SPU) as a whole, natively. KZ_RAYCAST_NATIVE=1 (native.h; kb, raycast-native). raycast.cpp has two functions of the same program, for when only those are native.
//
// Every particle that can hit something asks with a ray where; an explosion asks ten times as many as quiet play, and the next update waits for the answers. The program fetches the world piece by piece into small stores of its own, some
// 190 KB for a job, and mostly the same pieces again and again. Here everything is read where it lies.
//   parameters 112 bytes: +C a counter that goes up when all is answered, +14 the rays, +18 how many, +20 how many packets of four rays (nobody asks for those), +28 the tree of the world, +30 how deep it is, +40 and +50 the world's
//              box, +60 which kinds of things meet each other (a table; +20 which rule goes with it)
//   ray        64 bytes: +0 from, +10 to, +24 what kind of thing it is, +30 (a byte) 1: any hit will do, and how far is not wanted, +34 where the answer goes, +38 how many answers it wants (a particle 1; the rays of elf04, kdtree.cpp, up to 4), +3C how many it got
//   answer     80 bytes: +0 the normal, +10 how far along the ray (0 to 1), +14 which part of a capsule, +18 what the thing says of itself there, +20 the names on the way to what was hit (a triangle's), +44 the thing
//   thing      +0 its shape, +8 where it is (a matrix), +11 (a byte) 1: not to be hit, +1C what kind of thing it is
//   shape      +C its kind (below), +10 its radius, +8 what it says of itself
// The tree over the world and the byte code over a shape's triangles are described in raycast.cpp.
//
// The arithmetic is the program's, step by step, with its rounding (toward zero), so the answers are the same to the last bit, and so is the order in which things are tried: of two that are equally near the first one counts.
// All is worked out before anything is written or asked of the job manager. So if a shape turns up that is not known here, the whole job goes back to the program.
#include "raycast_job.h"
#include "native.h"
#include "kz/spu_ops.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstring>
using namespace kz;

namespace {
using F = __m128; using I = __m128i;
const I SWAP = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
#ifndef RAYS_READ
#define RAYS_READ(p, size) ((void)0) // (a place to count what is read)
#endif
u32 word(const u8* p) { RAYS_READ(p, 4); return ld32((u8*)p); }
u32 half(const u8* p) { RAYS_READ(p, 2); return ld16((u8*)p); }
float num(const u8* p) { return std::bit_cast<float>(word(p)); }
F quad(const u8* p) { RAYS_READ(p, 16); return _mm_castsi128_ps(_mm_shuffle_epi8(_mm_loadu_si128((const I*)p), SWAP)); }
void put(u8* p, F v) { _mm_storeu_si128((I*)p, _mm_shuffle_epi8(spu::pz(_mm_castps_si128(v)), SWAP)); } // (the SPU knows no -0 as a result)
const u8* at(u32 ea) { return g_mem + ea; }
F all(float v) { return _mm_set1_ps(v); }
F add(F a, F b) { return _mm_add_ps(a, b); }
F sub(F a, F b) { return _mm_sub_ps(a, b); }
F mul(F a, F b) { return _mm_mul_ps(a, b); }
F fma(F a, F b, F c) { return _mm_fmadd_ps(a, b, c); }   // a * b + c
F less(F a, F b, F c) { return _mm_fnmadd_ps(a, b, c); } // c - a * b
float fma(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
float less(float a, float b, float c) { return __builtin_fmaf(-a, b, c); }
template <int L> F lane(F v) { return _mm_permute_ps(v, L * 0x55); }
float first(F v) { return _mm_cvtss_f32(v); }
template <int L> float one(F v) { return first(lane<L>(v)); }
F yzx(F v) { return _mm_permute_ps(v, 0xC9); }
F zxy(F v) { return _mm_permute_ps(v, 0xD2); }
F cross(F a, F b) { return less(zxy(a), yzx(b), mul(yzx(a), zxy(b))); }
float dot(F a, F b) { const F m = mul(a, b); return one<0>(m) + one<2>(m) + one<1>(m); } // in the program's order
float part(float a, float d) { const float r = 1.f / d, p = a * r; return fma(less(p, d, a), r, p); } // a / d as the program does it, d not 0: an estimate, and one step of Newton
F unit(F v) { const float d = dot(v, v); if (d == 0) return _mm_setzero_ps(); const float r = 1.f / std::sqrt(d); return mul(v, all(fma(less(d, r * r, 1.f), r * .5f, r))); }

struct Ray { F from, to; };
struct Frame { F x, y, z, at; }; // the axes of a thing's own space, and where it is
Frame frame(const u8* p) { return { quad(p), quad(p + 16), quad(p + 32), quad(p + 48) }; }
F into(const Frame& f, F p) { // a point, in a thing's own space
    const F d = sub(p, f.at), a = _mm_unpacklo_ps(f.x, f.z), b = _mm_unpackhi_ps(f.x, f.z), x = _mm_unpacklo_ps(a, f.y), y = _mm_blend_ps(_mm_unpackhi_ps(a, a), f.y, 2), z = _mm_unpacklo_ps(b, lane<2>(f.y));
    return fma(lane<2>(d), z, fma(lane<1>(d), y, mul(lane<0>(d), x)));
}
F out_of(const Frame& f, F v) { return fma(lane<2>(v), f.z, fma(lane<1>(v), f.y, mul(lane<0>(v), f.x))); } // a direction, back again

struct Found { // what the ray has met so far on its way through a thing
    F normal; float t; u32 side = ~0u, of = 0; bool says = false; u32 depth = 0; u32 name[8]; u32 named = 1; // side: which part of a capsule; of: what the shape says of itself, if it does. named: which of the names are set
    void at(F n, float how_far, const u8* shape) { normal = n; t = how_far; if (shape) { of = word(shape + 8); says = true; } call(~0u); }
    void call(u32 n) { name[depth] = n; named |= 1u << depth; }
};
enum Kind : u32 { SPHERE = 3, CYLINDER, TRIANGLE, BOX, CAPSULE, SOLID, PLANES, LIST, TREE, TREE_OTHER, MOVED, TURNED, MESH };

// ---- shapes that are rare: in the SPU's own arithmetic, as nothing says here how large or small the numbers get. A register holds its first word last (spu_ops.h)
namespace exact {
using namespace kz::spu;
V bits(u32 v) { return _mm_set1_epi32((int)v); }
V reg(const u8* p) { RAYS_READ(p, 16); return rev(_mm_loadu_si128((const V*)p)); }
V reg(F v) { return _mm_shuffle_epi32(_mm_castps_si128(v), 0x1B); }
F back(V v) { return _mm_castsi128_ps(_mm_shuffle_epi32(v, 0x1B)); }
V n(float v) { return _mm_castps_si128(_mm_set1_ps(v)); }
V wide(V v) { return _mm_shuffle_epi32(v, 0xFF); }
V sum(V m) { return fa(fa(m, rotqbyi(m, 8)), rotqbyi(m, 4)); }
V dot(V a, V b) { return sum(fm(a, b)); }
bool more(V a, V b) { return w0(fcgt(a, b)) != 0; }
V minus(V a) { return xor_(a, bits(0x80000000)); }
V part(V a, V d) { const V r = recip(d), p = fm(a, r); return fma(fnms(p, d, a), r, p); }
V root_over(V d) { const V r = rsqrt(d); return fma(fnms(d, fm(r, r), n(1)), fm(r, n(.5f)), r); }
V root_over_or_0(V d) { return selb(root_over(d), bits(0), ceqi(d, 0)); }
V root(V d) { const V r = rsqrt(d), p = fm(r, d); return fma(fnms(r, p, bits(0x3F800001)), fm(p, n(.5f)), p); }
V between(V t, V a, V b) { const V w = wide(t); return fma(w, b, fm(fs(n(1), w), a)); }
V nearest(V p, V a, V b) { // to p, on the way from a to b
    const V d = fs(b, a), along = minus(dot(d, fs(a, p))), all = dot(d, d); if (!more(along, bits(0))) return a; if (!more(all, along)) return b; return fma(d, wide(part(along, all)), a);
}
struct Lines { V t, distance2; }; // where two lines are nearest to each other: how far along the first, and how far apart they are there
Lines nearest(V a, V along_a, V b, V along_b) {
    const V aa = dot(along_a, along_a), bb = dot(along_b, along_b), ab = dot(along_a, along_b), way = fs(b, a), bw = dot(along_b, way), aw = dot(along_a, way), p = fm(aa, bb), q = fm(ab, ab), d = fs(p, q);
    const V t = more(mag(d), fm(fa(q, mag(p)), fm(bits(0x34000000), n(8)))) ? part(fms(aw, bb, fm(ab, bw)), d) : bits(0), u = part(fms(ab, t, bw), bb), apart = fs(fma(along_a, wide(t), a), fma(along_b, wide(u), b)); return { t, dot(apart, apart) };
}
bool ball(V from, V to, V r, float best, V& t, V& normal) { // round the origin
    const V d = fs(to, from), r2 = fm(r, r), dd = dot(d, d); V along = dot(d, from), p = from, before = bits(0), along2 = fm(along, along); if (!more(bits(0), along)) return false;
    if (more(along2, fm(fm(r2, dd), n(100)))) { if (more(r2, dd)) return false; before = minus(along); p = between(part(before, dd), from, to); along = along2 = bits(0); } // from far away: from where it is nearest
    const V under = fnms(dd, fs(dot(p, p), r2), along2); if (!more(under, bits(0))) return false; const V in = fa(before, fs(minus(along), root(under))); if (!more(fm(dd, n(best)), in) || more(bits(0), in)) return false;
    t = part(in, dd); normal = fm(between(t, from, to), wide(part(n(1), r))); return true;
}
bool sphere(const u8* s, const Ray& ray, Found& c) { V t, normal; if (!ball(reg(ray.from), reg(ray.to), n(num(s + 16)), c.t, t, normal)) return false; c.at(back(normal), std::bit_cast<float>(w0(t)), s); return true; }
bool capsule(const u8* s, const Ray& ray, Found& c) {
    const V from = reg(ray.from), to = reg(ray.to), end[2] = { reg(s + 32), reg(s + 48) }, r = n(num(s + 16)), off = fs(from, nearest(from, end[0], end[1])), d2 = dot(off, off); if (more(r, selb(fm(d2, root_over(d2)), bits(0), ceqi(d2, 0)))) return false;
    const V way = fs(to, from), axis = fs(end[1], end[0]), r2 = fm(r, r); const Lines l = nearest(from, way, end[0], axis); if (more(l.distance2, r2)) return false;
    V dd = dot(axis, axis), length = bits(0), along = bits(0); if (more(dd, bits(0x34000000))) { const V over = wide(root_over(dd)); length = fm(dd, over); along = fm(axis, over); }
    const V deep = root(fms(r, r, l.distance2)), across = fma(along, wide(minus(dot(way, along))), way), a2 = dot(across, across), t = w0(fceq(a2, bits(0))) ? n(-1) : fnms(deep, root_over_or_0(a2), l.t); if (!more(n(c.t), t)) return false;
    const V p = between(t, from, to), start = dot(end[0], along), up = fs(dot(p, along), start); const bool behind = more(bits(0), t);
    if (!behind && more(up, bits(0)) && more(length, up)) { const V q = fs(p, between(part(up, length), end[0], end[1])); c.at(back(fm(q, wide(root_over_or_0(dot(q, q))))), std::bit_cast<float>(w0(t)), s); c.side = 2; return true; }
    const V o = fs(from, between(part(fs(dot(from, along), start), length), end[0], end[1])), o2 = dot(o, o); if (more(selb(fm(o2, root_over(o2)), bits(0), ceqi(o2, 0)), r) && behind) return false; // it starts outside of the tube and leads away
    const u32 which = more(up, bits(0)); V in, normal; if (!ball(fs(from, end[which]), fs(to, end[which]), r, c.t, in, normal)) return false; c.at(back(normal), std::bit_cast<float>(w0(in)), s); c.side = which; return true;
}
bool cylinder(const u8* s, const Ray& ray, Found& c) {
    const V from = reg(ray.from), to = reg(ray.to), one = reg(s + 64), two = reg(s + 80);
    const V y = reg(yzx(back(two))), z = reg(zxy(back(one))), y1 = reg(yzx(back(one))), z1 = reg(zxy(back(two))), in = fm(fnms(z1, y1, fm(y, z)), n(num(s + 16))), a = fa(reg(s + 32), in), b = fs(reg(s + 48), in), r = fa(n(num(s + 16)), n(num(s + 20)));
    const V off = fs(from, nearest(from, a, b)), d2 = dot(off, off), axis = fs(b, a); if (more(r, selb(fm(d2, root_over(d2)), bits(0), ceqi(d2, 0))) && more(dot(axis, fs(from, a)), bits(0)) && more(bits(0), dot(axis, fs(from, b)))) return false; // it starts inside
    const V way = fs(to, from), r2 = fm(r, r); const Lines l = nearest(from, way, a, axis); if (!more(r2, l.distance2)) return false; const V dd = dot(axis, axis); if (!more(dd, bits(0x34000000))) return false;
    const V over = wide(root_over(dd)), length = fm(dd, over), along = fm(axis, over), deep = root(fs(r2, l.distance2)), across = fma(along, wide(minus(dot(way, along))), way), c2 = dot(across, across), t = w0(fceq(c2, bits(0))) ? n(-1) : fnms(deep, root_over_or_0(c2), l.t);
    if (!more(n(c.t), t)) return false; const V p = between(t, from, to), start = dot(a, along), up = fs(dot(p, along), start);
    if (!more(bits(0), t) && more(up, bits(0)) && more(length, up)) { const V q = fs(p, between(part(up, length), a, b)); c.at(back(fm(q, wide(root_over_or_0(dot(q, q))))), std::bit_cast<float>(w0(t)), nullptr); return true; }
    const V high = dot(from, along); const bool below = more(start, high); if (!below && !more(high, fa(length, start))) return false; const V sign = n(below ? -1.f : 1.f), end = below ? a : b; // one of its two ends
    const V far_ = fm(fm(sign, dot(fs(end, from), along)), n(-1)); if (more(bits(0), far_)) return false; const V speed = fm(fm(sign, n(-1)), dot(way, along)); if (!more(fm(speed, n(c.t)), far_)) return false;
    const V when = part(far_, speed), q = fs(between(when, from, to), end); if (more(dot(q, q), r2)) return false; c.at(back(fm(along, sign)), std::bit_cast<float>(w0(when)), s); return true;
}
}

// ---- eight rays at once, neighbours. They go through the trees together: at each cut some go into the one half, some into the other, some into both, the nearer one first; where they do not agree which that is, one half is visited twice.
// So each ray does just what it would do alone, in its own order and with its own numbers, but the tree is read once for all of them (a sixth less time than one by one: particles are spread out, two rays share a step on average).
// A set of rays has a bit for each.
using W = __m256; using Set = u32;
W all8(float v) { return _mm256_set1_ps(v); }
W add(W a, W b) { return _mm256_add_ps(a, b); }
W sub(W a, W b) { return _mm256_sub_ps(a, b); }
W mul(W a, W b) { return _mm256_mul_ps(a, b); }
W fma(W a, W b, W c) { return _mm256_fmadd_ps(a, b, c); }
W less(W a, W b, W c) { return _mm256_fnmadd_ps(a, b, c); }
W more(W a, W b) { return _mm256_cmp_ps(a, b, _CMP_GT_OQ); }
W same(W a, W b) { return _mm256_cmp_ps(a, b, _CMP_EQ_OQ); }
W both(W a, W b) { return _mm256_and_ps(a, b); }
W either(W a, W b) { return _mm256_or_ps(a, b); }
W pick(W a, W b, W second) { return _mm256_blendv_ps(a, b, second); }
W lesser(W a, W b) { return _mm256_min_ps(a, b); }
W greater(W a, W b) { return _mm256_max_ps(a, b); }
Set set_of(W m) { return (Set)_mm256_movemask_ps(m); }
W mask(Set s) { const __m256i bit = _mm256_setr_epi32(1, 2, 4, 8, 16, 32, 64, 128); return _mm256_castsi256_ps(_mm256_cmpeq_epi32(_mm256_and_si256(_mm256_set1_epi32((int)s), bit), bit)); }
W part(W a, W d) { const W r = _mm256_div_ps(all8(1), d), p = mul(a, r); return fma(less(p, d, a), r, p); }
template <class G> void each(Set s, G g) { for (; s; s &= s - 1) g((u32)_tzcnt_u32(s)); }
struct Points { W x[3]; };
Points across(const F* p) { Points r; const W a = _mm256_set_m128(p[4], p[0]), b = _mm256_set_m128(p[5], p[1]), c = _mm256_set_m128(p[6], p[2]), d = _mm256_set_m128(p[7], p[3]), ab = _mm256_unpacklo_ps(a, b), cd = _mm256_unpacklo_ps(c, d), AB = _mm256_unpackhi_ps(a, b), CD = _mm256_unpackhi_ps(c, d); r.x[0] = _mm256_shuffle_ps(ab, cd, 0x44); r.x[1] = _mm256_shuffle_ps(ab, cd, 0xEE); r.x[2] = _mm256_shuffle_ps(AB, CD, 0x44); return r; }
W dot(const float* n, const Points& p) { return add(add(mul(all8(n[0]), p.x[0]), mul(all8(n[2]), p.x[2])), mul(all8(n[1]), p.x[1])); }
Points between(W t, const Points& a, const Points& b) { Points r; const W rest = sub(all8(1), t); for (u32 k = 0; k < 3; k++) r.x[k] = fma(t, b.x[k], mul(rest, a.x[k])); return r; }
W corner(const Points& a, const Points& b, const float* n) { // dot(cross(a, b), n)
    const W x = less(a.x[2], b.x[1], mul(a.x[1], b.x[2])), y = less(a.x[0], b.x[2], mul(a.x[2], b.x[0])), z = less(a.x[1], b.x[0], mul(a.x[0], b.x[1])); return add(add(mul(x, all8(n[0])), mul(z, all8(n[2]))), mul(y, all8(n[1])));
}
struct Eight { // rays in the space of a shape, and what each has met
    Points from, to; alignas(32) float t[8]; Found f[8];
    Ray one(u32 i) const { return { _mm_setr_ps(from.x[0][i], from.x[1][i], from.x[2][i], 0), _mm_setr_ps(to.x[0][i], to.x[1][i], to.x[2][i], 0) }; }
};

struct Caster {
    bool known = true; // false: a kind of shape that is left to the program

    Set triangle(F a, F b, F c, Eight& e, Set s, const auto& says) {
        const F n = cross(sub(b, a), sub(c, a)); const float d = dot(a, n); alignas(16) float N[4], A[4], B[4], C[4]; _mm_store_ps(N, n); _mm_store_ps(A, a); _mm_store_ps(B, b); _mm_store_ps(C, c); const W zero = _mm256_setzero_ps();
        const W to = sub(dot(N, e.to), all8(d)), from = sub(dot(N, e.from), all8(d)); s &= set_of(either(more(zero, mul(from, to)), _mm256_andnot_ps(same(to, zero), same(from, zero)))); if (!s) return 0;
        const W t = part(from, sub(from, to)); s &= set_of(more(_mm256_load_ps(e.t), t)); if (!s) return 0; const Points p = between(t, e.from, e.to); Points pa, pb, pc; for (u32 k = 0; k < 3; k++) { pa.x[k] = sub(all8(A[k]), p.x[k]); pb.x[k] = sub(all8(B[k]), p.x[k]); pc.x[k] = sub(all8(C[k]), p.x[k]); }
        const W edge = all8(dot(n, n) * -0x1.a36e2ep-14f); s &= ~set_of(either(more(edge, corner(pa, pb, N)), either(more(edge, corner(pb, pc, N)), more(edge, corner(pc, pa, N))))); if (!s) return 0; // on the inner side of all three edges, or nearly
        const u32 of = says(); each(s, [&](u32 i) { e.t[i] = t[i]; e.f[i].at(unit(from[i] > 0 ? n : sub(_mm_setzero_ps(), n)), t[i], nullptr); e.f[i].of = of; e.f[i].says = true; }); return s;
    }
    bool box(const u8* s, const Ray& r, Found& f) {
        const F size = add(quad(s + 32), all(num(s + 16))), least = sub(_mm_setzero_ps(), size); const auto bits = [](F m) { return _mm_movemask_ps(m) & 7; };
        const int from[2] = { bits(_mm_cmpge_ps(r.from, size)), bits(_mm_cmple_ps(r.from, least)) }, to[2] = { bits(_mm_cmpge_ps(r.to, size)), bits(_mm_cmple_ps(r.to, least)) };
        if (from[0] & to[0] || from[1] & to[1] || !(from[0] | from[1])) return false; // beside it, or it starts inside
        alignas(16) float a[4], b[4], c[4]; _mm_store_ps(a, r.from); _mm_store_ps(b, r.to); _mm_store_ps(c, least); float in = 0, out = f.t; F normal = _mm_setzero_ps();
        for (int side = 0; side < 2; side++) { const float sign = side ? -1.f : 1.f;
            for (int k = 2; k >= 0; k--) {
                if (!((from[side] | to[side]) >> k & 1)) continue; const float d = fma(sign, a[k], c[k]), t = part(d, d - fma(sign, b[k], c[k]));
                if (from[side] >> k & 1) { if (!(in > t)) { in = t; alignas(16) float n[4] = {}; n[k] = sign; normal = _mm_load_ps(n); } } else if (!(t > out)) out = t;
                if (in > out) return false;
            }
        }
        f.at(normal, in, s); return true;
    }
    bool solid(const u8* s, u32 list, const Ray& r, Found& f, bool says) { // what lies behind all of its planes
        const u8* const p = at(word(s + list)); const s32 n = (s32)word(s + list + 4); if (n <= 0) return false; float in = -1, out = f.t; F normal = _mm_setzero_ps();
        for (s32 k = n; k--;) {
            const F q = quad(p + k * 16); const float w = one<3>(q), from = dot(q, r.from) + w, to = dot(q, r.to) + w;
            if (!(0 > from)) { if (!(0 > to)) return false; const float t = part(from, from - to); if (!(in > t)) { normal = q; in = t; } }
            else { if (0 > to) continue; const float t = part(from, from - to); if (!(t > out)) out = t; }
            if (in > out) return false;
        }
        if (0 > in) return false; f.at(normal, in, says ? s : nullptr); return true;
    }
    bool turned(const Frame& w, const u8* child, const Ray& r, Found& f) { // a shape in a space of its own within the thing's
        f.depth++; const bool hit = shape(child, { into(w, r.from), into(w, r.to) }, f); f.depth--; if (hit) { f.normal = out_of(w, f.normal); f.call(0); } return hit;
    }
    bool moved(F by, const u8* child, const Ray& r, Found& f) { f.depth++; const bool hit = shape(child, { sub(r.from, by), sub(r.to, by) }, f); f.depth--; if (hit) f.call(0); return hit; }

    // ---- what a mesh has under a name (triangle.cpp)
    static Frame rotation(F q) { // of a quaternion
        const F d = add(q, q); const float x = one<0>(q), y = one<1>(q), z = one<2>(q), w = one<3>(q), x2 = one<0>(d), y2 = one<1>(d), z2 = one<2>(d), xx = x * x2, yy = y * y2, zz = z * z2, xy = x * y2, xz = x * z2, yz = y * z2, xw = x2 * w, yw = y2 * w, zw = z2 * w;
        return { _mm_setr_ps(1.f - (yy + zz), xy + zw, xz - yw, 0), _mm_setr_ps(xy - zw, 1.f - (xx + zz), yz + xw, 0), _mm_setr_ps(xz + yw, yz - xw, 1.f - (xx + yy), 0), _mm_setzero_ps() };
    }
    static u32 cut(u32 v, u32 by) { return by & 32 ? 0 : v >> (by & 31); }
    static bool simple(u32 kind) { return kind >= SPHERE && kind <= PLANES; }
    template <class G> static Set alone(Eight& e, Set s, G g) { Set hit = 0; each(s, [&](u32 i) { e.f[i].t = e.t[i]; if (g(e.one(i), e.f[i])) { hit |= 1u << i; e.t[i] = e.f[i].t; } }); return hit; } // one after the other
    Set of_mesh(const u8* m, u32 name, Eight& e, Set s) {
        const u32 bits = (u32)(s8)m[0x90], n = name & cut(~0u, bits), which = cut(name & 0x7FFFFFFF, 32 - bits); RAYS_READ(m + 0x90, 5);
        if ((s32)name < 0) { // a shape of another kind
            const u8 *const p = at(word(m + 0xA0) + which * 128), *const child = at(word(at(word(p + 8) + n * 4))); RAYS_READ(p + 16, 2); if (!simple(word(child + 12))) { known = false; return 0; }
            return alone(e, s, [&](const Ray& r, Found& f) { return p[0x11] ? turned(frame(p + 32), child, r, f) : p[0x10] ? moved(quad(p + 80), child, r, f) : shape(child, r, f); });
        }
        const u8* const part = word(m + 0x9C) == 1 ? m + 0x20 : at(word(m + 0x98) + which * 64); RAYS_READ(part + 8, 4);
        const u8* const p = at(word(part + 0x14) + n * (s32)(s8)m[0x93]); const u32 odd = n & (s32)(s8)m[0x91], second = odd + 1, third = (odd ^ 1) + 1; u32 corner[3];
        if (part[8] == 1) { corner[0] = half(p); corner[1] = half(p + second * 2); corner[2] = half(p + third * 2); } else { corner[0] = word(p); corner[1] = word(p + second * 4); corner[2] = word(p + third * 4); }
        const u32 base = word(part + 0xC), step = (u32)(s32)(s8)m[0x92]; const F scale = quad(m + 0x60), by = part[10] ? quad(part + 0x20) : _mm_setzero_ps(); F v[3]; for (u32 i = 0; i < 3; i++) v[i] = mul(quad(at(base + corner[i] * step)), scale);
        if (part[11]) { const Frame w = rotation(quad(part + 0x30)); for (F& c : v) c = fma(lane<2>(c), w.z, fma(lane<1>(c), w.y, fma(lane<0>(c), w.x, by))); } else for (F& c : v) c = add(c, by);
        return triangle(v[0], v[1], v[2], e, s, [&] { const u32 names = word(part + 0x2C); const s32 each = (s8)m[0x94]; if (!names || each <= 0) return ~0u; const u8* q = at(names + n * each); RAYS_READ(q, 2); return part[9] == 1 ? (u32)*q : half(q); });
    }
    bool of_list(const u8* s, u32 n, const Ray& r, Found& f) { return shape(at(word(at(word(s + 24) + n * 16))), r, f); }
    bool list(const u8* s, const Ray& r, Found& f) {
        const s32 n = (s32)word(s + 28); u32 last = ~0u; f.depth++; for (s32 i = 0; i < n && known; i++) if (of_list(s, i, r, f)) last = i; f.depth--; if (last != ~0u) f.call(last); return last != ~0u;
    }

    // ---- the byte code over a mesh (raycast.cpp says what it is)
    struct Scale { F moved; float times; u32 names; };
    struct Later { Points a, b; Scale q; const u8* code; float plane; u32 axis, piece; Set set, again; bool up; }; // a half that waits. again: those that have been in the other one first; up: it is the second half
    Set tree(const u8* s, Eight& e, Set all_) {
        const u8* const code = at(word(s + 20)); const u8* const child = word(s + 0x38) ? at(word(s + 0x34)) : s + 64; const u32 kind = word(child + 12); if (kind != MESH && kind != LIST) { known = false; return 0; }
        const F origin = quad(s + 32); const float scale = one<3>(origin), unit24 = ::part(1.f, scale); alignas(16) float low[4]; _mm_store_ps(low, origin); RAYS_READ(code, 1); const u32 marked = code[0] == 13 ? ~0u : 0; alignas(32) float met[8] = { 1, 1, 1, 1, 1, 1, 1, 1 }; Set hit = 0, set = all_;
        Later later[96]; u32 waiting = 0; Scale q{ _mm_setzero_ps(), scale * 0x1p-16f, 0 }; const u8* p = code; u32 piece = 0; Points a, b; for (u32 k = 0; k < 3; k++) { a.x[k] = mul(sub(e.from.x[k], all8(low[k])), all8(q.times)); b.x[k] = mul(sub(e.to.x[k], all8(low[k])), all8(q.times)); }
        const auto reached = [&](u32 name) { name = name + q.names | (piece << 8 & marked); each(set, [&](u32 i) { e.f[i].depth += 2; }); const Set yes = kind == MESH ? of_mesh(child, name, e, set) : alone(e, set, [&](const Ray& r, Found& f) { return of_list(child, name, r, f); }); each(set, [&](u32 i) { e.f[i].depth--; }); each(yes, [&](u32 i) { met[i] = e.t[i]; e.f[i].call(name); }); each(set, [&](u32 i) { e.f[i].depth--; }); hit |= yes; };
        const W zero = _mm256_setzero_ps();
        for (;;) {
            float lo, hi; W b0, b1; u32 axis = 9, go = 0, second; const u8* next; bool ended = false; RAYS_READ(p, 7);
            switch (const u32 op = *p) {
            case 0: ended = true; break;
            case 1: case 2: case 3: case 4: { const float by = (float)(1 << op); const F off = _mm_cvtepi32_ps(_mm_cvtepu8_epi32(_mm_cvtsi32_si128((int)(__builtin_bswap32(word(p)) >> 8)))); for (u32 k = 0; k < 3; k++) { const W o = all8((float)p[k + 1]), m = all8(by); a.x[k] = mul(sub(a.x[k], o), m); b.x[k] = mul(sub(b.x[k], o), m); } q.moved = mul(add(q.moved, off), all(by)); q.times *= by; p += 4; continue; }
            case 5: p += 2 + p[1]; continue; case 6: p += 3 + half(p + 1); continue; case 7: p += 4 + (p[1] << 16 | p[2] << 8 | p[3]); continue;
            case 9: q.names += p[1]; p += 2; continue; case 10: q.names += half(p + 1); p += 3; continue; case 11: q.names = word(p + 1); p += 5; continue;
            case 12: piece = half(p + 1); p = code + piece * 512; continue; case 13: p += 5; continue;
            case 16: case 17: case 18: axis = op - 16; hi = p[1]; lo = p[2]; second = p[3]; next = p + 4; b0 = a.x[axis]; b1 = b.x[axis]; break;
            #define PAIR(i, j, by, off) { hi = (float)(2 * p[1] - off); lo = (float)(2 * p[2] - off); second = p[3]; next = p + 4; b0 = by(a.x[i], a.x[j]); b1 = by(b.x[i], b.x[j]); break; }
            case 19: PAIR(1, 2, add, 0) case 20: PAIR(1, 2, sub, 255) case 21: PAIR(0, 2, add, 0) case 22: PAIR(0, 2, sub, 255) case 23: PAIR(0, 1, add, 0) case 24: PAIR(0, 1, sub, 255)
            #undef PAIR
            #define ALL(by, and_by, off) { hi = (float)(3 * p[1] - off); lo = (float)(3 * p[2] - off); second = p[3]; next = p + 4; b0 = and_by(by(a.x[0], a.x[1]), a.x[2]); b1 = and_by(by(b.x[0], b.x[1]), b.x[2]); break; }
            case 25: ALL(add, add, 0) case 26: ALL(add, sub, 255) case 27: ALL(sub, add, 255) case 28: ALL(sub, sub, 510)
            #undef ALL
            case 32: case 33: case 34: axis = op - 32; lo = p[1]; hi = lo + 1; second = p[2]; next = p + 3; b0 = a.x[axis]; b1 = b.x[axis]; break;
            case 35: case 36: case 37: axis = op - 35; hi = p[1]; lo = p[2]; go = half(p + 3); second = half(p + 5); next = p + 7; b0 = a.x[axis]; b1 = b.x[axis]; break;
            case 38: case 39: case 40: case 41: case 42: case 43: { // what is outside of two planes goes
                const bool fine = op > 40; axis = op - (fine ? 41 : 38); if (!fine) { lo = p[1]; hi = p[2]; p += 3; }
                else { alignas(16) float w[4]; _mm_store_ps(w, q.moved); const auto plane = [&](const u8* b) { return __builtin_fmaf((float)(b[0] << 16 | b[1] << 8 | b[2]) * unit24, q.times, -w[axis]); }; lo = plane(p + 1); hi = plane(p + 4); p += 7; }
                const W a0 = a.x[axis], a1 = b.x[axis], up = more(a1, a0), l = all8(lo), h = all8(hi); set &= ~set_of(either(more(l, greater(a0, a1)), more(lesser(a0, a1), h))); if (!set) { ended = true; break; }
                const W h0 = sub(a0, h), h1 = sub(a1, h), l0 = sub(a0, l), l1 = sub(a1, l), over = more(zero, mul(h0, h1)), under = more(zero, mul(l0, l1));
                if (set_of(either(over, under)) & set) { const Points s0 = a, e0 = b, top = between(part(h0, sub(h0, h1)), s0, e0), bottom = between(part(l0, sub(l0, l1)), s0, e0);
                    for (u32 k = 0; k < 3; k++) { b.x[k] = pick(pick(b.x[k], top.x[k], both(over, up)), bottom.x[k], _mm256_andnot_ps(up, under)); a.x[k] = pick(pick(a.x[k], top.x[k], _mm256_andnot_ps(up, over)), bottom.x[k], both(under, up)); } }
                continue; }
            case 48 ... 79: reached(op - 48); ended = true; break;
            case 80: reached(p[1]); ended = true; break; case 81: reached(half(p + 1)); ended = true; break; case 82: reached(p[1] << 16 | p[2] << 8 | p[3]); ended = true; break; case 83: reached(word(p + 1)); ended = true; break;
            case 96: case 97: case 98: case 99: p += 2; continue; case 100: case 101: case 102: case 103: p += 3; continue; case 104: case 105: case 106: case 107: p += 5; continue; // (properties of the triangles, which a ray does not ask for)
            default: known = false; return 0;
            }
            if (!known) return 0;
            if (!ended) { // ---- two halves, which may overlap: the first goes up to hi, the second begins at lo
                const W l = all8(lo), h = all8(hi); const Set below = set & set_of(both(more(l, b0), more(l, b1))), above = set & ~below & set_of(both(more(b0, h), more(b1, h))), two = set & ~(below | above);
                if (!two) { if (!above) { p = next + go; continue; } if (!below) { p = next + second; continue; } if (waiting == std::size(later)) { known = false; return 0; } Later& w = later[waiting++]; w.a = a; w.b = b; w.q = q; w.code = next + second; w.piece = piece; w.set = above; w.again = 0; set = below; p = next + go; continue; }
                if (waiting + 2 > std::size(later)) { known = false; return 0; }
                const W h0 = sub(b0, h), h1 = sub(b1, h), l0 = sub(b0, l), l1 = sub(b1, l), over = more(zero, mul(h0, h1)), under = more(zero, mul(l0, l1)); const Set up = two & set_of(more(h1, h0)), down = two & ~up; // each goes into the nearer half first
                Points top = a, bottom = a; if (set_of(over) & two) top = between(part(h0, sub(h0, h1)), a, b); if (set_of(under) & two) bottom = between(part(l0, sub(l0, l1)), a, b); const W ups = mask(up), downs = mask(down);
                if (down) { Later& w = later[waiting++]; const W m = both(over, downs); for (u32 k = 0; k < 3; k++) w.a.x[k] = pick(a.x[k], top.x[k], m); w.b = b; w.q = q; w.code = next + go; w.plane = hi; w.axis = axis; w.piece = piece; w.set = w.again = down; w.up = false; }
                Points a2 = a, b2 = b; const W m = both(under, ups), n = both(under, downs); for (u32 k = 0; k < 3; k++) { a2.x[k] = pick(a.x[k], bottom.x[k], m); b2.x[k] = pick(b.x[k], bottom.x[k], n); }
                if (const Set now = below | up) { Later& w = later[waiting++]; w.a = a2; w.b = b2; w.q = q; w.code = next + second; w.plane = lo; w.axis = axis; w.piece = piece; w.set = above | two; w.again = up; w.up = true; const W o = both(over, ups); for (u32 k = 0; k < 3; k++) b.x[k] = pick(b.x[k], top.x[k], o); set = now; p = next + go; }
                else { a = a2; b = b2; set = above | two; p = next + second; }
                continue;
            }
            for (;;) {
                if (!waiting) { each(hit, [&](u32 i) { e.f[i].call(0); }); return hit; }
                const Later& w = later[--waiting]; q = w.q; a = w.a; b = w.b; set = w.set;
                if (const W t = _mm256_load_ps(met); const Set nearer = w.again & set_of(more(all8(1), t))) { // up to the nearest hit so far
                    const W m = mask(nearer); const Points end = between(t, e.from, e.to); alignas(16) float moved[4]; _mm_store_ps(moved, q.moved); for (u32 k = 0; k < 3; k++) b.x[k] = pick(b.x[k], sub(mul(sub(end.x[k], all8(low[k])), all8(q.times)), all8(moved[k])), m);
                    if (w.axis < 3) { const W x = b.x[w.axis], plane = all8(w.plane); set &= ~(nearer & set_of(w.up ? more(plane, x) : more(x, plane))); if (!set) continue; } } // the hit is nearer than that half
                p = w.code; piece = w.piece; break;
            }
        }
    }

    Set shapes(const u8* s, Eight& e, Set set) { return word(s + 12) == TREE ? tree(s, e, set) : alone(e, set, [&](const Ray& r, Found& f) { return shape(s, r, f); }); }
    static Eight& of_one(Eight& e, const Ray& r, const Found& f) { for (u32 k = 0; k < 3; k++) { alignas(16) float a[4], b[4]; _mm_store_ps(a, r.from); _mm_store_ps(b, r.to); e.from.x[k] = all8(a[k]); e.to.x[k] = all8(b[k]); } e.t[0] = f.t; e.f[0] = f; return e; }
    bool shape(const u8* s, const Ray& r, Found& f) {
        if (f.depth > 5) { known = false; return false; }
        switch (word(s + 12)) {
        case 0: case 1: case 2: case MESH: return false; // (a ray meets no mesh but through its tree)
        case SPHERE: return exact::sphere(s, r, f); case CYLINDER: return exact::cylinder(s, r, f); case CAPSULE: return exact::capsule(s, r, f);
        case TRIANGLE: { Eight e; const bool hit = triangle(quad(s + 32), quad(s + 48), quad(s + 64), of_one(e, r, f), 1, [&] { return word(s + 8); }); f = e.f[0]; return hit; }
        case BOX: return box(s, r, f); case SOLID: return solid(s, 80, r, f, true); case PLANES: return solid(s, 20, r, f, false);
        case LIST: return list(s, r, f); case TREE: { Eight e; const bool hit = tree(s, of_one(e, r, f), 1); f = e.f[0]; return hit; }
        case MOVED: return moved(quad(s + 32), word(s + 28) ? at(word(s + 24)) : s + 48, r, f); case TURNED: return turned(frame(s + 32), word(s + 28) ? at(word(s + 24)) : s + 96, r, f);
        default: known = false; return false;
        }
    }
};

struct World {
    F low, width, step; const u8* root; const u8* rule; u32 kind, deepest;
    explicit World(const u8* par) : low(quad(par + 64)), width(sub(quad(par + 80), low)), step(mul(width, all(0x1.0001p-16f))), root(at(word(par + 40))), rule(word(par + 96) ? at(word(par + 96)) : nullptr), kind(rule ? word(rule + 32) : 1), deepest((s32)word(par + 48) > 0 ? word(par + 48) : 128) {}
    bool meet(u32 a, u32 b) const { // do two kinds of things meet at all?
        if (kind == 4) { const u32 group = 0x7F8000; if (!((a ^ b) & group) && a & group) return (a >> 10 & 31) != (b >> 5 & 31) && (b >> 10 & 31) != (a >> 5 & 31); return word(rule + 48 + (a & 31) * 4) >> (b & 31) & 1; }
        if (kind == 2) { const u32 group = 0xFFFF0000; if (!((a ^ b) & group) && a & group) return (a >> 5 & 31) != (b >> 10 & 31) && (b >> 5 & 31) != (a >> 10 & 31); return word(rule + 52 + (a & 31) * 4) >> (b & 31) & 1; }
        return true;
    }
};
// Up to eight rays through the world. False: something on their way is not known here.
bool cast(const World& w, const u8* const* ray, u32 n, raycast::Answer* const* answer) {
    F p[8], q[8]; u32 is[8]; for (u32 i = 0; i < 8; i++) { const u8* r = ray[i < n ? i : 0]; p[i] = quad(r); q[i] = quad(r + 16); is[i] = word(r + 36); } for (u32 i = 0; i < n; i++) answer[i]->hit = 0;
    const Points from = across(p), to = across(q); const W zero = _mm256_setzero_ps(), one_ = all8(1); Points way; for (u32 k = 0; k < 3; k++) way.x[k] = sub(to.x[k], from.x[k]); Caster c; alignas(32) float best[8] = { 1, 1, 1, 1, 1, 1, 1, 1 };
    const W l2 = add(add(mul(way.x[0], way.x[0]), mul(way.x[2], way.x[2])), mul(way.x[1], way.x[1])), somewhere = _mm256_cmp_ps(l2, zero, _CMP_NEQ_UQ), r = _mm256_div_ps(one_, _mm256_sqrt_ps(l2)), o = fma(less(l2, mul(r, r), one_), mul(r, all8(.5f)), r), length = both(somewhere, mul(l2, o));
    alignas(16) float lows[4], widths[4]; _mm_store_ps(lows, w.low); _mm_store_ps(widths, w.width); Points slope, start, over; W forward[3], none[3]; Set stands[3], up[3], moves = 0; const Set all_ = (1u << n) - 1;
    for (u32 k = 0; k < 3; k++) {
        const W d = pick(way.x[k], mul(way.x[k], o), somewhere), still = same(d, zero), full = pick(d, one_, still), e = _mm256_div_ps(one_, full); over.x[k] = _mm256_andnot_ps(still, fma(less(e, full, one_), e, e)); stands[k] = set_of(still); up[k] = set_of(more(d, zero));
        slope.x[k] = mul(mul(all8(widths[k]), over.x[k]), all8(0x1.0001p-16f)); start.x[k] = mul(sub(all8(lows[k]), from.x[k]), over.x[k]); forward[k] = _mm256_cmp_ps(over.x[k], zero, _CMP_NLT_UQ); none[k] = same(over.x[k], zero); moves |= ~set_of(none[k]);
    }
    struct Later { W least, most; const u8* node; Set set, again; }; Later later[256]; // (as in tree())
    u32 waiting = 0; const u8* node = w.root; Set set = all_; W least = zero, most = length, reach = length;
    const auto place = [&](u32 i, float t) -> raycast::Answer* { // where this answer goes, and how far the ray still has to look. Where any hit will do, the first one ends it
        raycast::Answer& one = *answer[i]; if (one.most == 1) { if (one.hit && !(one.t > t)) return nullptr; one.hit = 1; best[i] = ray[i][48] ? 0 : t; return &one; }
        raycast::Answer* const more = &one + one.more; if (one.hit < one.most) { best[i] = 1; return one.hit++ ? more + one.hit - 2 : &one; }
        raycast::Answer* far_ = &one; for (u32 k = 0; k + 1 < one.most; k++) if (more[k].t > far_->t) far_ = more + k; if (!(far_->t > t)) return nullptr; best[i] = far_->t; return far_; // instead of the farthest. (As the program has it: up to where that one was, not to the farthest that is left)
    };
    const auto limit = [&] { reach = lesser(most, mul(length, _mm256_load_ps(best))); };
    for (;;) {
        const u32 v = word(node), v2 = word(node + 4);
        if ((s32)v < 0) {
            const u32 axis = v & 3; if (axis > 2 || waiting + 2 > std::size(later)) return false; const u8 *const one_half = node + (v & 0x7FFFFFFC), *const other = one_half + 8; const float begins = (float)(v2 >> 16), ends = (float)(v2 & 0xFFFF);
            const W at_begin = fma(all8(begins), slope.x[axis], start.x[axis]), at_end = fma(all8(ends), slope.x[axis], start.x[axis]); const Set ahead = up[axis], beyond = (ahead & set_of(more(least, at_end))) | (~ahead & set_of(more(least, at_begin))), near_only = ~beyond & ((ahead & set_of(more(at_begin, reach))) | (~ahead & set_of(more(at_end, reach))));
            Set first_ = set & ((ahead & near_only) | (~ahead & beyond)), second = set & ((ahead & beyond) | (~ahead & near_only)), two = set & ~(beyond | near_only), on = two & ahead, back = two & ~ahead, along = 0;
            if (const Set st = stands[axis] & set) { // along the cut: on which side it is, maybe both
                const float r = 0x1.0001p-16f, b0 = begins * r, e0 = ends * r, b1 = fma(less(b0, 65535.f, begins), r, b0), e1 = fma(less(e0, 65535.f, ends), r, e0), b = fma(widths[axis], b1, lows[axis]) - 0x1.a36e2ep-14f, e = fma(widths[axis], e1, lows[axis]) + 0x1.a36e2ep-14f;
                const Set in_other = st & ~set_of(more(all8(b), from.x[axis])), in_one = st & ~set_of(more(from.x[axis], all8(e))); along = in_one & in_other; first_ = (first_ & ~st) | (in_one & ~in_other); second = (second & ~st) | (in_other & ~in_one); on &= ~st; back &= ~st;
            }
            if (back) { Later& l = later[waiting++]; l = { greater(at_end, least), most, one_half, back, back }; } const W near_most = back ? pick(most, lesser(most, at_begin), mask(back)) : most;
            if (const Set now = first_ | on | along) { if (const Set rest = second | back | on | along) later[waiting++] = { on ? pick(least, greater(at_begin, least), mask(on)) : least, near_most, other, rest, on | along }; if (on) { most = pick(most, lesser(most, at_end), mask(on)); limit(); } set = now; node = one_half; continue; }
            if (const Set now = second | back) { if (back) { most = near_most; limit(); } set = now; node = other; continue; }
        } else if (v != 0x7FFFFFFF) { // a thing: first its box
            const u8* const b = at((u32)(node - g_mem) + v2 & ~15u); RAYS_READ(b, 16); const I box = _mm_shuffle_epi8(_mm_loadu_si128((const I*)b), _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14)); alignas(16) float low[4], high[4]; _mm_store_ps(low, fma(w.step, _mm_cvtepi32_ps(_mm_cvtepu16_epi32(box)), w.low)); _mm_store_ps(high, fma(w.step, _mm_cvtepi32_ps(_mm_cvtepu16_epi32(_mm_srli_si128(box, 8))), w.low));
            W leaves = reach, enters = least, beside = zero; for (u32 k = 0; k < 3; k++) { const W l = all8(low[k]), h = all8(high[k]), th = mul(sub(h, from.x[k]), over.x[k]), tl = mul(sub(l, from.x[k]), over.x[k]); beside = either(beside, both(none[k], either(more(from.x[k], h), more(l, from.x[k])))); leaves = lesser(leaves, pick(pick(tl, th, forward[k]), all8(0x1.ffffdap127f), none[k])); enters = greater(enters, pick(pick(th, tl, forward[k]), all8(-0x1.ffffdap127f), none[k])); }
            Set in = set & ~set_of(beside) & (~moves | set_of(more(leaves, enters)));
            if (const u8* const thing = at(v); in && (RAYS_READ(thing + 17, 1), !thing[17]) && word(thing)) { const u32 what = word(thing + 28); each(in, [&](u32 i) { if (!w.meet(is[i], what)) in &= ~(1u << i); }); if (in) {
                const Frame f = frame(at(word(thing + 8))); Eight e; alignas(16) float at_[4], axes[3][4]; _mm_store_ps(at_, f.at); _mm_store_ps(axes[0], f.x); _mm_store_ps(axes[1], f.y); _mm_store_ps(axes[2], f.z); Points d, g; for (u32 k = 0; k < 3; k++) { d.x[k] = sub(from.x[k], all8(at_[k])); g.x[k] = sub(to.x[k], all8(at_[k])); }
                for (u32 k = 0; k < 3; k++) { const W x = all8(axes[k][0]), y = all8(axes[k][1]), z = all8(axes[k][2]); e.from.x[k] = fma(d.x[2], z, fma(d.x[1], y, mul(d.x[0], x))); e.to.x[k] = fma(g.x[2], z, fma(g.x[1], y, mul(g.x[0], x))); }
                _mm256_store_ps(e.t, _mm256_load_ps(best)); each(in, [&](u32 i) { e.f[i].name[0] = ~0u; }); const Set hit = c.shapes(at(word(thing)), e, in); if (!c.known) return false;
                each(hit, [&](u32 i) { const Found& found = e.f[i]; const float t = e.t[i]; raycast::Answer* const to_ = place(i, t); if (!to_) return; raycast::Answer& a = *to_; a.normal = out_of(f, found.normal); a.t = ray[i][48] ? 0 : t; a.side = found.side; a.of = found.of; a.says = found.says; a.thing = v; a.named = found.named; memcpy(a.name, found.name, sizeof a.name); });
            } }
        }
        for (set = 0; !set;) { if (!waiting) return true; const Later& l = later[--waiting]; least = l.least; most = l.most; node = l.node; limit(); set = l.set & (~l.again | set_of(more(reach, least))); }
    }
}
}

namespace raycast {
const bool on = [] { const char* e = getenv("KZ_RAYCAST_NATIVE"); return e && *e >= '1' && *e <= '9'; }();
void Answer::store(u8* p) const {
    put(p, normal); st32(p + 16, std::bit_cast<u32>(t + 0.f)); st32(p + 20, side); st32(p + 24, says ? of : 0); st32(p + 28, 0); for (u32 k = 0; k < 8; k++) st32(p + 32 + k * 4, named >> k & 1 ? name[k] : 0); st32(p + 64, 0); st32(p + 68, thing); st32(p + 72, 0); st32(p + 76, 0);
}
static __declspec(noinline) bool cast_all(const u8* par, const u8* ray, u32 n, std::vector<Answer>& all_answers, bool several) {
    const World w(par); if (w.deepest > 512) return false; all_answers.resize(n); u32 places = n;
    F low = _mm_setzero_ps(), high = low;
    for (u32 i = 0; i < n; i++) { // numbers beyond any world, answers from before: left to the program
        const u8* const r = ray + i * 64; const F from = quad(r), far_ = _mm_max_ps(_mm_andnot_ps(all(-0.f), from), _mm_andnot_ps(all(-0.f), quad(r + 16))); if ((_mm_movemask_ps(_mm_cmp_ps(far_, all(0x1p20f), _CMP_NLT_UQ)) & 7) || word(r + 60)) return false;
        const u32 k = word(r + 56); if (k != 1 && (!several || k - 1 >= 16)) return false; all_answers[i].most = k; all_answers[i].more = places - i; places += k - 1;
        low = i ? _mm_min_ps(low, from) : from; high = i ? _mm_max_ps(high, from) : from;
    }
    all_answers.resize(places); Answer* const answers = all_answers.data();
    static thread_local std::vector<u64> order; order.resize(n); const F size = _mm_max_ps(sub(high, low), all(0x1p-10f)), cells = _mm_div_ps(all(1023), size); // neighbours together: by the bits of x, y and z in turns. No ray knows of the others, so their order changes nothing
    for (u32 i = 0; i < n; i++) { alignas(16) u32 c[4]; _mm_store_si128((I*)c, _mm_cvttps_epi32(mul(sub(quad(ray + i * 64), low), cells))); u64 key = 0; for (u32 b = 0; b < 10; b++) for (u32 k = 0; k < 3; k++) key |= (u64)(c[k] >> b & 1) << (b * 3 + k); order[i] = key << 32 | i; }
    std::sort(order.begin(), order.end());
    for (u32 i = 0; i < n; i += 8) { const u32 k = std::min(n - i, 8u); const u8* r[8]; Answer* a[8]; for (u32 q = 0; q < k; q++) { const u32 x = (u32)order[i + q]; r[q] = ray + x * 64; a[q] = &answers[x]; } if (!cast(w, r, k, a)) return false; }
    return true;
}
bool cast(const u8* par, const u8* ray, u32 n, std::vector<Answer>& answers, bool several) { const u32 mode = _mm_getcsr(); _mm_setcsr(kSpuMxcsr); const bool all_known = cast_all(par, ray, n, answers, several); _mm_setcsr(mode); return all_known; } // numbers are cut off, not rounded
void write(native::Job& j, u32 rays, u32 n, const std::vector<Answer>& answers) {
    for (u32 i = 0; i < n; i++) {
        const u32 ray = rays + i * 64, hits = answers[i].hit, to_ = word(j.in(ray + 52));
        for (u32 q = 0; q < hits; q++) {
            const Answer& a = answers[q ? i + answers[i].more + q - 1 : i]; const u32 to = to_ + q * 80; a.store(j.out(to, 80)); j.wrote(to, 80);
            j.unread(to + 28, 4); if (!a.says) j.unread(to + 24, 4); for (u32 k = 0; k < 8; k++) if (!(a.named >> k & 1)) j.unread(to + 32 + k * 4, 4); j.unread(to + 64, 4); j.unread(to + 72, 8);
        }
        st32(j.out(ray + 60, 4), hits); j.wrote(ray + 60, 4);
    }
}
}

namespace {
bool whole(native::Job& j) {
    alignas(16) u8 par[112]; memcpy(par, j.at(j.ls32(j.context + 0x20)), sizeof par); const u32 n = word(par + 24), rays_ea = word(par + 20), done = word(par + 12); if (word(par + 32) || n > 0x10000 || rays_ea & 15 || !done) return false;
    static thread_local std::vector<raycast::Answer> answers; if (!raycast::cast(par, j.in(rays_ea), n, answers)) {
        static std::atomic<u32> told{ 0 }; if (told.load(std::memory_order_relaxed) < 4 && told++ < 4) kz_log("KZ_RAYCAST_NATIVE: a job of %u rays is left to the program", n); return false; }
    // as the program asks, and what came in between is dealt with after each call
    const auto ask = [&](u32 slot, std::initializer_list<u32> args) { j.c.int_enabled = 0; j.manager(slot, args); j.c.int_enabled = 1; if (j.c.int_pending) { j.c.r[0] = spu_pref(native::Job::HERE); spu_interrupts_enabled(j.c, native::Job::HERE); } };
    ask(0x34, { 0, 1, 0, 0 });
    raycast::write(j, rays_ea, n, answers);
    ask(0x44, { 0, j.ls32(j.context + 0x44) }); line_update(done, [&](u8* l) { u8* const q = l + (done & 127); st32(q, ld32(q) + 1); return true; }); return true;
}
const native::AddJob mine({ "wws04", 0x30, "KZ_RAYCAST_NATIVE", "the particles' ray casts", whole });
}
