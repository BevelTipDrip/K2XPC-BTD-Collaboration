// The physics' collisions: elf01 (hkpCollide, Havok's own program for an SPU). After an explosion each piece of debris is held against the level around it, and the main thread waits for that. KZ_COLLIDE=1 does the largest function
// natively: 23878, which finds the triangles of a shape that a box touches (kb, collide-native).
//
// A shape's tree is a byte code (Havok's MOPP), in pieces of 512 bytes, the same as in raycast.cpp: each instruction asks on which side of a plane the box lies, a last one names a triangle. All numbers are whole ones: 0 to 255 over the part
// of the shape that is looked at, and 24 bits over the whole of it. The program fetches the pieces into a small store of its own, looks each up again after every branch, and reads every byte as 16 bytes, a rotation and a mask.
//
// Its object (r3), a word at the start of every 16 bytes: +0 where the names go, +10 how many there are, +20 room for how many, +30 to +50 the box's end along x, y, z in 24 bits, +60 to +80 its beginning, +A0 a mask for the number of the piece that
// goes into a name, +C0 the first piece in the game's memory. What changes on the way (r4), the same way: +0 to +20 the end plus one and +30 to +50 the beginning, in the numbers of this part, +60 to +80 where this part begins, +90 what is
// added to a name, +A0 how far the numbers are shifted. r5: where to begin, in its store; r6: the number of that piece.
#include "native.h"
#include "hle.h"
#include "havok.h"
using native::Call;

namespace {
enum Op : u8 { BAD, RETURN, SCALE, SKIP2, SKIP3, SKIP5, NAME4, NAME8, NAME16, NAME24, NAME32, NAMES8, NAMES16, NAMES32, GO8, GO16, GO24, PIECE, SPLIT, SPLIT_1, SPLIT_GO, XY_, X_Y, XZ_, X_Z, YZ_, Y_Z, XYZ_, XY_Z, X_YZ, X_Y_Z, CUT, CUT24 };
struct Ops { // which instruction is which: by the address of the program's own code for it
    static constexpr u32 TABLE = 0x23924; Op of[108]; Ops(const u8* ls) {
        static const struct { u32 at; Op op; } known[] = { { 0x23B94, RETURN }, { 0x23BC8, SCALE }, { 0x23E5C, SKIP2 }, { 0x23E20, SKIP3 }, { 0x23D04, SKIP5 }, { 0x24404, SKIP5 }, { 0x23EDC, NAME4 }, { 0x23ED4, NAME8 }, { 0x23EC0, NAME16 }, { 0x23E88, NAME24 },
            { 0x23B00, NAME32 }, { 0x24414, NAMES8 }, { 0x2461C, NAMES16 }, { 0x2453C, NAMES32 }, { 0x24528, GO8 }, { 0x24500, GO16 }, { 0x244B8, GO24 }, { 0x246C8, PIECE }, { 0x243D0, SPLIT }, { 0x24098, SPLIT_1 }, { 0x24020, SPLIT_GO }, { 0x24348, XY_ },
            { 0x24310, X_Y }, { 0x24394, XZ_ }, { 0x24380, X_Z }, { 0x243BC, YZ_ }, { 0x243A8, Y_Z }, { 0x242C8, XYZ_ }, { 0x24278, XY_Z }, { 0x24180, X_YZ }, { 0x241E8, X_Y_Z }, { 0x23FD0, CUT }, { 0x23EE8, CUT24 } };
        for (u32 i = 0; i < 108; i++) { const u32 at = ld32((u8*)ls + TABLE + i * 4) & 0x3FFFC; of[i] = BAD; for (auto& k : known) if (k.at == at) of[i] = k.op; }
    }
};
struct Part { s32 hi[3], lo[3], off[3]; u32 names, shift; };
struct Box {
    SpuThread& t; const Ops& ops; const u8* code; u8* out; u32 n, room, mask; s32 hi[3], lo[3];
    void name(u32 v, const Part& q, u32 piece) { if ((s32)room > (s32)n) { st32(out + n * 4, v + q.names | (piece << 8 & mask)); n++; } }
    void run(const Part& given, const u8* p, u32 piece) {
        Part own; const Part* q = &given; auto mine = [&]() -> Part& { if (q != &own) { own = *q; q = &own; } return own; };
        for (;;) {
            const u32 c = *p; u32 first = 0, second; s32 end, begin, least, most; const u8* next; // (the box here: from least to most; the first half goes up to end, the second begins at begin)
            switch (c < 108 ? ops.of[c] : BAD) {
            case RETURN: return;
            case SCALE: { Part& m = mine(); m.shift += c; const u32 by = 16 - m.shift & 63, s = by > 31 ? 31 : by; for (int i = 0; i < 3; i++) { m.off[i] = (s32)((u32)(m.off[i] + p[1 + i]) << c); m.hi[i] = (hi[i] >> s) - m.off[i] + 1; m.lo[i] = (lo[i] >> s) - m.off[i]; } p += 4; continue; }
            case SKIP2: p += 2; continue; case SKIP3: p += 3; continue; case SKIP5: p += 5; continue; // (properties of the triangles, which nobody reads here; data)
            case NAME4: return name(c - 48, *q, piece);
            case NAME8: return name(p[1], *q, piece);
            case NAME16: return name(p[1] << 8 | p[2], *q, piece);
            case NAME24: return name(p[1] << 16 | p[2] << 8 | p[3], *q, piece);
            case NAME32: return name(ld32((u8*)p + 1), *q, piece);
            case NAMES8: mine().names += p[1]; p += 2; continue;
            case NAMES16: mine().names += p[1] << 8 | p[2]; p += 3; continue;
            case NAMES32: mine().names = ld32((u8*)p + 1); p += 5; continue;
            case GO8: p += 2 + p[1]; continue;
            case GO16: p += 3 + (p[1] << 8 | p[2]); continue;
            case GO24: p += 4 + (p[1] << 16 | p[2] << 8 | p[3]); continue;
            case PIECE: piece = p[1] << 8 | p[2]; p = code + piece * 512; continue;
            case CUT: { const u32 i = c - 38; if (p[1] > q->hi[i] || p[2] <= q->lo[i]) return; p += 3; continue; } // nothing outside of these two planes
            case CUT24: { const u32 i = c - 41; if ((p[1] << 16 | p[2] << 8 | p[3]) > hi[i] || lo[i] > (p[4] << 16 | p[5] << 8 | p[6])) return; p += 7; continue; }
            case SPLIT_1: { const u32 i = c - 32; next = p + 3; if (q->hi[i] <= p[1]) { p = next; continue; } if (q->lo[i] <= p[1]) run(*q, next, piece); p = next + p[2]; continue; }
            case SPLIT: { const u32 i = c - 16; end = p[1]; begin = p[2]; second = p[3]; next = p + 4; least = q->lo[i]; most = q->hi[i]; break; }
            case SPLIT_GO: { const u32 i = c - 35; end = p[1]; begin = p[2]; first = p[3] << 8 | p[4]; second = p[5] << 8 | p[6]; next = p + 7; least = q->lo[i]; most = q->hi[i]; break; }
            #define SUM(times, less, low, high) { end = times * p[1] - less; begin = times * p[2] - less; second = p[3]; next = p + 4; least = low; most = high; break; }
            #define L(i) q->lo[i]
            #define H(i) q->hi[i]
            case XY_: SUM(2, 0, L(0) + L(1), H(0) + H(1)) case X_Y: SUM(2, 255, L(0) - H(1), H(0) - L(1)) case XZ_: SUM(2, 0, L(0) + L(2), H(0) + H(2)) case X_Z: SUM(2, 255, L(0) - H(2), H(0) - L(2)) case YZ_: SUM(2, 0, L(1) + L(2), H(1) + H(2)) case Y_Z: SUM(2, 255, L(1) - H(2), H(1) - L(2))
            case XYZ_: SUM(3, 0, L(0) + L(1) + L(2), H(0) + H(1) + H(2)) case XY_Z: SUM(3, 255, L(0) + L(1) - H(2), H(0) + H(1) - L(2)) case X_YZ: SUM(3, 255, L(0) - H(1) + L(2), H(0) - L(1) + H(2)) case X_Y_Z: SUM(3, 510, L(0) - H(1) - H(2), H(0) - L(1) - L(2))
            #undef SUM
            #undef L
            #undef H
            default: spu_die(t, "collisions: instruction %02X of a shape at %08X", c, (u32)(p - g_mem));
            }
            if (most > begin) { if (end > least) run(*q, next + first, piece); p = next + second; } else if (end > least) p = next + first; else return;
        }
    }
};
bool near_box(Call& a) {
    static const Ops ops(a.ls); u8* const o = a.at(a.word(3)); const u8* const s = a.at(a.word(4)); const u32 piece = a.word(6); auto at = [](const u8* p, u32 i) { return (s32)ld32((u8*)p + i * 16); };
    Box b{ a.t, ops, g_mem + ld32(o + 192), a.at(ld32(o)), ld32(o + 16), ld32(o + 32), ld32(o + 160), { at(o, 3), at(o, 4), at(o, 5) }, { at(o, 6), at(o, 7), at(o, 8) } };
    b.run({ { at(s, 0), at(s, 1), at(s, 2) }, { at(s, 3), at(s, 4), at(s, 5) }, { at(s, 6), at(s, 7), at(s, 8) }, ld32((u8*)s + 144), ld32((u8*)s + 160) }, b.code + piece * 512 + (a.word(5) & 511), piece); st32(o + 16, b.n); return true;
}
void found(Call& a, native::Parts& parts) { const u32 o = a.word(3); parts.push_back({ native::Part::EXACT, o + 16, 4 }); parts.push_back({ native::Part::EXACT, ld32(a.at(o)), ld32(a.at(o + 32)) * 4 }); }
const native::Add all[] = { native::Function{ "elf01", 0x23878, "KZ_COLLIDE", "collisions, the triangles near a box", near_box, found } };
}
u32 havok::triangles_near(SpuThread& t, const u8* ls, u32 code, const int hi[3], const int lo[3], u8* names, u32 room) { // hi and lo in 24 bits over the whole of the shape
    static const Ops ops(ls); const u8* const p = g_mem + code; Box b{ t, ops, p, names, 0, room, *p == 13 ? ~0u : 0u, { hi[0], hi[1], hi[2] }, { lo[0], lo[1], lo[2] } };
    b.run({ { (hi[0] >> 16) + 1, (hi[1] >> 16) + 1, (hi[2] >> 16) + 1 }, { lo[0] >> 16, lo[1] >> 16, lo[2] >> 16 }, { 0, 0, 0 }, 0, 0 }, p, 0); return b.n;
}
