// Havok's programs for the physics, elf00 (hkpIntegrate) and elf01 (hkpCollide): what they fetch, piece by piece and each time waiting for it, is asked for beforehand here. KZ_PHYSICS_AHEAD=1; the program does all as before.
#include "native.h"
#include "hle.h"
using native::Call;

namespace {
u32 at(u32 ea) { return ld32(g_mem + ea); }
void fetch(u32 ea, u32 size) { if (!ea) return; for (u32 l = ea & ~63u; l < ea + size; l += 64) _mm_prefetch((const char*)g_mem + l, _MM_HINT_T0); }

// A job of elf01, r6: +C where in the list it begins (by 16 bytes), +14 how many pieces, +18 the list: the address of each piece; a piece has up to four pairs, 128 bytes each, +1C: the bytes of the last piece.
// A pair: +8 its contacts (128 bytes; +3C the points, +40 their bytes, +6C 48 bytes more), +10 and +14 the two bodies, 16 bytes in (512 bytes; +10 the shape, +22 its bytes), +20 the triangles that were near last time: +4 how many pieces of 512 bytes,
// +8 negative: their addresses follow at +C, else they are at +0.
bool pairs(Call& a) {
    const u8* const j = a.at(a.word(6)); const u32 n = ld32((u8*)j + 0x14), list = ld32((u8*)j + 0x18) + ld32((u8*)j + 0xC) * 16, last = ld32((u8*)j + 0x1C); u32 pair[256], count = 0; fetch(list, n * 4);
    for (u32 i = 0; i < n; i++) for (u32 k = 0, e = at(list + i * 4), size = i + 1 < n ? 0x200 : last; k < size && count < 256; k += 128) fetch(pair[count++] = e + k, 128);
    u32 before = 0; for (u32 i = 0; i < count; i++) { const u32 p = pair[i]; fetch(at(p + 8), 128); for (u32 k : { 0x10u, 0x14u }) if (const u32 b = at(p + k) - 16; b != before) fetch(before = b, 512); if (g_mem[p] == 2 && at(p + 0x24)) if ((s32)at(p + 0x28) >= 0) fetch(at(p + 0x20), 16); else fetch(at(p + 0x2C), 512); }
    before = 0; for (u32 i = 0; i < count; i++) { const u32 p = pair[i], m = at(p + 8); fetch(at(m + 0x3C), at(m + 0x40)); fetch(at(m + 0x6C), 48); for (u32 k : { 0x10u, 0x14u }) if (const u32 b = at(p + k) - 16; b != before) { before = b; fetch(at(b + 0x10), ld16(g_mem + b + 0x22)); } if (g_mem[p] == 2 && at(p + 0x24) && (s32)at(p + 0x28) >= 0) fetch(at(at(p + 0x20)), 512); }
    return false;
}
const native::Add all[] = { native::Function{ "elf01", 0x43F0, "KZ_PHYSICS_AHEAD", "collisions, what a job needs is fetched beforehand", pairs } };
}
