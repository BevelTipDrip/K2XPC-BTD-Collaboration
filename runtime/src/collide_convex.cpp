// Havok's program for collisions (elf01, hkpCollide): two convex shapes against each other, natively (KZ_COLLIDE_WHOLE=1, see collide_whole.cpp). Each step begins with the corners it ended with the step before, and most
// often nothing has changed: a support point of each shape along the way between them, and it is known.
#include "havok.h"
using namespace havok;

namespace collide_convex {
constexpr u32 KINDS = 0x26A80, NAME = 0x3F000000; // KINDS: 64 bytes of functions for each kind of shape. NAME: a corner's number is in the last place of its point, with this
const V NO = _mm_setzero_si128();
V named(V v, u32 number) { return _mm_insert_epi32(v, (int)(NAME | number), 0); } V with_name(V v, V of) { return i(_mm_blend_ps(f(v), f(of), 1)); }
u32 kind(const Run& r, u32 shape) { return r.w(shape + 12); }
u32 below_zero(V v) { return (u32)_mm_movemask_ps(f(fcgt(NO, v))) & 14; } // 8: the first of the three numbers, 4, 2
V yzx(V v) { return _mm_shuffle_epi32(v, 0x9C); } V zxy(V v) { return _mm_shuffle_epi32(v, 0x78); }
V cross(V a, V b) { return fnms(zxy(a), yzx(b), fm(yzx(a), zxy(b))); }
V dot(V a, V b) { return sum842(fm(a, b)); }
V over(V a, V b) { const V g = recip(b), t = fm(a, g); return fma(fnms(t, b, a), g, t); } // a / b
struct Rows { V n[3]; Rows(V a, V b, V c) { const __m128 no = _mm_setzero_ps(), p = _mm_unpackhi_ps(f(c), f(a)), q = _mm_unpacklo_ps(f(c), f(a)); n[0] = i(_mm_unpackhi_ps(f(b), p)); n[1] = i(_mm_unpacklo_ps(_mm_unpackhi_ps(no, f(b)), p)); n[2] = i(_mm_unpackhi_ps(_mm_unpacklo_ps(no, f(b)), q)); }
    V operator()(V v) const { return fma(z(v), n[2], fma(y(v), n[1], fm(x(v), n[0]))); } }; // the three columns of a rotation, turned: it goes the other way
struct Place { V c[4]; Place(const Run& r, u32 at) : c{ r.q(at), r.q(at + 16), r.q(at + 32), r.q(at + 48) } {} V operator()(V v) const { return fma(z(v), c[2], fma(y(v), c[1], fma(x(v), c[0], c[3]))); } };

// ---- the shapes
u8* hull(const Run& r, u32 shape, u32 block) { return r.at(r.w(shape + 64) + block * 48); } // its corners, by fours: x, y, z. Read where they lie: nobody writes them
V corner(const Run& r, u32 shape, u32 number) { u8* const p = hull(r, shape, number >> 2) + (number & 3) * 4; return _mm_setr_epi32((int)(NAME | number), (int)ld32(p + 32), (int)ld32(p + 16), (int)ld32(p)); }
V support(Run& r, u32 shape, V d) { // the corner that lies farthest along d
    switch (kind(r, shape)) {
    case 5: { // a triangle, with how thick it is
        const V t = Rows(r.q(shape + 32), r.q(shape + 48), r.q(shape + 64))(d), two = turn(t, 8), one = turn(t, 4), extra = r.q(shape + 80); const bool last = more(two, one); u32 k = more(t, last ? two : one) ? 0 : last ? 2 : 1; V v = r.q(shape + 32 + k * 16);
        if (more(dot(d, extra), NO)) { k += 3; v = fa(v, extra); } return named(v, k); }
    case 6: { const V v = _mm_xor_si128(_mm_and_si128(d, num(0x80000000)), r.q(shape + 32)); return named(v, below_zero(v)); }
    case 7: { const V a = r.q(shape + 32), b = r.q(shape + 48); return more(NO, dot(fs(b, a), d)) ? named(a, 0) : named(b, 16); }
    case 8: {
        const u32 n = r.w(shape + 68); u8* p = hull(r, shape, 0); const V dx = x(d), dy = y(d), dz = z(d); V best = num(0xFF7FFFED), which = NO, at = _mm_setr_epi32(3, 2, 1, 0); const auto four = [](const u8* p) { return rev(_mm_loadu_si128((const V*)p)); };
        for (u32 i = 0; i < n; i++, p += 48, at = _mm_add_epi32(at, _mm_set1_epi32(4))) { const V t = fma(dz, four(p + 32), fma(dx, four(p), fm(dy, four(p + 16)))), m = fcgt(t, best); which = selb(which, at, m); best = selb(best, t, m); }
        const V b = turn(best, 4), c = turn(best, 8), e = turn(best, 12); const bool ab = more(best, b), cd = more(c, e); const bool first = more(ab ? best : b, cd ? c : e); return corner(r, shape, (u32)w0(turn(which, first ? ab ? 0 : 4 : cd ? 8 : 12))); }
    case 13: if ((int)r.w(shape + 28) > 0) r.call(0xC3A0, shape, r.w(shape + 28)); return fa(support(r, shape + 48, d), r.q(shape + 32)); // another one, moved
    case 14: { if ((int)r.w(shape + 28) > 0) r.call(0xBC78, shape, r.w(shape + 28)); const Place p(r, shape + 32); const V v = support(r, shape + 96, Rows(p.c[0], p.c[1], p.c[2])(d)); return with_name(p(v), v); } // turned and moved
    }
    Frame frame(r, 48); r.call(r.w(KINDS + kind(r, shape) * 64), shape, d, frame.at + 32); return r.q(frame.at + 32);
}
void corners(Run& r, u32 shape, u32 numbers, u32 n, V* to) { // those with these numbers
    const u32 k = kind(r, shape); if ((int)n <= 0) return;
    switch (k) {
    case 5: for (u32 i = 0; i < n; i++) { const u32 c = r.h(numbers + i * 2); to[i] = named(fma(r.q(shape + 80), num(r.w(0x256E0 + c * 4)), r.q(shape + 32 + r.w(0x26EB0 + c * 16) * 16)), c); } return;
    case 6: for (u32 i = 0; i < n; i++) { const u32 c = r.h(numbers + i * 2); to[i] = named(fm(r.q(shape + 32), r.q(0x255F0 + c * 8)), c); } return;
    case 7: for (u32 i = 0; i < n; i++) { const u32 c = r.h(numbers + i * 2); to[i] = named(r.q(shape + 32 + c), c); } return;
    case 8: for (u32 i = 0; i < n; i++) to[i] = corner(r, shape, r.h(numbers + i * 2)); return;
    case 13: { if ((int)r.w(shape + 28) > 0) r.call(0xC3A0, shape, r.w(shape + 28)); corners(r, shape + 48, numbers, n, to); const V by = r.q(shape + 32); for (u32 i = 0; i < n; i++) to[i] = fa(to[i], by); return; }
    case 14: { if ((int)r.w(shape + 28) > 0) r.call(0xBC78, shape, r.w(shape + 28)); corners(r, shape + 96, numbers, n, to); const Place p(r, shape + 32); for (u32 i = 0; i < n; i++) to[i] = with_name(p(to[i]), to[i]); return; }
    }
    Frame frame(r, n * 16 + 32); r.call(r.w(KINDS + k * 64 + 4), shape, numbers, n, frame.at + 32); for (u32 i = 0; i < n; i++) to[i] = r.q(frame.at + 32 + i * 16);
}

// ---- the way between two convex shapes, by the simplex that comes nearest to the origin (programs: 1AF38, 1BEE0)
// The program's own record of it, 464 bytes, for what is still left to it: +0, +10 how many corners of A and B, +20, +30 a corner that need not be asked for again, +50 has it changed, +60 A's corners, +E0 B's as A sees them, +120 B's own, +160 the way,
// +170 the nearest points of two edges, +1A0 on which side of a triangle's edges, +1B0 how many of B's there were, +1C0 8, -8: the shape that gives no new corner this time.
struct Simplex {
    V at[29] = {}; V* const A = at + 6, * const B = at + 14, * const own = at + 18; V& way = at[22], * const nearest = at + 23, & sides = at[26]; int na, nb;
    void put(const Run& r, u32 to) { at[0] = num(na); at[1] = num(nb); for (u32 i = 0; i < 29; i++) r.q(to + i * 16, at[i]); }
    void get(const Run& r, u32 from) { for (u32 i = 0; i < 29; i++) at[i] = r.q(from + i * 16); na = (int)w0(at[0]); nb = (int)w0(at[1]); }
};
u32 two_edges(V p, V d, V q, V e, V out[3]) { // 1, 2: at the end of the first one, at its beginning; 4, 8: of the second (program: 24E10)
    const V a = fs(q, p), de = dot(d, e), ee = dot(e, e), dd = dot(d, d), ea = dot(e, a), da = dot(d, a), one = fone(), de2 = fm(de, de), all = fm(dd, ee), det = fs(all, de2), top = fms(da, ee, fm(de, ea)), size = andc(det, num(0x80000000)); u32 what = 1; V s = one, t;
    if (more(fm(size, size), fm(size, top))) { what = 2; s = NO; if (more(top, NO)) { if (more(size, fm(fa(all, de2), fm(num(0x34000000), num(0x41000000))))) { s = over(top, size); what = 0; } else { s = one; what = 1; } } }
    const V tt = fms(s, de, ea); bool inside = false; if (more(ee, tt)) { if (more(tt, NO)) { t = over(tt, ee); inside = true; } else { t = NO; what = 8; } } else { t = one; what = 4; }
    if (!inside) { const V ss = fma(t, de, da); if (more(ss, NO)) { if (more(dd, ss)) s = over(ss, dd); else { what |= 1; s = one; } } else { what |= 2; s = NO; } }
    const V b = fma(e, x(t), q); out[0] = fma(d, x(s), p); out[1] = fs(out[0], b); out[2] = dot(out[1], out[1]); return what;
}
u32 which_side(Simplex& s, V p, V* t, V* own) { // of the three edges of a triangle; 14: over it, and then the way is its normal (program: 1A0A8)
    const V a = fs(t[1], t[0]), b = fs(t[2], t[1]), c = fs(t[0], t[2]), n = cross(b, c); s.sides = of(dot(cross(fs(p, t[1]), b), n), dot(cross(fs(p, t[2]), c), n), dot(cross(fs(p, t[0]), a), n), NO); const u32 in = below_zero(s.sides);
    s.way = n; if (in != 14 || !more(NO, dot(n, fs(s.A[0], s.B[0])))) return in;
    s.way = fs(NO, n); std::swap(t[0], t[1]); if (own) std::swap(own[0], own[1]); s.sides = _mm_shuffle_epi32(s.sides, 0xB4); s.at[5] = num(1); return in;
}
// The corners that do not count are left out, and the way is square to what is left: 0. 1: it has them on both sides, and there is nothing to be left out
bool fewer(Run& r, Simplex& s, u32 S) {
    V* const A = s.A, * const B = s.B, * const own = s.own; int& na = s.na, & nb = s.nb;
    const auto done = [&] { s.at[27] = num(nb); return false; }; const auto drop_b = [&](int k) { nb--; B[k] = B[nb]; own[k] = own[nb]; }; const auto drop_a = [&](int k) { na--; A[k] = A[na]; };
    const auto left_to_it = [&](u32 fn, auto... args) { s.put(r, S); const u32 v = r.call(fn, args...); s.get(r, S); return v; };
    const auto three = [&](V p, V* t, bool of_b, bool& again) { // a corner and a triangle. again: an edge is left
        const u32 in = which_side(s, p, t, of_b ? own : nullptr); if (in == 14) return true; const int k = (int)(signed char)r.b(0x25E70 + in); const auto drop = [&](int c) { if (of_b) drop_b(c); else drop_a(c); };
        if (k < 0) { drop(k + 8 > 3 ? 1 : k + 8); again = false; return false; }
        const int first = (int)(signed char)r.b(0x25E80 + k), second = (int)(signed char)r.b(0x25E80 + k + 2); const V d = fs(p, t[k]), e = fs(t[first], t[k]), g = fs(t[second], t[k]); again = true;
        if (!more(NO, dot(d, e))) { drop(second); return false; } const V m = dot(d, g); drop(first); if (more(NO, m)) drop(second == 2 ? first : second); return false; };
    for (;;) switch (na << 4 | nb) {
    case 0x11: s.way = fs(A[0], B[0]); return done();
    case 0x14: { s.put(r, S); const int k = (int)r.call(0x19C50, S + 96, S + 224, num(0x3F800000)); s.get(r, S); if (k < 0) return true; drop_b(k); } [[fallthrough]];
    case 0x13: { bool again = false; if (three(A[0], B, true, again)) return done(); if (again) continue; } [[fallthrough]];
    case 0x12: { const V e = fs(B[1], B[0]), p = fs(B[0], A[0]), q = fs(B[1], A[0]); const bool n0 = more(NO, dot(p, e)), n1 = more(NO, dot(q, e)); if (n0 != n1) { s.way = cross(e, cross(q, p)); return done(); } if (n1) { B[0] = B[1]; own[0] = own[1]; } nb--; s.way = fs(A[0], B[0]); return done(); }
    case 0x41: { s.put(r, S); const int k = (int)r.call(0x19C50, S + 224, S + 96, num(0xBF800000)); s.get(r, S); if (k < 0) return true; drop_a(k); } [[fallthrough]];
    case 0x31: { bool again = false; if (three(B[0], A, false, again)) return done(); if (again) continue; } [[fallthrough]];
    case 0x21: { const V e = fs(A[1], A[0]), p = fs(A[0], B[0]), q = fs(A[1], B[0]); const bool n0 = more(NO, dot(p, e)), n1 = more(NO, dot(q, e)); if (n0 != n1) { s.way = cross(cross(q, p), e); return done(); } if (n1) A[0] = A[1]; na--; s.way = fs(A[0], B[0]); return done(); }
    case 0x23: case 0x32: { const bool b = nb == 3; const u32 what = b ? left_to_it(0x1AA58, S, S + 96, S + 224, S, S + 16, w0(s.at[27]) == 2 ? 0x01000000u : 0u, 8u) : left_to_it(0x1AA58, S, S + 224, S + 96, S + 16, S, w0(s.at[27]) == 2 ? 0x01000000u : 0u, (u32)-8); if (what == 1) return true; if (what != 2) return done(); } [[fallthrough]];
    case 0x22: {
        const V d = fs(A[1], A[0]), e = fs(B[1], B[0]); const u32 what = two_edges(A[0], d, B[0], e, s.nearest);
        if (!what) { const V n = cross(d, e); s.way = _mm_xor_si128(n, _mm_and_si128(x(dot(n, fs(A[0], B[0]))), num(0x80000000))); return done(); }
        if (what & 1) { na = 1; A[0] = A[1]; } else if (what & 2) na = 1; if (what & 4) { nb = 1; B[0] = B[1]; own[0] = own[1]; } else if (what & 8) nb = 1; continue; }
    default: return true;
    }
}
V way_between(Run& r, Simplex& s, u32 S, u32 a, u32 b, u32 place) { // the way, one metre long, and how far. place: B as A sees it
    const Place T(r, place); const Rows back(T.c[0], T.c[1], T.c[2]); int& na = s.na, & nb = s.nb; for (int k = 0; k < nb; k++) s.B[k] = T(s.own[k]); V tol = num(0x2EDBE6FE); u32 took = 0; bool odd = false;
    for (;;) {
        s.at[28] = NO; tol = fa(tol, tol); const int had = na + nb; s.at[5] = num(took); const bool end = fewer(r, s, S); took = w0(s.at[5]) | (u32)(na + nb - had); const V v = s.way, len = dot(v, v), ahead = dot(fs(s.A[0], s.B[0]), v), least = fm(tol, len), minus = fs(NO, v), to = back(v);
        if (end || !more(fm(ahead, andc(ahead, num(0x80000000))), least) || !(more(len, tol) || same_number(len, tol))) { s.at[5] = num(took); s.put(r, S); r.call(0x1A5C8, S, a, b, place); s.get(r, S); took = w0(s.at[5]); break; } // they touch, or are in each other
        const int extra = (int)w0(s.at[28]); const auto farther = [&](V p, V than, V along) { const V d = dot(fs(p, than), along); return !more(least, fm(d, andc(d, num(0x80000000)))); }; bool new_a = na != (int)w0(s.at[2]) && extra != 8, new_b = nb != (int)w0(s.at[3]) && extra != -8;
        if (new_a) { const V p = support(r, a, minus); s.A[na] = p; new_a = farther(p, s.A[0], minus) && (na != 3 || farther(p, s.A[2], minus)) && (na != 2 || farther(p, s.A[1], minus)); }
        if (new_b) { const V p = support(r, b, to); s.own[nb] = p; new_b = farther(p, s.own[0], to) && (nb != 3 || farther(p, s.own[2], to)) && (nb != 2 || farther(p, s.own[1], to)); }
        odd = !odd; const bool take_a = new_a && (odd || !new_b), take_b = new_b && !(take_a && odd); if (take_b) { s.B[nb] = T(s.own[nb]); nb++; } if (take_a) na++; if (!take_a && !take_b) break; took = 1; // one at a time
    }
    s.at[5] = num(took); const V len = dot(s.way, s.way), n = pref(w0(len)), g = rsqrt(n), scale = w0(n) ? x(fma(fnms(n, fm(g, g), fone()), fm(g, num(0x3F000000)), g)) : NO, v = fm(s.way, scale); return set_w(v, dot(fs(s.A[0], s.B[0]), v));
}
void remember(const Run& r, const Simplex& s, u32 mem) { // the corners it ended with: the greatest number first, and the others so that a triangle keeps its sense (program: 194A8)
    r.b(mem + 8, (u32)s.na); r.b(mem + 9, (u32)s.nb); const auto side = [&](const V* p, int n, u32 to) {
        const auto name = [&](int k) { return (u32)_mm_cvtsi128_si32(p[k]) & 0xFFFF; }; u32 most = name(0), other = 0; if (n > 1) { u32 at = 0; other = name(1); if (other > most) { std::swap(most, other); at = 1; }
            if (n > 2) { const u32 third = name(2); u32 last = third; if (third > most) { last = most; most = third; at++; } if (at == 1) std::swap(last, other); r.h(to + 4, last); } r.h(to + 2, other); } r.h(to, most); };
    side(s.A, s.na, mem); side(s.own, s.nb, mem + (u32)s.na * 2);
}

// ---- what the two keep between the steps (program: 18D58): +8, +9 how many corners it ended with, +0 their numbers, +A which need not be asked for again, +B flags, +C, +D how many corners of each the contacts stand on, +E how many contacts; +10 eight bytes a contact, then the corners.
// Unpacked: +0, +10, +20 those three numbers, +30 the contacts, 64 bytes each: +0, +10 on how many corners of each, +20 the number of the point, +30 which corners, a byte each: place in the list * 16; +130 where the numbers of the corners are
constexpr u32 PLACES = 304;
bool known(const Run& r, u32 M, u32 mem) { // is there a contact on the corners it ended with? It goes to the front (program: 1F230)
    const u32 na = r.b(mem + 8), nb = r.b(mem + 9), n = r.w(M + 32), numbers = r.w(M + PLACES); const auto of_place = [&](u32 at) { return r.h(numbers + (r.b(at) >> 3)); };
    for (u32 i = 0; i < n; i++) { const u32 c = M + 48 + i * 64; if (r.w(c) != na || r.w(c + 16) != nb) continue; u32 k = 0; while (k < na + nb && (k > 3 || of_place(c + 48 + k) == r.h(mem + k * 2))) k++; if (k < na + nb) continue; // (at least two)
        if (i) for (u32 k = 0; k < 64; k += 16) { const V v = r.q(c + k); r.q(c + k, r.q(M + 48 + k)); r.q(M + 48 + k, v); } return true; }
    if (na != 1 && nb != 1) return false;
    for (u32 i = 0; i < n; i++) { const u32 c = M + 48 + i * 64, ca = r.w(c); if ((ca == 1 && na == 1 && of_place(c + 48) == r.h(mem)) || (nb == 1 && r.w(c + 16) == 1 && of_place(c + 48 + ca) == r.h(mem + na * 2))) { r.q(c, NO); r.q(c + 16, NO); break; } } // it stands on a corner of one: it is made anew
    return false;
}
struct Two { u32 a, b, motion_a, motion_b, all; V ra, rb; Two(const Run& r, u32 in) : a(r.w(r.w(in))), b(r.w(r.w(in + 16))), motion_a(r.w(r.w(in) + 32)), motion_b(r.w(r.w(in + 16) + 32)), all(r.w(in + 32)), ra(r.one(a + 16)), rb(r.one(b + 16)) {} };
void contacts_again(Run& r, const Two& t, u32 in, u32 M, V plane, u32 first, u32 out) { // those there are, as the two lie now
    Frame frame(r, 368); const u32 W = frame.at + 32, na = r.w(M), nb = r.w(M + 16), numbers = r.w(M + PLACES); V p[16]; const V most = r.one(t.all + 32), wide = fa(fa(most, t.ra), t.rb);
    const Place of_a(r, t.motion_a), of_b(r, t.motion_b); corners(r, t.a, numbers, na, p); for (u32 i = 0; i < na; i++) r.q(W + i * 16, of_a(p[i])); corners(r, t.b, numbers + na * 2, nb, p); for (u32 i = 0; i < nb; i++) r.q(W + (na + i) * 16, of_b(p[i]));
    r.q(W + 256, plane); r.q(W + 272, t.ra); r.q(W + 288, t.rb); r.q(W + 304, most); r.q(W + 320, fm(wide, wide)); r.call(0x202A8, M, W, first, out, r.q(in + 48));
}
void nearest_contact(Run& r, u32 in, u32 mem, u32 M, u32 sep, u32 out) { // program: 1C828
    const Two t(r, in); Frame frame(r, 544); const u32 S = frame.at + 80, P = frame.at + 32, N = frame.at + 48; r.b(mem + 11, r.b(mem + 11) & ~16u); const auto forget = [&] { r.call(0x1F618, M, r.q(in + 48), r.q(out + 16)); };
    { // the nearest points (program: 1BEE0)
        Simplex s; s.na = r.b(mem + 8); s.nb = r.b(mem + 9); s.at[2] = num(r.b(mem + 10) >> 4); s.at[3] = num(r.b(mem + 10) & 15); corners(r, t.a, mem, s.na, s.A); corners(r, t.b, mem + s.na * 2, s.nb, s.own);
        const V v = way_between(r, s, S, t.a, t.b, in + 64), w = turn(v, 12); if (w0(s.at[5])) remember(r, s, mem); const V c0 = r.q(t.motion_a), c1 = r.q(t.motion_a + 16), c2 = r.q(t.motion_a + 32), far_ = fs(fs(w, t.ra), t.rb);
        const V plane = set_w(fma(z(v), c2, fma(y(v), c1, fm(x(v), c0))), far_); r.q(sep, plane); if (!more(r.one(t.all + 32), far_)) { if (r.w(M + 32)) forget(); return; }
        const V to_b = x(fs(t.rb, w)), p = s.nb == 1 ? fma(v, x(t.rb), s.B[0]) : fma(v, to_b, s.na == 1 ? s.A[0] : s.nearest[0]); r.q(P, fma(z(p), c2, fma(y(p), c1, fma(x(p), c0, r.q(t.motion_a + 48))))); r.q(N, plane);
    }
    if (kind(r, t.b) == 5) { // a triangle: does it touch its inside, or an edge that another one has too?
        const u32 what = r.call(r.w(KINDS + 5 * 64 + 8), t.b, mem + 2 * r.b(mem + 8), mem + 9, P, t.motion_b, t.a, t.motion_a, N); if (!what) { forget(); return; } if (what == 1) r.b(mem + 11, r.b(mem + 11) | 16); }
    const u32 begin = r.w(out); const bool had = known(r, M, mem); const V plane = r.q(N); if (r.w(M + 32) > (u32)had) contacts_again(r, t, in, M, plane, had, out);
    const u32 to = r.w(out); r.q(to, r.q(P)); r.q(to + 16, plane); if (had) { r.q(to + 32, r.q(M + 80)); r.all(out, to + 48); return; }
    const u32 quality = r.w(t.all + 208); if (!more(r.one(quality + (r.b(mem + 8) + r.b(mem + 9) == 4 ? 4 : 8)), pref(w0(turn(r.q(sep), 12))))) return; // near enough for a new one
    const u32 what = r.call(0x1F718, M, r.q(in), r.q(in + 16), r.q(in + 32), out, mem, to, begin, r.q(in + 48), r.b(t.all + 244)); if (what == 6) { r.all(out, r.w(out) - 48); return; } if (what != 4) return;
    if (r.w(to + 32) == 0xFFFF) { const u32 got = r.call(0x6480, r.q(in + 48), r.q(in), r.q(in + 16), r.q(in + 32), out, mem, to) & 0xFFFF; r.all(to + 32, got); if (got == 0xFFFF) { r.call(0x1F168, M, 0u); return; } r.all(M + 80, got); }
    r.all(out, r.w(out) + 48);
}
u32 compare(Run& r, u32 in, u32 entry, u32 mem, u32 sep, u32 out) {
    Frame frame(r, 416); const u32 M = frame.at + 32, n = r.b(mem + 14); r.all(M, r.b(mem + 12)); r.all(M + 16, r.b(mem + 13)); r.all(M + 32, n); r.w(M + PLACES, mem + 16 + n * 8); for (u32 i = 0; i < n; i++) { const u32 c = M + 48 + i * 64, p = mem + 16 + i * 8; r.all(c, r.b(p)); r.all(c + 16, r.b(p + 1)); r.all(c + 32, r.h(p + 2)); r.w(c + 48, r.w(p + 4)); }
    const u32 all = r.w(in + 32), quality = r.w(all + 208); const V d = r.one(in + 128); bool look = false;
    if (r.w(quality + 16)) { // will they touch in this step?
        const auto length = [&](u32 t) { while (const u32 up = r.w(t + 48)) t = up; return r.q(t + 80); }; const V a = length(r.w(in)), b = length(r.w(in + 16)), least = selb(a, b, fcgt(a, b)), w = turn(r.q(sep), 12); const auto bound = [&](u32 k) { const V v = r.q(k), p = fm(least, v), q = fma(least, turn(v, 4), w); return selb(p, q, fcgt(p, q)); };
        if (const V p = bound(quality + 32); more(p, d)) { r.call(0x1D680, in, least, p, bound(quality + 48), mem, sep, out); look = true; }
    }
    if (look || !more(d, r.one(quality + 12)) || r.b(mem + 11) & 16) nearest_contact(r, in, mem, M, sep, out);
    else { r.w(sep + 12, w0(d)); if (n) contacts_again(r, Two(r, in), in, M, r.q(sep), 0, out); }
    const u32 na = r.w(M), nb = r.w(M + 16), left = r.w(M + 32); r.b(entry + 2, left); r.b(mem + 12, na); r.b(mem + 13, nb); r.b(mem + 14, left); for (u32 i = 0; i < left; i++) { const u32 c = M + 48 + i * 64, p = mem + 16 + i * 8; r.b(p, r.w(c)); r.b(p + 1, r.w(c + 16)); r.h(p + 2, r.w(c + 32)); r.w(p + 4, r.w(c + 48)); }
    return mem + (((na & 255) + (nb & 255) + (left & 255) * 4) * 2 + 31 & ~15u);
}
bool f18d58(native::Call& a) { const u32 in = a.word(3), entry = a.word(4), mem = a.word(5), sep = a.word(6), out = a.word(7); u32 end; { Run r(a); end = compare(r, in, entry, mem, sep, out); } a.c.r[3] = kz::spu_pref(end); return true; }
const native::Add add = native::Function{ "elf01", 0x18D58, "KZ_COLLIDE_WHOLE", "collisions, two convex shapes", f18d58 };
}
