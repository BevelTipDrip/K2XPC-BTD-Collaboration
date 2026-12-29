// Havok's programs for an SPU, done natively: what the functions of collide_whole.cpp have in common. An address is that of the local store below 40000, and of the game's memory above: so the same function works on what
// the program has fetched and on what lies where it lies.
#pragma once
#include "native.h"
#include "hle.h"
#include <kz/spu_ops.h>
#include <cstring>

namespace havok {
using namespace kz; using namespace kz::spu; // V: a register, its first word in the last place; fa, fm ..: as the SPU counts
struct Run {
    SpuContext& c; SpuThread& t; u8* const ls; V stack; const V back[2]; // stack: r1 of the function that runs. back: r0 and r1, which the caller wants to find again
    explicit Run(native::Call& a) : c(a.c), t(a.t), ls(a.ls), stack(a.c.r[1]), back{ a.c.r[0], a.c.r[1] } {} ~Run() { c.r[0] = back[0]; c.r[1] = back[1]; }
    u8* at(u32 a) const { return (a < kSpuLsSize ? ls : g_mem) + a; }
    u32 w(u32 a) const { return ld32(at(a)); } void w(u32 a, u32 v) const { st32(at(a), v); }
    u32 h(u32 a) const { return ld16(at(a)); } void h(u32 a, u32 v) const { st16(at(a), (u16)v); }
    u32 b(u32 a) const { return *at(a); } void b(u32 a, u32 v) const { *at(a) = (u8)v; }
    V q(u32 a) const { return rev(_mm_load_si128((const V*)at(a))); } void q(u32 a, V v) const { _mm_store_si128((V*)at(a), rev(v)); }
    void all(u32 a, u32 v) const { q(a, _mm_set1_epi32((int)v)); } // the same word four times
    V one(u32 a) const { return pref(w(a)); } // a number, in the first word
    void copy(u32 to, u32 from, u32 n) const { for (u32 i = 0; i < n; i += 16) _mm_store_si128((V*)(at(to) + i), _mm_load_si128((const V*)(at(from) + i))); }
    void get(u32 to, u32 ea, u32 n) const { if (line_others) [[unlikely]] line_others(ea, n); memcpy(ls + to, g_mem + ea, n); }
    void put(u32 from, u32 ea, u32 n) const { memcpy(g_mem + ea, ls + from, n); spu_lines_written(ea, n); }
    void unread(u32 ea, u32 n) const { if (n && native::Job::leftovers) native::Job::leftovers->push_back({ ea, n }); } // what lies there is left over from something else, and nobody reads it: not compared (job_tapes.cpp)
    // A function of the program, with these arguments; it has its stack below ours
    template <class... A> u32 call(u32 fn, A... args) const {
        u32 k = 3; ((c.r[k++] = arg(args)), ...); c.r[0] = pref(native::Job::HERE); c.r[1] = stack; u32 pc = fn; c.depth++;
        do pc = spu_dispatch(c, ls, pc); while (pc != native::Job::HERE && !(pc & 3)); c.depth--; if (pc != native::Job::HERE) spu_die(t, "%05X did not come back", fn); return w0(c.r[3]); }
    static V arg(u32 v) { return _mm_set1_epi32((int)v); } static V arg(V v) { return v; }
};
struct Frame { // room on the stack of the program for a function of ours, given back at its end
    Run& r; const V before; const u32 at; Frame(Run& r, u32 size) : r(r), before(r.stack), at((w0(r.stack) - size) & kSpuLsMask) { r.stack = ai(r.stack, -(int)size); } ~Frame() { r.stack = before; }
};
SPUOP V x(V v) { return _mm_shuffle_epi32(v, 0xFF); } SPUOP V y(V v) { return _mm_shuffle_epi32(v, 0xAA); } SPUOP V z(V v) { return _mm_shuffle_epi32(v, 0x55); } SPUOP V u(V v) { return _mm_shuffle_epi32(v, 0); } // one of its words, four times
SPUOP V num(u32 v) { return _mm_set1_epi32((int)v); }
SPUOP V turn(V v, int by) { return !by ? v : by == 4 ? _mm_shuffle_epi32(v, 0x93) : by == 8 ? _mm_shuffle_epi32(v, 0x4E) : _mm_shuffle_epi32(v, 0x39); }
SPUOP V set_w(V v, V w) { return _mm_castps_si128(_mm_insert_ps(f(v), f(w), 0xC0)); } // the first word of w in the last place of v
SPUOP V of(V a, V b, V c, V d) { return i(_mm_movehl_ps(_mm_unpackhi_ps(f(b), f(a)), _mm_unpackhi_ps(f(d), f(c)))); } // their first words, put together
SPUOP bool more(V a, V b) { return w0(fcgt(a, b)) != 0; } SPUOP bool same_number(V a, V b) { return w0(fceq(a, b)) != 0; }
SPUOP V sum842(V p) { return fa(fa(p, turn(p, 8)), turn(p, 4)); } // x + z, then y (in this order)
SPUOP V signs() { return K(0x80000000, 0x80000000, 0x80000000, 0); }
u32 triangles_near(SpuThread& t, const u8* ls, u32 code, const int hi[3], const int lo[3], u8* names, u32 room); // collide.cpp: the names of a shape's triangles that a box touches
}
