// Havok's program for collisions (elf01, hkpCollide), done natively: KZ_COLLIDE_WHOLE=1. After an explosion the main thread waits for it: each piece of debris is held against the level around it.
#include "havok.h"
#include <utility>
using namespace havok;

namespace {
constexpr u32 ROOM = 0x27230, BLOCKS = 0x27210, KINDS = 0x26A80, FILTER = 0x261B0; // in the program's local store: where free room begins, its blocks of memory, 64 bytes of functions for each kind of shape, the function that says whether two things touch at all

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
V unit(V v, V len2) { const V n = pref(w0(len2)), g = rsqrt(n), s = fma(fnms(n, fm(g, g), fone()), fm(g, num(0x3F000000)), g); return w0(n) == 0 ? _mm_setzero_si128() : x(s); } // what makes v one long; 0 for nothing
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
struct Entries { // a list that is read and written again at the same time
    const Run& r; const u32 track; u32 old, fresh, piece[2], out[2]; u32 next = 1, written = 0, ea, src, src_end, e; bool more_out = false; // track: +0 where the addresses of the pieces are, +4 how many, +8 for how many there is room (negative: they follow at +C)
    void open(u32 room) { // room: 1000 bytes
        old = room; fresh = room + 0x400; piece[0] = room + 0x800; piece[1] = room + 0xA00; out[0] = room + 0xC00; out[1] = room + 0xE00; const u32 n = r.w(track + 4); if ((int)r.w(track + 8) >= 0) r.get(old, r.w(track), n * 4 + 15 & ~15u); else for (u32 i = 0; i < n; i++) r.w(old + i * 4, r.w(track + 12 + i * 4));
        ea = r.w(old); r.get(piece[0], ea, PIECE); begin(piece[0]); e = out[0] + 16; }
    void begin(u32 p) { src = p + 16; src_end = p + r.w(p) + 16; }
    bool another() { if ((int)r.w(track + 4) <= (int)next) return false; r.get(piece[1], r.w(old + next * 4), PIECE); give(r, r.w(old + next * 4), PIECE); next++; std::swap(piece[0], piece[1]); begin(piece[0]); return true; }
    void store() { r.w(out[0], e - (out[0] + 16)); r.w(fresh + written * 4, ea); r.put(out[0], ea, PIECE); }
    bool room_for_next() { if ((int)(r.b(src + 3) + e - (out[0] + 16)) <= 416) return true; store(); ea = take(r, PIECE); std::swap(out[0], out[1]); written++; e = out[0] + 16; return false; } // false: it goes on in a new piece
    void keep() { const u32 n = r.b(src + 3); u32 i = 0; do r.q(e + i, r.q(src + i)); while ((i += 16) < (n & 0xF0)); src += n; } // the next old entry is one of the new list, too
    void close(u32 room) { store(); const u32 n = written + 1; r.w(track + 4, n); u32 flags = r.w(track + 8), have = flags & 0x3FFFFFFF, to = r.w(track); if ((int)n > (int)have) { if ((int)flags >= 0) give(r, to, have * 4); do have *= 2; while ((int)n > (int)have); to = take(r, have * 4); flags = have; r.w(track, to); } r.put(fresh, to, n * 4 + 15 & ~15u); r.w(track + 8, flags); r.q(ROOM, ai(r.q(ROOM), -0x1000)); }
};
u32 child(const Run& r, u32 mesh, u32 name, u32 to) { return r.call(r.w(KINDS + r.w(mesh + 12) * 64 + 36), mesh, name, to); }
bool apart(const Run& r, u32 in, u32 e, V& how_far) { // they have not come near enough since they were last looked at
    const V m = r.q(in + 160), d = fs(r.one(e + 28), fa(sum842(fm(m, r.q(e + 16))), u(m))); how_far = d; return !more(r.one(r.w(in + 32) + 32), d);
}
bool list_against(Run& r, u32 track, u32 input, u32 mesh, u32 names, u32 out) { // names: which ones are near, in order, the last is FFFFFFFF; 0: the same as last time
    const V before = r.q(ROOM); Frame frame(r, 2000); const u32 F = frame.at, in = F + 400, part = F + 80, shape = F + 752, other = F + 576, then_a = F + 272, then_b = F + 144; r.q(ROOM, ai(before, 0x1000));
    r.copy(in, input, INPUT); const u32 b = r.w(in + 16), ways = r.w(r.w(in + 32)); r.all(in + 16, part); r.q(part + 32, r.q(b + 32)); r.all(part + 48, b); bool have_a = false, have_b = false; Entries l{ r, track }; l.open(w0(before)); r.all(in + 144, l.ea - l.out[0]);
    const auto way = [&](u32 e, int which) { return r.w(ways + r.b(e + 1) * 32 + WAYS + which); };
    for (;;) {
        u32 name; const u32 e = l.e; bool fresh = false;
        if (!names) { name = r.w(l.src + 8); l.keep(); }
        else if (name = r.w(names); name == r.w(l.src + 8)) { l.keep(); names += 4; }
        else if (name > r.w(l.src + 8)) { const u32 s = l.src; l.src += r.b(s + 3); r.call(way(s, -12), s, (r.b(s) & 14) == 4 ? s + 32 : s + 16, r.w(in + 48), r.w(out + 16), ways); goto next; } // no longer near
        else fresh = true;
        if (fresh) {
            if (!(r.call(r.w(FILTER), r.w(in + 32), r.w(input), r.w(input + 16), mesh, name) >> 24)) { r.w(e, 0x10); r.w(e + 4, ~0u); r.w(e + 8, name); }
            else {
                const u32 s = child(r, mesh, name, shape); r.all(part + 16, name); r.all(part, s); r.w(e + 4, ~0u); r.w(e + 8, name); const u32 table = ways + r.w(r.w(r.w(in)) + 12) * 16 + r.w(s + 12) + (r.w(r.w(in + 32) + 80) ? 256 : 0); r.b(e + 1, r.b(table)); r.b(e + 2, 0);
                const bool swap = way(e, 8) == 2; if (swap) swapped(r, in, other); const u32 kind = way(e, -4) ? 4 : 2; r.b(e, kind + swap); if (kind == 4) { r.w(e + 12, 0xBF800000); r.q(e + 16, _mm_setzero_si128()); } r.b(e + 3, r.call(way(e, -16), swap ? other : in, e, e + (kind == 4 ? 32 : 16)) - e);
            }
            names += 4;
        }
        switch (const u32 kind = r.b(e)) {
        case 0: case 1: l.e = e + 16; break;
        case 2: { const u32 s = child(r, mesh, name, shape); r.all(part + 16, name); r.all(part, s); l.e = r.call(way(e, 0), in, e, e + 16, 0u, out); r.b(e + 3, l.e - e); break; }
        case 3: { swapped(r, in, other); const u32 s = child(r, mesh, name, shape); r.all(part + 16, name); r.all(part, s); const V moment = r.one(out + 3136); const u32 from = r.w(out); l.e = r.call(way(e, 0), other, e, e + 16, 0u, out); r.b(e + 3, l.e - e); swap_contacts(r, out, from, moment); break; }
        case 4: case 5: {
            const bool swap = kind == 5; if (swap) swapped(r, in, other); const u32 my = swap ? other : in, all = r.w(my + 32); V d; bool near_ = false;
            if (!same_number(r.one(e + 12), r.one(all + 144))) {
                const u32 quality = r.w(all + 208);
                if (!r.w(quality + 16)) { r.w(e + 12, r.w(all + 160)); d = fm(r.one(quality + 32), num(swap ? 0x3F000000 : 0x3DCCCCCC)); r.q(e + 16, _mm_setzero_si128()); r.w(e + 28, w0(d)); near_ = true; }
                else {
                    const u32 then = swap ? then_b : then_a, things = swap ? F + 1264 : F + 1008; if (bool& have = swap ? have_b : have_a; !have) { begin_of_step(r, my, things, then); have = true; if (swap) { const u32 p = r.w(other + 16); r.q(F + 1344, r.q(p + 16)); r.q(F + 1328, r.q(p)); } }
                    const u32 s = child(r, mesh, name, shape), t = swap ? things : things + 64; r.all(part + 16, name); r.all(part, s); r.all(t, s); r.all(t + 16, name); r.call(way(e, -4), then, e, e + 32, e + 16);
                }
            }
            if (!near_) { r.w(e + 12, r.w(r.w(my + 32) + 160)); if (apart(r, my, e, d)) { r.w(e + 28, w0(d)); if (!r.b(e + 2)) l.e = e + r.b(e + 3); else { l.e = r.call(way(e, -8), e, e + 32, r.w(my + 48), r.w(out + 16)); r.b(e + 3, l.e - e); } break; } }
            r.all(my + 128, w0(d)); const u32 s = child(r, mesh, name, shape); r.all(part, s); r.all(part + 16, name); const V moment = r.one(out + 3136); const u32 from = r.w(out); l.e = r.call(way(e, 0), my, e, e + 32, e + 16, out); r.b(e + 3, l.e - e); if (swap) swap_contacts(r, out, from, moment); break; }
        case 6: l.e = e + 32; break;
        }
    next:
        if (l.src == l.src_end && !l.another()) break;
        if (!l.room_for_next()) r.all(in + 144, l.ea - l.out[0]);
    }
    l.close(w0(before)); return true;
}

bool f15688(native::Call& a) { Run r(a); return list_against(r, a.word(3), a.word(5), a.word(6), a.word(7), a.word(8)); }
const native::Add all[] = { native::Function{ "elf01", 0x15688, "KZ_COLLIDE_WHOLE", "collisions, a list of triangles against a thing", f15688 } };
}
