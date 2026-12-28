// The rays of the particles: wws04 (a job of the engine's own, Havok's ray cast on an SPU). Each particle looks with a ray whether it meets something; an explosion casts ten times as many as quiet play, some 20 us each. Two functions take
// three quarters of that. Both are done here (KZ_RAYS_NATIVE=0: as spu_native.cpp does them): 06C58, the walk through the tree over the world, and 0C9C8, the byte code of a shape.
//
// The tree halves the world along one axis after another. A node is 8 bytes in the game's memory:
//   first word negative: two more nodes side by side, so many bytes on (its bits 2 to 30), cut along axis (bits 0 and 1). The second word has two planes, 16 bits each over the whole width of the world: where the second one's part begins
//   and where the first one's ends. They may overlap.
//   first word 7FFFFFFF: nothing there. Any other: something of the world, its number; the second word says how far on its box is, eight 16-bit numbers: least x, y, z and one unused, most x, y, z and one unused.
// The program fetches nodes 256 bytes at a time into a small store that it looks through for each of them, and asks the object that gathers the hits after every step how far it still has to look. That is where its time goes; the sums are few.
//
// The object (r8): its table of functions first; +50 how far along the ray the nearest hit is, 0 to 1, +60 how many hits. Of the table +8 takes the number of a thing whose box the ray meets and casts the ray at it, +C ends, +10 says how far.
//
// The same two functions, instruction for instruction, are in elf04 (KdTreeSpu: the rays of the sounds, of the game's logic and of the physics itself). Just the addresses differ (Places). They are done
// here too (KZ_PHYSICS_RAYS=0: not). The second is also in elf02 (hkpCollisionQuery, 1FDF0, moved by 13428); no test ever saw it called, so that one stays as it is.
#include "native.h"
#include "hle.h"
#include "kz/spu_ops.h"
using native::Call;

namespace {
constexpr u32 FRAME = 496; // of the walk
struct Places { // where things are in a program. room: the end of the room it has given out; how_far, any_hit: two functions of the object that only read a word of it; moved: how far on the second function lies than in wws04; kinds: the kinds
    u32 room, how_far, any_hit, moved, kinds, filter; // of shape, 64 bytes each: +1C casts a ray at one, +24 gives the triangle with a name; filter: a function that says whether a triangle counts
};
constexpr Places PARTICLES{ 0x11AF0, 0x4838, 0x47C0, 0, 0x11640, 0x76F0 }, WORLD{ 0x1A1A0, 0x48F0, 0x4878, 0x8E98, 0x19D00, 0xE070 };
constexpr float STEP = 0x1.0001p-16f; // 1 / 65535 (37800080)
float real(const u8* p) { const u32 w = ld32((u8*)p); float f; memcpy(&f, &w, 4); return f; }
float mul(float a, float b) { return _mm_cvtss_f32(_mm_mul_ss(_mm_set_ss(a), _mm_set_ss(b))); }

u32 ask(Call& a, const Places& in, u32 function, u32 object, u32 number) { // a function of the program's own
    const u32 BACK = 0xCD08 + in.moved; a.c.r[0] = kz::spu::pref(BACK); a.c.r[3] = kz::spu::pref(object); a.c.r[4] = kz::spu::pref(number);
    if (const u32 at = kz::spu_call_indirect(a.c, a.ls, function & 0x3FFFC, BACK); at != BACK) spu_die(a.t, "ray cast: %X came back to %X", function, at);
    return a.word(3);
}

bool walk(Call& a, const Places& in) {
    const u32 root = a.word(3), object = a.word(8), deepest = a.word(9); if (deepest > 512) return false;
    const __m128 width = a.quad(a.at(a.word(4))), origin = a.quad(a.at(a.word(5))), from = a.quad(a.at(a.word(6))), to = a.quad(a.at(a.word(7)));
    const u32 table = ld32(a.at(object)), take = ld32(a.at(table + 8)), end = ld32(a.at(table + 12)), far_ = ld32(a.at(table + 16)); if ((far_ & 0x3FFFC) != in.how_far) return false;
    // ---- the ray: how long it is and one over its direction, as the program has them (its estimates, one step of Newton)
    const __m128 zero = _mm_setzero_ps(), one = _mm_set1_ps(1), w_only = _mm_castsi128_ps(_mm_setr_epi32(0, 0, 0, -1)); __m128 way = _mm_sub_ps(to, from), q = _mm_mul_ps(way, way);
    const float length2 = _mm_cvtss_f32(_mm_add_ss(_mm_add_ss(q, _mm_shuffle_ps(q, q, 0xAA)), _mm_shuffle_ps(q, q, 0x55))); float length = 0;
    if (length2 != 0) { const __m128 l = _mm_set_ss(length2), e = _mm_castsi128_ps(kz::spu::rsqrt(_mm_castps_si128(l))), r = _mm_fmadd_ss(_mm_fnmadd_ss(l, _mm_mul_ss(e, e), one), _mm_mul_ss(e, _mm_set_ss(.5f)), e); length = _mm_cvtss_f32(_mm_mul_ss(l, r)); way = _mm_mul_ps(way, _mm_shuffle_ps(r, r, 0)); }
    const __m128 still = _mm_cmpeq_ps(way, zero), full = _mm_blendv_ps(way, one, w_only), e = _mm_castsi128_ps(kz::spu::recip(_mm_castps_si128(full))), over = _mm_andnot_ps(still, _mm_andnot_ps(w_only, _mm_fmadd_ps(_mm_fnmadd_ps(e, full, one), e, e)));
    const __m128 slope = _mm_mul_ps(_mm_mul_ps(width, over), _mm_set1_ps(STEP)), start = _mm_mul_ps(_mm_sub_ps(origin, from), over), unit = _mm_mul_ps(width, _mm_set1_ps(STEP));
    alignas(16) float slopes[4], starts[4], froms[4], widths[4], origins[4]; _mm_store_ps(slopes, slope); _mm_store_ps(starts, start); _mm_store_ps(froms, from); _mm_store_ps(widths, width); _mm_store_ps(origins, origin);
    const int stands = _mm_movemask_ps(still) & 7, up = _mm_movemask_ps(_mm_cmpgt_ps(way, zero)); const __m128 forward = _mm_cmp_ps(over, zero, _CMP_NLT_UQ), none = _mm_cmpeq_ps(over, zero);

    u8* const best = a.at(object + 80); const u32 base = ld32(a.at(in.room)); st32(a.at(in.room), base + (deepest * 16 + 127 & ~127u)); // (what the program would have taken, so that everything else lies where it lies there)
    const __m128i sp = a.c.r[1], back = a.c.r[0]; a.c.r[1] = _mm_sub_epi32(sp, _mm_set1_epi32(FRAME)); Call::store(a.at(a.word(1)), _mm_castsi128_ps(_mm_shuffle_epi32(sp, 0x1B)));
    struct { u32 node; float least, most; } later[512]; u32 n = 0; auto limit = [&] { return mul(length, real(best)); };
    u32 node = root; float least = 0, most = length, reach = limit(); if (!(length > reach)) reach = length; bool there = true;
    while (there) {
        const u8* const p = g_mem + node; const u32 w = ld32((u8*)p), w2 = ld32((u8*)p + 4);
        if ((s32)w < 0) {
            const u32 axis = w & 3, first = node + (w & 0x7FFFFFFC), second = first + 8; const float begins = (float)(w2 >> 16), ends = (float)(w2 & 0xFFFF);
            if (stands >> axis & 1) { // along the cut: on which side it is, maybe both
                const __m128 over_all = _mm_setr_ps(65535, 65535, 0, 0), r = _mm_castsi128_ps(kz::spu::recip(_mm_castps_si128(over_all))), v = _mm_setr_ps(begins, ends, 0, 0), part = _mm_mul_ps(v, r), exact = _mm_fmadd_ps(_mm_fnmadd_ps(part, over_all, v), r, part);
                alignas(16) float s[4]; _mm_store_ps(s, _mm_fmadd_ps(_mm_set1_ps(widths[axis]), exact, _mm_set1_ps(origins[axis]))); const float at = froms[axis], b = _mm_cvtss_f32(_mm_sub_ss(_mm_set_ss(s[0]), _mm_set_ss(0x1.a36e2ep-14f))), c = _mm_cvtss_f32(_mm_add_ss(_mm_set_ss(s[1]), _mm_set_ss(0x1.a36e2ep-14f)));
                const bool in_second = !(b > at), in_first = !(at > c); if (in_first && in_second) { if (n == 512) spu_die(a.t, "ray cast: too deep"); later[n++] = { second, least, most }; node = first; continue; }
                if (in_first || in_second) { node = in_first ? first : second; continue; }
            } else {
                const __m128 t = _mm_fmadd_ps(_mm_setr_ps(begins, ends, 0, 0), _mm_set1_ps(slopes[axis]), _mm_set1_ps(starts[axis])); const float at_begin = _mm_cvtss_f32(t), at_end = _mm_cvtss_f32(_mm_shuffle_ps(t, t, 0x55)); const bool ahead = up >> axis & 1;
                const u32 near_ = ahead ? first : second, far_one = ahead ? second : first; const float leaves = ahead ? at_end : at_begin, enters = ahead ? at_begin : at_end;
                if (least > leaves) { node = far_one; continue; }
                if (!(enters > reach)) { if (n == 512) spu_die(a.t, "ray cast: too deep"); later[n++] = { far_one, enters > least ? enters : least, most }; if (most > leaves) most = leaves; reach = limit(); if (!(most > reach)) reach = most; }
                node = near_; continue;
            }
        } else if (w != 0x7FFFFFFF) {
            const __m128i box = _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)(g_mem + (node + w2 & ~15u))), _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14));
            const __m128 low = _mm_fmadd_ps(unit, _mm_cvtepi32_ps(_mm_cvtepu16_epi32(box)), origin), high = _mm_fmadd_ps(unit, _mm_cvtepi32_ps(_mm_cvtepu16_epi32(_mm_srli_si128(box, 8))), origin), inside = _mm_andnot_ps(_mm_or_ps(_mm_cmpgt_ps(from, high), _mm_cmpgt_ps(low, from)), _mm_castsi128_ps(_mm_set1_epi32(-1)));
            const __m128 th = _mm_mul_ps(_mm_sub_ps(high, from), over), tl = _mm_mul_ps(_mm_sub_ps(low, from), over); const __m128 huge_ = _mm_castsi128_ps(_mm_set1_epi32(0x7F7FFFED)), out = _mm_blendv_ps(_mm_blendv_ps(tl, th, forward), huge_, none), entry = _mm_blendv_ps(_mm_blendv_ps(th, tl, forward), _mm_castsi128_ps(_mm_set1_epi32((int)0xFF7FFFED)), none);
            alignas(16) float o[4], i[4]; _mm_store_ps(o, out); _mm_store_ps(i, entry); auto lesser = [](float x, float y) { return x > y ? y : x; }; auto greater = [](float x, float y) { return x > y ? x : y; };
            const float leaves = lesser(reach, lesser(lesser(o[0], o[1]), o[2])), enters = greater(least, greater(greater(i[0], i[1]), i[2]));
            if ((_mm_movemask_ps(_mm_blendv_ps(leaves > enters ? _mm_castsi128_ps(_mm_set1_epi32(-1)) : zero, inside, none)) & 7) == 7) ask(a, in, take, object, w);
        }
        for (there = false; n && !there;) { const auto& l = later[--n]; most = l.most; reach = limit(); if (!(most > reach)) reach = most; least = l.least; node = l.node; there = reach > least; }
    }
    st32(a.at(in.room), base); const bool hit = (end & 0x3FFFC) == in.any_hit ? ld32(a.at(object + 96)) != 0 : ask(a, in, end, object, 0) >> 24 != 0; a.c.r[0] = back; a.c.r[1] = sp; a.c.r[3] = kz::spu::pref(hit); return true;
}
void walked(Call& a, native::Parts& parts) { const u32 object = a.word(8), found = ld32(a.at(object + 128)); for (u32 at : { object + 80, object + 96 }) parts.push_back({ native::Part::EXACT, at, 4 }); if (found) { parts.push_back({ native::Part::FLOATS, found, 16, 1e-6f }); parts.push_back({ native::Part::EXACT, found + 16, 8 }); } } // how far, how many; the normal of what was hit (its last bit, once in 10,000), how far again

// ---- a shape of many triangles. Its tree is a byte code (Havok's MOPP), in pieces of 512 bytes: each instruction cuts the box that is left, and a last one names a triangle. The numbers in it are bytes, 0 to 255 over the box as it is by
// then; now and then an instruction moves and widens the scale. The program reads every byte as 16 bytes, two shifts and a mask. Its table of instructions (CA6C, one address each) says which is which, so what is written below goes by the
// address of the program's own code for it.
//
// Its object (r3): +30 where the scale began, +40 a unit of the numbers with 24 bits, +50 and +60 the ray as it came, +70 a filter (its second word, 0: none), +80 whether it met something, +90 how far, +A0 who gathers hits, +D0 the shape,
// +E0 a mask for the number of the piece that goes into a triangle's name, +F0 the first piece.
enum Op : u8 { BAD, RETURN, SCALE, SKIP2, SKIP3, SKIP5, NAME4, NAME8, NAME16, NAME24, NAME32, NAMES8, NAMES16, NAMES32, GO8, GO16, GO24, PIECE, SPLIT, SPLIT_1, SPLIT_GO, XY_, X_Y, XZ_, X_Z, YZ_, Y_Z, XYZ_, XY_Z, X_YZ, X_Y_Z, CUT, CUT24 };
constexpr u32 TABLE = 0xCA6C; // the instructions (this and the addresses below as in wws04)
struct Ops {
    Op of[108]; Ops(const u8* ls, u32 moved) {
        static const struct { u32 at; Op op; } known[] = { { 0xCE10, RETURN }, { 0xCE70, SCALE }, { 0xD0F8, SKIP2 }, { 0xD098, SKIP3 }, { 0xCF78, SKIP5 }, { 0xDC28, SKIP5 }, { 0xD1EC, NAME4 }, { 0xD1D4, NAME8 }, { 0xD198, NAME16 }, { 0xD140, NAME24 }, { 0xCC48, NAME32 },
            { 0xDE78, NAMES8 }, { 0xDDB4, NAMES16 }, { 0xDCC8, NAMES32 }, { 0xDFBC, GO8 }, { 0xDF78, GO16 }, { 0xDF18, GO24 }, { 0xDC30, PIECE }, { 0xDBD0, SPLIT }, { 0xD3F8, SPLIT_1 }, { 0xD7E8, SPLIT_GO }, { 0xD9C8, XY_ }, { 0xD948, X_Y }, { 0xDA78, XZ_ },
            { 0xDA38, X_Z }, { 0xDB50, YZ_ }, { 0xDAC8, Y_Z }, { 0xD8B0, XYZ_ }, { 0xD760, XY_Z }, { 0xD6C0, X_YZ }, { 0xD5F8, X_Y_Z }, { 0xD378, CUT }, { 0xD1F8, CUT24 } };
        for (u32 i = 0; i < 108; i++) { const u32 at = (ld32((u8*)ls + TABLE + moved + i * 4) & 0x3FFFC) - moved; of[i] = BAD; for (auto& k : known) if (k.at == at) of[i] = k.op; }
    }
};
struct Scale { __m128 moved; float times; u32 names; };
struct Shape {
    Call& a; const Places& in; const Ops& ops; u32 object, shape, gathers; const u8* code; float unit; __m128 began, from, to; u32 piece_mask;
    __m128 quad(u32 at) const { return a.quad(a.at(at)); }
    float met() const { return real(a.at(object + 144)); }
    static __m128 mix(__m128 s, __m128 e, float part, float whole) { // the point where it crosses: one step of Newton for the division, as there
        const __m128 n = _mm_set_ss(part), d = _mm_sub_ss(n, _mm_set_ss(whole)), r = _mm_castsi128_ps(kz::spu::recip(_mm_castps_si128(d))), p = _mm_mul_ss(n, r), t = _mm_fmadd_ss(_mm_fnmadd_ss(p, d, n), r, p), all = _mm_shuffle_ps(t, t, 0); return _mm_fmadd_ps(all, e, _mm_mul_ps(_mm_sub_ps(_mm_set1_ps(1), all), s));
    }
    static float at(__m128 v, u32 axis) { alignas(16) float f[4]; _mm_store_ps(f, v); return f[axis]; }
    static float sub(float a, float b) { return _mm_cvtss_f32(_mm_sub_ss(_mm_set_ss(a), _mm_set_ss(b))); }
    static float add(float a, float b) { return _mm_cvtss_f32(_mm_add_ss(_mm_set_ss(a), _mm_set_ss(b))); }
    __m128 shorter(const Scale& q) const { const __m128 f = _mm_set1_ps(met()); return _mm_sub_ps(_mm_mul_ps(_mm_sub_ps(_mm_fmadd_ps(f, to, _mm_mul_ps(_mm_sub_ps(_mm_set1_ps(1), f), from)), began), _mm_set1_ps(q.times)), q.moved); } // to the nearest hit so far
    void triangle(u32 name) {
        u8* const o = a.at(object); const u32 shape_kind = ld32(a.at(shape + 12)), child = call(ld32(a.at(in.kinds + shape_kind * 64 + 36)), shape, name, a.word(1) + 128);
        if (const u32 filter = ld32(o + 116); filter && call(in.filter, filter - 16, object + 80, child, shape, name) >> 24) {} else if (filter) return;
        u8* const c = a.at(gathers); auto deeper = [&](int by) { _mm_storeu_si128((__m128i*)(c + 64), swap(_mm_add_epi32(swap(_mm_loadu_si128((const __m128i*)(c + 64))), _mm_set1_epi32(by)))); };
        deeper(1); const bool hit = call(ld32(a.at(in.kinds + ld32(a.at(child + 12)) * 64 + 28)), child, object + 80, gathers) >> 24; deeper(-1); if (!hit) return;
        for (u32 i = 0; i < 4; i++) st32(o + 128 + i * 4, 1); memcpy(o + 144, c + 16, 16); st32(c + ld32(c + 64) * 4 + 80, name);
    }
    static __m128i swap(__m128i v) { return _mm_shuffle_epi8(v, _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12)); }
    u32 call(u32 function, u32 r3, u32 r4, u32 r5, u32 r6 = 0, u32 r7 = 0) { a.c.r[5] = kz::spu::pref(r5); a.c.r[6] = kz::spu::pref(r6); a.c.r[7] = kz::spu::pref(r7); return ask(a, in, function, r3, r4); }

    void run(Scale q, const u8* p, __m128 s, __m128 e, u32 piece) {
        const float none = 0;
        for (;;) {
            const u8 code_ = *p; const Op op = code_ < 108 ? ops.of[code_] : BAD; u32 axis = 9, first = 0, second; float hi, lo, b0, b1; const u8* next;
            switch (op) {
            case RETURN: return;
            case SCALE: { const __m128 k = _mm_set1_ps((float)(1 << code_)), off = _mm_setr_ps(p[1], p[2], p[3], 0); s = _mm_mul_ps(_mm_sub_ps(s, off), k); e = _mm_mul_ps(_mm_sub_ps(e, off), k); q.moved = _mm_mul_ps(_mm_add_ps(q.moved, off), k); q.times = mul((float)(1 << code_), q.times); p += 4; continue; }
            case SKIP2: p += 2; continue; case SKIP3: p += 3; continue; case SKIP5: p += 5; continue; // (properties of the triangles, which a ray does not ask for; data)
            case NAME4: triangle(code_ - 48 + q.names | (piece << 8 & piece_mask)); return;
            case NAME8: triangle(p[1] + q.names | (piece << 8 & piece_mask)); return;
            case NAME16: triangle((p[1] << 8 | p[2]) + q.names | (piece << 8 & piece_mask)); return;
            case NAME24: triangle((p[1] << 16 | p[2] << 8 | p[3]) + q.names | (piece << 8 & piece_mask)); return;
            case NAME32: triangle(ld32((u8*)p + 1) + q.names | (piece << 8 & piece_mask)); return;
            case NAMES8: q.names += p[1]; p += 2; continue;
            case NAMES16: q.names += p[1] << 8 | p[2]; p += 3; continue;
            case NAMES32: q.names = ld32((u8*)p + 1); p += 5; continue;
            case GO8: p += 2 + p[1]; continue;
            case GO16: p += 3 + (p[1] << 8 | p[2]); continue;
            case GO24: p += 4 + (p[1] << 16 | p[2] << 8 | p[3]); continue;
            case PIECE: piece = p[1] << 8 | p[2]; p = code + piece * 512; continue;
            case CUT: case CUT24: { // what is outside of two planes goes
                axis = code_ - (op == CUT ? 38 : 41); const float a0 = at(s, axis), a1 = at(e, axis); if (op == CUT) { lo = p[1]; hi = p[2]; p += 3; }
                else { const float w = at(q.moved, axis); auto far_ = [&](const u8* b) { return _mm_cvtss_f32(_mm_fmsub_ss(_mm_set_ss(mul((float)(b[0] << 16 | b[1] << 8 | b[2]), unit)), _mm_set_ss(q.times), _mm_set_ss(w))); }; lo = far_(p + 1); hi = far_(p + 4); p += 7; }
                const bool up = a1 > a0; if (up ? lo > a1 || a0 > hi : lo > a0 || a1 > hi) return; const __m128 s0 = s, e0 = e; float n1 = sub(a1, hi), n0 = sub(a0, hi);
                if (none > mul(n0, n1)) (up ? e : s) = mix(s0, e0, n0, n1); n1 = sub(a1, lo); n0 = sub(a0, lo); if (none > mul(n0, n1)) (up ? s : e) = mix(s0, e0, n0, n1); continue; }
            case SPLIT: axis = code_ - 16; hi = p[1]; lo = p[2]; second = p[3]; next = p + 4; b0 = at(s, axis); b1 = at(e, axis); break;
            case SPLIT_1: axis = code_ - 32; lo = p[1]; hi = lo + 1; second = p[2]; next = p + 3; b0 = at(s, axis); b1 = at(e, axis); break;
            case SPLIT_GO: axis = code_ - 35; hi = p[1]; lo = p[2]; first = p[3] << 8 | p[4]; second = p[5] << 8 | p[6]; next = p + 7; b0 = at(s, axis); b1 = at(e, axis); break;
            #define PAIR(i, j, sum, off) { hi = (float)(2 * p[1] - off); lo = (float)(2 * p[2] - off); second = p[3]; next = p + 4; b0 = sum(at(s, i), at(s, j)); b1 = sum(at(e, i), at(e, j)); break; }
            case XY_: PAIR(0, 1, add, 0) case X_Y: PAIR(0, 1, sub, 255) case XZ_: PAIR(0, 2, add, 0) case X_Z: PAIR(0, 2, sub, 255) case YZ_: PAIR(1, 2, add, 0) case Y_Z: PAIR(1, 2, sub, 255)
            #undef PAIR
            #define ALL(one, two, off) { hi = (float)(3 * p[1] - off); lo = (float)(3 * p[2] - off); second = p[3]; next = p + 4; b0 = two(one(at(s, 0), at(s, 1)), at(s, 2)); b1 = two(one(at(e, 0), at(e, 1)), at(e, 2)); break; }
            case XYZ_: ALL(add, add, 0) case XY_Z: ALL(add, sub, 255) case X_YZ: ALL(sub, add, 255) case X_Y_Z: ALL(sub, sub, 510)
            #undef ALL
            default: spu_die(a.t, "ray cast: instruction %02X of a shape at %08X", code_, (u32)(p - g_mem));
            }
            // ---- two halves, which may overlap: the first goes up to hi, the second begins at lo
            if (lo > b0 && lo > b1) { p = next + first; continue; } if (b0 > hi && b1 > hi) { p = next + second; continue; }
            const float h0 = sub(b0, hi), h1 = sub(b1, hi), l0 = sub(b0, lo), l1 = sub(b1, lo);
            if (h1 > h0) {
                run(q, next + first, s, none > mul(h0, h1) ? mix(s, e, h0, h1) : e, piece); if (none > mul(l0, l1)) s = mix(s, e, l0, l1);
                if (1 > met()) { e = shorter(q); if (axis < 3 && lo > at(e, axis)) return; } p = next + second;
            } else {
                run(q, next + second, s, none > mul(l0, l1) ? mix(s, e, l0, l1) : e, piece); if (none > mul(h0, h1)) s = mix(s, e, h0, h1);
                if (1 > met()) { e = shorter(q); if (axis < 3 && at(e, axis) > hi) return; } p = next + first;
            }
        }
    }
};
bool shape(Call& a, const Places& in, const Ops& ops) {
    const u32 object = a.word(3), query = a.word(4), ray = a.word(6), piece = a.word(7); u8* const o = a.at(object); const u32 gathers = ld32(o + 160); if (!gathers) return false; // (without somebody who gathers it does something else)
    const __m128 q1 = a.quad(a.at(query + 16)); Shape m{ a, in, ops, object, ld32(o + 208), gathers, g_mem + ld32(o + 240), real(o + 64), a.quad(a.at(ld32(o + 48) + 16)), a.quad(o + 80), a.quad(o + 96), ld32(o + 224) };
    const __m128i sp = a.c.r[1], back = a.c.r[0]; a.c.r[1] = _mm_sub_epi32(sp, _mm_set1_epi32(672)); Call::store(a.at(a.word(1)), _mm_castsi128_ps(_mm_shuffle_epi32(sp, 0x1B)));
    m.run({ a.quad(a.at(query)), _mm_cvtss_f32(_mm_shuffle_ps(q1, q1, 0x55)), ld32(a.at(query + 24)) }, m.code + piece * 512 + (a.word(5) & 511), a.quad(a.at(ray)), a.quad(a.at(ray + 16)), piece); a.c.r[0] = back; a.c.r[1] = sp; return true;
}
void shaped(Call& a, native::Parts& parts) { const u32 object = a.word(3), gathers = ld32(a.at(object + 160)); for (u32 at : { object + 128, object + 144 }) parts.push_back({ native::Part::EXACT, at, 4 }); if (gathers) { parts.push_back({ native::Part::FLOATS, gathers, 16, 1e-6f }); parts.push_back({ native::Part::EXACT, gathers + 16, 40 }); parts.push_back({ native::Part::EXACT, gathers + 64, 32 }); } } // (+38 and +3C: what was in the rest of a register)
template <const Places& IN> bool walk_in(Call& a) { return walk(a, IN); }
template <const Places& IN> bool shape_in(Call& a) { static const Ops ops(a.ls, IN.moved); return shape(a, IN, ops); }
const native::Add all[] = { native::Function{ "wws04", 0x6C58, "KZ_RAYS_NATIVE", "ray cast, the walk", walk_in<PARTICLES>, walked }, native::Function{ "wws04", 0xC9C8, "KZ_RAYS_NATIVE", "ray cast, a shape", shape_in<PARTICLES>, shaped },
    native::Function{ "elf04", 0xD5D8, "KZ_PHYSICS_RAYS", "physics' rays, the walk", walk_in<WORLD>, walked }, native::Function{ "elf04", 0x15860, "KZ_PHYSICS_RAYS", "physics' rays, a shape", shape_in<WORLD>, shaped } };
}
