// The lights' list of commands (1.29): elf09, "DeferredRenderingLightsSPU", natively. KZ_LIGHTS_NATIVE=1 (off unless set).
// For each light that may be seen: its numbers are worked out and written into a copy of its fragment program, the pixels that it reaches are marked, then a body around it is drawn: a ball for a lamp, a cone for a beam, the whole picture
// for the sun. A light with a shadow has its shadow map drawn first: the maps' list is made by two tasks that are started here (what the light sees, elf13, then elf06) while this one goes on; they get a block, and a gate in this list
// that opens when they are done. The program fetched each light, made each copy of 2 KB in its local store and sent it out; here all of it is read and written where it lies. The writer of commands is the one of the other lists: lists.h.
// The numbers go through the SPU's own arithmetic (kz/spu_ops.h) in the program's order, so they are the same to the last bit; the frequent ones first without its checks (Quick).
// A run is given back only if a light is of a kind that has not been seen: more than 12 samples, a sun without steps, no address.
//
// All numbers are big-endian, offsets hexadecimal.
// The task's arguments: {parameters, description of where the commands go, counter to be taken down at the end, what of the description is to be another or 0}. The last, 20: +0 which: bit 0 +4, +8 the gate and where the card goes
//   after the last command; bit 1 +C, +10 the first command's place and how much fits there; bit 2 +14 the mark; bit 3 +18, +1C the lowest and highest. Of the description itself, besides lists.h: +38 bit 0: shadow maps are made.
// The parameters (A20): +0 a matrix for the fragment programs, +50 what every light's program gets (C0; +80, +90, +B0: 10 for each kind of light), +D0 a matrix, +120 to +170, +180 to the picture, +1C0 what a light's place is given in,
//   +200 the same to the picture, +248 the card's question, +250 where the card draws to (54), +2B0 the picture's edges, +2C0 one pixel, +2D0 the eye, +2E0 where it looks, +2F0 the picture's planes, +350 how many; +3A4 how small things
//   look from afar, +3A8, +3AC, +3B0, +3B4 limits, +3B8 the shadow maps, +3BC, +3E0 to +424 the picture's frustum: place, ahead, up, the nearest, the farthest, four edges; +770 to +79C a matrix, +930, +9D0 to +9D8 for elf13;
//   +9F0 the ball: +9F8 how many vertices, +9FC indices, +A00, +A04 where; +A08 how much larger than the light; +A0C, +A10 the list of lights and how many; +A18 the program for depth alone, +A1C the table of programs.
// The list: addresses of lights + 60. A light (190): +20 a matrix, +C0 colour, +C3 how much it shines back, +C4 how strong, +C9, +CA what it takes part in: CA a shadow; +D0 which picture, +D8 what it is: 0 a lamp, 1 a beam, 2 the sun;
//   +E4 how large its shadow map, +E8 how many samples (0: by +F0, how soft), +F0 to +F8 depth added, +FC, +100 between which sizes on the screen its shadow and it fade.
//   A lamp: +104 from where on it fades, +108 how far, +10C how wide its shadow, +110 to +118. A beam: +104 how wide, +114 to +11C, +120, +124 from where to where, +128 to +13C its box, +140 and +14C a ball around it, +150 it throws the
//   picture at +170 with +160. The sun: +104 how many steps, +110 how far each, +120 the least depth of each, +130, +140; for each C: +150 how many samples, +154 which program, +158 how large.
// The table of programs: 1C each: {vertex, fragment, -, sizes, where the parameters go and how much that is, -}. 0 to E the sun's (0 to 6 with a shadow, 7 marks, 8 without), F to 15 a beam's, 16 to 1C with a picture, 1D to 23 a lamp's,
//   24 to 2A one that shines back; each by how many pairs of samples. Where the parameters go: +10 the matrix, +14, +18 the light's own, +1C the shadow's.
// The shadow maps (2A0): +4, +8 which parameters take four numbers and the matrix, +20 for each size where the card draws to, 54, +1D0 as a texture, 20; +270 the program, +280 the maps' counter, +284 elf13's, +290 elf13, +294 its taskset, +298, +29C arguments.
// What elf06 gets: shadows.cpp. What elf13 gets (140): +0 planes, +C0 how many, +D0 from where, +E0 1: from the sun, +EC how wide, +F0, +100, +110, +120 a counter, +130 the task that comes after: {-, a beam's parameters, the sun's, counter}.
#include "numbers.h"
#include <bit>
using namespace lists; using namespace numbers;

namespace {
constexpr Tables TABLES = { 0, 0, 0x1C410, 0x1C420, 0x1C430, 0x1C440, 0x1C550 }; constexpr u32 LIGHT_SIZE = 0x190, SAMPLES = 0x1C4AC, SAMPLES_END = 0x1C870, SIDES = 0x1C4D0, NOT_ASKED = 0x807, PLANES = 12, STEPS = 4;

// Angles as the program's library works them out: the quarter turns first, then what is left of them
struct Angle { u32 quarters; V x, xx; };
Angle angle(V a) { const V q = mul(a, one(0.636619747f)), n = spu::cflts<0>(add(q, _mm_or_si128(_mm_and_si128(q, bits(0x80000000)), HALF))), f = spu::csflt<0>(n), x = nms(f, bits(0x33A22168), nms(f, one(1.57079613f), a)); return { first(n), x, mul(x, x) }; }
V wave(const Angle& a, u32 quarters) {
    const V v = !(quarters & 1) ? mad(mad(mad(a.xx, one(-0.000195072687f), one(0.00833207555f)), a.xx, one(-0.166666523f)), mul(a.xx, a.x), a.x) : mad(mad(mad(a.xx, one(-0.00136022479f), one(0.0416566916f)), a.xx, one(-0.499999017f)), a.xx, ONE);
    return quarters & 2 ? neg(v) : v;
}
V sine(V a) { const Angle x = angle(a); return wave(x, x.quarters); } V cosine(V a) { const Angle x = angle(a); return wave(x, (x.quarters & 3) + 1); }
V tangent(V a) {
    const Angle x = angle(a); const V p = mad(mad(x.xx, one(0.00970993564f), one(-0.42911616f)), x.xx, ONE), o = mad(mul(x.xx, x.x), one(-0.0957822949f), x.x);
    auto by = [](V a, V b) { const V r = spu::recip(b), q = mul(a, r); return mad(nms(b, r, one(1.00000012f)), q, q); }; return x.quarters & 1 ? neg(by(p, o)) : by(o, p);
}
V around(V distance, V half, V n) { // half of a beam's width in degrees, a little more, so that n edges lie around all of it
    const V r = spu::csflt<0>(n), q = mul(inverse(cosine(mul(divided(one(6.28318501f), r), HALF))), mul(distance, tangent(mul(half, one(0.0174532905f))))), t = mul(inverse(distance), q);
    const V large = spu::fcmgt(t, ONE), v = choose_(large, neg([&] { const V r = spu::recip(t); return mad(nms(t, r, one(1.00000012f)), r, r); }()), t), vv = mul(v, v), v4 = mul(vv, vv);
    const V s1 = mad(mad(mad(mad(vv, one(0.00286622578f), one(-0.0161657371f)), vv, one(0.0429096147f)), vv, one(-0.0752896369f)), vv, one(0.106562637f)), s2 = mad(mad(vv, one(-0.142088994f), one(0.199935511f)), vv, one(-0.333331466f));
    const V s3 = add(v, _mm_and_si128(large, _mm_or_si128(_mm_slli_epi32(_mm_srli_epi32(t, 31), 31), one(1.57079625f)))); return mul(mad(s1, mul(mul(v4, v4), v), mad(s2, mul(vv, v), s3)), one(57.2957764f));
}

// Where a light looks, and how wide
struct Lens { Rows m, askew; }; // askew: for y and z changed over, y the other way round
Lens lens_of(V s, V to, V w_) { const V x = mul(X1, s), y = mad(Y1, s, w_), z = mul(Z1, s); return { { { x, y, z, to } }, { { xzyw(x), xzyw(z), neg(xzyw(y)), xzyw(to) } } }; }
Lens lens(V near_, V far_, V wide) { // near_, far_, wide: the same number four times
    const V a = firsts(wide, far_, wide, near_), s = mul(inverse(sub(a, firsts(ZERO, near_, ZERO, far_))), add(firsts(ZERO, far_, ZERO, near_), near_)); return lens_of(s, mixed_<2>(ZERO, all<3>(mul(s, far_))), W1);
}
Rows view(const Rows& m) { // the way back into a light's own directions
    const V f = unit(m.r[1]), s = unit(cross(f, m.r[2])), u = cross(s, f), a = low(s, u), b = low(f, W1), z = low(high(s, u), high(f, W1)); Rows v{ { low(a, b), high(a, b), z } };
    v.r[3] = mixed_<8>(turned3(v, neg(mixed_<8>(m.r[3], ONE))), ONE); return v;
}
Rows askew(const Rows& m) { auto t = [](V v) { return xzyw(mixed_<2>(v, neg(v))); }; return { { t(m.r[0]), t(m.r[1]), t(m.r[2]), t(m.r[3]) } }; }

struct Planes {
    alignas(16) V p[PLANES + 8]; u32 n = 0;
    void around(const Rows& m) { const Rows c = across(m); p[5] = plane_unit(add(c.r[3], c.r[2])); p[0] = plane_unit(add(c.r[3], c.r[1])); p[1] = plane_unit(sub(c.r[3], c.r[1])); p[2] = plane_unit(add(c.r[3], c.r[0])); p[3] = plane_unit(sub(c.r[3], c.r[0])); p[4] = plane_unit(sub(c.r[3], c.r[2])); n = 6; }
    bool meet(V place, V size) const { for (u32 i = 0; i < n; i++) if (is_above(neg(size), add(sum3(mul(p[i], place)), all<3>(p[i])))) return false; return true; } // a ball
    // the plane through three points, if all others lie on one side of it
    template <class... Others> void behind(V a, V b, V c, Others... others) {
        struct Side { V q; int way; }; const Side s = quickly([&](auto& n) {
            const V n3 = _mm_and_si128(n.done(n.unit(n.cross(n.sub(b, a), n.sub(c, b)))), XYZ), q = mixed_<8>(n3, neg(n.done(n.sum3(n.mul(n3, mixed_<8>(a, ONE)))))), d = all<3>(q); const V far_[] = { n.add(n.sum3(n.mul(q, others)), d)... };
            bool front = true, back = true; for (V v : far_) { front &= !n.is_above(one(1e-4f), v); back &= !n.is_above(v, one(-1e-4f)); } return Side{ q, front ? 1 : back ? -1 : 0 }; });
        if (s.way) p[n++] = s.way > 0 ? s.q : neg(s.q);
    }
};
struct Corners { V p[4]; };
Corners corners(const u8* P, V far_) { // of the picture's frustum, so far away. (+3E0: place, ahead, up; the last number of each is there twice)
    auto three = [&](u32 o) { const V v = _mm_loadu_si128((const __m128i*)(P + o)); return _mm_shuffle_epi32(turned(v), 0xA4); }; auto n = [&](u32 o) { return get1(P + o); };
    const V ahead = three(0x3EC), up = three(0x3F8), middle = mad(far_, ahead, three(0x3E0)), side = cross(ahead, up), s = mad(inverse(n(0x410)), far_, ZERO);
    const V left = mul(side, mul(n(0x418), s)), right = mul(side, mul(n(0x41C), s)), top = mul(up, mul(n(0x420), s)), bottom = mul(up, mul(n(0x424), s)); return { { add(middle, add(left, top)), add(middle, add(right, top)), add(middle, add(left, bottom)), add(middle, add(right, bottom)) } };
}
V ball(V a, V b, V c, V d) { // around four points: its middle, and how large
    auto apart = [](V p, V q) { const V v = sub(p, q); return sum3(mul(v, v)); }; const V ab = sub(b, a), ac = sub(c, a), ad = sub(d, a), bb = sum3(mul(ab, ab)), cc = sum3(mul(ac, ac)), dd = sum3(mul(ad, ad)); auto x = [](V v) { return all<0>(v); }; auto y = [](V v) { return all<1>(v); }; auto z = [](V v) { return all<2>(v); };
    const V flat = mul(most(bb, most(cc, dd)), one(0.000999999931f)), volume = mul(mad(x(ad), spu::fms(y(ab), z(ac), mul(y(ac), z(ab))), spu::fms(x(ab), spu::fms(y(ac), z(ad), mul(y(ad), z(ac))), mul(x(ac), spu::fms(y(ab), z(ad), mul(y(ad), z(ab)))))), one(2)); V middle, q;
    if (is_above(most(flat, bits(0x358637BD)), _mm_andnot_si128(bits(0x80000000), volume))) { middle = mul(add(add(add(a, b), c), d), one(0.249999985f)); q = most(most(apart(a, middle), apart(b, middle)), most(apart(c, middle), apart(d, middle))); }
    else { const V o = mul(inverse(volume), mad(bb, cross(ac, ad), mad(dd, cross(ab, ac), mul(cc, cross(ad, ab))))); q = sum3(mul(o, o)); middle = add(a, o); }
    return mixed_<8>(middle, choose_(above(q, bits(0x00800000)), mul(inverse_root(q), q), ZERO));
}

u32 samples(V soft) { return !is_above(soft, HALF) ? 2 : !is_above(soft, ONE) ? 4 : !is_above(soft, one(2)) ? 6 : !is_above(soft, one(3)) ? 8 : !is_above(soft, one(4)) ? 10 : 12; }
struct Size { u32 n, which; V f; }; // a shadow map's: 64, 128, 256, 512, 1024
Size map_size(u32 v) { const u32 n = v <= 64 ? 64 : v > 512 ? 1024 : 2u << (31 - _lzcnt_u32(v - 1)), k = _tzcnt_u32(n) - 6; return { n, k, spu::csflt<0>(bits(n)) }; }

struct Body { u32 kind = 3, stride = 12, vertices = 0, indices = 0, at = 0, index = 0; }; // what is drawn around a light
struct Shadow { V least_, most_, wide, fade, texel, move, picture; Rows m; const u8* texture; u32 from, to; }; // of one light
struct Steps { V soft[STEPS], texel[STEPS], scale[STEPS], picture; Rows m[STEPS]; u32 which[STEPS], from, to, maps; }; // of the sun, for each step of distance

struct Lights : List {
    alignas(64) u8 S[0x2A0], T[0x500], light[LIGHT_SIZE]; u8 D[0x20]; u32 loaded = NONE, sp, flags = 0; Program v, f, dv, df; const u8* to = nullptr; V eye; Rows picture; // of the parameters: +2D0, +180
    u32 stencil_bits = 0; // which of the stencil's bits are written
    struct { u32 base = 0, used = 0, mark = 0; } rooms[2]; // blocks for the shadow maps' lists
    Lights(Job& j, u32 params, u32 sp) : List(j, work(), TABLES), sp(sp) { see(params, 0xA20, P); eye = get(P + 0x2D0); picture = rows(P + 0x180); }
    bool seen_from(V centre, V r) const { return quickly([&](auto& n) { const u32 e = w(P + 0x350); for (u32 i = 0; i < e; i++) { const V p = get(P + 0x2F0 + i * 16); if (n.is_above(neg(r), n.add(n.sum3(n.mul(p, centre)), all<3>(p)))) return false; } return true; }); }
    u32 sampled(u32 o) const { const int s = (int)w(light + o); return s > 0 ? (u32)s : samples(n(0xF0)); }
    u32 here() const { return ea + (u32)(at - from); } const u8* L(u32 o) const { return light + o; } V n(u32 o) const { return get1(light + o); } V pn(u32 o) const { return get1(P + o); }

    // the card's state
    void anew() { static_cast<Told&>(*this) = Told(); stencil_bits = 0; begin(); }
    void blending(bool on) { if (blend == (on ? 3u : 0)) return; blend = on ? 3 : 0; fits(16); put(0x40310, on, 0x4036C, on ? 14 : 0); fits(12); put(0x80314, 0x10001, 0x10001); fits(8); put(0x40320, 0x80068006); }
    void all_pixels() { if (reference || alpha != 7) { alpha = 7; reference = 0; alphas(7, 0); } } void no_dither() { if (dither) { dither = 0; set8(0xA68, 0); } }
    void both(bool on) { if (blend_all != (on ? 1 : 0)) { blend_all = on; coverage(!on, on); } } void colouring(u16 c) { if (colours != c) { colours = c; coloured(c); } } void depth_kept() { if (depth_write) { depth_write = 0; fits(8); put(0x40A70, 0); } }
    void sides(u32 c) { if (cull != c) { cull = c; culled(c); } } void testing(u32 d) { if (depth != d) { depth = d; tested(d); } } void stencilled(bool on) { if (stencil != (on ? 1 : 0)) { stencil = on; set8(0x328, on); set8(0x348, on); } }
    void stencil_mask(u32 m) { if (stencil_bits != m) { stencil_bits = m; fits(16); put(0x4032C, m, 0x4034C, m); } } void three(u32 reg, u32 a, u32 b, u32 c) { fits(32); put(0xC0000 | reg, a, b, c, 0xC0020 + reg, a, b, c); }
    void between(V a, V b) { fits(12); put(0x80384, first(a), first(b)); set8(0x380, 1); } void any_depth() { fits(12); put(0x80384, 0, 0x3F800000); set8(0x380, 0); }

    // where the commands go
    void taken(u32 block, u32 m) { change(table + (block - base) / size * 4, [&](u32) { return (frame & 0xF0000000) | m; }); }
    u32 mark_on(u32 by) { // the marks up to there are the shadow maps'. What was this block's
        const u32 was = mark, m = std::max(was, was + by), a = table + (here() - base) / size * 4, now = (frame & 0xF0000000) | m, f = now >> 28; for (;;) { alignas(64) u8 l[128]; Job::look(a, l); const u32 e = ld32(l + (a & 127)), g = e >> 28, lately = f + (g > f ? 16 : 0), to_ = (g == lately ? e <= now : (int)(lately - 10) <= (int)g) ? now : e; if (change(a, [&](u32 v) { return v == e ? to_ : v; }) == e) break; }
        mark = m; stamped(was); return was;
    }
    u32 room_for_maps(u32 m, u32 n, u32 align) {
        const u32 mine = low > m ? low : std::min(high, m); for (auto& r : rooms) { const u32 a = r.used + align - 1 & 0 - align; if (a + n > (r.base ? r.base + size : 0)) continue; r.mark = std::max(r.mark, mine); r.used = a + n; return a; }
        auto have = [](const auto& r) { return r.base ? r.used - r.base : 0xFFFFFF00u; }; auto& r = have(rooms[1]) > have(rooms[0]) ? rooms[1] : rooms[0]; if (r.base) taken(r.base, r.mark); r.base = claim(0xFFFFF00); const u32 a = r.base + align - 1 & 0 - align; r.used = a + n; r.mark = mine; return a;
    }
    u32 gate_here(u32 on) { // what comes after waits for the tasks; on: where the card goes meanwhile, 0: just on
        fits(16); const u32 g = here(); jump(g); put(2u, 0x20000000 | offset(on ? on : g + 12)); next(false); const u32 before = gate; gate = g; piece(); if (before) open(before); return g;
    }
    void maps_task(u32 lamp, u32 sun, u8* A); // what it starts when it is done

    // programs
    void load(u32 id); void fragment(); void vertices(const Program& p, const Body& b); void alone(const Rows& m, const Body& b); // alone: depth alone
    void give(u32 n, const u8* v, u32 rows_) { if (n) changes(f, n, v, rows_); } void give(u32 n, V v) { alignas(16) u8 b[16]; set(b, v); give(n, b, 1); } void give(u32 n, const Rows& m) { if (n) { alignas(16) u8 b[64]; set(b, m); changes(f, n, b, 4); } }
    const u8* takes(u32 o) const { return to + (w(to + o) & 0xFFFFFF); } void light_numbers(const u8* L), spread(const u8* q, u32 n, V a, V b);

    // bodies
    u32 vertices_room(Body& b, u32 at_, u32 index_) { b.at = at_ ? at_ : room(b.vertices * b.stride, 0x80); if (b.indices) b.index = index_ ? index_ : room(b.indices * 2, 0x80); return b.at; }
    Body cone(V near_, V far_, V half, u32 n, V* points);

    // lights
    V fading(V place, V size, V limit, bool& shadowed, bool& inside) const; void common(u8* L, const Rows& m, const u8* own) const;
    void lamp(), beam(), sun(), one_light(u32 ea); bool mark_pixels(u32 how, const Rows& m, const Body& b); void draw(u32 how, const u8* L, const Rows& m, const Body& b, bool clears), drawn_all(bool asked_), pass_again();
    void shadow_map(const Rows& m, Shadow& s), shadow_numbers(const Shadow& s, u32 n), sun_maps(const Rows& m, Steps& s), sun_step(const Steps& s, u32 i, u32 most_, V from_, V to_, const Body& b), sun_gate(const Steps& s, u32 i), place_numbers(); u32 steps() const { return std::min(w(light + 0x104), STEPS); }
    bool known(); void run();
};

void Lights::load(u32 id) { if (id == loaded) return; loaded = id; const u8* e = T + id * 0x1C; const u32 sizes = w(e + 12); v.is(see_large(w(e), (sizes >> 22) * 16, k.parts[0])); f.is(see_large(w(e + 4), (sizes >> 11 & 0x7FF) * 16, k.parts[1])); to = see(w(e + 0x10), std::min(w(e + 0x14), 0x8000u), k.small[0]); k.now++; k.changes = 0; }
void Lights::fragment() { // the program at hand with its constants: they stay in it from one light to the next. The same with the same constants as one of the last 32 is used again
    const u8 *c = f.code, *code = c + w(c + 0x10); const __m128i halves = _mm_setr_epi8(2, 3, 0, 1, 6, 7, 4, 5, 10, 11, 8, 9, 14, 15, 12, 13); u64 key = (f.name() + 1ull) * 0x9E3779B97F4A7C15ull;
    for (u32 x = 0; x < k.changes; x++) { const u32 b = k.changed[x]; const V q = _mm_shuffle_epi8(k.constant[b & 0x1FFF].v, halves); const u8* uses = c + w(c + 0x18 + b * 4); if (_mm_movemask_epi8(_mm_cmpeq_epi8(q, _mm_loadu_si128((const __m128i*)(code + h(uses + 2) * 16)))) == 0xFFFF) continue; u64 m = ((u64)_mm_cvtsi128_si64(q) ^ b * 0xD6E8FEB86659FD93ull) * 0xBF58476D1CE4E5B9ull; m = ((m ^ m >> 32) + (u64)_mm_extract_epi64(q, 1)) * 0x94D049BB133111EBull; key += m ^ m >> 29; }
    u32 a = 0; const u32 k1 = (u32)(key >> 32), k2 = (u32)key; { const __m256i x1 = _mm256_set1_epi32((int)k1), x2 = _mm256_set1_epi32((int)k2); for (u32 i = 0; i < 32 && !a; i += 8) if (const u32 there = (u32)_mm256_movemask_ps(_mm256_castsi256_ps(_mm256_and_si256(_mm256_cmpeq_epi32(_mm256_load_si256((const __m256i*)(fragment_sum + i)), x2), _mm256_cmpeq_epi32(_mm256_load_si256((const __m256i*)(fragment_name + i)), x1))))) a = fragment_ea[i + _tzcnt_u32(there)]; } // (Told's lists, as they are emptied where the program does it; what is in them is this sum here)
    if (!a) { const u32 n = w(c) + 15 & ~15u; a = room(n, 0x80); fragment_last = fragment_last + 1 & 31; fragment_name[fragment_last] = k1; fragment_sum[fragment_last] = k2; fragment_ea[fragment_last] = a; u8* p = g_mem + a; memcpy(p, code, n); for (u32 x = 0; x < k.changes; x++) { const u32 b = k.changed[x]; const V q = _mm_shuffle_epi8(k.constant[b & 0x1FFF].v, halves); const u8* uses = c + w(c + 0x18 + b * 4); for (u32 y = 0, m = h(uses); y < m; y++) _mm_storeu_si128((__m128i*)(p + h(uses + 2 + y * 2) * 16), q); } wrote(a, n); }
    if (a != fragment_now) { fragment_used(f, a); fragment_now = a; }
}
void Lights::vertices(const Program& p, const Body& b) { // of a body: only places, three numbers each
    const u32 had = used, how = 0x32 | b.stride << 8; used = 0; bool local; const u32 o = offset(b.at, local); const u8* q = p.p + h(p.p + 0x10);
    for (u32 i = 0, n = h(p.p + 0xA); i < n; i++, q += 8) { if (w(q)) continue; const u32 a = w(q + 4) & 15; if (format[a] != how) { format[a] = how; fits(8); put((a * 4 + 0x1740) | 0x40000, how); } if (address[a] != b.at) { address[a] = b.at; fits(8); put((a * 4 + 0x1680) | 0x40000, (local ? 0 : 0x80000000) | o); } used |= 1u << a; }
    attributes_off(had & ~used); const u32 what = own(TABLES.figure + b.kind * 4); if (!b.indices) return in_order(what, 0, b.vertices); const u32 i = offset(b.index, local); by_index(what, i, (local ? 0u : 1u) | 0x10, 0, b.indices);
}
void Lights::alone(const Rows& m, const Body& b) {
    fits(0x48); put(0x441EFC, h(dv.parameter(w(D + 0x14)) + 8)); set(at, m); at += 64; vertex_program(dv); if (df.name() != fragment_now) { fragment_now = df.name(); fragment_used(df, df.name()); } vertices(dv, b);
}
void Lights::light_numbers(const u8* L) { // what each kind of light gives its program
    const u8* q = takes(0x18); auto p = [&](u32 o) { return w(q + o); }; give(p(0), L, 1); give(p(4), L + 0x10, 1); give(p(8), L + 0x20, 1); give(p(12), L + 0x40, 1); give(p(0x10), L + 0x50, 1); give(p(0x14), L + 0x60, 1); give(p(0x18), L + 0x30, 1); give(p(0x1C), L + 0x70, 4); if (p(0x20)) textured(p(0x20), L + 0xB0);
}
void Lights::spread(const u8* q, u32 n, V a, V b) { // where the shadow map is looked at, in pairs: a table for each number of them
    const u32 m = (n + 1) >> 1; const u8* t_ = t.ls + (own(SAMPLES + m * 4) & kz::kSpuLsMask); if (!m) return; alignas(16) u8 o[12][16]; const V s = mul(a, b); for (u32 i = 0; i < 2 * m; i++, t_ += 8) set(o[i], firsts(mul(s, get1(t_)), mul(s, get1(t_ + 4)), ZERO, ZERO)); give(w(q), o[0], m); give(w(q + 4), o[m], m);
}

// ---- bodies. A beam's is a cone without its tip, of n sides, along y
Body Lights::cone(V near_, V far_, V half, u32 n, V* points) {
    Body b; b.stride = 16; b.vertices = 2 * n; b.indices = 12 * n - 12; vertices_room(b, 0, 0); alignas(16) u8 list[2 * 12 * 16]; u8* p = list; auto put3 = [&](u32 x, u32 y, u32 z) { st16(p, (u16)x); st16(p + 2, (u16)y); st16(p + 4, (u16)z); p += 6; };
    for (u32 i = 0; i < n; i++) { const u32 a = 2 * i, c = (i + 1) % n * 2; put3(a, a + 1, c + 1); put3(a, c + 1, c); } for (u32 i = 2; i < n; i++) put3(2 * i, 0, 2 * i - 2); for (u32 i = 2; i < n; i++) put3(2 * i - 1, 1, 2 * i + 1);
    const u32 bytes = b.indices * 2 + 15 & ~15u; memset(p, 0, list + sizeof list - p); memcpy(g_mem + b.index, list, bytes); if (bytes > b.indices * 2) j.unread(b.index + b.indices * 2, bytes - b.indices * 2); wrote(b.index, bytes);
    // on both edges, one corner after the other: each is the one before turned on
    const V turn = divided(one(6.28318501f), spu::csflt<0>(bits(n))), across_ = inverse(cosine(mul(turn, HALF))), t = tangent(mul(half, one(0.0174532905f))), a = mul(across_, mul(near_, t)), c = mul(across_, mul(far_, t)), on = cosine(turn), off = sine(turn), low_ = mul(near_, ONE), high_ = mul(far_, ONE); V x = ONE, y = ZERO; u8* q = g_mem + b.at;
    for (u32 i = 0; i < n; i++, q += 32) { const V x2 = spu::fms(x, on, mul(y, off)); y = mad(y, on, mul(x, off)); x = x2; const V p1 = firsts(mul(a, x), low_, mul(a, y), mul(a, y)), p2 = firsts(mul(c, x), high_, mul(c, y), mul(c, y)); set(q, p1); set(q + 16, p2); points[2 * i] = p1; points[2 * i + 1] = p2; }
    wrote(b.at, n * 32); return b;
}

// ---- what all lights have in common
V Lights::fading(V place_, V size_, V limit, bool& shadowed, bool& inside) const { // how far its shadow is faded in, {that, the rest}, by how large it looks
    struct Faded { V v; bool shadowed, inside; }; const Faded f_ = quickly([&](auto& n) {
        const V to_ = n.sub(place_, eye), away = n.length(to_), looks = n.is_above(ZERO, n.sum3(n.mul(to_, get(P + 0x2E0)))) || n.is_above(size_, away) ? ONE : n.mul(n.inverse(n.mul(away, pn(0x3A4))), size_);
        const V by = n.inverse(pn(0x3A8)), all_ = n.mul(by, get1(light + 0x100)), none = n.mul(by, get1(light + 0xFC)); const bool small_ = n.is_above(none, looks), large_ = n.is_above(looks, all_); V s = small_ ? ZERO : ONE; if (!small_ && !large_) { const V x = n.divided(n.sub(looks, none), n.sub(all_, none)); s = n.done(n.mul(n.mul(x, x), n.mad(x, one(-2), one(3)))); }
        s = n.limited(s); return Faded{ firsts(n.done(s), n.done(n.sub(ONE, s)), ZERO, ZERO), light[0xCA] && !small_, !n.is_above(limit, looks) }; });
    shadowed = f_.shadowed; inside = f_.inside; return f_.v;
}
V wide_of(V near_, V far_, V wide) { return mul(near_, tangent(mul(around(far_, mul(wide, HALF), bits(10)), one(0.0174532905f)))); } // at its near end, so that a cone of ten sides holds all of the beam
V depth_of(const Rows& to_picture, V p) { return quickly([&](auto& n) { const V c = n.place(to_picture, p), w_ = all<3>(c), z = all<2>(c); return n.is_above(z, neg(w_)) ? n.done(n.limited(n.mad(all<2>(n.mul(n.inverse(w_), c)), HALF, HALF))) : ZERO; }); }
V colour(const u8* light) { return mul(spu::csflt<0>(_mm_setr_epi32(light[0xC2], light[0xC1], light[0xC0], light[0xC3])), one(0.00392156839f)); }
void Lights::common(u8* L, const Rows& m, const u8* own_) const {
    const Rows in = rows(P + 0x1C0); set(L, ONE); memcpy(L + 0x10, own_, 16); set(L + 0x20, through(in, m.r[3])); set(L + 0x30, neg(_mm_and_si128(unit(through(in, m.r[1])), XYZ))); set(L + 0x40, mul(colour(light), n(0xC4))); memcpy(L + 0x50, P + 0x50, 16); memcpy(L + 0x60, P + 0x110, 0x70);
}
void Lights::pass_again() { anew(); surfaces(P + 0x250); const u32 x = w(P + 0x2B0), y = w(P + 0x2B4), wide = w(P + 0x2B8) - x, high_ = w(P + 0x2BC) - y; viewport(x, y, wide, high_, 0, 1); scissor(x, y, wide, high_); }

// The pixels that a light's body holds are marked first: those whose depth lies behind its far side and not behind its near one. how: 1 the eye is in the body, 2 not, 4 marks are used, 8 and 10 with a shadow
bool Lights::mark_pixels(u32 how, const Rows& m, const Body& b) { // true: the card's question has been asked, and what follows depends on the answer
    if (!(how & 4)) return false; const u32 ask = w(P + 0x248); const bool asked_ = ask != NOT_ASKED; const Rows seen = through(picture, m);
    stencilled(true); colouring(0); sides(2); blending(false); depth_kept(); testing(4); all_pixels(); no_dither(); both(true); stencil_mask(0xFF); three(0x330, 0x207, 1, 0xFF); three(0x33C, 0, 0, 0x1E01);
    auto answered = [&] { if (asked_) { fits(8); put(0x41800, asked(ask) | 1u << 24); } }; auto asks = [&] { if (asked_) { fits(8); put(0x417C8, 1); } }; bool any = (how & 0x11) == 0x11; if (any) asks(); alone(seen, b); if (any) answered();
    if ((how & 0x1A) == 0x1A) { asks(); stencilled(true); colouring(0); sides(1); blending(false); depth_kept(); testing(3); all_pixels(); no_dither(); both(true); stencil_mask(0); three(0x330, 0x205, 0, 0xFF); three(0x33C, 0x1E00, 0x1E00, 0x1E00); alone(seen, b); answered(); any = true; }
    if (any && asked_) { fits(16); put(0x40100, 0, 0x41E98, asked(ask) | 0x2000000); } return any;
}
void Lights::draw(u32 how, const u8* L, const Rows& m, const Body& b, bool clears) {
    const u32 side = how & 1 ? 2 : 1, test = how & 1 ? 4 : 3; blending(true); all_pixels(); no_dither(); both(true); colouring(0xF); depth_kept(); sides(side); testing(test);
    if (how & 4) { stencilled(true); stencil_mask(0); three(0x330, 0x205, 0, 0xFF); three(0x33C, 0x1E00, 0x1E00, 0x1E00); } else stencilled(false);
    const u8* q = takes(0x14); give(w(q), P, 1); give(w(q + 4), P + 0x10, 4); light_numbers(L); const Rows seen = through(picture, m); fits(0x48); put(0x441EFC, h(v.parameter(w(takes(0x10))) + 8)); set(at, seen); at += 64; vertex_program(v); fragment(); vertices(v, b); if (!clears) return;
    stencilled(true); colouring(0); sides(side); blending(false); depth_kept(); testing(test); all_pixels(); no_dither(); both(true); stencil_mask(0xFF); three(0x330, 0x205, 0, 0xFF); three(0x33C, 0x1E00, 0x1E00, 0); alone(seen, b); stencil_mask(0);
}
void Lights::drawn_all(bool asked_) { stencil_mask(0xFF); stencilled(false); if (asked_ && w(P + 0x248) != NOT_ASKED) { fits(16); put(0x40100, 0, 0x41E98, 0x1000000); } drawn(); any_depth(); drawn(); }

// ---- a lamp
void Lights::lamp() {
    const V r = n(0x108); if (!is_above(r, ZERO)) return; const Rows own_ = rows(light + 0x20), m{ { mul(own_.r[0], r), mul(own_.r[1], r), mul(own_.r[2], r), add(own_.r[3], ZERO) } }; const V centre = m.r[3], size_ = mul(r, pn(0xA08)); if (!seen_from(centre, size_)) return;
    bool shadowed, inside; const V fade = fading(centre, r, pn(0x3B0), shadowed, inside), reach = add(size_, pn(0x3B4)), off = sub(centre, eye); const bool in_it = !is_above(sum3(mul(off, off)), mul(reach, reach)), marked = in_it || inside || shadowed; const u32 s = shadowed ? sampled(0xE8) : 0, how = (in_it ? 1 : 2) | (marked ? 4 : 0), base_ = light[0xC9] ? 0x24 : 0x1D;
    load(base_ + (s + 1) / 2); const V ahead_ = mul(size_, get(P + 0x2E0)), z1 = depth_of(picture, add(centre, ahead_)), z2 = depth_of(picture, sub(centre, ahead_)), from_ = least(z1, z2), to_ = most(z1, z2); between(from_, to_);
    alignas(32) u8 L[0xD0]; common(L, m, P + 0xB0); const V v2 = n(0x114), a = inverse(sub(n(0x118), v2)), starts = mul(r, n(0x104)), c = inverse(sub(add(r, one(0.000999999931f)), starts)); set(L + 0x60, firsts(neg(c), nms(c, neg(starts), ONE), a, mul(a, neg(v2))));
    Body b; b.vertices = w(P + 0x9F8); b.indices = w(P + 0x9FC); vertices_room(b, w(P + 0xA00), w(P + 0xA04)); const bool asked_ = mark_pixels(how, m, b);
    if (shadowed) {
        any_depth(); Shadow q; q.least_ = least(mul(r, HALF), one(0.099999994f)); q.most_ = r; q.wide = n(0x10C); q.fade = fade; Planes p; p.around(through(lens(q.least_, r, wide_of(q.least_, r, q.wide)).m, view(own_))); const bool in_beam = p.meet(eye, pn(0x3B4));
        V points[24]; const Body beam_ = cone(q.least_, r, mul(q.wide, HALF), in_beam ? 12 : inside ? 10 : 6, points); shadow_map(own_, q); pass_again(); between(from_, to_); shadow_numbers(q, s); draw((marked ? 4 : 0) | 8 | (in_beam ? 1 : 2), L, own_, beam_, true); load(base_); drawn();
    }
    set(L + 0x40, mul(get(L + 0x40), HALF)); draw(how, L, m, b, false); drawn_all(asked_);
}
// ---- a beam
void Lights::beam() {
    const V near_ = n(0x120), far_ = n(0x124), wide = n(0x104); if (!is_above(far_, near_)) return; const Rows m = rows(light + 0x20), back = across(m); const V small_ = get(light + 0x128), large_ = firsts(n(0x134), n(0x138), n(0x13C), n(0x13C));
    for (u32 i = 0, e = w(P + 0x350); i < e; i++) { const V p = plane_unit(through(back, get(P + 0x2F0 + i * 16))); if (is_above(ZERO, add(sum3(mul(p, choose_(above(ZERO, p), small_, large_))), all<3>(p)))) return; }
    bool shadowed, inside; const V fade = fading(place(m, get(light + 0x140)), n(0x14C), pn(0x3AC), shadowed, inside); const u32 s = shadowed ? sampled(0xE8) : 0; load((w(light + 0x150) ? 0x16 : 0xF) + (s + 1) / 2);
    Planes p; p.around(through(lens(near_, far_, wide_of(near_, far_, wide)).m, view(m))); const bool in_it = p.meet(eye, pn(0x3B4)); const u32 how = (in_it ? 1 : 2) | (shadowed ? 0x1C : in_it || inside ? 4 : 0);
    V points[24]; const u32 n_ = in_it ? 12 : inside ? 10 : 6; const Body b = cone(near_, far_, mul(wide, HALF), n_, points); const Rows seen = through(picture, m); V from_ = ONE, to_ = ZERO; for (u32 i = 0; i < 2 * n_; i++) { const V z = depth_of(seen, points[i]); from_ = least(from_, z); to_ = most(to_, z); }
    between(from_, to_); const bool asked_ = mark_pixels(how, m, b); Shadow q; if (shadowed) { any_depth(); q.least_ = near_; q.most_ = far_; q.wide = wide; q.fade = fade; shadow_map(m, q); pass_again(); between(from_, to_); }
    alignas(32) u8 L[0xD0]; common(L, m, P + 0x80); memcpy(L + 0x50, P + 0x50 + w(light + 0xD0) * 16, 16); const V starts = mul(far_, n(0x114)), c = inverse(sub(far_, starts)), v2 = n(0x118), a = inverse(sub(n(0x11C), v2)); set(L + 0x60, firsts(a, mul(a, neg(v2)), neg(c), nms(c, neg(starts), ONE)));
    if (w(light + 0x150)) { // it throws a picture
        memcpy(L + 0x10, P + 0x90, 16); set(L + 0x70, through(rows(P + 0xD0), through(lens(near_, far_, mul(near_, tangent(mul(wide, one(0.00872664526f))))).askew, through(askew(view(m)), rows(P + 0x200))))); memcpy(L + 0xB0, light + 0x160, 32);
    }
    if (shadowed) shadow_numbers(q, s); else set(L + 0x40, mul(get(L + 0x40), HALF)); draw(how, L, m, b, false); drawn_all(asked_);
}
// ---- shadow maps
void Lights::maps_task(u32 lamp_, u32 sun_, u8* A) { // elf06 comes after elf13, and one more is under way
    count(w(S + 0x280), 1); if (const u32 c = w(S + 0x284)) { st32(A + 0x120, c); st32(A + 0x130, w(P + 0x3BC)); st32(A + 0x134, lamp_); st32(A + 0x138, sun_); st32(A + 0x13C, w(S + 0x280)); }
}
static void for_the_views(const u8* P, u8* A, u32 kind, V angle_) { st32(A + 0xE0, kind); st32(A + 0xE4, 1); st32(A + 0xE8, 1); set1(A + 0xEC, angle_); memcpy(A + 0xF0, P + 0x9D0, 4); st32(A + 0xF4, 0x300); memcpy(A + 0x100, P + 0x930, 16); memcpy(A + 0x110, P + 0x9D0, 8); memcpy(A + 0x118, P + 0x3C4, 4); A[0x11C] = P[0x9D8]; }
static void of_the_maps(const u8* P, const u8* S, u8* B, u32 from_, u32 to_, u32 block) { // what the sun's and a beam's parameters have in common
    st32(B, 15); st32(B + 0x14, from_); st32(B + 0x18, from_); st32(B + 0x1C, to_); memcpy(B + 0x30, P + 0x2D0, 32); memcpy(B + 0x50, P + 0x3A4, 4); st32(B + 0x7C, block); st32(B + 0x80, 0x4000); memcpy(B + 0x90, S + 0x270, 8); memcpy(B + 0x9C, S + 0x27C, 4); memcpy(B + 0xA0, S + 4, 8);
}
void Lights::shadow_map(const Rows& m, Shadow& s) { // a lamp's or a beam's
    const u32 was = mark; s.from = was + 1; s.to = was + 0x40; mark_on(0x41); const Size z = map_size(w(light + 0xE4)); const V deeper = n(0xF4), more = least(mul(inverse(pn(0x2C0)), deeper), mul(inverse(pn(0x2C4)), deeper));
    const V near_ = most(s.least_, one(0.25f)), far_ = most(add(near_, one(0.099999994f)), s.most_); const Lens l = lens(near_, far_, mul(near_, tangent(mul(s.wide, one(0.00872664526f))))); const Rows back = view(m), to_map = through(l.askew, askew(back)); s.m = through(to_map, rows(P + 0x200));
    const V both_ = inverse(add(far_, near_)); s.picture = firsts(mul(both_, one(2)), sub(mul(mul(near_, both_), one(2)), ONE), ZERO, ZERO); Planes p, q; p.around(through(l.m, back));
    { const Corners c = corners(P, pn(0x414)); const V a = c.p[0], b = c.p[1], d = c.p[2], e = c.p[3], eye = _mm_shuffle_epi32(get(P + 0x3E0), 0xA4), x = m.r[3]; q.behind(a, b, x, eye, d, e); q.behind(b, e, x, eye, a, d); q.behind(e, d, x, eye, a, b); q.behind(d, a, x, eye, b, e); q.behind(a, eye, x, b, d, e); q.behind(eye, b, x, a, d, e); q.behind(d, eye, x, a, b, e); q.behind(eye, e, x, a, b, d); }
    for (u32 i = 0; i < q.n && p.n < PLANES; i++) p.p[p.n++] = q.p[i]; // what lies between the light and what the picture shows
    s.texel = inverse(z.f); s.texture = S + 0x1D0 + z.which * 0x20; surfaces(S + 0x20 + z.which * 0x54); if (!(flags & 1)) return;
    const u32 b_at = room(0x200, 0x10), a_at = room(0x140, 0x10); alignas(16) u8 A[0x140] = {}, B[0x200] = {}; const V wide = mul(s.wide, one(0.0174532905f)); for (u32 i = 0; i < p.n; i++) set(A + i * 16, p.p[i]); st32(A + 0xC0, p.n); set(A + 0xD0, m.r[3]); for_the_views(P, A, 0, wide); maps_task(b_at, 0, A); memcpy(g_mem + a_at, A, sizeof A); wrote(a_at, sizeof A);
    set(B + 0x20, s.picture); for (u32 i = 0; i < q.n; i++) set(B + 0xB0 + i * 16, q.p[i]); st32(B + 0x170, q.n); set(B + 0x180, to_map); set1(B + 0x1C0, n(0xEC)); set(B + 0x1D0, m.r[3]); set(B + 0x1E0, unit(m.r[1])); set(B + 0x1F0, firsts(mul(wide, HALF), more, divided(n(0xF8), z.f), bits(z.n)));
    const u32 block = room_for_maps(s.from, 0x10000, 0x80); of_the_maps(P, S, B, s.from, s.to, block); st32(B + 4, gate_here(block)); st32(B + 8, here()); stamped(s.to); memcpy(g_mem + b_at, B, sizeof B); wrote(b_at, sizeof B); next(false); if (w(S + 0x290)) start_task("elf09", 0x1BE00, sp, w(S + 0x294), w(S + 0x290), a_at, b_at + 0x60, w(S + 0x298), w(S + 0x29C)); // elf13
}
void Lights::shadow_numbers(const Shadow& s, u32 n_) {
    const u8* q = takes(0x1C); const V half = mul(spu::csflt<0>(bits(n_)), HALF), less = all<1>(s.fade); give(w(q + 4), through(rows(P + 0xD0), s.m)); if (w(q + 8)) give(w(q + 8), firsts(mul(all<0>(s.picture), HALF), mad(all<1>(s.picture), HALF, HALF), ZERO, ZERO));
    if (w(q + 12)) give(w(q + 12), mul(firsts(less, less, less, mul(inverse(half), all<0>(s.fade))), HALF)); if (w(q)) textured(w(q), s.texture); spread(q + 0x10, n_, n(0xF0), s.texel);
}

// ---- the sun: a shadow map for each step of distance, and what lies behind them all without one
void Lights::sun_maps(const Rows& m, Steps& s) {
    const u32 n_ = steps(); Size z[STEPS]; V far_[STEPS], own_[STEPS], sizes = ZERO, larger = ZERO; Rows to_map[STEPS]; auto lane = [](V v, u32 i, V x) { alignas(16) u32 a[4]; _mm_store_si128((__m128i*)a, v); a[i] = first(x); return _mm_load_si128((const __m128i*)a); };
    for (u32 i = 0; i < n_; i++) { z[i] = map_size(w(light + 0x158 + i * 12)); sizes = lane(sizes, i, z[i].f); far_[i] = n(0x110 + i * 4); own_[i] = n(0x120 + i * 4); }
    const V low_ = most(n(0xE4), one(0.25f)), high_ = most(add(low_, one(0.099999994f)), n(0xE8)), kept_ = n(0x100); const Rows back = askew(view(m)); Corners before_ = corners(P, pn(0x410)); V fine = ONE, soft = ONE;
    V r, pixel; auto map_of = [&](const Corners& c, V size_, V least_) { // a map holds a ball around its part of the picture's frustum, and moves by whole pixels
        const V b = ball(before_.p[0], before_.p[3], c.p[0], c.p[3]), half = mul(size_, HALF); pixel = inverse(half); r = mul(all<3>(b), mul(add(most(least_, kept_), add(half, ONE)), pixel)); before_ = c;
        const V a = firsts(r, high_, r, ONE), d = firsts(neg(r), low_, neg(r), ZERO), by = inverse(sub(a, d)); const Rows to_ = through(lens_of(mul(by, one(2)), mixed_<8>(mul(by, neg(add(a, d))), ONE), ZERO).askew, back);
        const V centre = place(to_, b); auto whole = [&](V v) { return neg(mul(spu::csflt<0>(spu::cflts<0>(mul(half, v))), pixel)); }; return through(Rows{ { X1, Y1, Z1, firsts(whole(all<0>(centre)), whole(all<1>(centre)), ZERO, ONE) } }, to_);
    };
    for (u32 i = 0; i < n_; i++) {
        to_map[i] = map_of(corners(P, far_[i]), z[i].f, own_[i]); s.m[i] = through(to_map[i], rows(P + 0x200)); const V now = mul(r, pixel); larger = lane(larger, i, r);
        soft = is_above(ZERO, own_[i]) ? i ? mul(soft, divided(fine, now)) : kept_ : own_[i]; s.soft[i] = soft; fine = now; s.texel[i] = inverse(z[i].f); s.scale[i] = mul(s.texel[i], _mm_unpacklo_epi64(z[i].f, ZERO)); s.which[i] = z[i].which;
    }
    const Rows whole_ = map_of(corners(P, pn(0x410)), z[0].f, own_[0]); // and one around all of it, for what elf13 looks through
    s.picture = X1; const V along = m.r[1]; auto between_ = [&](V near_, V last, Planes& p, const Rows* into, V size_, u8* edges) { // the planes around a piece of the frustum, drawn out along the light; and where that is in the map
        V c[8]; memcpy(c, &(const Corners&)corners(P, near_), 64); memcpy(c + 4, &(const Corners&)corners(P, last), 64); for (u32 e = 0; e < 12; e++) { const u8* q = t.ls + SIDES + e * 8; const V b = c[q[1] & 7]; p.behind(c[q[0] & 7], b, add(b, along), c[q[2] & 7], c[q[3] & 7], c[q[4] & 7], c[q[5] & 7], c[q[6] & 7], c[q[7] & 7]); } if (!into) return;
        V lo = bits(0x7F7FFFFE), hi = bits(0xFF7FFFFE); for (V x : c) { const V v = place(*into, x), q = mul(inverse(all<3>(v)), v); lo = choose_(above(lo, q), q, lo); hi = choose_(above(hi, q), hi, q); }
        const V half = mul(size_, HALF); const int whole = (int)first(spu::cflts<0>(size_)); auto pixel = [&](V v, int more) { return std::min(std::max((int)(first(spu::cflts<0>(mul(half, v))) + (u32)more), 0), whole); };
        const int y0 = pixel(sub(ONE, all<1>(hi)), -8), y1 = pixel(sub(ONE, all<1>(lo)), 8), x0 = pixel(add(all<0>(lo), ONE), -8), x1 = pixel(add(all<0>(hi), ONE), 8); st16(edges, (u16)std::min(x0, x1)); st16(edges + 2, (u16)std::min(y0, y1)); st16(edges + 4, (u16)std::max(x0, x1)); st16(edges + 6, (u16)std::max(y0, y1));
    };
    alignas(16) u8 A[0x140] = {}, B[0x5A0] = {};
    for (u32 i = 0; i < n_; i++) {
        Planes p; u8* const e = B + 0x550 + i * 8; between_(i ? far_[i - 1] : pn(0x410), far_[i], p, &to_map[i], z[i].f, e); B[0x594 + i] = ld16(e) != ld16(e + 4) && ld16(e + 2) != ld16(e + 6);
        set(B + 0xB0 + i * 64, to_map[i]); u8* q = B + 0x1F0 + i * 0xD0; for (u32 x = 0; x < p.n; x++) set(q + x * 16, p.p[x]); st32(q + 0xC0, p.n); st16(B + 0x534 + i * 8, (u16)z[i].n); st16(B + 0x536 + i * 8, (u16)z[i].n);
    }
    Planes p; p.around(through(Rows{ { X1, Z1, Y1, W1 } }, whole_)); p.n = 2; between_(pn(0x410), far_[n_ - 1], p, nullptr, ZERO, nullptr); // above and below, and all of the frustum
    for (u32 i = 0; i < std::max(p.n, 6u); i++) set(A + i * 16, p.p[i]); st32(A + 0xC0, p.n); for_the_views(P, A, 1, one(3.1415925f)); const u32 b_at = room(0x5A0, 0x10), a_at = room(0x140, 0x10); s.maps = b_at;
    set(B + 0x20, s.picture); memcpy(B + 0x1B0, light + 0xF0, 16); set(B + 0x1C0, mul(get(light + 0x130), least(inverse(pn(0x2C0)), inverse(pn(0x2C4))))); set(B + 0x1D0, mul(inverse(sizes), get(light + 0x140))); set(B + 0x1E0, mul(larger, one(1.41421354f))); st32(B + 0x590, n_);
    of_the_maps(P, S, B, s.from, s.to, room_for_maps(s.from, 0x10000, 0x80)); memcpy(g_mem + b_at, B, sizeof B); wrote(b_at, sizeof B); if (flags & 1) maps_task(0, b_at, A); memcpy(g_mem + a_at, A, sizeof A); wrote(a_at, sizeof A); if (w(S + 0x290)) start_task("elf09", 0x1BE00, sp, w(S + 0x294), w(S + 0x290), a_at, b_at + 0x60, w(S + 0x298), w(S + 0x29C)); // elf13
}
void Lights::place_numbers() { const u8* q = takes(0x14); if (const u32 p = w(q)) constants(v, p, P, 1); if (const u32 p = w(q + 4)) { const V a = mul(pn(0x2C0), HALF), b = mul(pn(0x2C4), HALF); fits(0x18); put(0x141EFC, h(v.parameter(p) + 8)); set(at, firsts(a, b, a, b)); at += 16; } }
void Lights::sun_step(const Steps& s, u32 i, u32 most_, V from_, V to_, const Body& b) { // the light on what lies between the two. i == steps(): behind the last
    const u32 n_ = steps(), own_ = i < n_ ? (int8_t)light[0x150 + i * 12] > 0 ? light[0x150 + i * 12] : std::min(samples(s.soft[i]), most_) : 0, kind = w(light + 0x154 + i * 12), e = std::min(i, n_ - 1); load((kind ? kind == 1 : i + 1 < n_) ? (own_ + 1) / 2 : 8 + (own_ + 1) / 2); place_numbers();
    const u8* q = takes(0x14); give(w(q + 8), P + 0x10, 4); if (w(q + 0x10)) { // the places in the maps, which begin at the top
        const V z = s.scale[e]; const Rows in = { { mixed_<1>(ZERO, z), mixed_<2>(ZERO, z), mixed_<4>(ZERO, mul(all<0>(s.picture), HALF)), firsts(all<2>(z), all<3>(z), mad(all<1>(s.picture), HALF, HALF), ONE) } }; give(w(q + 0x10), through(in, through(rows(P + 0xD0), s.m[e]))); }
    if (w(q + 12)) textured(w(q + 12), S + 0x1D0 + s.which[e] * 0x20); spread(q + 0x14, own_, s.soft[e], s.texel[e]);
    blending(true); sides(0); all_pixels(); testing(7); no_dither(); both(false); depth_kept(); colouring(0xF); between(from_, to_); stencilled(true); stencil_mask(0); three(0x330, 0x205, 0, 0xFF); three(0x33C, 0x1E00, 0x1E00, 0x1E00);
    alignas(32) u8 L[0xD0]; common(L, rows(light + 0x20), P + 0xA0); light_numbers(L); vertex_program(v); fragment(); vertices(v, b);
}
void Lights::sun_gate(const Steps& s, u32 i) { // the map of this step is drawn here, between two of the light's own draws: elf06 is told where to go on, and where the jump is that is to go to its commands
    surfaces(S + 0x20 + s.which[i] * 0x54); const u32 g = gate_here(0), wait = here(); jump(wait); const u32 on = here(); fits(8); put(0x40100, 0); next(false); change(s.maps + 0x580 + i * 4, [&](u32) { return on; }); change(s.maps + 0x570 + i * 4, [&](u32) { return wait; }); open(g);
}
void Lights::sun() {
    const u32 strong = w(light + 0xC4) >> 23 & 255; if (!(_mm_cvtss_f32(_mm_castsi128_ps(n(0xE8))) != 0) || strong <= 127 - 80) return;
    { const V c = colour(light), least_ = bits(0x358637BD), a = mul(all<0>(c), all<0>(c)), b = mad(all<1>(c), all<1>(c), a), d = mad(all<2>(c), all<2>(c), b), e = mad(all<3>(c), all<3>(c), d); if (!is_above(a, least_) && is_above(least_, e) && !is_above(d, least_) && !is_above(b, least_)) return; }
    load(7); const u32 n_ = steps(), was = mark; const Rows m = rows(light + 0x20); Steps s; s.from = was + 1; s.to = was + 0x100; mark_on(0x101); sun_maps(m, s);
    Body b; b.kind = 4; b.vertices = 4; vertices_room(b, 0, 0); static constexpr float corner[12] = { 1, -1, -1, -1, -1, -1, 1, 1, -1, -1, 1, -1 }; for (u32 i = 0; i < 12; i++) st32(g_mem + b.at + i * 4, std::bit_cast<u32>(corner[i])); wrote(b.at, 0x30);
    pass_again(); stencil_mask(0xFF); fits(8); put(0x41D8C, 0xFFFFFF00); fits(8); put(0x41438, 2); blending(false); sides(0); testing(7); all_pixels(); no_dither(); both(false); depth_kept(); colouring(0); stencilled(true); stencil_mask(0xFF); three(0x330, 0x207, 1, 0xFF); three(0x33C, 0x1E00, 0x1E00, 0x1E01);
    place_numbers(); vertex_program(v); fragment(); vertices(v, b);
    V z[STEPS + 2]; z[0] = ONE; z[n_ + 1] = ZERO; for (u32 i = 0; i < n_; i++) { const V d = n(0x110 + i * 4), q = inverse(mad(d, pn(0x77C), pn(0x79C))); z[n_ - i] = mad(mul(mad(d, pn(0x774), pn(0x794)), q), HALF, HALF); }
    const u32 most_ = (int8_t)light[0x150] > 0 ? light[0x150] : samples(s.soft[0]); any_depth(); for (u32 i = n_;; i--) { pass_again(); sun_step(s, i, most_, z[n_ - i + 1], z[n_ - i], b); if (!i) break; any_depth(); sun_gate(s, i - 1); }
    stamped(s.to); open(gate_here(0)); any_depth(); stencil_mask(0xFF); stencilled(false); drawn();
}
void Lights::one_light(u32 ea_) { see(ea_, LIGHT_SIZE, light); const u32 kind = w(light + 0xD8); if (!kind) lamp(); else if (kind == 1) beam(); else if (kind == 2) sun(); }

bool Lights::known() { // the list, and whether all lights are of the kinds that are done here
    const u32 n_ = w(P + 0xA10); if (n_ > LISTS) return false; see(w(P + 0xA0C), n_ * 4, (u8*)k.lists);
    for (u32 i = 0; i < n_; i++) {
        if (i + 6 < n_) { const u8* l = g_mem + w((const u8*)&k.lists[i + 6]) - 0x60; for (u32 x = 0; x < LIGHT_SIZE; x += 64) _mm_prefetch((const char*)(l + x), _MM_HINT_T0); }
        const u32 a = k.lists[i] = w((const u8*)&k.lists[i]); if (!a) return false; const u8* l = see_large(a - 0x60, LIGHT_SIZE, light); const u32 kind = w(l + 0xD8); if ((kind < 2 && (int)w(l + 0xE8) > 12) || (kind == 1 && w(l + 0xD0) > 8)) return false;
        if (kind == 2) { const int s = (int)w(l + 0x104); if (s < 1) return false; for (int q = 0; q < std::min<int>(s, STEPS); q++) if ((int8_t)l[0x150 + q * 12] > 12) return false; }
    }
    return true;
}
void Lights::run() {
    anew(); see(w(P + 0xA1C), sizeof T, T); see(w(P + 0xA18), sizeof D, D); see(w(P + 0x3B8), sizeof S, S); const u32 sizes = w(D + 12); dv.is(see_large(w(D), (sizes >> 22) * 16, k.small[2])); df.is(see_large(w(D + 4), (sizes >> 11 & 0x7FF) * 16, k.small[3]));
    for (u32 i = 0, e = w(P + 0xA10); i < e; i++) one_light(k.lists[i] - 0x60); close(); for (auto& r : rooms) if (r.base) taken(r.base, r.mark);
}
bool lights(Job& j) {
    SpuThread& t = j.t; alignas(16) u32 a[4]; _mm_store_si128((__m128i*)a, _mm_shuffle_epi32(t.c.r[3], 0x1B)); const u32 sp = j.word(1) & kz::kSpuLsMask; if (recorded(t)) return false; Lights l(j, a[0], sp); if (!l.known()) return false;
    Rounding toward_zero; alignas(16) u8 d[0x90], o[0x20]; if (a[3]) l.see(a[3], sizeof o, o); l.see(a[1], sizeof d, d);
    if (a[3]) { const u32 which = w(o); if (which & 1) memcpy(d + 0x30, o + 4, 8); if (which & 2) { st32(d + 0x44, w(o + 12)); st32(d + 0x48, w(o + 12) + w(o + 16)); } if (which & 4) memcpy(d + 0x4C, o + 20, 4); if (which & 8) memcpy(d + 0x50, o + 24, 8); }
    l.where(d); l.flags = w(d + 0x38); l.run(); if (a[2]) l.count(a[2], -1); st32(t.ls + 0x2FD0, 0); return true;
}
const native::AddJob mine({ "elf09", 0x78, "KZ_LIGHTS_NATIVE", "the lights' list", lights, TABLES.sides, SAMPLES_END });
}
