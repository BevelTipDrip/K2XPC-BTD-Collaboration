// The particles' update: wws02 (Gfx.Particles.UpdateJob, some 500 jobs a frame in the second level) as a whole, natively. KZ_UPDATE_NATIVE=1 (native.h; kb, particle-update).
//
// A job is one system of particles for one step in time. It reads how the update before left the system and writes how this one leaves it, each to a place of its own:
//   system   384 bytes, before and after: +10 its kind of effect, +14 its object, +84 the emitters' states, +90 the kind of particles, +94 bytes of one, +98 how many there are, +9C how many of those are dead, +A0 how many are new,
//            +A4 where they are, +30 and +50 its box in the world and in its own space, +70 how many it wants next time, +0 to +C what its vertices are made with
//   effect   3408 bytes, only read: curves over time, how many emitters (+CAC, +CB0) and all that moves the particles (+A40). +A20 the particles are in the system's own space, not in the world. Of objects: +7C the main thread is told of new ones, +88 and +8C what they can look like, +C68 they stay where they hit, +C69 they end there,
//            +C7C and +C80 how a hit sounds
//   object   560 bytes: +20 its matrix, +D0 and +E0 the time before and now (the same while the game is paused: then nothing moves or ages, but all of this is done all the same), +150 the state of its random numbers
//   emitter  4128 bytes, only read: +C where new ones begin (bit 20: in a ball, 2: at the corners of a box), +58 how long it emits and +68 how long it waits then (behind each: by how much that differs), +1010 it has a sound, curves; and a state of 80 bytes: +0 (0 begins, 1 emits, 2 waits, 3 has ended), +4 until when, +C how many are due, +20 and +30 where it was
//   particle 128 bytes: +0 place, +10 speed, +20 how long it lives, size at the start, size, colour, +30 turn (a quaternion), +40 direction, +50 to +70 place, turn and size before, +74 a number of its own, +76 its age (15 bits of its life; bit 0: new)
// Time runs in every curve from key to key. Then the vertices' job (wws01) is put on its list, if there is something to draw.
//
// Most systems have nothing alive, and what the program does for them is mostly to fetch 9 KB; here it is read where it lies. The arithmetic is the program's, step by step, with its rounding: the numbers are the same.
// With KZ_PARTICLE_GROUPS a job is up to sixteen of them, with their light and their vertices (particle_groups.h).
// What it takes from the job manager is only the call that ends its input (+44): it needs no tags for transfers, and nobody misses them (a bit is set and cleared that only those two calls look at; giving one back also carries on with
// fetching the next job, which the job manager does anyway before it starts it).
// Left to the program: what no tape has shown (see unknown).
#include "job_tapes.h"
#include "particle_groups.h"
#include "probes.h"
#include "kz/spu_ops.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
using namespace kz;

namespace {
using F = __m128; using I = __m128i;
const I SWAP = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
I words(const u8* p) { return _mm_shuffle_epi8(_mm_loadu_si128((const I*)p), SWAP); }
F quad(const u8* p) { return _mm_castsi128_ps(words(p)); }
void put(u8* p, F v) { _mm_storeu_si128((I*)p, _mm_shuffle_epi8(spu::pz(_mm_castps_si128(v)), SWAP)); } // (the SPU knows no -0 as a result)
u32 word(const u8* p) { return ld32((u8*)p); }
float num(const u8* p) { return std::bit_cast<float>(word(p)); }
void copy(u8* p, F v) { _mm_storeu_si128((I*)p, _mm_shuffle_epi8(_mm_castps_si128(v), SWAP)); } // as it is, -0 too
void put(u8* p, float v) { st32(p, std::bit_cast<u32>(v)); }
F all(float v) { return _mm_set1_ps(v); }
F add(F a, F b) { return _mm_add_ps(a, b); }
F sub(F a, F b) { return _mm_sub_ps(a, b); }
F mul(F a, F b) { return _mm_mul_ps(a, b); }
F fma(F a, F b, F c) { return _mm_fmadd_ps(a, b, c); }   // a * b + c
F less(F a, F b, F c) { return _mm_fnmadd_ps(a, b, c); } // c - a * b
float fma(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
float less(float a, float b, float c) { return __builtin_fmaf(-a, b, c); }
template <int L> F lane(F v) { return _mm_permute_ps(v, L * 0x55); }
template <int N> F turned(F v) { return _mm_permute_ps(v, N == 1 ? 0x39 : N == 2 ? 0x4E : 0x93); } // N lanes to the left
float first(F v) { return _mm_cvtss_f32(v); }
F signs(int x, int y, int z, int w) { return _mm_castsi128_ps(_mm_setr_epi32(x << 31, y << 31, z << 31, w << 31)); }
F flip(F v, F s) { return _mm_xor_ps(v, s); }
const F XYZ = _mm_castsi128_ps(_mm_setr_epi32(-1, -1, -1, 0));
F xyz(F v) { return _mm_and_ps(v, XYZ); }
float over(float d) { const float r = 1.f / d; return fma(less(r, d, 1.f), r, r); } // the program's 1 / d: an estimate and one step
constexpr float TINY = 0x1p-126f;
float root_over(float d) { const float r = 1.f / std::sqrt(std::max(d, TINY)); return fma(less(d, r * r, 1.f), r * .5f, r); } // 1 / sqrt(d)
float dot3(F a, F b) { const F s = mul(a, b); return first(s) + first(lane<1>(s)) + first(lane<2>(s)); }
float length(F v) { const float d = dot3(v, v); return d > TINY ? root_over(d) * d : 0.f; }

// quaternions, x y z w
F times(F a, F b) {
    const F t = mul(a, lane<3>(b)), u = fma(lane<0>(b), flip(_mm_permute_ps(a, 0x1B), signs(0, 0, 1, 1)), t), v = fma(lane<1>(b), flip(_mm_permute_ps(a, 0x4E), signs(1, 0, 0, 1)), u); return fma(lane<2>(b), flip(_mm_permute_ps(a, 0xB1), signs(0, 1, 0, 1)), v);
}
F back(F q) { return flip(q, signs(1, 1, 1, 0)); }
F turn(F q, F v) { return times(times(q, v), back(q)); } // v with w = 0
F unit(F q) { const F s = mul(q, q); const float d = first(s) + first(lane<1>(s)) + first(lane<2>(s)) + first(lane<3>(s)); return mul(q, all(root_over(d))); }

// random numbers: four at a time
I next(I s) { return _mm_add_epi32(_mm_mullo_epi32(s, _mm_set1_epi32(0x19660D)), _mm_set1_epi32(0x3C6EF35F)); }
F from_0_to_1(I s) { return sub(_mm_castsi128_ps(_mm_or_si128(_mm_srli_epi32(s, 9), _mm_set1_epi32(0x3F800000))), all(1)); }
F both_ways(I s) { return _mm_fmsub_ps(from_0_to_1(s), all(2), all(1)); } // -1 to 1

// curves over time
float part_of(float t, float from, float to) { // how far t is between two keys
    const float d = to - from, w = over(d > 9.99999997e-07f ? d : 9.99999997e-07f) * (t - from), v = w > 1.f ? 1.f : w; return v > 0 ? v : 0.f;
}
F curve(const u8* p, float t) { // keys of three numbers and a time; how many comes first
    const u8* k = p + 16; if (!(t > num(k + 12))) return quad(k); const int n = (int)word(p); if (n < 2) return quad(k); int i = 1; while (t > num(k + i * 16 + 12) && i + 1 != n) i++;
    const F a = quad(k + i * 16 - 16), b = quad(k + i * 16); return fma(sub(b, a), all(part_of(t, first(lane<3>(a)), first(lane<3>(b)))), a);
}
float slope(const u8* p, float t) { u32 k = 0; while (k < 7 && t > num(p + k * 12 + 12)) k++; p += k * 12; return fma(num(p + 8), t - num(p), num(p + 4)); } // eight keys: time, value, slope
struct Turns { F x, y, z; };
Turns turns(const u8* p, float t) { // three turns, one about each axis: keys of their sines and a time, and of their cosines
    const u8* k = p + 16; const int last = (int)word(p) - 1; int i = 0; while (t > num(k + i * 32 + 12) && last > i) i++; const u8* b = k + i * 32, * a = i ? b - 32 : b; const float w = part_of(t, num(a + 12), num(b + 12));
    const F s = fma(sub(quad(b), quad(a)), all(w), quad(a)), c = fma(sub(quad(b + 16), quad(a + 16)), all(w), quad(a + 16)), zero = _mm_setzero_ps();
    return { _mm_insert_ps(_mm_blend_ps(zero, s, 1), c, 0x30), _mm_insert_ps(_mm_blend_ps(zero, s, 2), c, 0x70), _mm_insert_ps(_mm_blend_ps(zero, s, 4), c, 0xB0) };
}
F turn_at(const u8* p, float t) { const Turns q = turns(p, t); return unit(times(times(q.z, q.y), q.x)); }
F turn_near(const u8* p, float t, F by) { const Turns q = turns(p, t); const F b = _mm_blend_ps(by, all(1), 8), x = unit(mul(q.x, b)), y = unit(mul(q.y, b)), z = unit(mul(q.z, b)); return times(times(z, y), x); } // each only so far
struct Quarter { F x, y; Quarter() { // a quarter turn, back about x and on about y: with the program's sine, and under its rounding (volatile: the compiler would round in its own way)
    auto of = [](float v) { const volatile float w = v; const float a = w, y = a * a; return _mm_setr_ps(fma(fma(fma(y, -0.000195072687f, 0.00833207555f), y, -0.166666523f), y * a, a), fma(fma(fma(y, -0.00136022479f, 0.0416566916f), y, -0.499999017f), y, 1.f), 0, 0); };
    x = unit(_mm_permute_ps(of(-0.785398126f), 0x68)); y = unit(_mm_permute_ps(of(0.785398126f), 0x62)); } };
const Quarter& quarter() { static const Quarter q; return q; }

F to_turn(const u8* m) { // of a matrix
    auto e = [&](u32 r, u32 c) { return num(m + r * 16 + c * 4); }; alignas(16) float q[4]; const float t = e(0, 0) + e(1, 1) + e(2, 2);
    auto root = [](float v) { const float r = 1.f / std::sqrt(std::max(v, TINY)), s = r * v; return fma(less(r, s, 1.00000012f), s * .5f, s); }; auto half_over = [](float s) { const float r = 1.f / s, h = .5f * r; return fma(less(h, s, .5f), r, h); };
    if (t > 0) { const float s = root(t + 1.f), k = half_over(s); q[3] = s * .5f; q[0] = (e(1, 2) - e(2, 1)) * k; q[1] = (e(2, 0) - e(0, 2)) * k; q[2] = (e(0, 1) - e(1, 0)) * k; return _mm_load_ps(q); }
    u32 i = e(1, 1) > e(0, 0) ? 1 : 0; if (e(2, 2) > e(i, i)) i = 2; const u32 n = (i + 1) % 3, l = (i + 2) % 3; float s = root(e(i, i) - (e(n, n) + e(l, l)) + 1.f); q[i] = s * .5f; if (s != 0) s = half_over(s);
    q[3] = (e(n, l) - e(l, n)) * s; q[n] = (e(i, n) + e(n, i)) * s; q[l] = (e(i, l) + e(l, i)) * s; return _mm_load_ps(q);
}
struct Matrix { F r[4]; };
Matrix matrix(const u8* p) { return { quad(p), quad(p + 16), quad(p + 32), quad(p + 48) }; }
Matrix inverse(const Matrix& m) {
    const F r64 = turned<1>(m.r[2]), r60 = turned<2>(m.r[1]), r50 = turned<3>(m.r[1]), r67 = turned<1>(m.r[0]), r62 = turned<1>(m.r[3]), r25 = mul(r64, m.r[3]), r77 = mul(r64, turned<2>(m.r[3])), r76 = mul(r64, turned<3>(m.r[3])), r55 = turned<1>(r64);
    const F r74 = mul(r67, m.r[1]), r57 = turned<1>(r67), r65 = mul(r67, r60), r71 = mul(r67, r50), r52 = turned<1>(r62), r68 = sub(turned<1>(r77), turned<2>(r25)), r59 = sub(turned<2>(r76), r76), r47 = sub(r77, turned<1>(r25));
    const F r63 = sub(turned<1>(r65), turned<2>(r74)), r54 = sub(turned<2>(r71), r71), r42 = sub(r65, turned<1>(r74)), r39 = fma(r50, r47, fma(r60, r59, mul(r68, turned<1>(m.r[1])))), r34 = mul(r39, m.r[0]), r28 = add(r34, turned<2>(r34));
    const F k = all(over(first(sub(r28, lane<1>(r28))))), a = signs(1, 0, 1, 0), b = signs(0, 1, 0, 1), r13 = mul(k, flip(fma(r42, turned<1>(r55), fma(r55, r54, mul(r64, r63))), a)), r12 = mul(k, flip(r39, b));
    const F r11 = mul(k, flip(fma(r47, turned<1>(r57), fma(r57, r59, mul(r67, r68))), a)), r14 = mul(k, flip(fma(r42, turned<1>(r52), fma(r52, r54, mul(r62, r63))), b));
    const F r4 = _mm_unpackhi_ps(r11, r13), r9 = _mm_unpackhi_ps(r12, r14), r8 = _mm_unpacklo_ps(r12, r14), r7 = _mm_unpacklo_ps(r11, r13); return { _mm_unpacklo_ps(r8, r7), _mm_unpackhi_ps(r8, r7), _mm_unpacklo_ps(r9, r4), _mm_unpackhi_ps(r9, r4) };
}
struct Box { F lo = all(3.40282326e+38f), hi = all(-3.40282326e+38f); void add(F v) { lo = _mm_min_ps(lo, v); hi = _mm_max_ps(hi, v); } bool empty() const { return _mm_movemask_ps(_mm_cmpgt_ps(lo, hi)) & 7; } };
Box moved(const Matrix& m, const Box& b) { // the box around it when it is turned
    if (b.empty()) return b; Box r{ m.r[3], m.r[3] }; auto axis = [&](F row, F lo, F hi) { const F p = mul(row, lo), q = mul(row, hi), more = _mm_cmpgt_ps(p, q); r.lo = add(r.lo, _mm_blendv_ps(p, q, more)); r.hi = add(r.hi, _mm_blendv_ps(q, p, more)); };
    axis(m.r[0], lane<0>(b.lo), lane<0>(b.hi)); axis(m.r[1], lane<1>(b.lo), lane<1>(b.hi)); axis(m.r[2], lane<2>(b.lo), lane<2>(b.hi)); return r;
}

// ---- memory that others change as well
void keep(const native::Job& j, u32 ea, u32 size) { if (j.t.before == before::WRITES) before::keep(ea, size); }
template <class Fn> u32 change(native::Job& j, u32 ea, Fn f) { // returns what was there. f(what is there, what to put there): false leaves it
    u32 was = 0; line_update(ea, [&](u8* l) { std::atomic_ref<u32> a(*(u32*)(l + (ea & 127))); u32 old = a.load(std::memory_order_relaxed); for (;;) { u32 to; if (!f(was = _byteswap_ulong(old), to)) return false; keep(j, ea, 4); if (a.compare_exchange_weak(old, _byteswap_ulong(to))) return true; } }); return was;
}
u32 count(native::Job& j, u32 ea, u32 by) { return change(j, ea, [&](u32 v, u32& to) { to = v + by; return true; }); }
void set(native::Job& j, u32 ea, u32 to) { change(j, ea, [&](u32, u32& v) { v = to; return true; }); }
void look_again(native::Job& j, u32 ea) { j.c.mfc = { 0x80, 0, ea & ~127u, 128, 0 }; spu_mfc_command(j.c, 0xD0); } // as the program looks at a line: who does it often is put to sleep until it changes
bool one_less(native::Job& j, u32 ea) { return change(j, ea, [&](u32 v, u32& to) { to = v - 1; return v != 0; }); } // false: there was none
void wait(native::Job& j, u32 ea, u32 n) { if (j.t.guard) j.t.guard(ea, 4); if (n > 64) res_yield(); else _mm_pause(); }
void enter(native::Job& j, u32 ea) { for (u32 n = 0; !one_less(j, ea); n++) wait(j, ea, n); }
void leave(native::Job& j, u32 ea) { count(j, ea, 1); }

// The vertices' memory: blocks of 256 KB. +4 a block's size, +8 a mark for each (until when it is in use), +C where they begin, +18 where the mark that has been reached is, +1C this frame's, +24 how many are free, +30 and +3C two blocks
// in work: where, used up to, until when; +50 the lock
struct Marks { u32 at[2], until[2], marks, blocks, size, frame; Marks() = default; explicit Marks(const u8* h) : at{ word(h + 0x30), word(h + 0x3C) }, until{ word(h + 0x38), word(h + 0x44) }, marks(word(h + 8)), blocks(word(h + 12)), size(word(h + 4)), frame(word(h + 0x1C) & 0xF0000000) {} };
void mark(native::Job& j, const Marks& m) { for (u32 k = 0; k < 2; k++) if (m.at[k]) set(j, m.marks + (m.at[k] - m.blocks) / m.size * 4, m.frame | m.until[k]); } // the blocks in work are in use
constexpr u32 LAST = 0xFFFFF00;
u32 free_block(native::Job& j, u32 heap) { // waits until there is one
    const u8* h = g_mem + heap; one_less(j, word(h + 0x24)); const u32 mine = (word(h + 0x1C) & 0xF0000000) | LAST;
    for (u32 looks = 0;; looks++) {
        const u32 label = word(h + 0x18); wait(j, label, looks); const u32 now = std::atomic_ref<const u32>(*(const u32*)j.get(label, 4)).load(), reached = _byteswap_ulong(now), n = word(h), marks = word(h + 8);
        for (u32 i = 0; i < n; i++) {
            const u32 at = marks + i * 4; if (i % 32 == 0) j.get(at, 128); const u32 v = _byteswap_ulong(std::atomic_ref<u32>(*(u32*)(g_mem + at)).load()), a = v >> 28, b = reached >> 28, c = (a > b ? 16 : 0) + b; if (a == c ? v > reached : (int)(c - 10) > (int)a) continue;
            if (change(j, at, [&](u32 is, u32& to) { to = mine; return is == v; }) == v) return word(h + 12) + i * word(h + 4);
        }
    }
}
u32 take(native::Job& j, u32 heap, u32 size, Marks& m) { // 0: more than a block
    enter(j, heap + 0x50); j.get(heap, 80); u8* h = j.out(heap + 0x30, 24) - 0x30; const u32 block = word(h + 4), a = word(h + 0x48), b = word(h + 0x4C), until = a > LAST ? a : std::min(b, LAST); u32 at = 0;
    const bool fits = size <= block; for (u32 k = 0; fits && k < 2 && !at; k++) { u8* w = h + 0x30 + k * 12; const u32 from = word(w), to = word(w + 4) + 127 & ~127u; if (to + size > (from ? from + block : 0)) continue; st32(w + 8, std::max(word(w + 8), until)); st32(w + 4, to + size); at = to; }
    if (fits && !at) { // the fuller of the two makes room for another block
        auto used = [&](const u8* w) { return word(w) ? word(w + 4) - word(w) : 0xFFFFFF00u; }; u8* w = h + (used(h + 0x3C) > used(h + 0x30) ? 0x3C : 0x30); if (word(w)) { Marks old(h); old.at[w == h + 0x30] = 0; mark(j, old); }
        const u32 from = free_block(j, heap); at = from + 127 & ~127u; st32(w, from); st32(w + 4, at + size); st32(w + 8, until);
    }
    m = Marks(h); j.wrote(heap + 0x30, 24); leave(j, heap + 0x50); return at;
}
void add_job(native::Job& j, u32 list, u32 job, u32 kind) { // to a list of the job manager: into the first free place
    const u8* const h = j.get(list, 128); const u32 from = ld16((u8*)h + 0x70); u32 i = from; bool done = false;
    while (!done) { const u32 ea = word(h + 0x3C) + i * 8; if (j.t.guard) j.t.guard(ea, 8); line_update(ea, [&](u8* l) { for (u32 k = ea & 127; k < 128; k += 8, i++) if (!word(l + k) && !word(l + k + 4)) { keep(j, (ea & ~127u) + k, 8); std::atomic_ref<u64>(*(u64*)(l + k)).store(_byteswap_uint64((u64)kind << 32 | job)); return done = true; } return false; }); }
    if (++i, (i ^ from) & ~15u) line_update(list, [&](u8* l) { if (i <= ld16(l + 0x70)) return false; keep(j, list + 0x70, 2); st16(l + 0x70, (u16)i); return true; });
}
void ready(native::Job& j, u32 which, u8 n) { // SPURS wakes a worker for that list: through the program's own commands, as the runtime watches this line
    const u32 ea = j.ls32(0x1C4) & ~127u; do { j.c.mfc = { 0x100, 0, ea, 128, 0 }; spu_mfc_command(j.c, 0xD0); spu_rdch(j.c, 27); *j.at(0x100 + (which & 15)) = n; j.c.mfc = { 0x100, 0, ea, 128, 0 }; spu_mfc_command(j.c, 0xB4); } while (spu_rdch(j.c, 27));
}

// What the sound is told: a list of 16 KB. +8 how much of it is in use, +C how many there are, +10 where, +14 the place of the next number, +18 its lock (it is held while one writes)
//   80 bytes, an object that hits something: +0 2, +4 the size, +10 where, +20 the wall, +30 which way it flew, +40 its sound (the effect's, +C7C), +42 what it hit (the answer's +18)
//   48 bytes, what an emitter does: +0 1, +4 the size (a byte), +8 0 it begins, 1 it goes on, 2 it is over, +C its number, +10 a name made of that, +14 the emitter, +20 where it was. The emitter's state knows: +40 1 (the sound has it), +44 the number, +48 the name
u8* tell(native::Job& j, u32 list, u32 kind, u32 size) { // one more. Returns where it is to go; null: no room
    u8* const h = g_mem + list; const u32 used = word(h + 8), at = word(h + 16) + used; if ((int)(used + size) > 0x4000) return nullptr;
    j.out(list + 8, 8); st32(h + 8, used + size); st32(h + 12, word(h + 12) + 1); j.wrote(list + 8, 8); if (!at) return nullptr; u8* const e = j.out(at, size); memset(e, 0, size); st32(e, kind); e[4] = (u8)size; return e; // (what is not named above the program leaves as it lay on its stack)
}
u32 name_of(u32 n) { n += ~(n << 16); n ^= n >> 5; n += n << 3; n ^= n >> 13; n += ~(n << 9); return n ^ n >> 17; }
void heard(native::Job& j, u32 list, u8* state, u32 emitter) { // an emitter with a sound: its state as it was before this step
    enter(j, list + 0x18); const u8* const h = j.get(list, 32); const u32 st = word(state); const bool has = state[0x40]; u32 number = word(state + 0x44), name = word(state + 0x48); // (the program looks at the list even if there is nothing to tell)
    if (st == 0) number = count(j, word(h + 20), 1), name = name_of(number);
    if (st == 0 || (st < 4 && has)) {
        u8* const e = tell(j, list, 1, 48); if (e) { st32(e + 8, std::min(st, 2u)); st32(e + 12, number); st32(e + 16, name); st32(e + 20, emitter); memcpy(e + 32, state + 32, 16); const u32 ea = (u32)(e - g_mem); j.wrote(ea, 48); j.unread(ea + 5, 3); j.unread(ea + 24, 8); }
        if (st == 0 && e) { state[0x40] = 1; st32(state + 0x44, number); st32(state + 0x48, name); } else if (st > 1) { state[0x40] = 0; st32(state + 0x44, 0); st32(state + 0x48, 0xAC85E9BD); }
    }
    leave(j, list + 0x18);
}

// ---- particles
constexpr float OF_LIFE = 3.05185094e-05f; // 1 / 32767
struct Moves { // what the effect does to its particles: +A40 of it
    const u8* p; u32 what; F push, wind, turmoil; bool own_way, drag_curve, wild; float drag; F spin, spin_by; float spin_log; bool spin_same; const u8* effect; float stretch, dt;
    void read(const u8* e, const u8* shared, float step) {
        p = e + 0xA40; what = word(p); effect = e; dt = step; push = _mm_insert_ps(quad(p + 0x120), quad(p + 0x120), 0xB0); own_way = p[0x19C]; drag_curve = p[0x194]; drag = num(p + 0x12C); wind = mul(all(num(p + 0x198)), quad(shared + 0x20)); wild = num(p + 0x1A0) > 0; turmoil = all(num(p + 0x1A0));
        stretch = e[0xCBC] ? num(e + 0xCC0) : 0;
        if (what & 2) {
            constexpr float DEG = 0.0174532905f; const F d = all(dt); auto two = [&](u32 k) { return mul(mul(_mm_setr_ps(num(p + 0x10C + k), num(p + 0xEC + k), num(p + 0xFC + k), num(p + 0xFC + k)), all(DEG)), d); }; spin = two(0); spin_by = two(4);
            const float r = 1.f - num(p + 0x11C), s = r > 1.f ? 1.f : r, b = 0 > s ? 0.f : s; spin_same = b == 1.f; spin_log = b == 0 ? -INFINITY : log2(b);
        }
    }
    static float log2(float b) {
        const u32 u = std::bit_cast<u32>(b); const float m = std::bit_cast<float>((u & 0x807FFFFF) | 0x3F000000); const bool low = 0.707106769f > m; const float n = low ? m + m : m, up = n + 1.f, less1 = n - 1.f, r = 1.f / up, q = less1 * r, x = fma(less(up, r, 1.00000012f), q, q), y = x * x;
        return fma(less1, 1.4426949f, (float)((int)(u >> 23 & 255) - 0x7E - low)) + fma(less1, 1.92596286e-08f, x * __builtin_fmaf(fma(fma(y, 0.29884398f, 0.399765491f), y, 0.666667879f), y, -less1) * 1.44269502f);
    }
};
F angles_to_turn(F a) { // about x, y and z, one after the other
    const F h = mul(a, all(.5f)), g = mul(h, all(0.636619747f)); const I n = _mm_cvttps_epi32(add(g, _mm_or_ps(_mm_and_ps(g, all(-0.f)), all(.5f)))), m = _mm_add_epi32(n, _mm_set1_epi32(1)); const F w = _mm_cvtepi32_ps(n), r = less(w, all(7.54978942e-08f), less(w, all(1.57079613f), h)), y = mul(r, r);
    const F s = fma(fma(fma(y, all(-0.000195072687f), all(0.00833207555f)), y, all(-0.166666523f)), mul(y, r), r), c = fma(fma(fma(y, all(-0.00136022479f), all(0.0416566916f)), y, all(-0.499999017f)), y, all(1));
    auto pick = [&](I k) { return flip(_mm_blendv_ps(s, c, _mm_castsi128_ps(_mm_slli_epi32(k, 31))), _mm_castsi128_ps(_mm_slli_epi32(_mm_srli_epi32(k, 1), 31))); }; // the quarter it is in
    alignas(16) float S[4], C[4]; _mm_store_ps(S, pick(n)); _mm_store_ps(C, pick(m)); const float sx = S[0], sy = S[1], sz = S[2], cx = C[0], cy = C[1], cz = C[2], ss = sy * sz, cs = cy * sz, cc = cy * cz, sc = sy * cz;
    return _mm_setr_ps(__builtin_fmaf(sx, cc, -(cx * ss)), fma(cx, sc, sx * cs), __builtin_fmaf(cx, cs, -(sx * sc)), fma(cx, cc, sx * ss));
}
float power(float y) { // 2 to the y
    if (-126.f > y) return 0; const int n = (int)(y < 0 ? y : y + 0.99999994f); if (n < -125) return 0; const float t = ((float)n - y) * 0.693147123f, u = t * t;
    return fma(u * u, fma(t, fma(t, fma(t, -0.000141316094f, 0.00132988195f), -0.0083013596f), 0.0416573472f), fma(t, fma(t, fma(t, -0.166665301f, 0.499999911f), -1.f), 1.f)) * std::bit_cast<float>((u32)(n + 127) << 23);
}
constexpr u32 DEAD = 0xFFFE, SMALL = 128, BIG = 352;
struct Near { static F add(F a, F b) { return _mm_add_ps(a, b); } static F mul(F a, F b) { return _mm_mul_ps(a, b); } static F fma(F a, F b, F c) { return _mm_fmadd_ps(a, b, c); } static F less(F a, F b, F c) { return _mm_fnmadd_ps(a, b, c); } };
struct Far { // numbers up to 2 to the 129 are nothing special to an SPU, and the unused fourth ones get there
    static I i(F v) { return _mm_castps_si128(v); } static F f(I v) { return _mm_castsi128_ps(v); }
    static F add(F a, F b) { return f(spu::fa(i(a), i(b))); } static F sub(F a, F b) { return f(spu::fs(i(a), i(b))); } static F mul(F a, F b) { return f(spu::fm(i(a), i(b))); } static F fma(F a, F b, F c) { return f(spu::fma(i(a), i(b), i(c))); } static F less(F a, F b, F c) { return f(spu::fnms(i(a), i(b), i(c))); }
    static bool is(F v) { return spu::ext(i(v)); }
};
struct Push { F push, wind, blown, wall; float drag, t, slip; bool touches; };
template <class A> void push_on(const Push& p, F& v, F& at, F& force) { // touches: it slides along what it lies on
    const F t = all(p.t); F f = force = A::mul(A::add(A::add(p.push, p.wind), p.blown), t); if (p.touches) { f = A::mul(f, all(p.slip)); const float d = -dot3(f, p.wall); f = A::fma(p.wall, all(d > 0 ? d : 0.f), f); } v = A::add(A::less(all(p.drag), v, v), f); at = A::fma(v, t, at);
}
__declspec(noinline) void push_far(const Push& p, F& v, F& at, F& force) { push_on<Far>(p, v, at, force); }
u32 aged(u32 state, float life, float step) { // 15 bits of its life
    const u32 age = state >> 1; if (state == DEAD || state & 1) return age; const float x = step * over(life); const u32 more = std::fabs(life) < TINY || x >= 4294967296.f ? ~0u : x > 0 ? (u32)x : 0, now = age + std::max(more, 1u); return now > 0x7FFE ? 0x7FFF : now;
}
// Particles that are objects of their own have 352 bytes: +80 its matrix when it began, +C0 what it looks like, +C4, +C8, +D0 what belongs to it in the scene (not set here, but for 0), +E0 its matrix, +120 what pushed it last, +130 the wall that it touches, +140 how far its ray looks ahead,
// +150 the part of that which it moves itself, +154 1: it touches something, 2: it lies still, 4: it has asked for a ray. Those rays are the next update's answers: 80 bytes each, the wall's direction and how far away (+10)
struct Rays { native::Job& j; bool ask; u8* ray; u32 answers, n; u32 scene, told; const Matrix* body; }; // told: the sound's list, if hits are heard. body: of the system, if its objects are in its space (an effect with +A20; their rays are in that space, too, as the program has them)
// What the main thread is asked to do in the scene: 96 bytes each from +160 of it on, counted at +30160. +0 what: 2, 3 and 6: an object has ended, what belongs to it (+C4, +C8, +D0) may go; 4: what belongs to it (+C8) goes on for a step, +14 how long that is; 5: this system has new ones (an effect with +7C); 8: what belongs to it (+D0) moves, +20 its
// matrix (only here). +10 whom it is about
void ask(native::Job& j, u32 scene, u32 what, u32 whom, const u8* matrix = nullptr, float step = 0) {
    const u32 ea = scene + 0x160 + count(j, scene + 0x30160, 1) * 96; u8* t = j.out(ea, 96); memset(t, 0, 32); st32(t, what); st32(t + 16, whom); if (what == 4) put(t + 20, step); if (matrix) memcpy(t + 32, matrix, 64); j.wrote(ea, 96); j.unread(ea + 4, 12); j.unread(ea + (what == 4 ? 24 : 20), what == 4 ? 8 : 12); if (!matrix) j.unread(ea + 32, 64); // (there the program leaves what lay on its stack)
}
float slip_of(const u8* m, const u8* p) { const float v = fma(num(m + 0x21C), (float)(s16)ld16((u8*)p + 0x74) * OF_LIFE, num(m + 0x218)), w = v > 1.f ? 1.f : v; return 0 > w ? 0.f : w; }
bool hit(const u8* answer) { const float t = num(answer + 0x10); return t > 0 && 1.f > t; }
void ends(const Rays& r, const u8* p, u32 n, float step) { // what belongs to those that are over goes: the main thread is asked, for all of these before the first of them moves
    for (; n; n--, p += BIG) { const u32 a = word(p + 0xC4), b = word(p + 0xD0), c = word(p + 0xC8); if (!(a | b | c) || aged(ld16((u8*)p + 0x76), num(p + 0x20), step) != 0x7FFF) continue; if (a) ask(r.j, r.scene, 2, a); if (c) ask(r.j, r.scene, 3, c); if (b) ask(r.j, r.scene, 6, b); }
}
void struck(const Rays& r, const Moves& m, I& seed, u8* p, u32 n, const u8*& answer, const u8* end) {
    bool telling = false; for (; n; n--, p += BIG) {
        if (!(p[0x154] & 4)) continue; const u8* const a = answer; if (a != end) answer += 80; if (a == end || !hit(a)) { p[0x154] &= ~1; continue; }
        const F q = quad(a), wall = _mm_permute_ps(q, 0xA4), v = quad(p + 0x10); const auto there = [&] { return Far::fma(quad(p + 0x140), all(num(a + 0x10)), quad(p)); }; // (Far: in the fourth numbers lies anything)
        if (r.told && length(v) > num(m.p + 0x244)) { // heard, if it is fast enough. The list is this job's from the first one until all are done
            if (!telling) { enter(r.j, r.told + 0x18); r.j.get(r.told, 32); telling = true; }
            if (u8* const e = tell(r.j, r.told, 2, 80)) { put(e + 16, there()); copy(e + 32, wall); put(e + 48, mul(v, all(root_over(dot3(v, v))))); memcpy(e + 64, m.p + 0x23C, 2); memcpy(e + 66, a + 0x1A, 2); const u32 ea = (u32)(e - g_mem); r.j.wrote(ea, 80); r.j.unread(ea + 5, 11); r.j.unread(ea + 68, 12); }
        }
        if (m.p[0x229]) st16(p + 0x76, DEAD); else if (m.p[0x228]) { put(p, there()); put(p + 0x10, _mm_setzero_ps()); }
        else if (length(v) > 0) { // it bounces, more or less, and loses some of its speed
            const F to = flip(v, all(-0.f)); const float into = dot3(wall, to), d = -dot3(v, wall), stays = 1.f - slip_of(m.p, p); seed = next(seed); const F slides = mul(fma(wall, all(d > 0 ? d : 0.f), v), all(1.f - stays)), back = _mm_fmsub_ps(wall, all(into * 2.f), to);
            put(p + 0x10, fma(sub(fma(sub(back, slides), fma(all(num(m.p + 0x20C)), from_0_to_1(seed), all(num(m.p + 0x208))), slides), v), all(num(m.p + 0x234)), v));
        }
        copy(p + 0x130, wall); p[0x154] = (u8)(p[0x154] | (m.p[0x228] ? 3 : 1));
    }
    if (telling) leave(r.j, r.told + 0x18);
}
template <class A> Matrix made_of(F at, F q, float size) {
    const F d = A::add(q, q), a = _mm_permute_ps(q, 0x09), b = _mm_permute_ps(q, 0x12), w = lane<3>(d), one = xyz(A::less(b, _mm_permute_ps(d, 0x12), A::less(a, _mm_permute_ps(d, 0x09), all(1)))), minus = xyz(A::less(b, w, A::mul(a, d))), plus = xyz(A::fma(b, d, A::mul(a, w))), s = all(size);
    return { A::mul(_mm_blend_ps(_mm_blend_ps(one, plus, 2), minus, 4), s), A::mul(_mm_blend_ps(_mm_blend_ps(minus, one, 2), plus, 4), s), A::mul(_mm_blend_ps(_mm_blend_ps(plus, minus, 2), one, 4), s), _mm_blend_ps(A::add(at, _mm_setzero_ps()), all(1), 8) };
}
Matrix matrix_of(F at, F q, float size) { const Matrix m = made_of<Near>(at, q, size); return Far::is(m.r[0]) || Far::is(m.r[1]) || Far::is(m.r[2]) || Far::is(m.r[3]) ? made_of<Far>(at, q, size) : m; }
Matrix within(const Matrix& m, const Matrix& of) { // what is turned and placed in the space of another: where it is in the world
    const auto row = [&]<class A>(A, F v) { return A::fma(of.r[3], lane<3>(v), A::fma(of.r[2], lane<2>(v), A::fma(of.r[1], lane<1>(v), A::mul(of.r[0], lane<0>(v))))); };
    Matrix r; for (u32 i = 0; i < 4; i++) { r.r[i] = row(Near(), m.r[i]); if (Far::is(r.r[i])) r.r[i] = row(Far(), m.r[i]); } return r;
}
void put(u8* p, const Matrix& m) { for (u32 i = 0; i < 4; i++) put(p + i * 16, m.r[i]); }
struct Things { const u8* list; u32 n, next = 0; }; // what an effect's new objects are to look like (+88 how many, +8C where): one after another, and again from the first
void begin(u8* p, Things& t) { // a new object, after Births::one: nothing belongs to it yet, it has hit nothing
    memset(p + 0xC0, 0, 12); st32(p + 0xD0, 0); st32(p + 0x78, 0); memset(p + 0x120, 0, 16); p[0x154] = 0; if (ld16(p + 0x76) == DEAD) return; put(p + 0xE0, matrix_of(quad(p), quad(p + 0x30), num(p + 0x28)));
    if ((int)t.n > 0) if (const u32 thing = word(t.list + t.next++ % t.n * 4)) { st32(p + 0xC0, thing); memcpy(p + 0x80, p + 0xE0, 64); }
}
void object(Rays& r, const Moves& m, u8* p, F at, F v, F q, float size, u32 age, float life, float dt) { // its matrix, and its next ray
    { const Matrix it = matrix_of(at, q, size); put(p + 0xE0, r.body ? within(it, *r.body) : it); }
    if (const u32 what = word(p + 0xD0)) ask(r.j, r.scene, 8, what, p + 0xE0); if (const u32 what = word(p + 0xC8)) ask(r.j, r.scene, 4, what, nullptr, dt);
    if (!r.ask) return; if (p[0x154] & 2 || age == 0x7FFF || num(m.p + 0x230) > (float)(int)age * OF_LIFE * life) { p[0x154] &= ~4; return; }
    const F pushed = quad(p + 0x120); const float l = length(pushed); const F way = l == 0 ? _mm_setr_ps(-0.f, -0.f, -1, -0.f) : mul(all(over(l)), pushed), step = Far::mul(v, all(dt)); const float reach = size * num(m.p + 0x22C), e = dot3(way, way);
    const F ahead = mul(all(reach > 9.99999975e-05f ? reach : 9.99999975e-05f), mul(way, all(root_over(e)))), all_of_it = add(step, ahead), to = add(add(at, step), ahead); u8* ray = r.ray + r.n * 64;
    put(ray, _mm_blend_ps(at, _mm_setzero_ps(), 8)); put(ray + 16, _mm_blend_ps(to, _mm_setzero_ps(), 8)); st32(ray + 32, 0); st32(ray + 36, 12); st32(ray + 40, 0); st32(ray + 44, 0); st32(ray + 48, 0); st32(ray + 52, r.answers + r.n++ * 80); st32(ray + 56, 1); st32(ray + 60, 0);
    put(p + 0x140, all_of_it); put(p + 0x150, over(length(all_of_it)) * length(step)); p[0x154] = (u8)(p[0x154] | 4);
}
// Returns how many are left; the dead are left out. born: new ones, which move for the part of the step that they have lived (their age) and grow no older; all stay where they are. So do all others while time stands still (the game is paused). was: objects as they were before they hit something, which can have moved them.
template <u32 SIZE> u32 move(const Moves& m, I& seed, const u8* in, u8* out, u32 n, Box& box, bool born, Rays* rays = nullptr, const u8* was = nullptr) {
    const float step = m.dt * 32767.f, dt = born ? 0 : m.dt; u8* to = out; const ptrdiff_t to_was = SIZE == BIG && was ? was - in : 0;
    for (; n; n--, in += SIZE) {
        const u32 state = ld16((u8*)in + 0x76), age = state >> 1; const bool fresh = state & 1; const float life = num(in + 0x20), old = (float)(int)age * OF_LIFE;
        const bool moves = m.what & 1 && (SIZE == SMALL || !(in[0x154] & 2)); F blown = _mm_setzero_ps(); if (moves && m.wild) { seed = next(seed); const F r = both_ways(seed); const float d = dot3(r, r); if (d > std::bit_cast<float>(0x0DA2425Fu)) blown = mul(mul(mul(r, all(root_over(d))), m.turmoil), all(slope(m.p + 0x1A8, old))); }
        const u32 now = born ? age : aged(state, life, step); const bool dead = now * 2 == DEAD; if (dead && !born) continue;
        F at = quad(in), v = quad(in + 0x10); const F q = quad(in + 0x30); const I was_at = _mm_loadu_si128((const I*)(in + to_was)), was_turned = _mm_loadu_si128((const I*)(in + 0x30)); u32 colour; memcpy(&colour, in + 0x2C, 4); float size = num(in + 0x28);
        if (m.what & 4) { // (what has just ended where it hit has the colour of its age)
            const float k = (SIZE == BIG ? (float)(int)(ld16((u8*)in + to_was + 0x76) >> 1) * OF_LIFE : old) * 31.f; const int i = (int)k; auto four = [&](int i) { return mul(_mm_cvtepi32_ps(_mm_cvtepu8_epi32(_mm_loadu_si32(m.p + 0x6C + i * 4))), all(0.00392156839f)); }; const F a = four(i), b = i == 31 ? a : four(i + 1); const float w = k - (float)i;
            const F c = mul(_mm_max_ps(_mm_min_ps(fma(a, all(1.f - w), mul(b, all(w))), all(1)), _mm_setzero_ps()), all(255)); const I x = _mm_cvttps_epi32(c); colour = (u32)_mm_cvtsi128_si32(_mm_shuffle_epi8(x, _mm_setr_epi8(0, 4, 8, 12, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1)));
        }
        F force = _mm_setzero_ps(); if (moves) {
            const float t = fresh ? old * life + dt : dt; float drag = m.drag * t; if (m.drag_curve) drag *= slope(m.p + 0x134, old); 
            Push p{ m.own_way ? mul(quad(in + 0x40), lane<2>(m.push)) : m.push, m.wind, blown, _mm_setzero_ps(), drag, t, 0, false }; if constexpr (SIZE == BIG) if (in[0x154] & 1) { p.touches = true; p.wall = quad(in + 0x130); p.slip = slip_of(m.p, in); }
            const F v0 = v, at0 = at; push_on<Near>(p, v, at, force); if (Far::is(v) || Far::is(at)) { v = v0; at = at0; push_far(p, v, at, force); }
        }
        F turned_to = q; const bool spins = m.what & 2; if (spins && born) turned_to = Far::is(q) ? Far::add(q, _mm_setzero_ps()) : add(q, _mm_setzero_ps()); else if (spins) { // (by nothing. What is too small for a number becomes 0, here as there)
            const u32 own = 0x9E3779B1u * ld16((u8*)in + 0x74); const F r = both_ways(next(next(_mm_add_epi32(_mm_set1_epi32((int)own), _mm_setr_epi32(0, 1, 2, 3))))), a = fma(r, m.spin_by, m.spin);
            turned_to = times(q, angles_to_turn(m.spin_same ? a : mul(a, all(m.spin_log == -INFINITY ? 0.f : power(old * life * m.spin_log)))));
        }
        if (m.what & 8) size = slope(m.p + 8, old) * num(in + 0x24);
        if constexpr (SIZE == BIG) if (to != in) memcpy(to + SMALL, in + SMALL, BIG - SMALL);
        const F c = xyz(at), r = all(size); F lo = c, hi = c;
        if (m.effect[0xCBC]) { const float l = length(v), s = m.stretch * l, by = 1.f > s ? 1.f : s; const F k = all(over(l > 9.99999997e-07f ? l : 9.99999997e-07f)), tail = Far::is(v) ? Far::less(Far::mul(Far::mul(v, k), all(by)), r, c) : less(mul(mul(v, k), all(by)), r, c); lo = _mm_min_ps(c, tail); hi = _mm_max_ps(c, tail); }
        if (!dead) { box.add(sub(lo, r)); box.add(add(hi, r)); }
        const I life_line = _mm_loadu_si128((const I*)(in + 0x20)), last_line = _mm_loadu_si128((const I*)(in + 0x70)), way = _mm_loadu_si128((const I*)(in + 0x40)); // (it may be written where it is read)
        put(to, at); put(to + 0x10, v); _mm_storeu_si128((I*)(to + 0x20), life_line); put(to + 0x28, size); memcpy(to + 0x2C, &colour, 4); if (spins) put(to + 0x30, turned_to); else _mm_storeu_si128((I*)(to + 0x30), was_turned);
        if (!born) { _mm_storeu_si128((I*)(to + 0x40), way); _mm_storeu_si128((I*)(to + 0x50), was_at); _mm_storeu_si128((I*)(to + 0x60), was_turned); _mm_storeu_si128((I*)(to + 0x70), _mm_blend_epi32(last_line, _mm_srli_si128(life_line, 8), 1)); } else if (to != in) memcpy(to + 0x40, in + 0x40, 0x40); st16(to + 0x76, (u16)(now * 2));
        if constexpr (SIZE == BIG) { if (moves) put(to + 0x120, force); object(*rays, m, to, at, v, turned_to, size, now, life, dt); } to += SIZE;
    }
    return (u32)(to - out) / SIZE;
}

// ---- emitters
struct Place { F turn, at, world, world_turn, before, before_turn, size; }; // in the system's space and in the world; and where it was
struct Spot { const u8 *effect, *object; float now, dt; F eye, body_turn; bool in_world; };
F with_kind(u32 kind, F size) { return kind == 1 ? _mm_permute_ps(size, 0x06) : kind == 2 ? _mm_permute_ps(size, 0x58) : size; }
Place place(const Spot& s, I& seed, const u8* e, const u8* state, Box& box) {
    const bool still = s.dt == 0; const auto any = [&] { if (still) return _mm_setzero_ps(); seed = next(seed); return both_ways(seed); }; // (no time has passed: everything in its middle, and no random numbers)
    const F r = any(), size = fma(curve(e + 0xBF0, s.now), r, curve(e + 0xA60, s.now)); const u32 what = word(e + 0xC), kind = word(e + 0x10); const F full = what & 0x60 ? lane<0>(size) : with_kind(kind, size);
    const F q = any(); Place p; { const F a = curve(e + 0x120, s.now), b = curve(e + 0x2B0, s.now); p.at = Far::fma(q, b, a); } p.turn = times(turn_at(e + 0x440, s.now), turn_near(e + 0x750, s.now, q)); if (kind == 1) p.turn = times(quarter().y, p.turn); else if (kind == 2) p.turn = times(quarter().x, p.turn); // (Far: a last key's time may be as large as numbers get)
    if (s.in_world) { p.world = p.at; p.world_turn = p.turn; } else { p.world = add(turn(s.body_turn, xyz(p.at)), quad(s.object + 0x50)); p.world_turn = times(s.body_turn, p.turn); }
    const bool moved = !s.in_world && word(state); p.before = moved ? quad(state + 0x20) : p.world; p.before_turn = moved ? quad(state + 0x30) : p.world_turn; p.size = full;
    const F half = turn(p.world_turn, xyz(mul(full, all(.5f)))); box.add(xyz(add(p.at, half))); box.add(xyz(sub(p.at, half))); return p;
}
u32 emit(const Spot& s, I& seed, const u8* e, u8* state, const Place& p) { // returns how many are due
    const float due = num(state + 12); float left = std::fabs(due) < 1048576.f ? due - (float)(int)due : 0.f; auto twice = [&] { seed = next(next(seed)); return first(both_ways(seed)); }; u32 st = word(state); // (only the part of a particle is left of the last time)
    if (s.object[0x121]) { st = 2; st32(state + 4, 0); }
    else if (const float end = num(state + 8); end > 0 && s.now > end) st = 3;
    else {
        const float lasts = num(e + 0x58) + std::fabs(num(e + 0x5C)); if (st == 0) st = num(e + 0x38) + std::fabs(num(e + 0x3C)) != 0 || (lasts != 0 && !(lasts > std::bit_cast<float>(0x7EFFFFFEu))) ? 1 : 3; // it begins, or begins again after a wait. One without (+38) whose time is nothing or has no end is over
        if (const float until = num(state + 4); (st == 1 || st == 2) && s.now > until) {
            if (st == 2) { const float r = twice(); put(state + 4, fma(num(e + 0x5C), r, until + num(e + 0x58))); st = 0; }
            else if (lasts > 0) { const float from = s.now + num(e + 0x68), t = fma(num(e + 0x6C), twice(), from); put(state + 4, t); st = t == 0 ? 0 : 2; }
        }
    }
    st32(state, st); if (length(sub(xyz(p.world), s.eye)) > num(e + 0xFF4)) left = 0;
    else if (st == 0) { const float r = twice(); const int n = (int)word(e + 0xFD8) + (int)fma(r, (float)(int)word(e + 0xFDC), .5f); left = (float)std::max(n, 0); }
    else if (st == 1) { seed = next(next(seed)); const F rate = mul(all(num(s.object + 0x140)), fma(all(slope(e + 0xF60, s.now)), both_ways(seed), all(slope(e + 0xF00, s.now)))); const float r = _mm_movemask_ps(_mm_cmpgt_ps(rate, _mm_setzero_ps())) == 15 ? first(rate) : 0.f; left += word(e + 0x14) == 1 ? length(sub(p.world, p.before)) * r : s.dt * r; }
    else left = 0;
    left = 0 > left ? 0.f : left; put(state + 12, left); put(state + 0x20, p.world); put(state + 0x30, p.world_turn); return (u32)(int)left;
}

// ---- new particles
F between(F a, F b, float t) { // turns: the short way from one to the other
    const F s = mul(a, b); const float d = first(s) + first(lane<1>(s)) + first(lane<2>(s)) + first(lane<3>(s)), c = std::fabs(d), o = 1.f - c, rest = 1.f - t; float x = rest, y = t;
    if (0.998999953f > c) {
        const float r = 1.f / std::sqrt(std::max(o, TINY)), h = r * o, root = fma(less(r, h, 1.00000012f), h * .5f, h), angle = root * fma(fma(fma(fma(c, -0.0012624911f, 0.0066700899f), c, -0.0170881264f), c, 0.0308918804f), (c * c) * (c * c), fma(fma(fma(c, -0.0501743034f, 0.0889789909f), c, -0.214598805f), c, 1.57079625f));
        const F v = mul(_mm_setr_ps(1, rest, t, rest), all(angle)), g = mul(v, all(0.636619747f)); const I n = _mm_cvttps_epi32(add(g, all(.5f))); const F w = _mm_cvtepi32_ps(n), e = less(w, all(7.54978942e-08f), less(w, all(1.57079613f), v)), q = mul(e, e);
        const F sine = fma(fma(fma(q, all(-0.000195072687f), all(0.00833207555f)), q, all(-0.166666523f)), mul(q, e), e), cosine = fma(fma(fma(q, all(-0.00136022479f), all(0.0416566916f)), q, all(-0.499999017f)), q, all(1));
        const F of = flip(_mm_blendv_ps(sine, cosine, _mm_castsi128_ps(_mm_slli_epi32(n, 31))), _mm_castsi128_ps(_mm_slli_epi32(_mm_srli_epi32(n, 1), 31))); const float k = 1.f / first(of); const F part = mul(of, all(k)), whole = fma(all(less(first(of), k, 1.00000012f)), part, part); x = first(lane<1>(whole)); y = first(lane<2>(whole));
    }
    return fma(a, all(x), mul(0 > d ? flip(b, all(-0.f)) : b, all(y)));
}
void circle(float degrees, float& x, float& y) { // roughly: a parabola for each quarter
    static const volatile float full = 6.28318501f; const float a = degrees * 0.0174532905f * 1024.f, f = full, k = 1.f / f, p = a * k; const int n = (int)fma(less(p, f, a), k, p); const float s = __builtin_fmaf((float)(n & 255), 0.00390625f, -.5f), c = fma(s * -0.850270033f, s, 0.712567508f);
    switch (n >> 8 & 3) { case 0: x = c + s; y = c - s; break; case 1: x = c - s; y = -c - s; break; case 2: x = -c - s; y = s - c; break; default: x = s - c; y = c + s; }
}
struct Births { // where and how an emitter's new particles begin
    const Spot& s; const u8 *e; const Place& p; F way_a, way_b, turned_a, turned_b, speed, own; float side; F life, life_by, turn; Turns by; float later = 0, each; I& seed;
    Births(const Spot& s, I& seed, const u8* e, const Place& p, u32 n) : s(s), e(e), p(p), seed(seed) {
        way_a = all(slope(e + 0xD80, s.now)); way_b = all(slope(e + 0xDE0, s.now)); turned_a = all(slope(e + 0xE40, s.now)); turned_b = all(slope(e + 0xEA0, s.now)); own = Far::mul(Far::mul(all(over(s.dt > 9.99999975e-05f ? s.dt : 9.99999975e-05f)), Far::sub(p.world, p.before)), all(num(e + 0xFD0))); side = e[0xFD4] ? -1.f : 1.f; each = over((float)(int)n) * s.dt; // (Far: the unused fourth numbers)
        life = curve(s.effect + 0xA0, s.now); life_by = curve(s.effect + 0x230, s.now); turn = turn_at(s.effect + 0x3C0, s.now); by = turns(s.effect + 0x6D0, s.now);
    }
    void one(u8* q) {
        later += each; seed = next(seed); const F l = Far::fma(life_by, both_ways(seed), life); const float lives = first(l), speed = first(lane<1>(l)), size = first(lane<2>(l));
        float lived = 1; if (lives > 0) { const float v = over(lives) * (s.dt - later), w = v > 1.f ? 1.f : v; lived = w > 0 ? w : 0; }
        if (lived < 1) {
            const u32 what = word(e + 0xC); seed = next(next(seed)); const float around = first(fma(turned_b, both_ways(seed), turned_a)); seed = next(next(seed)); const float down = first(fma(way_b, both_ways(seed), way_a)); float x1, y1, x2, y2; circle(around, x1, y1); circle(down, x2, y2); const F way = _mm_setr_ps(y1 * x2, x1, y1 * y2, y1 * y2);
            seed = next(seed); const auto corner = [](F v) { return _mm_blendv_ps(all(1), all(-1), _mm_cmpgt_ps(_mm_setzero_ps(), v)); }; // (+C of the emitter: 20 in a ball, 2 at the corners of a box, else anywhere in it)
            const F from = what & 0x20 ? mul(mul(way, _mm_max_ps(quad(e + 0xFC0), from_0_to_1(seed))), lane<0>(p.size)) : mul(mul(what & 2 ? corner(both_ways(seed)) : both_ways(seed), p.size), all(.5f));
            const float part = over(s.dt > 0.000999999931f ? s.dt : 0.000999999931f) * later, f = 0 > part ? 0.f : part > 1.f ? 1.f : part; const F turned_now = between(p.before_turn, p.world_turn, f), here = ::turn(turned_now, xyz(from)), out = ::turn(turned_now, xyz(way));
            seed = next(seed); const u32 age = (u32)std::clamp((int)(lived * 32767.f), 0, 0x7FFF); const int number = std::min((int)(first(from_0_to_1(seed)) * 32767.f), 0x7FFF);
            const F at = Far::add(here, Far::fma(Far::sub(p.world, p.before), all(f), p.before)), v = Far::fma(all(side * speed), out, own); const float d = dot3(v, v), r = root_over(d);
            put(q, at); put(q + 0x10, v); put(q + 0x20, lives); put(q + 0x24, size); put(q + 0x28, size); st16(q + 0x74, (u16)(s16)number); st16(q + 0x76, (u16)(age * 2 | 1)); put(q + 0x40, 9.99999975e-05f > (d > TINY ? r * d : 0.f) ? _mm_setzero_ps() : Far::mul(v, all(r)));
            seed = next(seed); const F own_turn = both_ways(seed), none = _mm_setr_ps(0, 0, 0, 1); auto some = [&](F to, float t) { return mul(between(none, to, std::fabs(t)), 0 > t ? _mm_setr_ps(-1, -1, -1, 1) : all(1)); };
            F t = times(turn, unit(times(times(some(by.x, first(own_turn)), some(by.y, first(lane<1>(own_turn)))), some(by.z, first(lane<2>(own_turn)))))); const u32 kind = word(s.effect + 0x14); if (kind == 4) t = times(p.world_turn, t); else if (kind == 2) t = times(quarter().x, t); else if (kind == 1) t = times(quarter().y, t); put(q + 0x30, t);
        } else { put(q + 0x20, 1.f); st32(q + 0x24, 0); st32(q + 0x28, 0); st16(q + 0x74, 0); st16(q + 0x76, DEAD); } // over before it began
        memcpy(q + 0x50, q, 16); memcpy(q + 0x60, q + 0x30, 16); memcpy(q + 0x70, q + 0x28, 4);
    }
};

u32 at_spot(const u8* e, const u8* spot) { return (u32)std::max((int)fma((float)(int)word(e + 0xFDC), num(spot + 0x20), (float)(int)word(e + 0xFD8)), 0); } // an effect can also be given a list of places, 48 bytes each: where, turned how, and how strong. How many are born there
Place moved_to(const Spot& s, const Place& p, const u8* spot) {
    Place q = p; if (s.in_world) { q.world = p.at; q.world_turn = p.turn; } else { const F t = quad(spot + 0x10); q.world = add(turn(t, xyz(p.world)), quad(spot)); q.world_turn = times(p.world_turn, t); } q.before = q.world; q.before_turn = q.world_turn; return q;
}

// ---- the job
struct Sys { u32 before, after, shared, vertices; const u8 *was, *is, *par, *effect, *object, *from; const u8* spots; u32 object_ea, emitters, parts, born, extra; const u8* emitter[16]; };
const char* objects(native::Job& j, const Sys& s) { // those of 352 bytes: is there anything that is not done here?
    const u8 *e = s.effect, *m = e + 0xA40; const bool rays = m[3] & 0x40; if (word(s.is + 0x90) != 1 || word(s.is + 0x94) != BIG || (s.born && (word(s.was + 0x90) != 1 || word(s.was + 0x94) != BIG))) return "objects of another kind"; if (rays && word(s.is + 0x150) < s.parts) return "objects, more than rays"; if (rays && m[0x240] && ld16((u8*)m + 0x23C) && !word(s.par + 8)) return "objects that are heard, and no list for it";
    return nullptr;
}
void soon(const u8* p, std::initializer_list<u32> at) { for (const u32 a : at) _mm_prefetch((const char*)p + a, _MM_HINT_T0); } // all that a job reads lies in some 40 places: asked for together they come together, one after another they take most of its time
const char* unknown(native::Job& j, Sys& s, u32 before, u32 after, u32 shared) { // why it is left to the program, or null. Nothing is written or asked before that is clear
    s.before = before; s.after = after; s.shared = shared; soon(j.in(s.before), { 0x84, 0x158 }); soon(j.in(s.after), { 0, 0x84, 0x158 }); soon(j.in(s.shared), { 0, 0x70 }); s.was = j.in(s.before); s.is = j.in(s.after); s.par = j.in(s.shared); s.effect = j.in(word(s.was + 0x10)); s.object_ea = word(s.was + 0x14); s.object = j.in(s.object_ea);
    const u8 *e = s.effect, *o = s.object; soon(e, { 0xCB0, 0xA20, 0xA40, 0x9E4 }); soon(o, { 0x20, 0x5F, 0xD0, 0x110, 0x15F, 0x220 }); soon(j.in(word(s.was + 0x84)), { 0, 0x4F }); soon(j.in(word(s.is + 0x84)), { 0, 0x4F }); s.emitters = word(e + 0xCAC); s.parts = word(s.is + 0x98) - word(s.is + 0x9C); s.born = word(s.is + 0xA0); s.from = j.in(word(s.was + 0x84)); { const u8* l = o + (word(o + 0x110) ? 0xF8 : 0x104); s.extra = word(l); s.spots = j.in(word(l + 4)); }
    if (s.emitters - 1 > 15) return "none or too many emitters"; if (s.extra > 31) return "too many spots"; if (s.born > s.parts || (int)s.parts < 0) return "its counts"; if (word(s.is + 0x154)) return "rays already there"; if (!(num(o + 0xE0) > num(o + 0xD0)) && memcmp(o + 0xE0, o + 0xD0, 16)) return "time runs backwards"; if (word(e + 0x9E4) == 2) return "vertices of kind 2"; if (word(s.is + 0x14) != s.object_ea) return "another object";
    if (s.parts) { if (word(s.is + 0x90)) { if (const char* const why = objects(j, s)) return why; } else if (word(s.is + 0x94) != SMALL) return "small ones of another size"; else if (word(e + 0xA40) & 0x40) return "small ones with rays"; }
    const u8* list = j.in(word(e + 0xCB0)); u32 due = 0; for (u32 i = 0; i < s.emitters; i++) soon(j.in(word(list + i * 4)), { 0, 0x50, 0x120, 0x2B0, 0x440, 0x46F, 0x750, 0x77F, 0xA60, 0xBF0, 0xF00, 0xF60, 0xFD0, 0xFF4, 0x1010 });
    if (s.parts) { soon(e, { 0xA80, 0xAC0, 0xB00, 0xB40, 0xB80, 0xBC0, 0xC00, 0xC40 }); soon(j.in(word(s.was + 0xA4)), { 0, 64, 128, 192 }); soon(j.in(word(s.is + 0xA4)), { 0, 64, 128, 192 }); soon(j.in(word(s.is + 4)), { 8, 0x58, 0x80 }); soon(j.in(word(s.is + 8)), { 0x80, 0xC0 }); }
    soon(j.in(word(s.is + 12)), { 8 }); soon(j.in(word(s.par + 0x70)), { 0 });
    for (u32 i = 0; i < s.emitters; i++) { const u8 *r = s.emitter[i] = j.in(word(list + i * 4)), *st = s.from + i * 80; if (word(r + 0xC) & 0x40) return "an emitter with (+C: 40)"; if (word(r + 0x1010) && word(s.par + 8) && e[0xCA8]) return "an emitter that is heard at spots"; if (!s.born) continue; if (!e[0xCA8]) due += (u32)std::max((int)num(st + 12), 0); else { const u32 so_far = due; for (u32 k = 0; k < s.extra; k++) due += at_spot(r, s.spots + k * 48); if (due == so_far) return "spots with none"; /* (the program then looks at one more, behind the last) */ } } if (due < s.born) return "more new ones than are due"; // (+1010: it has a sound)
    if (!word(s.is + 8) || !word(s.is + 4) || !o[0x124] || !s.parts) { s.vertices = 0; return nullptr; }
    s.vertices = word(e + 0x9E4) == 1 ? 12 : 4; return nullptr;
}
bool known(native::Job& j, Sys& s, u32 before, u32 after, u32 shared) {
    const char* const why = unknown(j, s, before, after, shared); if (!why) return true;
    static struct { std::atomic<const char*> what; std::atomic<u32> n; } of[32]; static std::atomic<u32> all; for (auto& k : of) { const char* is = nullptr; if (k.what.compare_exchange_strong(is, why) || is == why) { k.n++; break; } } // (by address: one text, one place)
    if (const u32 n = ++all; n >= 64 && !(n & n - 1)) { std::string t; for (auto& k : of) if (const char* w = k.what.load()) t += std::string(t.empty() ? " " : ", ") + std::to_string(k.n.load()) + " " + w; kz_log("KZ_UPDATE_NATIVE: %u left to the program:%s", n, t.c_str()); }
    return false;
}
void cast(native::Job& j, const Sys& s, u32 n) { // a job for the ray casts (wws04)
    const u32 done = word(s.is + 0x15C), job = s.after + 0xE0; st32(j.out(done, 4), ((n - 1) >> 8) + 1); j.wrote(done, 4); set(j, s.after + 0x158, 0);
    u8* w = j.out(job, 112); const u32 q[16] = { 0x320000, 0, done, s.after + 0x158, 0x100, word(s.is + 0x160), n, 0, 0, word(s.par + 0x34), word(s.par + 0x38), word(s.par + 0x3C), word(s.par + 0x40) }; for (u32 k = 0; k < 16; k++) st32(w + k * 4, q[k]); memcpy(w + 64, s.par + 0x50, 32); memset(w + 96, 0, 16); st32(w + 96, word(s.par + 0x44)); j.wrote(job, 112); j.unread(job + 2, 2); j.unread(job + 0x34, 12); j.unread(job + 0x64, 12); // (there the program leaves what lay on its stack, and the ray casts do not look at it)
    add_job(j, word(s.par + 0x84), s.after + 0xB0, 0xA00001); ready(j, word(s.par + 0x88), 8);
}
struct Later { u32 n = 0; struct { u32 system, view, format, kind; } of[particle_groups::MOST]; }; // whose vertices are to be made in the same job
void vertices_job(native::Job& j, const u8* shared, u32 system, u32 view, u32 format, u32 kind) { // a job for wws01
    Marks m; const u32 job = take(j, word(shared + 4), 48, m); u8* w = j.out(job, 48); const u32 q[12] = { 0x200, 0x10000100u | (u32)shared[0x9B] << 16, (word(shared + 0x9C) >> 4 & 0x3FFF) << 18 | 0xA400, word(shared + 0x94) & ~15u, 0x600, 1, 0xA00, 0, system, view, format, kind }; for (u32 k = 0; k < 12; k++) st32(w + k * 4, q[k]); j.wrote(job, 48);
    add_job(j, word(shared + 0x8C), job, 0x300001); ready(j, word(shared + 0x90), 8); mark(j, m);
}
void work(native::Job& j, const Sys& s, Later* later) { // the count of what still runs is for the caller
    const u8 *e = s.effect, *o = s.object; const bool hits = word(e + 0xA40) & 0x40; j.get(s.before, 384); j.get(s.after, 384); j.get(s.object_ea, 560); j.get(word(s.was + 0x84), s.emitters * 80);
    for (j.get(s.before + 0x158, 4); !std::atomic_ref<const u32>(*(const u32*)(s.was + 0x158)).load();) look_again(j, s.before + 0x158); // the answers to its rays
    I seed = words(o + 0x150); Spot at{ e, o, num(o + 0xE0), 0, quad(s.par + 0x10), {}, e[0xA20] != 0 }; at.dt = at.now - num(o + 0xD0); if (!at.in_world) at.body_turn = to_turn(o + 0x20); const Matrix body = matrix(o + 0x20);
    const bool big = s.parts && word(s.is + 0x90); const u32 one = big ? BIG : SMALL, CHUNK = 0x10000 / one, born_ea = word(s.is + 0xA4); u8* const born = s.born ? j.out(born_ea, s.born * one) : nullptr; u32 made = 0; if (born) j.get(born_ea, s.born * one); Moves moves; if (s.parts) moves.read(e, s.par, at.dt); // (the program has room for so many at a time, and moves them when it is full)
    Rays rays{ j, hits, hits && s.parts ? j.out(word(s.is + 0x160), s.parts * 64) : nullptr, word(s.is + 0x164), 0, word(o + 0x12C), hits && e[0xC80] && ld16((u8*)e + 0xC7C) ? word(s.par + 8) : 0, at.in_world ? &body : nullptr }; Things things{ j.in(word(e + 0x8C)), word(e + 0x88) };
    Box emitters, box; u32 due = 0, going = 0; const bool off = e[0xCA8]; { const u32 ea = word(s.is + 0x84), size = s.emitters * 80; u8* to = j.out(ea, size); for (u32 i = 0; i < s.emitters; i++, to += 80) { const u8* from = s.from + i * 80; const Place p = place(at, seed, s.emitter[i], from, emitters); going += word(from) != 3 && !o[0x121]; memcpy(to, from, 80); if (const u32 told = word(s.par + 8); told && word(s.emitter[i] + 0x1010)) heard(j, told, to, (u32)(s.emitter[i] - g_mem));
        auto bear = [&](const Place& p, u32 n) { if (made == s.born || !n) return; Births b(at, seed, s.emitter[i], p, n);
            for (u32 k = 0; k < n && made < s.born; k++) { u8* const q = born + made++ * one; b.one(q); if (big) begin(q, things); if (made % CHUNK && made != s.born) continue; const u32 of = (made - 1) / CHUNK * CHUNK; u8* const c = born + of * one; if (big) move<BIG>(moves, seed, c, c, made - of, box, true, &rays); else move<SMALL>(moves, seed, c, c, made - of, box, true); } };
        if (!off) bear(p, (u32)std::max((int)num(from + 12), 0)); else if (s.born) for (u32 k = 0; k < s.extra; k++) bear(moved_to(at, p, s.spots + k * 48), at_spot(s.emitter[i], s.spots + k * 48));
        if (!off) due += emit(at, seed, s.emitter[i], to, p); } j.wrote(ea, size); }
    if (s.born && (int)word(e + 0x7C) > 0) ask(j, rays.scene, 5, s.after);
    if (born) j.wrote(born_ea, s.born * one);
    u32 left = 0; const u32 old = s.parts - s.born; if (old) {
        const bool still = at.dt == 0; const u32 ea = born_ea + s.born * one; const u8* const from = j.get(word(s.was + 0xA4), old * one); u8* const to = j.out(ea, old * one);
        if (!big) left = move<SMALL>(moves, seed, from, to, old, box, still);
        else { const float step = moves.dt * 32767.f;
            const u8* answer = hits ? j.in(word(s.was + 0x164)) : nullptr, * const end = hits ? answer + word(s.was + 0x154) * 80 : nullptr; // (what they hit comes first, for as many as the program has at a time: the random numbers come in that order)
            const bool met = answer != end; for (u32 at = 0, n; at < old; at += n) { n = std::min(old - at, CHUNK); const u8 *const was = from + at * BIG, *c = was; u8* const t = to + left * BIG; if (met) { memcpy(t, c, n * BIG); struck(rays, moves, seed, t, n, answer, end); c = t; } if (!still) ends(rays, c, n, step); left += move<BIG>(moves, seed, c, t, n, box, still, &rays, was); }
        }
        j.wrote(ea, left * one); if (big) j.unread(ea + left * one, (old - left) * one); // (behind the last one lies what is left of those that are over)
    }
    if (rays.n) { const u32 ea = word(s.is + 0x160), end = rays.n * 64; j.wrote(ea, end); j.unread(ea + end, s.parts * 64 - end); } // (the program also puts out what was in its room behind the last one)
    { u8* r = j.out(s.object_ea + 0x150, 16); _mm_storeu_si128((I*)r, _mm_shuffle_epi8(seed, SWAP)); j.wrote(s.object_ea + 0x150, 16); } if (off) going = s.emitters * s.extra; if ((int)going > 0) count(j, s.object_ea + 0x128, going);
    u8* const is = j.out(s.after, 384); if (at.in_world) { if (box.empty()) box = emitters; } else if (box.empty()) box = { add(emitters.lo, body.r[3]), add(emitters.hi, body.r[3]) };
    const Box other = moved(at.in_world ? body : inverse(body), box); const Box &world = at.in_world ? other : box, &own = at.in_world ? box : other; put(is + 0x30, world.lo); put(is + 0x40, world.hi); put(is + 0x50, own.lo); put(is + 0x60, own.hi); st32(is + 0x70, due); st32(is + 0x9C, old - left); left += s.born; if (rays.n) st32(is + 0x154, rays.n);
    j.wrote(s.after, 384); if (rays.n) cast(j, s, rays.n);
    const u32 scene = word(is + 12), n = left * s.vertices, heap = word(s.par + 4); Marks m; u32 place = 0;
    if (n) { const u32 how = word(is + 4); place = take(j, heap, n * j.get(how, 144)[0x58], m); mark(j, m); u8* v = j.out(how, 144); st32(v + 8, place ? n : 0); if (place) { st32(v + 0x64, place); st32(v + 0x80, word(s.par)); } j.wrote(how, 144); }
    if (place) { // a job for wws01
        const u32 draw = word(is + 8); j.get(draw, 240); u8* const d = j.out(draw, 240); st32(d + 0xD4, 0); st32(d + 0xD8, n); j.wrote(draw, 240);
        if (word(is) != ~0u) set(j, scene + 8, 15); set(j, s.after + 0x20, 2); count(j, s.object_ea + 0x220, 1); count(j, word(s.par + 0x74) + 4, 1);
        if (later) later->of[later->n++] = { s.after, word(s.par + 0x78), word(e + 0xCD4), word(e + 0xCD0) }; else vertices_job(j, s.par, s.after, word(s.par + 0x78), word(e + 0xCD4), word(e + 0xCD0));
        j.get(draw, 240); put(d + 0x80, world.lo); put(d + 0x90, world.hi); put(d + 0xA0, _mm_permute_ps(body.r[3], 0xA4)); j.wrote(draw, 240);
    } else { set(j, s.after + 0x20, 0); if (scene) set(j, scene + 8, 0); }
}
void finish(native::Job& j, u32 shared, u32 updates, const Later& later) { // the updates are done
    u32 n = 0; for (u32 i = 0; i < later.n; i++) { const auto& v = later.of[i]; if (particle_groups::vertices_known(j, n, v.system, v.view, v.format)) n++; else vertices_job(j, j.in(shared), v.system, v.view, v.format, v.kind); } // (here, as nothing but the systems and the view may be looked at once the count is down: the next update may begin)
    count(j, word(j.in(shared) + 0x70), 0 - updates); for (u32 i = 0; i < n; i++) particle_groups::vertices_make(j, i);
}

// ---- several of them in one job: particle_groups.h
struct { std::atomic<u64> jobs{ 0 }, parts{ 0 }, updates{ 0 }, lights{ 0 }; } so_far; // updates and lights: those that got a job of their own
void own_job(native::Job& j, const u8* g, u32 before, u32 after, u32 shared) { // one that is not known here: the job that it would have had
    Marks m; const u32 job = take(j, word(j.in(shared) + 4), 48, m); u8* w = j.out(job, 48); memcpy(w, g, 48); st32(w + 32, before); st32(w + 36, after); st32(w + 44, 0); so_far.updates++; j.wrote(job, 48); add_job(j, word(g + 0x38), job, 0x300001); ready(j, word(g + 0x3C), 8); mark(j, m);
}
void lights(native::Job& j, const u8* g, u32 n, u32 shared) { // The light on each system. The place where it goes is locked since the manager put the system on this job
    using namespace particle_groups; probes::Here here; alignas(32) u8 job[LIGHT_JOB]; memcpy(job, g + LIGHT, LIGHT_JOB);
    for (u32 i = 0; i < n; i++) {
        const u8* e = g + ENTRIES + i * ENTRY; const u32 system = word(e + 8); if (!system) continue; memcpy(job + 0x80, e + 16, 16); st32(job + 0x90, system + 0x170 | 1); st32(job + 0xA4, system + 0x200);
        if (here.light(job)) { j.wrote(system + 0x170, 0x90); count(j, system + 0x200, 1); continue; } // (not kept for the draw lists, as wws05 does not either)
        so_far.lights++; Marks m; const u32 ea = take(j, word(j.in(shared) + 4), LIGHT_JOB, m); memcpy(j.out(ea, LIGHT_JOB), job, LIGHT_JOB); j.wrote(ea, LIGHT_JOB); count(j, word(job + 0x78), 1); add_job(j, word(g + 0xF0), ea, LIGHT_JOB << 16 | 1); ready(j, word(g + 0xF4), 8); mark(j, m); // a kind of light that is not known here
    }
    count(j, word(job + 0x78), ~0u); // the points for the light may go: the manager counted this job as one that reads them
}
void group(native::Job& j, const u8* g, u32 shared) {
    using namespace particle_groups; const u32 n = word(g + HEAD + 4); if (word(g + HEAD) != MAGIC || !n || n > MOST) spu_die(j.t, "wws02: %08X is no list of particle systems", (u32)(g - g_mem));
    j.manager(0x44, { j.context + 0x44, 0x44 }); for (u32 i = 0; i < n; i++) { const u8* e = g + ENTRIES + i * ENTRY; soon(j.in(word(e)), { 0, 0x84, 0x158 }); soon(j.in(word(e + 4)), { 0, 0x84, 0x158 }); } lights(j, g, n, shared);
    Sys s[MOST]; u32 have = 0; for (u32 i = 0; i < n; i++) { const u8* e = g + ENTRIES + i * ENTRY; if (known(j, s[have], word(e), word(e + 4), shared)) have++; else own_job(j, g, word(e), word(e + 4), shared); } // all are looked at first: what the later ones need is on its way while the first are done
    Later later; for (u32 i = 0; i < have; i++) work(j, s[i], how & 2 ? &later : nullptr); finish(j, shared, have, later);
    const u64 parts = so_far.parts += n, jobs = ++so_far.jobs; if (jobs >= 1024 && !(jobs & jobs - 1)) kz_log("KZ_PARTICLE_GROUPS=%u: %llu jobs with %.1f particle systems each; on their own: %llu updates, %llu lights", how, (unsigned long long)jobs, (double)parts / jobs, (unsigned long long)so_far.updates.load(), (unsigned long long)so_far.lights.load());
}
bool update(native::Job& j) {
    const u32 mode = _mm_getcsr(); _mm_setcsr(kSpuMxcsr); struct Back { u32 m; ~Back() { _mm_setcsr(m); } } b{ mode }; const u8* a = j.at(j.ls32(j.context + 0x20)); const u32 shared = word(a + 8);
    if (particle_groups::how & 1 && word(a + 12)) { group(j, j.in(word(a + 12)), shared); return true; } // (0 in every other one: the manager is done natively, too)
    Sys s; if (!known(j, s, word(a), word(a + 4), shared)) return false; j.manager(0x44, { j.context + 0x44, 0x44 }); Later later; work(j, s, particle_groups::how & 2 ? &later : nullptr); finish(j, shared, 1, later); return true;
}
const native::AddJob mine({ "wws02", 0x30, "KZ_UPDATE_NATIVE", "particle update", update });
}
bool job_tapes::update_rare(SpuThread& t, u32 base) { native::Job j(t, base); const u8* a = j.at(j.ls32(j.context + 0x20)); Sys s; return unknown(j, s, word(a), word(a + 4), word(a + 8)) != nullptr; }
namespace particle_groups {
const u32 how = [] { // whoever makes such a job and whoever does it have to be native, both
    const auto on = [](const char* name) { const char* e = getenv(name); return e && *e && *e != '0'; }; const char* e = getenv("KZ_PARTICLE_GROUPS"); u32 v = e ? (u32)atoi(e) & 3 : 0;
    if (!on("KZ_UPDATE_NATIVE")) v = 0; if (!on("KZ_FEEDER_NATIVE")) v &= ~1u; if (!on("KZ_VERTICES_NATIVE")) v &= ~2u; return v; }();
}
