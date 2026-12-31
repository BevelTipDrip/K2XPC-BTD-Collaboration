// The marks of bullets and explosions: wws00 (Gfx.DecalUpdate, some 13 jobs a frame in a battle) as a whole, natively. KZ_DECALS_NATIVE=1 (native.h; kb, decals-native). When these jobs run is decals.cpp.
//
// A job is one set of marks. It ages them, takes out those that are gone, puts the new ones behind the others, works out a box for each material and one for the set, looks which materials are in view, and writes their vertices and indices.
// The program copies all marks into its local store and all of them back, though in most frames none has changed: here they stay where they are, and only what changes is written.
//   arguments  {the set, its state: one more when the job is done}; room 1: what follows, made anew by the engine for each job; room 2: to work in
//              +0 planes of the view, +60 how many, +7C the kind of mark, +80 the time step, +88 bytes a vertex, +B4 vertices so far, +B8 how many materials, +BC which (a byte each), +FC so many bytes of the old marks go at once,
//              +100 the old marks from, to, and their room to, +10C the new ones from, to, +11C where vertices go and +120 how many fit, +124 where indices go and +128 how many, +12C where 48 bytes about the set go: its box, triangles,
//              vertices, bytes of marks
//   material   144 bytes each from +130 on: the box, +2C whether it has a matrix, +34 and +38 its indices from, to, +3E 1: in view, 2: not, 0: there is none of it, +40 the matrix, +80 triangles, +84 vertices, +88 where its first 64 bytes go
//              (0: the material is gone, and its marks with it)
//   kind       96 bytes: +10 above four times so many vertices marks begin to go, +20 they come slowly, +24 how fast, +28 they go, +2C how fast, +30 how much shows is one byte from 0 to 255 (0), or up to 128, and from 128 up while it goes
//   mark       +10 its size, +12 vertices, +14 how much shows of it (-1 to 0: it goes), +18 material, +1A polygons, +1C the corners of each; then, from the next 4 bytes on, the vertices: the place, +F how much shows
//
// The arithmetic is the SPU's own (spu_ops.h), in the program's order: the bytes are the same. Left to the program: what does not add up (corners, sizes, rooms), more than 6 planes, marks of a material that the set does not name
// and that is still there. Not written: what the program sends of its local store without having set it (behind the last index and the last vertex, the last word about the set).
#include "native.h"
#include "kz/spu_ops.h"
#include <algorithm>
#include <atomic>
#include <cstring>
using namespace kz;

namespace {
using V = __m128i; using spu::fa; using spu::fcgt; using spu::fm; using spu::fma; using spu::selb; constexpr u32 LIST = 0x2530, MATERIAL = 0x130, EACH = 0x90, MOST = 64, LARGE = 8192;
u32 word(const u8* p) { return ld32((u8*)p); }
u32 half(const u8* p) { return ld16((u8*)p); }
V turned(V v) { return _mm_shuffle_epi8(v, _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12)); } // each number, not the order: x is the first
V four(const u8* p) { return turned(_mm_loadu_si128((const V*)p)); }
void put(u8* p, V v) { _mm_storeu_si128((V*)p, turned(v)); }
V all(u32 v) { return _mm_set1_epi32((int)v); }
bool is(V v) { return _mm_cvtsi128_si32(v) != 0; }
template <int N> V only(V v) { return _mm_shuffle_epi32(v, N * 0x55); }
V low(V a, V b) { return selb(a, b, fcgt(a, b)); }
V high(V a, V b) { return selb(b, a, fcgt(a, b)); }

struct Mark { const u8* p; u32 size, vertices, polygons, material; explicit Mark(const u8* p) : p(p), size(half(p + 0x10)), vertices(half(p + 0x12)), polygons(half(p + 0x1A)), material(half(p + 0x18)) {} u32 first() const { return 0x1C + polygons * 2 + 3 & ~3u; } };
struct Material { V lo, hi; const u8* in; u32 triangles, vertices, from, to; u16 state; }; // set up by of()
struct Set {
    const u8 *l, *kind; u32 count = 0, used = 0, added = 0, state, stride, old, gone, room, fresh, planes, vertices, indices, places; const u8* which; u64 named = 0, there = 0; Material m[MOST];
};

// Do these marks add up? Their vertices and triangles are added to what is wanted. named: the materials that the set names
bool sound(const Set& s, const u8* p, u32 size, bool is_new, u32& vertices, u32& triangles) {
    for (const u8* const end = p + size; p != end;) {
        const Mark k(p); if (!k.size || k.size & 15 || k.size > (u32)(end - p) || k.material >= MOST || k.first() + k.vertices * s.stride > k.size) return false;
        if (!(s.named >> k.material & 1) && (is_new || word(s.l + MATERIAL + k.material * EACH + 0x88))) return false;
        u32 n = 0; for (u32 i = 0; i < k.polygons; i++) { const u32 c = half(p + 0x1C + i * 2); if (c < 2) return false; n += c; } if (n != k.vertices) return false; vertices += n; triangles += n - 2 * k.polygons; p += k.size;
    }
    return true;
}
const char* unknown(native::Job& j, Set& s) { // why it is left to the program, or null. Nothing is written or asked before that is clear
    const u8* a = j.at(j.ls32(j.context + 0x20) & ~15u); s.state = word(a + 4); const u32 rooms = 0xDF0 + (j.ls32(0x12E0) & 3) * 64, one = j.ls32(rooms + 4), two = j.ls32(rooms + 8); if (!s.state || s.state & 3 || !one || !two) return "arguments";
    const u8* l = s.l = j.input(j.buffer(1), LIST); const u32 kind = word(l + 0x7C), from = word(l + 0x100), to = word(l + 0x104), end = word(l + 0x108), n = word(l + 0x10C), n_end = word(l + 0x110); s.kind = j.in(kind); s.planes = word(l + 0x60); s.stride = word(l + 0x88); s.count = word(l + 0xB8); s.which = l + 0xBC;
    s.old = from; s.gone = word(l + 0xFC); s.used = to - from; s.room = end - from; s.fresh = n; s.added = n_end - n; s.vertices = word(l + 0x11C); s.indices = word(l + 0x124); s.places = word(l + 0x128); const u32 about = word(l + 0x12C);
    if (!kind || kind & 15 || s.planes > 6 || s.stride < 16 || s.stride > 256 || s.stride & 3 || s.count > MOST || about & 15) return "the set";
    if ((from | n | s.used | s.added | s.gone) & 15 || s.used > s.room || s.gone > s.used || s.room > 0x40000 || s.added > 0x40000 || s.used - s.gone + s.added > s.room || (s.room && !from) || (s.added && !n) || 128 + (s.room + 127 & ~127u) + LARGE * 3 + s.added > (two >> 16 & 0xFF) << 10) return "the room for its marks";
    for (u32 i = 0; i < s.count; i++) { const u32 k = s.which[i]; if (k >= MOST || s.named >> k & 1) return "materials"; const u8* m = l + MATERIAL + k * EACH; const u32 ea = word(m + 0x88); if (!ea || ea & 15 || word(m + 0x80) || word(m + 0x84)) return "a material"; s.named |= 1ull << k; }
    for (u32 i = 0; i < s.used; i += 64) _mm_prefetch((const char*)j.in(from) + i, _MM_HINT_T0); // (some 16 KB, all of which is wanted)
    u32 vertices = 0, triangles = 0; if (!sound(s, j.in(from + s.gone), s.used - s.gone, false, vertices, triangles) || !sound(s, j.in(n), s.added, true, vertices, triangles)) return "a mark";
    if (s.places > LARGE || s.places & 7 || triangles * 3 > s.places || (s.places && (!s.indices || s.indices & 15)) || vertices > word(l + 0x120) || (vertices && (!s.vertices || s.vertices & 15))) return "the room for vertices and indices";
    return nullptr;
}

Material& of(Set& s, u32 k) { Material& m = s.m[k]; if (!(s.there >> k & 1)) { s.there |= 1ull << k; m.in = s.l + MATERIAL + k * EACH; m.lo = four(m.in); m.hi = four(m.in + 16); m.triangles = m.vertices = m.from = m.to = m.state = 0; } return m; }
u8 shown(V a, bool halves) { // how much of it shows, as a byte
    auto whole = [&](u32 by) { return _mm_cvtsi128_si32(spu::cflts<0>(fm(by == 255 ? _mm_and_si128(a, all(0x7FFFFFFF)) : a, all(by == 255 ? 0x437F0000 : 0x43000000)))); }; const auto in = [](int v, int lo, int hi) { return (u8)(v > hi ? hi : v < lo ? lo : v); };
    return !halves ? in(whole(255), 0, 255) : is(fcgt(_mm_setzero_si128(), a)) ? in((int)((u32)whole(128) + 256), 128, 255) : in(whole(128), 0, 128);
}
u32 aged(Set& s, u8* const list, u32& from) { // the old marks, one step on. Returns the bytes that are left; from: the first that has changed
    const V none = _mm_setzero_si128(), one = all(0x3F800000), minus = all(0xBF800000), step = all(word(s.l + 0x80)), comes = all(word(s.kind + 0x24)), goes = all(word(s.kind + 0x2C)); const bool slowly = is(fcgt(all(word(s.kind + 0x20)), none)), end = is(fcgt(all(word(s.kind + 0x28)), none)), halves = s.kind[0x30];
    int over = (int)(word(s.l + 0xB4) - word(s.kind + 0x10) * 4); u8* to = list; from = s.gone ? 0 : s.used;
    for (u8 *p = list + s.gone, *const last = list + s.used; p != last;) {
        const Mark k(p); Material& m = of(s, k.material); if (!word(m.in + 0x88)) { from = std::min(from, (u32)(to - list)); p += k.size; continue; }
        const V a = all(word(p + 0x14)); V now = one; const bool going = is(fcgt(none, a));
        if (end && (going || over > 0)) { // it goes, or begins to
            now = fma(goes, step, going ? a : minus); over -= (int)k.vertices; if (is(fcgt(minus, now))) now = minus; else if (is(fcgt(now, none)) || !is(fcgt(all(0xBB83126E), now))) { from = std::min(from, (u32)(to - list)); p += k.size; continue; } // (gone: from -0.004 on)
        } else if (slowly) { now = fma(comes, step, a); if (is(fcgt(none, now))) now = none; else if (is(fcgt(now, one))) now = one; }
        m.triangles += k.vertices - 2 * k.polygons; m.vertices += k.vertices;
        if (to != p) memmove(to, p, k.size); // (first, so that behind the new end nothing changes)
        if (!is(spu::fceq(a, now))) { const u8 b = shown(now, halves); u8* v = to + k.first() + 15; for (u32 i = 0; i < k.vertices; i++, v += s.stride) *v = b; st32(to + 0x14, (u32)_mm_cvtsi128_si32(now)); from = std::min(from, (u32)(to - list)); }
        to += k.size; p += k.size;
    }
    return (u32)(to - list);
}
void joined(Set& s, u8* const to) { // the new ones: behind the others, and into the boxes
    memcpy(to, native::Job::in(s.fresh), s.added);
    for (const u8 *p = to, *const last = to + s.added; p != last;) {
        const Mark k(p); Material& m = of(s, k.material); m.triangles += k.vertices - 2 * k.polygons; m.vertices += k.vertices; const u8* v = p + k.first();
        for (u32 i = 0; i < k.vertices; i++, v += s.stride) { const V q = _mm_shuffle_epi32(four(v), 0xA4); m.lo = low(m.lo, q); m.hi = high(m.hi, q); } p += k.size;
    }
}
void moved(const u8* t, V& lo, V& hi) { // a box by its material's matrix; an empty one stays
    if (_mm_movemask_ps(_mm_castsi128_ps(fcgt(_mm_shuffle_epi32(lo, 0xA4), _mm_shuffle_epi32(hi, 0xA4))))) return; const V x = four(t), y = four(t + 16), z = four(t + 32), w = four(t + 48);
    const V a = fm(x, only<0>(lo)), b = fm(x, only<0>(hi)), c = fm(y, only<1>(lo)), d = fm(y, only<1>(hi)), e = fm(z, only<2>(lo)), f = fm(z, only<2>(hi)), g = fcgt(a, b), h = fcgt(c, d), i = fcgt(e, f);
    lo = fa(fa(fa(w, selb(a, b, g)), selb(c, d, h)), selb(e, f, i)); hi = fa(fa(fa(w, selb(b, a, g)), selb(d, c, h)), selb(f, e, i));
}
bool seen(const Set& s, V lo, V hi) {
    const V none = _mm_setzero_si128(); for (u32 i = 0; i < s.planes; i++) { const V p = four(s.l + i * 16), q = fm(p, selb(hi, lo, fcgt(none, p))); if (is(fcgt(none, fa(fa(fa(only<0>(q), only<1>(q)), only<2>(q)), only<3>(p))))) return false; } return true;
}
// Vertices as they are, one behind the other; of each polygon a fan of triangles, in the part of the indices that is its material's
u32 drawn(Set& s, const u8* const list, u32 size, u8* to, u8* const indices) {
    u8* const start = to; u8* at[MOST]; for (u32 i = 0; i < s.count; i++) at[s.which[i]] = indices + s.m[s.which[i]].from * 2; const V next = _mm_setr_epi16(0, 1, 1, 0, 0, 0, 0, 0), big = _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, -1, -1, -1, -1, -1, -1, -1, -1); u32 base = 0;
    for (const u8 *p = list, *const last = list + size; p != last;) {
        const Mark k(p); p += k.size; if (s.m[k.material].state != 1) continue; const u32 bytes = k.vertices * s.stride; memcpy(to, k.p + k.first(), bytes); to += bytes; u8* q = at[k.material];
        for (u32 i = 0; i < k.polygons; i++) {
            const u32 c = half(k.p + 0x1C + i * 2); V t = _mm_add_epi16(_mm_shufflelo_epi16(_mm_cvtsi32_si128((int)base), 0xC0), _mm_setr_epi16(0, 1, 2, 0, 0, 0, 0, 0)); base += c;
            for (u32 n = 2; n < c; n++, q += 6) { const u64 v = (u64)_mm_cvtsi128_si64(_mm_shuffle_epi8(t, big)); memcpy(q, &v, 4); const u16 w = (u16)(v >> 32); memcpy(q + 4, &w, 2); t = _mm_add_epi16(t, next); }
        }
        at[k.material] = q;
    }
    return (u32)(to - start);
}
void work(native::Job& j, Set& s) {
    j.c.int_enabled = 0; j.manager(0x44, { j.context + 0x44, 0x44 }); j.c.int_enabled = 1; if (j.c.int_pending) { j.c.r[0] = spu_pref(native::Job::HERE); spu_interrupts_enabled(j.c, native::Job::HERE); } // (all is there; its tags it need not ask for)
    j.get(word(s.l + 0x7C), 96); if (s.used) j.get(s.old, s.used); if (s.added) j.get(s.fresh, s.added); u8* const list = j.out(s.old, s.room); u32 from, size = aged(s, list, from); if (s.added) { from = std::min(from, size); joined(s, list + size); size += s.added; } if (from < size) j.wrote(s.old + from, size - from);
    V lo = all(0x7F7FFFFE), hi = all(0xFF7FFFFE); u32 triangles = 0, vertices = 0, places = 0;
    for (u32 i = 0; i < s.count; i++) {
        Material& m = of(s, s.which[i]); triangles += m.triangles; vertices += m.vertices; m.from = m.to = places; if (!m.vertices) continue; V a = m.lo, b = m.hi; if (word(m.in + 0x2C)) moved(m.in + 0x40, a, b); lo = low(lo, a); hi = high(hi, b);
        m.state = seen(s, a, b) ? 1 : 2; if (m.state == 1) m.to = places += m.triangles * 3;
    }
    if (vertices) { u8* const out = j.out(s.vertices, vertices * s.stride + 15 & ~15u); const u32 bytes = drawn(s, list, size, out, j.out(s.indices, places * 2)), whole = bytes + 15 & ~15u; if (whole) j.wrote(s.vertices, whole); if (whole > bytes) j.unread(s.vertices + bytes, whole - bytes); }
    if (places) j.wrote(s.indices, places * 2); if (s.places > places) j.unread(s.indices + places * 2, (s.places - places) * 2); // (the program sends all places, with what lay in its local store behind the last index)
    for (u32 i = 0; i < s.count; i++) { const Material& m = s.m[s.which[i]]; const u32 ea = word(m.in + 0x88); u8* p = j.out(ea, 64); put(p, m.lo); put(p + 16, m.hi); memcpy(p + 32, m.in + 32, 32); st32(p + 0x34, m.from); st32(p + 0x38, m.to); st16(p + 0x3E, m.state); j.wrote(ea, 64); }
    if (const u32 ea = word(s.l + 0x12C)) { u8* p = j.out(ea, 48); put(p, lo); put(p + 16, hi); st32(p + 32, triangles); st32(p + 36, vertices); st32(p + 40, size); j.wrote(ea, 44); j.unread(ea + 44, 4); }
    line_update(s.state, [&](u8* l) { std::atomic_ref<u32> a(*(u32*)(l + (s.state & 127))); u32 was = a.load(std::memory_order_relaxed); while (!a.compare_exchange_weak(was, _byteswap_ulong(_byteswap_ulong(was) + 1))) {} return true; });
}
bool decals(native::Job& j) {
    const u32 mode = _mm_getcsr(); _mm_setcsr(kSpuMxcsr); struct Back { u32 m; ~Back() { _mm_setcsr(m); } } b{ mode }; Set s; const char* const why = unknown(j, s); if (!why) { work(j, s); return true; }
    static std::atomic<u32> told{ 0 }; if (told.load(std::memory_order_relaxed) < 4 && told++ < 4) kz_log("KZ_DECALS_NATIVE: left to the program: %s (%u materials, %u + %u bytes of marks)", why, s.count, s.used, s.added); return false;
}
const native::AddJob mine({ "wws00", 0x30, "KZ_DECALS_NATIVE", "marks of bullets", decals });
}
