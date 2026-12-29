// Havok's program for collisions (elf01, hkpCollide), done natively: KZ_COLLIDE_WHOLE=1. After an explosion the main thread waits for it: each piece of debris is held against the level around it.
// Right to the last bit, but for Havok's stopwatch: the program notes the time at some 160 places of a run and puts the notes out if there is room for them. These functions make no notes, so now and then there is.
#include "havok.h"
#include <algorithm>
#include <utility>
using namespace havok;

namespace collide_whole {
constexpr u32 ROOM = 0x27230, BLOCKS = 0x27210, KINDS = 0x26A80, FILTER = 0x261B0; // in the program's local store: where free room begins, its blocks of memory, 64 bytes of functions for each kind of shape, the function that says whether two things touch at all

u32 there(u32 ea) { return ld32(g_mem + ea); }

// ---- how things lie
void turned_back(const Run& r, u32 to, u32 a, u32 b) { // b as a sees it: three columns and a place each
    const V a0 = r.q(a), a1 = r.q(a + 16), a2 = r.q(a + 32); const __m128 lo = _mm_unpackhi_ps(f(a2), f(a0)), hi = _mm_unpacklo_ps(f(a2), f(a0)); // (words) x of 0 and 2, y of 0 and 2; z and w
    const V p = i(lo), h = i(hi), n0 = shufb(p, a1, K(0x00010203, 0x10111213, 0x04050607, 0x14151617)), n1 = shufb(p, a1, K(0x08090A0B, 0x14151617, 0x0C0D0E0F, 0x00010203)), n2 = shufb(h, a1, K(0x00010203, 0x18191A1B, 0x04050607, 0x00010203));
    for (int k = 2; k >= 0; k--) { const V v = r.q(b + k * 16); r.q(to + k * 16, fma(z(v), n2, fma(y(v), n1, fm(x(v), n0)))); }
    const V d = fs(r.q(b + 48), r.q(a + 48)); r.q(to + 48, fma(z(d), n2, fma(y(d), n1, fm(x(d), n0))));
}
void other_way(const Run& r, u32 to, u32 from) { // the inverse
    const V c0 = r.q(from), c1 = r.q(from + 16), c2 = r.q(from + 32), no = _mm_setzero_si128(), o0 = of(c0, c1, c2, no), o1 = of(turn(c0, 4), turn(c1, 4), turn(c2, 4), no), o2 = of(turn(c0, 8), turn(c1, 8), turn(c2, 8), no), d = fs(no, r.q(from + 48));
    r.q(to, o0); r.q(to + 16, o1); r.q(to + 32, o2); r.q(to + 48, fma(z(d), o2, fma(y(d), o1, fm(x(d), o0))));
}
void from_rotation(V v, V o[3]) {
    const V one = fone(), no = _mm_setzero_si128(), qy = turn(v, 4), qz = turn(v, 8), qw = turn(v, 12), x2 = fa(v, v), y2 = fa(qy, qy), z2 = fa(qz, qz), xx = fm(v, x2), xw = fm(x2, qw), yy = fm(qy, y2), zz = fm(qz, z2), yw = fm(y2, qw), zw = fm(z2, qw), xz = fm(v, z2), xy = fm(v, y2), yz = fm(qy, z2);
    o[0] = of(fs(one, fa(yy, zz)), fa(xy, zw), fs(xz, yw), no); o[1] = of(fs(xy, zw), fs(one, fa(xx, zz)), fa(yz, xw), no); o[2] = of(fa(xz, yw), fs(yz, xw), fs(one, fa(xx, yy)), no);
}
V unit(V v, V len2) { const V g = rsqrt(len2), s = fma(fnms(len2, fm(g, g), fone()), fm(g, num(0x3F000000)), g); return w0(len2) == 0 ? _mm_setzero_si128() : x(s); } // what makes v one long; 0 for nothing
void at_time(const Run& r, u32 motion, V t, V dt, u32 to) { // where a thing is between the two ends of the step
    const V p0 = r.q(motion), p1 = r.q(motion + 16), q0 = r.q(motion + 32), q1 = r.q(motion + 48), k = fm(fa(dt, fs(t, turn(p0, 12))), x(turn(p1, 12))), s = fa(q0, q1), l = fm(s, s), n = fa(fa(l, turn(l, 8)), turn(fa(l, turn(l, 8)), 4));
    const V e = fma(n, num(0xBE000000), num(0x3F400000)), m = fm(e, fma(e, fm(e, fm(n, num(0xBF000000))), num(0x3FC00000))), mid = fm(s, x(m)), one = fone(); V v;
    if (more(num(0x3F000000), k)) { const V g = x(fa(k, k)); v = fma(g, mid, fm(fs(one, g), q0)); } else { const V g = x(fs(fa(k, k), one)); v = fma(g, q1, fm(fs(one, g), mid)); }
    const V l2 = fm(v, v), l3 = fa(l2, turn(l2, 8)); v = fm(v, unit(v, fa(l3, turn(l3, 4)))); V o[3]; from_rotation(v, o); r.q(to, o[0]); r.q(to + 16, o[1]); r.q(to + 32, o[2]);
    const V g = x(k), place = fma(g, p1, fm(fs(one, g), p0)), c = r.q(motion + 64); r.q(to + 48, fs(place, fma(z(c), o[2], fma(y(c), o[1], fm(x(c), o[0])))));
}

// ---- blocks of memory in the game's memory, by size; the program keeps up to eight of each
u32 block_kind(const Run& r, u32 all, u32 size) { return size <= 0x200 ? (u32)(signed char)r.b(all + size + 0x3A4) : r.w(all + ((int)(size - 1) >> 10) * 4 + 0x5A8); }
u32 take(const Run& r, u32 size) {
    const u32 all = r.w(BLOCKS), k = block_kind(r, all, size), list = all + k * 48 + 48, n = r.w(list + 32); if (!n) return r.call(0x10730, all, size); r.all(list + 32, n - 1); return r.w(list + (n - 1) * 4);
}
void give(const Run& r, u32 ea, u32 size) {
    if (!ea) return; const u32 all = r.w(BLOCKS), k = block_kind(r, all, size), list = all + k * 48 + 48, n = r.w(list + 32); if ((int)r.w(all + 36) <= (int)n) { r.call(0xFB80, all, k, ea); return; } r.w(list + n * 4, ea); r.all(list + 32, n + 1);
}

// ---- the things that lie in a mesh near another thing (program: 15688)
// A list of entries in the game's memory, in pieces of 512 bytes, in the order of their names: +0 how many bytes, +10 the entries. An entry: +0 what it is, +1 which way of comparing the two shapes, +2 how many contacts, +3 its bytes, +8 its name,
// +C when they were last seen apart, +10 along what and how far. What it is: 0 and 1 nothing to do, 2 compared each time, 3 the same with the two the other way round, 4 and 5 like these but not while they are apart, 6 nothing to do.
// Input (176 bytes): +0 thing A, +10 thing B, +20 what goes for all, +30, +40 B as A sees it, +80 how far apart, +90 what makes addresses in the local store ones of the game, +A0 how they move. A thing: +0 its shape, +10 the shape's name, +20 its motion, +30 whose part it is.
// Output: +0 where the next contact goes, 48 bytes each; from +C20 on the moment they will touch.
constexpr u32 INPUT = 176, PIECE = 512, WAYS = 656; // WAYS: 32 bytes for each way of comparing: +0 compare, -4 look how far apart, -8 forget the contacts, -C an entry goes, -10 a new entry, +8 1 or 2 (2: the other way round)
void swapped(const Run& r, u32 from, u32 to) { r.q(to, r.q(from + 16)); r.q(to + 32, r.q(from + 32)); r.q(to + 144, r.q(from + 144)); r.q(to + 48, r.q(from + 48)); r.q(to + 160, _mm_xor_si128(r.q(from + 160), signs())); r.q(to + 16, r.q(from)); other_way(r, to + 64, from + 64); }
void begin_of_step(const Run& r, u32 from, u32 at, u32 to) { // the input as it was when the step began. at: 256 bytes for the two things and where they were
    const u32 a = r.w(from), b = r.w(from + 16); const V t = r.one(r.w(from + 32) + 144), no = _mm_setzero_si128(); at_time(r, r.w(a + 32) + 64, t, no, at + 128); at_time(r, r.w(b + 32) + 64, t, no, at + 192);
    r.all(to, at); r.all(to + 16, at + 64); r.q(to + 48, r.q(from + 48)); r.q(to + 32, r.q(from + 32)); r.q(at + 16, r.q(a + 16)); r.q(at, r.q(a)); r.all(at + 32, at + 128); r.all(at + 48, a); r.all(at + 96, at + 192); r.all(at + 112, b); turned_back(r, to + 64, at + 128, at + 192);
}
void swap_contacts(const Run& r, u32 out, u32 from, V moment) { // contacts from there on, and the moment of touching if it is a new one, were found the other way round
    for (; from < r.w(out); from += 48) { const V n = r.q(from + 16), p = r.q(from); r.q(from + 16, _mm_xor_si128(n, signs())); r.q(from, fma(n, u(n), p)); }
    if (same_number(moment, r.one(out + 3136))) return; const u32 m = out + 0xC20, k = m + 64; r.q(m + 16, _mm_xor_si128(r.q(m + 16), signs())); const u32 v = r.b(k + 10); r.b(k + 10, v << 4 & 0xF0 | v >> 4); const u32 na = r.b(k + 8), nb = r.b(k + 9); r.b(k + 8, nb); r.b(k + 9, na);
    const u32 last = (na + nb - 1) * 2, first = r.h(k); r.h(k, r.h(k + last)); r.h(k + last, first); if (na == 2 && nb == 2) { const u32 s = r.h(k + 2); r.h(k + 2, r.h(k + 4)); r.h(k + 4, s); }
}
u32 memory_bytes(const Run& r, u32 m) { return (r.b(m + 12) + r.b(m + 13) + r.b(m + 14) * 4) * 2 + 16; } // what the comparison of two convex shapes keeps: the corners it ended with, by halfwords; rounded up to 16 bytes
struct Entries { // a list that is read and written again at the same time
    const Run& r; const u32 track; u32 old, fresh, piece[2], out[2]; u32 next = 1, written = 0, ea, src, src_end, e; bool more_out = false; // track: +0 where the addresses of the pieces are, +4 how many, +8 for how many there is room (negative: they follow at +C)
    void open(u32 room) { // room: 1000 bytes
        old = room; fresh = room + 0x400; piece[0] = room + 0x800; piece[1] = room + 0xA00; out[0] = room + 0xC00; out[1] = room + 0xE00; const u32 n = r.w(track + 4); if ((int)r.w(track + 8) >= 0) r.get(old, r.w(track), n * 4 + 15 & ~15u); else for (u32 i = 0; i < n; i++) r.w(old + i * 4, r.w(track + 12 + i * 4));
        ea = r.w(old); bring(piece[0], ea); begin(piece[0]); e = out[0] + 16; }
    void bring(u32 to, u32 from) { if (line_others) [[unlikely]] line_others(from, PIECE); const u32 n = std::min(there(from) + 31 & ~15u, PIECE); memcpy(r.ls + to, g_mem + from, n); } // what is in it; most have a few entries
    void begin(u32 p) { src = p + 16; src_end = p + r.w(p) + 16; }
    bool another() { if ((int)r.w(track + 4) <= (int)next) return false; bring(piece[1], r.w(old + next * 4)); give(r, r.w(old + next * 4), PIECE); next++; std::swap(piece[0], piece[1]); begin(piece[0]); return true; }
    void store() { r.w(out[0], e - (out[0] + 16)); r.w(fresh + written * 4, ea); const u32 used = e - out[0]; r.put(out[0], ea, used);
        if (!native::Job::leftovers) return; r.unread(ea + 4, 12); r.unread(ea + used, PIECE - used); // (what the rest held before)
        for (u32 p = out[0] + 16; p < e && r.b(p + 3); p += r.b(p + 3)) if (r.b(p) < 4) r.unread(ea + (p - out[0]) + 12, 4); else if ((r.b(p) & 14) == 4) { const u32 n = 32 + memory_bytes(r, p + 32); if (n < r.b(p + 3)) r.unread(ea + (p - out[0]) + n, r.b(p + 3) - n); } }
    bool room_for_next() { if ((int)(r.b(src + 3) + e - (out[0] + 16)) <= 416) return true; store(); ea = take(r, PIECE); std::swap(out[0], out[1]); written++; e = out[0] + 16; return false; } // false: it goes on in a new piece
    void keep() { const u32 n = r.b(src + 3); u32 i = 0; do r.q(e + i, r.q(src + i)); while ((i += 16) < (n & 0xF0)); src += n; } // the next old entry is one of the new list, too
    void close(u32 room) { store(); const u32 n = written + 1; r.w(track + 4, n); u32 flags = r.w(track + 8), have = flags & 0x3FFFFFFF, to = r.w(track); if ((int)n > (int)have) { if ((int)flags >= 0) give(r, to, have * 4); do have *= 2; while ((int)n > (int)have); to = take(r, have * 4); flags = have; r.w(track, to); } r.put(fresh, to, n * 4 + 15 & ~15u); r.w(track + 8, flags); r.q(ROOM, ai(r.q(ROOM), -0x1000)); }
};
bool apart(const Run& r, u32 in, u32 e, V& how_far) { // they have not come near enough since they were last looked at
    const V m = r.q(in + 160), d = fs(r.one(e + 28), fa(sum842(fm(m, r.q(e + 16))), u(m))); how_far = d; return !more(r.one(r.w(in + 32) + 32), d);
}
// names: which ones are near, in order, the last is FFFFFFFF; 0: the same as last time. With a mesh on both sides (one, mesh) a name is two words, A's and B's, and B's counts first; an entry has A's at +4
void list_against(Run& r, u32 track, u32 input, u32 one, u32 mesh, u32 names, u32 out) {
    struct Side { u32 mesh, part, shape, name = ~0u; }; const V before = r.q(ROOM); Frame frame(r, one ? 2416 : 2000); const u32 F = frame.at, in = one ? F + 464 : F + 400, other = one ? F + 640 : F + 576, then_a = one ? F + 336 : F + 272, then_b = one ? F + 208 : F + 144, step = one ? 8 : 4;
    Side A{ one, F + 80, F + 0x430 }, B{ mesh, one ? F + 144 : F + 80, one ? F + 0x530 : F + 752 }; r.q(ROOM, ai(before, 0x1000)); r.copy(in, input, INPUT); const u32 ways = r.w(r.w(in + 32)); bool have_a = false, have_b = false;
    const auto stands_for = [&](const Side& s, u32 at) { const u32 whole = r.w(at); r.all(at, s.part); r.q(s.part + 32, r.q(whole + 32)); r.all(s.part + 48, whole); }; if (one) stands_for(A, in); stands_for(B, in + 16); Entries l{ r, track }; l.open(w0(before)); r.all(in + 144, l.ea - l.out[0]);
    const auto way = [&](u32 e, int which) { return r.w(ways + r.b(e + 1) * 32 + WAYS + which); };
    const auto child = [&](Side& s, u32 name) { if (one && s.name == name) return; s.name = name; r.all(s.part, r.call(r.w(KINDS + r.w(s.mesh + 12) * 64 + 36), s.mesh, name, s.shape)); r.all(s.part + 16, name); };
    for (;;) {
        u32 name, first = ~0u; const u32 e = l.e; bool fresh = false; const u32 old = r.w(l.src + 8), old_first = r.w(l.src + 4); if (names) { name = r.w(names + step - 4); if (one) first = r.w(names); }
        if (!names) { name = old; first = old_first; l.keep(); }
        else if (name == old && (!one || first == old_first)) { l.keep(); names += step; }
        else if (name > old || (one && name == old && first > old_first)) { const u32 s = l.src; l.src += r.b(s + 3); r.call(way(s, -12), s, (r.b(s) & 14) == 4 ? s + 32 : s + 16, r.w(in + 48), r.w(out + 16), ways); goto next; } // no longer near
        else fresh = true;
        if (fresh) {
            const u32 meet = one ? r.call(r.w(FILTER + 16), r.w(in + 32), r.w(input), r.w(input + 16), one, mesh, first, name) : r.call(r.w(FILTER), r.w(in + 32), r.w(input), r.w(input + 16), mesh, name); names += step; r.w(e + 4, first); r.w(e + 8, name);
            if (!(meet >> 24)) r.w(e, 0x10);
            else {
                child(B, name); if (one) child(A, first); const u32 table = ways + r.w(r.w(r.w(in)) + 12) * 16 + r.w(r.w(r.w(in + 16)) + 12) + (r.w(r.w(in + 32) + 80) ? 256 : 0); r.b(e + 1, r.b(table)); r.b(e + 2, 0);
                const bool swap = way(e, 8) == 2; if (swap) swapped(r, in, other); const u32 kind = way(e, -4) ? 4 : 2; r.b(e, kind + swap); if (kind == 4) { r.w(e + 12, 0xBF800000); r.q(e + 16, _mm_setzero_si128()); } r.b(e + 3, r.call(way(e, -16), swap ? other : in, e, e + (kind == 4 ? 32 : 16)) - e);
            }
        }
        switch (const u32 kind = r.b(e)) {
        case 0: case 1: l.e = e + 16; break;
        case 2: child(B, name); if (one) child(A, first); l.e = r.call(way(e, 0), in, e, e + 16, 0u, out); r.b(e + 3, l.e - e); break;
        case 3: { swapped(r, in, other); child(B, name); if (one) child(A, first); const V moment = r.one(out + 3136); const u32 from = r.w(out); l.e = r.call(way(e, 0), other, e, e + 16, 0u, out); r.b(e + 3, l.e - e); swap_contacts(r, out, from, moment); break; }
        case 4: case 5: {
            const bool swap = kind == 5; if (swap) swapped(r, in, other); const u32 my = swap ? other : in, all = r.w(my + 32); V d; bool near_ = false;
            if (!same_number(r.one(e + 12), r.one(all + 144))) {
                const u32 quality = r.w(all + 208);
                if (!r.w(quality + 16)) { r.w(e + 12, r.w(all + 160)); d = fm(r.one(quality + 32), num(swap ? 0x3F000000 : 0x3DCCCCCC)); r.q(e + 16, _mm_setzero_si128()); r.w(e + 28, w0(d)); near_ = true; }
                else {
                    const u32 then = swap ? then_b : then_a, things = F + (one ? swap ? 816 : 1584 : swap ? 1264 : 1008); if (bool& have = swap ? have_b : have_a; !have) { begin_of_step(r, my, things, then); have = true; if (swap) { const u32 p = r.w(other + 16); r.q(things + 80, r.q(p + 16)); r.q(things + 64, r.q(p)); } }
                    child(B, name); if (one) child(A, first); const auto put = [&](u32 t, const Side& s) { r.all(t, r.w(s.part)); r.all(t + 16, s.name); }; put(swap ? things : things + 64, B); if (one) put(swap ? things + 64 : things, A); r.call(way(e, -4), then, e, e + 32, e + 16);
                }
            }
            if (!near_) { r.w(e + 12, r.w(r.w(my + 32) + 160)); if (apart(r, my, e, d)) { r.w(e + 28, w0(d)); if (!r.b(e + 2)) l.e = e + r.b(e + 3); else { l.e = r.call(way(e, -8), e, e + 32, r.w(my + 48), r.w(out + 16)); r.b(e + 3, l.e - e); } break; } }
            r.all(my + 128, w0(d)); child(B, name); if (one) child(A, first); const V moment = r.one(out + 3136); const u32 from = r.w(out); l.e = r.call(way(e, 0), my, e, e + 32, e + 16, out); r.b(e + 3, l.e - e); if (swap) swap_contacts(r, out, from, moment); break; }
        case 6: l.e = e + 32; break;
        }
    next:
        if (l.src == l.src_end && !l.another()) break;
        if (!l.room_for_next()) r.all(in + 144, l.ea - l.out[0]);
    }
    l.close(w0(before));
}

// ---- which triangles of a mesh, or parts of a thing, are near (programs: 13760, 14D98)
constexpr u32 NAMES = 0x400; // room for so many
u32 in_tree(const Run& r, u32 tree, V lo, V hi, u32 names, u32 room) { // tree: +14 its byte code, +20 where its box begins and how many steps a metre has
    const V o = r.q(tree + 32), scale = turn(o, 12), g = recip(scale), k = num(0x4B800000), n = fm(k, g), whole = x(pref(w0(fma(fnms(n, scale, k), g, n)))), end = fa(o, whole); lo = selb(lo, o, fcgt(o, lo)); hi = selb(end, hi, fcgt(end, hi));
    int a[3], b[3]; for (u32 i = 0; i < 3; i++) { const V at = r.one(tree + 32 + i * 4), s = pref(w0(scale)); a[i] = (int)w0(cflts<0>(fm(s, fs(pref(w0(turn(lo, i * 4))), at)))) - 1; b[i] = (int)w0(cflts<0>(fm(s, fs(pref(w0(turn(hi, i * 4))), at)))) + 1; }
    return triangles_near(r.t, r.ls, r.w(tree + 20), b, a, r.at(names), room);
}
void turned(const Run& r, u32 m, V n[3]) { const V a0 = r.q(m), a1 = r.q(m + 16), a2 = r.q(m + 32); n[0] = of(a0, a1, a2, turn(a1, 4)); n[1] = of(turn(a0, 4), turn(a1, 4), turn(a2, 4), a0); n[2] = of(turn(a0, 8), turn(a1, 8), turn(a2, 8), turn(a0, 8)); } // its rows
V across(V v, const V n[3]) { return fma(z(v), n[2], fma(y(v), n[1], fm(x(v), n[0]))); }
void box_of(const Run& r, u32 shape, u32 where, V more_, u32 to) { r.call(r.w(KINDS + r.w(shape + 12) * 64 + 24), shape, where, pref(w0(more_)), to); }
int near_names(Run& r, u32 a, u32 b, u32 where, V move, u32 all, u32 old, u32 names) { // a: a thing, b: one with a tree. where: a as b sees it. old: a box that is kept from step to step, or 0. -1: a is still in it (program: 13270)
    Frame frame(r, 352); const u32 mb = r.w(b + 32), ma = r.w(a + 32), box = frame.at + 32; V n[3]; turned(r, mb, n); V v = across(move, n), lo, hi, wide; const V no = _mm_setzero_si128(), half = num(0x3F000000), tolerance = r.one(all + 32);
    const bool swept = r.w(r.w(all + 208) + 16) != 0; if (!swept) { box_of(r, r.w(a), where, fm(tolerance, half), box); lo = r.q(box); hi = r.q(box + 16); wide = fs(hi, lo); }
    else {
        const V rb = r.one(mb + 156), k = fm(fm(rb, rb), r.one(mb + 160)); box_of(r, r.w(a), where, fma(tolerance, half, fma(fa(rb, r.one(ma + 156)), r.one(ma + 160), k)), box);
        const V centre = across(fs(r.q(ma + 80), r.q(mb + 48)), n), g = x(fa(k, fma(tolerance, half, r.one(ma + 160)))), l = fs(centre, g), h = fa(centre, g); lo = r.q(box); hi = r.q(box + 16); lo = selb(l, lo, fcgt(lo, l)); hi = selb(hi, h, fcgt(hi, h)); wide = fs(hi, lo);
        if (more(rb, no)) { const V d = fs(centre, r.q(mb + 128)), s = r.q(mb + 144), p = K(0x04050607, 0x08090A0B, 0x00010203, 0x0C0D0E0F), q = K(0x08090A0B, 0x00010203, 0x04050607, 0x0C0D0E0F); v = fma(fnms(shufb(d, d, q), shufb(s, s, p), fm(shufb(d, d, p), shufb(s, s, q))), x(fm(r.q(all + 176), u(r.q(mb + 80)))), v); }
    }
    const V back = fcgt(no, v), up = selb(v, no, back), down = selb(no, v, back); if (swept) { hi = fa(hi, up); lo = fa(lo, down); }
    if (old) {
        if ((w0(gb(kz::spu::vnot(_mm_or_si128(fcgt(r.q(old), lo), fcgt(hi, r.q(old + 16)))))) & 14) == 14) return -1;
        const V two = num(0xC0000000), margin = x(fm(tolerance, half)), most = fm(wide, num(0x3ECCCCCC)), a_ = fm(up, two), b_ = fm(down, two), least = fs(no, most); hi = fa(fa(hi, margin), selb(b_, most, fcgt(b_, most))); lo = fa(fs(lo, margin), selb(least, a_, fcgt(a_, least))); r.q(old + 16, hi); r.q(old, lo);
    }
    const u32 tree = r.w(b); int found = 0; r.q(box, lo); r.q(box + 16, hi); if (r.w(tree + 12) - 11 <= 1) found = (int)in_tree(r, tree, lo, hi, names, NAMES);
    if ((int)NAMES <= found) { found = (int)r.call(r.w(0x261D0), all, a, b, tree, box, names, NAMES); if (found > (int)NAMES - 1) found = NAMES - 1; }
    if (found > 1) std::sort((u32*)r.at(names), (u32*)r.at(names) + found, [](u32 p, u32 q) { return _byteswap_ulong(p) < _byteswap_ulong(q); }); r.w(names + found * 4, ~0u); return found;
}
u32 parts_of(const Run& r, u32 b) { // where the triangles come from (program: 13158)
    const u32 s = r.w(b), kind = r.w(s + 12); if (kind == 10 || kind == 12) return s; if (kind != 11) return 0; if ((int)r.w(s + 56) > 0) { r.get(s + 64, r.w(s + 52), r.w(s + 56) + 15 & ~15u); r.w(s + 56, 0); } return s + 64;
}
u32 in_mesh(Run& r, u32 in, u32 track, u32 out) {
    const V before = r.q(ROOM); const u32 names = w0(before); Frame frame(r, 176); r.q(ROOM, ai(before, 0x1000)); other_way(r, frame.at + 32, in + 64); const int n = near_names(r, r.w(in), r.w(in + 16), frame.at + 32, r.q(in + 160), r.w(in + 32), 0, names);
    list_against(r, track, in, 0, parts_of(r, r.w(in + 16)), n > -1 ? names : 0, out); r.q(ROOM, before); return track + 16;
}
u32 in_parts(Run& r, u32 in, u32 track, u32 out) { // all parts that are not switched off
    const V before = r.q(ROOM); const u32 names = w0(before), s = r.w(r.w(in + 16)), n = r.w(s + 28); Frame frame(r, 64); r.q(ROOM, ai(before, (int)(n * 4 + 131 & ~127u))); u32 k = 0; for (u32 i = 0; (int)i < (int)n; i++) if (i > 255 || r.w(s + 80 + (i >> 5) * 4) >> (i & 31) & 1) r.w(names + k++ * 4, i); r.w(names + k * 4, ~0u);
    list_against(r, track, in, 0, s, names, out); r.q(ROOM, before); return track + 16;
}

// ---- two meshes, or things of many parts (program: 14148). Boxes of 32 bytes: from where to where in whole numbers, +C whose, in the order in which they begin along x; then those that touch, then their triangles
struct Box { u32 lo[3], name, hi[3], last; }; constexpr u32 PAIRS = 0x3FF; // as the game has them, the last byte first
u32 num32(u32 v) { return _byteswap_ulong(v); }
void whole_box(const Run& r, u32 box, u32 all, u32 name, Box& to) {
    const V no = _mm_setzero_si128(), top = num(0x4EFFFC00), scale = r.q(all + 128); const auto whole = [&](V v) { v = fm(scale, v); v = selb(no, v, fcgt(v, no)); return cflts<0>(selb(v, top, fcgt(v, top))); };
    const V a = whole(fa(r.q(box), r.q(all + 96))), b = whole(fa(r.q(box + 16), r.q(all + 112))); _mm_storeu_si128((V*)&to, rev(a)); _mm_storeu_si128((V*)&to + 1, rev(b)); to.name = num32(name);
}
void in_order(Box* b, u32 n) { if (n > 1) std::sort(b, b + n, [](const Box& p, const Box& q) { return num32(p.lo[0]) < num32(q.lo[0]); }); }
u32 parts_boxes(Run& r, u32 thing, u32 parts, u32 all, u32 room, Box* to) { // the boxes of the parts of a thing (programs: 13D70, B1E0)
    const u32 n = r.w(parts + 28), swept = r.w(r.w(all + 208) + 16); Frame frame(r, 592 + 432); const u32 way = frame.at + 432, box = frame.at + 32; u32 count = 0;
    if (!r.w(thing + 48) && r.w(thing + 128) <= r.w(thing + 144)) { // they are kept with the body, with how far each may move, and which place it has in the order
        count = r.h(thing + 160); Box own[256], * const from = count <= 256 ? own : new Box[count]; const u32 ea = r.w(thing + 164); if (line_others) [[unlikely]] line_others(ea, count * 32); memcpy((void*)from, g_mem + ea, count * 32);
        for (u32 i = 0; i < count; i++) { Box& b = from[i]; const u8* const p = (const u8*)&b; if (swept) { const u32 by = p[15]; for (u32 k = 0; k < 3; k++) { b.lo[k] = num32(num32(b.lo[k]) - ((u32)p[12 + k] << by)); b.hi[k] = num32(num32(b.hi[k]) + ((u32)p[28 + k] << by)); } } b.name = num32(i); }
        for (u32 i = 0; i < count; i++) to[((const u8*)&from[i])[31]] = from[i]; if (from != own) delete[] from; if (count <= 255 && !swept) return count;
    } else {
        if (swept) { u32 root = thing; while (const u32 up = r.w(root + 48)) root = up; r.call(0xEB80, r.w(root + 32), way); } const u32 list = r.w(parts + 24), motion = r.w(thing + 32), shape = room & ~255u;
        for (u32 i = 0; i < n; i++) { if (i <= 255 && !(r.w(parts + 80 + (i >> 5) * 4) >> (i & 31) & 1)) continue; r.get(shape, there(list + i * 16), 256); box_of(r, shape, motion, r.one(all + 32), box); if (swept) r.call(0xE988, way, box, box); whole_box(r, box, all, i, to[count++]); }
    }
    in_order(to, count); return count;
}
u32 touching(const Box* a, u32 na, const Box* b, u32 nb, u32* to) { // pairs of names, a's first; after the last box of each list there is one that begins at the very end
    u32 n = 0, more_ = 0; const auto meet = [](const Box& p, const Box& q) { return !(((num32(q.hi[1]) - num32(p.lo[1])) | (num32(p.hi[1]) - num32(q.lo[1])) | (num32(q.hi[2]) - num32(p.lo[2])) | (num32(p.hi[2]) - num32(q.lo[2]))) >> 31); };
    const auto pair = [&](const Box& p, const Box& q) { if (n < PAIRS) { to[n * 2] = p.name; to[n * 2 + 1] = q.name; n++; } else more_++; };
    for (;;) if (num32(a->lo[0]) > num32(b->lo[0])) { for (const Box* p = a; num32(b->hi[0]) > num32(p->lo[0]); p++) if (meet(*p, *b)) pair(*p, *b); b++; if ((int)--nb <= 0) return n; }
        else { for (const Box* p = b; num32(a->hi[0]) > num32(p->lo[0]); p++) if (meet(*p, *a)) pair(*a, *p); a++; if ((int)--na <= 0) return n; }
}
u32 two_meshes(Run& r, u32 in, u32 track, u32 out) {
    const u32 a = r.w(in), b = r.w(in + 16), all = r.w(in + 32), ways = r.w(all), kind_a = r.w(r.w(a) + 12), kind_b = r.w(r.w(b) + 12); const bool tree_a = r.w(ways + kind_a * 4 + 512) >> 21 & 1, tree_b = r.w(ways + kind_b * 4 + 512) >> 21 & 1; bool parts_a = !tree_a; // tree: a byte code tells what is near; else all parts have boxes
    if (tree_a && tree_b) {
        const auto inner = [&](u32 t) { return r.w(r.w(t) + 12) == 11 ? parts_of(r, t) : 0; }; const u32 pa = inner(a), pb = inner(b); const bool ok_a = pa && r.w(pa + 12) == 10, ok_b = pb && r.w(pb + 12) == 10; if (!ok_a && !ok_b) return track + 16;
        parts_a = !ok_a ? false : !ok_b || (int)r.w(pa + 28) <= (int)r.w(pb + 28);
    } else if ((!tree_a && kind_a != 10) || (!tree_b && kind_b != 10)) return track + 16;
    const V before = r.q(ROOM); const u32 room = w0(before), pa = parts_of(r, a), pb = parts_of(r, b); Frame frame(r, 5280); const u32 F = frame.at; r.q(ROOM, ai(before, 0x2000)); // the pairs first
    static thread_local Box boxes[2][0x1000]; u32 n, m; const u32 swept = r.w(r.w(all + 208) + 16); u32 tree, other, tree_parts, other_parts;
    if (!tree_a && !tree_b) { r.q(ROOM, ai(before, 0x2000 + (int)(r.w(pa + 28) * 32 + 255 & ~127u))); n = parts_boxes(r, a, pa, all, room + 0x400, boxes[0]); tree = a; other = b; tree_parts = pa; other_parts = pb; }
    else {
        const u32 names = F + 0x310, box = F + 48; int near_; if (parts_a) { other_way(r, F + 48, in + 64); tree = b; other = a; tree_parts = pb; other_parts = pa; near_ = near_names(r, a, b, F + 48, r.q(in + 160), all, 0, names); } else { tree = a; other = b; tree_parts = pa; other_parts = pb; near_ = near_names(r, b, a, in + 64, _mm_xor_si128(r.q(in + 160), signs()), all, 0, names); }
        n = (int)near_ > 251 ? 252 : near_; if (swept) { u32 root = tree; while (const u32 up = r.w(root + 48)) root = up; r.call(0xEB80, r.w(root + 32), F + 368); }
        const u32 way = KINDS + r.w(tree_parts + 12) * 64 + 36; for (u32 i = 0; (int)i < (int)n; i++) { const u32 name = r.w(names + i * 4), s = r.call(r.w(way), tree_parts, name, F + 112); box_of(r, s, r.w(tree + 32), r.one(all + 32), box); if (swept) r.call(0xE988, F + 368, box, box); whole_box(r, box, all, name, boxes[0][i]); }
        in_order(boxes[0], n);
    }
    m = n ? parts_boxes(r, other, other_parts, all, room + 0x400, boxes[1]) : 0; for (u32 i = 0; i < 4; i++) boxes[0][n + i].lo[0] = boxes[1][m + i].lo[0] = ~0u;
    const u32 count = tree == a ? touching(boxes[0], n, boxes[1], m, (u32*)r.at(room)) : touching(boxes[1], m, boxes[0], n, (u32*)r.at(room)); u64* const pairs = (u64*)r.at(room); if (count > 1) std::sort(pairs, pairs + count, [](u64 p, u64 q) { return _byteswap_uint64(p) < _byteswap_uint64(q); }); pairs[count] = ~0ull;
    r.q(ROOM, ai(before, (int)(count * 8 + 8 + 127 & ~127u))); list_against(r, track, in, pa, pb, room, out); r.q(ROOM, before); return track + 16;
}

// ---- a store for what is fetched: +10 bytes of a line, +20 which bits of an address / 8 choose the row, +30 rows of four, +40 where the lines are, +50 the rows: where each of the four is, whose it is, how long ago it was asked for
void new_store(const Run& r, u32 s, u32 line, u32 bits, u32 rows, u32 room) {
    r.all(s, 1); r.all(s + 16, line); r.all(s + 32, bits); r.all(s + 48, rows); r.all(s + 64, room); u32 row = room + rows * 4 * line; r.all(s + 80, row); const V ages = r.q(0x25840); V at = _mm_add_epi32(num(room), _mm_mullo_epi32(ages, num(line)));
    for (u32 i = 0; i < rows; i++, row += 64) { r.q(row, at); r.q(row + 16, _mm_setzero_si128()); r.q(row + 32, ages); at = ai(at, (int)line * 4); }
}
u32 stored(const Run& r, u32 s, u32 ea) {
    const u32 row = r.w(s + 80) + (ea >> 3 & r.w(s + 32)); u32 found = 0, oldest = 0; for (u32 i = 0; i < 4; i++) { const u32 age = r.w(row + 32 + i * 4) + 1, mine = r.w(row + 16 + i * 4) == ea; if (mine) found = r.w(row + i * 4); r.w(row + 32 + i * 4, mine ? 0 : age); if (age > r.w(row + 32 + oldest * 4)) oldest = i; }
    if (found) return found; oldest = 0; for (u32 i = 1; i < 4; i++) if (r.w(row + 32 + i * 4) > r.w(row + 32 + oldest * 4)) oldest = i; r.w(row + 16 + oldest * 4, ea); r.w(row + 32 + oldest * 4, 0); found = r.w(row + oldest * 4); r.get(found, ea, r.w(s + 16)); return found;
}

// ---- a job: pairs of bodies (program: 43F0)
// The job, 128 bytes: +C where in the list it begins (16 bytes each), +14 how many pieces, +18 the list: the address of each piece; a piece has up to four pairs, +1C the bytes of the last one; +24 where the address for the result is; +30 to +6F what goes for this step.
// A pair, 128 bytes: +0 2 or 4 as with the entries above, +1 which way, +2 how many contacts, +8 its contacts, +C what matters for these two, +10 and +14 the two bodies, 16 bytes in; +18 when they were last seen apart, +20 along what and how far, and the memory of the way.
// The contacts, 128 bytes: +12 how often to ask the game, +20 the numbers of the points (where, how many, for how many), eight of them right here at +2C, +38 a word that is lent, +3C the points, +40 their bytes, +6C 48 bytes more.
void ahead(u32 ea, u32 size) { for (u32 l = ea & ~63u; l < ea + size; l += 64) _mm_prefetch((const char*)g_mem + l, _MM_HINT_T0); }
void store_numbers(const Run& r, u32 from, u32 list, u32 here, u32 here_ea) { // the numbers of the points back to their list: up to eight right there, else a block of memory (program: F150)
    const u32 n = r.w(from); r.w(list + 4, n); u32 flags = r.w(list + 8), have = flags & 0x3FFFFFFF; const u32 numbers = r.w(from + 32);
    if ((int)n <= 8) { for (u32 i = 0; i < (n + 3) >> 2; i++) r.w(here + i * 4, r.w(numbers + i * 4)); r.unread(here_ea + n, 0 - n & 3); if ((int)flags >= 0) { give(r, r.w(list), have); flags = 0x80000008; } r.w(list, here_ea); }
    else { u32 to = r.w(list); if ((int)n > (int)have) { if ((int)flags >= 0) give(r, to, have); do have *= 2; while ((int)n > (int)have); to = take(r, have); flags = have; r.w(list, to); } r.put(numbers, to, n + 15 & ~15u); r.unread(to + n, 0 - n & 15); }
    r.w(list + 8, flags);
}
V approach(const Run& r, u32 all, u32 a, u32 b) { // how the two move towards each other in this step; in the last place, how much turning may add
    const V step = r.q(all + 176), a0 = r.q(a + 64), a1 = r.q(a + 80), b0 = r.q(b + 64), b1 = r.q(b + 80), ka = fm(step, u(a1)), kb = fm(step, u(b1)), v = fma(fs(b1, b0), x(kb), fm(fs(a0, a1), x(ka)));
    return set_w(v, fma(fm(ka, r.one(a + 156)), r.one(a + 160), fm(fm(kb, r.one(b + 156)), r.one(b + 160))));
}
bool pairs(Run& r, u32 all, u32 queue, u32 params, u32 job, u32& result) {
    const V before = r.q(ROOM); const u32 S = w0(before); Frame frame(r, 1664); const u32 F = frame.at, out = S + 0x230, events = S + 192, B = S + 0xF80, points = S + 0x2D80, C = B + 128, none = 0x7F7FFFED; r.q(ROOM, ai(before, 0x5980));
    const u32 pieces = r.w(job + 0x14), list = r.w(job + 0x18) + r.w(job + 0xC) * 16; r.get(F + 32, list, pieces * 4 + 15 & ~15u);
    r.w(events, 0x25548); r.h(events + 6, 1); for (u32 i = 8; i < 24; i += 4) r.w(events + i, 0); r.w(S + 288, 0x10); r.w(S + 292, 0); r.w(S + 296, 0x100); r.all(events + 32, 0); r.all(events + 80, 0); r.all(out + 0xC40, none); r.w(out + 0xC70, 0); r.w(out + 0xC74, 0); r.all(out + 16, events);
    const V room = r.q(ROOM); new_store(r, S, 0x100, 0x40, 2, w0(room)); r.q(ROOM, ai(room, 0x880)); const V room2 = r.q(ROOM); r.w(S + 0x5900, w0(room2)); r.q(ROOM, ai(room2, 0x1200)); new_store(r, S + 96, 0x100, 0xC0, 4, w0(room2) + 255 & ~255u); r.all(0x26E80, S + 96);
    r.copy(all + 144, job + 48, 64); const u32 L = S + 0xEE0; u32 count = 0; for (u32 i = 0; i < pieces; i++) for (u32 e = r.w(F + 32 + i * 4), end = e + ((int)i < (int)pieces - 1 ? 0x200 : r.w(job + 0x1C)); e < end; e += 128) r.w(L + count++ * 4, e);
    const u32 ways = r.w(all); for (u32 i = 0; i < count && i < 4; i++) ahead(r.w(L + i * 4), 128); if (count > 1) { const u32 e = r.w(L + 4); ahead(there(e + 16) - 16, 512); ahead(there(e + 20) - 16, 512); ahead(there(e + 8), 128); }
    for (u32 i = 0; i < count; i++) {
        if (i + 4 < count) ahead(r.w(L + i * 4 + 16), 128); if (i + 2 < count) { const u32 e = r.w(L + i * 4 + 8); ahead(there(e + 16) - 16, 512); ahead(there(e + 20) - 16, 512); ahead(there(e + 8), 128); }
        if (i + 1 < count) { const u32 e = r.w(L + i * 4 + 4), c = there(e + 8); ahead(there(there(e + 16)), 256); ahead(there(there(e + 20)), 256); ahead(there(c + 0x3C), there(c + 0x40)); if (const u32 m = there(c + 0x6C)) ahead(m, 48); if (g_mem[e] == 2 && there(e + 36)) if ((int)there(e + 40) >= 0) ahead(there(e + 32), 16); else ahead(there(e + 44), 512); }
        const u32 ea = r.w(L + i * 4); r.get(B, ea, 128); const u32 bodies[2] = { r.w(B + 16) - 16, r.w(B + 20) - 16 }, contacts = r.w(B + 8); r.get(B + 0x100, bodies[0], 512); r.get(B + 0x300, bodies[1], 512); r.get(C, contacts, 128);
        const u32 shapes[2] = { stored(r, S, r.w(B + 0x110)), stored(r, S, r.w(B + 0x310)) }, T = points, lent = r.w(C + 56), more_ea = r.w(C + 108); r.get(T, r.w(C + 60), r.w(C + 64)); if (more_ea) r.get(T + 0xD80, more_ea, 48); r.w(C + 56, C + 68); r.all(T + 0xDF0, more_ea ? T + 0xD80 : 0);
        r.all(all + 208, ways + 0x4F0 + (int)(signed char)r.b(B + 12) * 80); r.all(all + 224, B + 0x520); r.q(all + 80, r.q(r.w(all + 208) + 16));
        const u32 things[2] = { F + 448, F + 640 }; for (u32 k = 0; k < 2; k++) { const u32 t = things[k], b = B + 0x100 + k * 0x200; r.all(t, shapes[k]); r.all(t + 16, ~0u); r.all(t + 32, b + 224); r.all(t + 48, 0); r.all(t + 64, b); r.all(t + 80, r.w(b + 0x58)); r.all(t + 112, r.w(b + 0x2C)); r.copy(t + 128, b + 48, 48); r.all(B + 0x520 + k * 16, t); }
        r.all(B + 0x540, C); r.w(C + 108, r.w(T + 0xDF0)); r.all(0x26120, T); r.all(0x26130, bodies[0]); r.all(0x26140, bodies[1]); r.all(0x26150, B + 0x100); r.all(0x26160, B + 0x300); r.all(0x26170, contacts);
        const u32 numbers = T + 0xDB0, n = r.w(C + 36); r.all(F + 80, numbers); r.all(F + 64, 0x40); r.all(F + 48, n); if ((int)r.w(C + 40) >= 0) r.get(numbers, r.w(C + 32), n + 15 & ~15u); else for (u32 k = 0; k < (n + 3) >> 2; k++) r.w(numbers + k * 4, r.w(C + 44 + k * 4));
        r.all(0x261E0, F + 48); r.all(events + 64, lent); const u32 had = r.b(B + 2), diff = ea - B, way = ways + r.b(B + 1) * 32 + WAYS; r.all(out + 0xC40, none); r.all(out, out + 32); r.all(out + 0xCA0, C);
        const u32 a = r.w(things[0] + 32), b = r.w(things[1] + 32); const auto input = [&](u32 at) { r.all(at, things[0]); r.all(at + 16, things[1]); r.all(at + 48, C); r.all(at + 32, all); r.q(at + 160, approach(r, all, a, b)); r.all(at + 144, diff); };
        if (const u32 kind = r.b(B); kind == 2) { input(F + 96); turned_back(r, F + 160, a, b); r.call(r.w(way), F + 96, B, B + 32, 0u, out); }
        else if (kind == 4) {
            const u32 in = F + 272; input(in); V d; bool near_ = false;
            if (!same_number(r.one(B + 24), r.one(all + 144))) {
                if (!r.w(r.w(all + 208) + 16)) { r.w(B + 24, r.w(all + 160)); d = num(0xFF7FFFED); r.q(B + 32, _mm_setzero_si128()); r.w(B + 44, 0xFF7FFFED); near_ = true; }
                else { const u32 G = F + 832; const V t = r.one(all + 144), no = _mm_setzero_si128(); at_time(r, a + 64, t, no, G + 128); at_time(r, b + 64, t, no, G + 192); r.all(F + 96, G); r.all(F + 112, G + 64); r.all(F + 144, C); r.all(F + 128, all); r.all(G + 32, G + 128); r.all(G + 48, things[0]); r.all(G + 96, G + 192); r.copy(G, things[0], 32); r.all(G + 112, things[1]); r.copy(G + 64, things[1], 32);
                    turned_back(r, F + 160, G + 128, G + 192); r.call(r.w(way - 4), F + 96, B, B + 48, B + 32); }
            }
            if (!near_) { r.w(B + 24, r.w(all + 160)); const V m = r.q(in + 160); d = fs(r.one(B + 44), fa(sum842(fm(m, r.q(B + 32))), u(m))); near_ = more(r.one(all + 32), d); if (!near_) { r.w(B + 44, w0(d)); if (r.b(B + 2)) r.call(r.w(way - 8), B, B + 48, C, r.w(out + 16)); } }
            if (near_) { r.all(in + 128, w0(d)); turned_back(r, in + 64, a, b); r.call(r.w(way), in, B, B + 48, B + 32, out); }
        }
        if (!same_number(r.one(out + 0xC40), num(none))) { // they will touch in this step: a list that all workers write to
            const u32 q = r.w(params + 32), h = F + 272, e = F + 96; const V lock = K(0, q + 0x340, 0, 0); r.call(0x126E8, lock); r.get(h, q + 48, 16); if (const u32 k = r.w(h + 4); (int)(r.w(h + 8) & 0x3FFFFFFF) > (int)k) {
                r.w(e, r.w(out + 0xC40)); r.w(e + 4, bodies[0]); r.w(e + 8, bodies[1]); r.w(e + 12, r.w(out + 0xC50)); r.w(e + 16, contacts); r.q(e + 32, r.q(out + 0xC20)); r.q(e + 48, r.q(out + 0xC30)); r.copy(e + 64, out + 0xC70, 48); r.put(e, r.w(h) + k * 112, 112); r.unread(r.w(h) + k * 112 + 20, 12); r.w(h + 4, k + 1); r.put(h, q + 48, 16); }
            r.call(0x128B8, lock); }
        if (r.w(out) != out + 32) {
            const u32 left = r.h(C + 18) - 1 & 0xFFFF; r.h(C + 18, left); if (left == 0xFFFF) { Frame f2(r, 128); const u32 s = f2.at + 32, ba = r.w(things[0] + 64), bb = r.w(things[1] + 64), na = r.h(ba + 150), nb = r.h(bb + 150); r.all(s, things[0]); r.all(s + 16, things[1]); r.all(s + 48, out); r.all(s + 64, C); r.h(C + 18, nb > na ? na : nb); r.call(r.w(0x26190), r.w(C + 12), ba, bb, s); }
            const u32 to = r.w(0x26120) + 48, where = r.w(r.w(0x261E0) + 32); for (u32 p = out + 32; p < r.w(out); p += 48) r.copy(to + r.b(where + r.w(p + 32)) * 32, p, 32); }
        store_numbers(r, F + 48, C + 32, C + 44, contacts + 44); r.w(C + 56, lent); r.w(C + 108, more_ea); r.put(T, r.w(C + 60), r.h(T + 2)); r.put(C, contacts, 128); if (r.w(T + 0xDF0)) r.put(T + 0xD80, more_ea, 32);
        if (const int k = (int)r.w(events + 32)) { const u32 e = S + 288 + r.w(S + 288) + r.w(S + 292); if (k > 0) { r.w(e + 8, r.w(events + 80)); r.w(e + 4, r.w(events + 48)); r.b(e, 0); r.all(events + 80, 0); } else { r.w(e + 4, r.w(events + 48)); r.b(e, 1); } r.w(S + 292, r.w(S + 292) + 16); }
        r.all(events + 32, 0); if (r.b(B + 2) != had) { g_mem[ea + 2] = (u8)r.b(B + 2); spu_lines_written(ea + 2, 1); } r.put(B + 16, ea + 16, 112); if (native::Job::leftovers && r.b(B) == 4) { const u32 n = 48 + memory_bytes(r, B + 48); if (n < 128) r.unread(ea + n, 0 - n & 15); }
    }
    r.all(0x26E80, 0); r.q(ROOM, r.q(S + 64)); const u32 R = points, used = r.w(S + 292); r.w(R + 16, 0x10); r.w(R + 20, 0); r.w(R + 24, 0x100); for (u32 i = 0; i < 16; i += 4) r.w(R + i, r.w(events + 8 + i)); for (u32 i = 0; i < used >> 4; i++) r.q(R + 32 + i * 16, r.q(S + 288 + r.w(S + 288) + i * 16)); r.w(R + 20, used);
    const u32 from = r.w(job + 0x24) + 8 + r.w(job + 0xC) * 4; if (line_others) [[unlikely]] line_others(from, 4); const u32 to = there(from); r.put(R, to, 0x120); r.unread(to + 28, 4); r.unread(to + 32 + used, 0x100 - used); r.q(ROOM, before); (void)queue; (void)result; return true;
}

bool f15688(native::Call& a) { Run r(a); list_against(r, a.word(3), a.word(5), 0, a.word(6), a.word(7), a.word(8)); return true; }
bool f16d50(native::Call& a) { Run r(a); list_against(r, a.word(3), a.word(5), a.word(6), a.word(7), a.word(8), a.word(9)); return true; }
bool f43f0(native::Call& a) { const u32 all = a.word(3), queue = a.word(4), params = a.word(5), job = a.word(6); u32 what = 0; { Run r(a); pairs(r, all, queue, params, job, what); what = r.call(0x11970, queue, 3u, job, job, 0u, 0u); } a.c.r[3] = kz::spu_pref(what); return true; }
bool f13760(native::Call& a) { const u32 in = a.word(3), track = a.word(5), out = a.word(7); u32 end; { Run r(a); end = in_mesh(r, in, track, out); } a.c.r[3] = kz::spu_pref(end); return true; }
bool f14d98(native::Call& a) { const u32 in = a.word(3), track = a.word(5), out = a.word(7); u32 end; { Run r(a); end = in_parts(r, in, track, out); } a.c.r[3] = kz::spu_pref(end); return true; }
bool f14148(native::Call& a) { const u32 in = a.word(3), track = a.word(5), out = a.word(7); u32 end; { Run r(a); end = two_meshes(r, in, track, out); } a.c.r[3] = kz::spu_pref(end); return true; }
const native::Add all[] = { native::Function{ "elf01", 0x14148, "KZ_COLLIDE_WHOLE", "collisions, two meshes", f14148 }, native::Function{ "elf01", 0x13760, "KZ_COLLIDE_WHOLE", "collisions, a thing and a mesh", f13760 }, native::Function{ "elf01", 0x14D98, "KZ_COLLIDE_WHOLE", "collisions, a thing and one of parts", f14d98 }, native::Function{ "elf01", 0x43F0, "KZ_COLLIDE_WHOLE", "collisions, a job", f43f0 }, native::Function{ "elf01", 0x15688, "KZ_COLLIDE_WHOLE", "collisions, a list of triangles against a thing", f15688 }, native::Function{ "elf01", 0x16D50, "KZ_COLLIDE_WHOLE", "collisions, a list of triangles against another", f16d50 } };
}
