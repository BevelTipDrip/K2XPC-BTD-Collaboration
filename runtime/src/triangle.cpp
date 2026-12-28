// A triangle of a mesh, by its name: a function of Havok's that is in several SPU programs, instruction for instruction: elf01 (collisions), elf04 (the world's rays), wws04 (the particles' rays). KZ_TRIANGLES=0: the program's own. This
// does it natively there. It is also in elf02 (queries, 09720), where no test ever saw it called: that one stays as it is. A mesh keeps three numbers for a triangle and a corner for each number; the program fetches both, and what part of the mesh they belong to, in lines of 128 and 256 bytes into a small store of its own
// (three to six looks into it for one triangle, and a transfer for each that misses). Here they are read where they are.
//
// Its arguments: r3 the mesh (in the local store), r4 the name of the triangle (its upper bits the part, how many says +90; negative: something else than a triangle), r5 where the shape made of it goes; that comes back in r3.
// The mesh: +20 its only part, or +98 where they are in the game's memory, 64 bytes each, and +9C how many; +60 its scale; +91 1: every second triangle the other way round, +92 bytes from corner to corner, +93 bytes from triangle to triangle,
// +94 bytes from name to name, +A8 numbers for the edges, +AC whether there are any, +B4 and +B8 what every triangle gets. A part: +8 1: 16-bit numbers, +9 1: names of one byte, else of two, +A moved, +B turned, +C the corners, +14 the
// numbers, +1C its first edge number, +20 where it is moved to, +2C the names.
#include "native.h"
#include "hle.h"
using native::Call;

namespace {
struct Places { u32 thick, named; }; // the first: how thick triangles are, a vector; the first byte of the second: the triangle gets a name of its own (of what it is made of)
constexpr Places COLLIDE{ 0x25700, 0x26E90 }, WORLD{ 0x197C0, 0x1A110 }, PARTICLES{ 0x11180, 0x11A50 };

template <const Places& IN> bool triangle(Call& a) {
    const u32 name = a.word(4), out = a.word(5); const u8* const m = a.at(a.word(3)); if ((s32)name < 0) return false;
    const u32 bits = (s8)m[0x90] & 63, n = bits > 31 ? 0 : name & 0xFFFFFFFF >> bits, down = 32 - (s8)m[0x90] & 63, which = down > 31 ? 0 : name >> down;
    const u8* const part = ld32((u8*)m + 0x9C) == 1 ? m + 0x20 : g_mem + (ld32((u8*)m + 0x98) + which * 64); if (part[11]) return false; // (turned: left to the original)
    const u8* const p = g_mem + (ld32((u8*)part + 0x14) + n * (s32)(s8)m[0x93]); const u32 odd = n & (s32)(s8)m[0x91], second = odd + 1, third = (odd ^ 1) + 1; u32 corner[3];
    if (part[8] == 1) { corner[0] = ld16((u8*)p); corner[1] = ld16((u8*)p + second * 2); corner[2] = ld16((u8*)p + third * 2); } else { corner[0] = ld32((u8*)p); corner[1] = ld32((u8*)p + second * 4); corner[2] = ld32((u8*)p + third * 4); }
    const u32 base = ld32((u8*)part + 0xC), step = (u32)(s32)(s8)m[0x92], edges = ld32((u8*)m + 0xAC) ? ld16(g_mem + (ld32((u8*)m + 0xA8) + (n + ld32((u8*)part + 0x1C)) * 2)) : 0;
    const __m128 scale = Call::quad(m + 0x60), zero = _mm_setzero_ps(), moved = part[10] ? Call::quad(part + 0x20) : zero, thick = a.quad(a.at(IN.thick)), t = _mm_mul_ps(thick, thick);
    u8* const o = a.at(out); if (*a.at(IN.named)) { u32 of = ~0u; if (const u32 names = ld32((u8*)part + 0x2C); names && (s8)m[0x94] > 0) { const u8* const q = g_mem + (names + n * (s8)m[0x94]); of = part[9] == 1 ? *q : ld16((u8*)q); } st32(o + 8, of); } st32(o + 12, 5); st32(o + 16, ld32((u8*)m + 0xB8)); st16(o + 20, (u16)edges); o[22] = m[0xB4]; o[23] = _mm_comigt_ss(_mm_add_ss(_mm_shuffle_ps(t, t, 0x55), _mm_add_ss(t, _mm_shuffle_ps(t, t, 0xAA))), zero);
    memcpy(o + 80, a.at(IN.thick), 16); const __m128 xyz = _mm_castsi128_ps(_mm_setr_epi32(-1, -1, -1, 0));
    for (u32 i = 0; i < 3; i++) Call::store(o + 32 + i * 16, _mm_and_ps(_mm_add_ps(_mm_mul_ps(Call::quad(g_mem + (base + corner[i] * step)), scale), moved), xyz)); // (the fourth is what lay on the program's stack: nobody's)
    a.c.r[3] = kz::spu_pref(out); return true;
}
void made(Call& a, native::Parts& parts) { const u32 o = a.word(5); parts.push_back({ native::Part::EXACT, o + 8, 16 }); for (u32 i = 0; i < 3; i++) parts.push_back({ native::Part::EXACT, o + 32 + i * 16, 12 }); parts.push_back({ native::Part::EXACT, o + 80, 16 }); }
#define ONE(program, at, in, text) native::Function{ program, at, "KZ_TRIANGLES", text, triangle<in>, made }
const native::Add all[] = { ONE("elf01", 0xA1D0, COLLIDE, "a triangle of a mesh, for collisions"), ONE("elf04", 0xED88, WORLD, "a triangle of a mesh, for the world's rays"), ONE("wws04", 0x8408, PARTICLES, "a triangle of a mesh, for the particles' rays") };
}
