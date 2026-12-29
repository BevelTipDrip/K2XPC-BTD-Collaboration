// What each view of a frame shows: elf13, "PortalZonesSPU", natively and as a whole. KZ_VISIBILITY_NATIVE=1 (off unless set). It is started for the picture, for the sun's shadow and for each lamp that casts one, and what it
// finds is what the draw lists (elf08, elf07, elf06) are made of. visible.cpp does two functions of the translated program instead; runs that are given back from here still use that.
//
// 1. From the volume (or volumes) that the view begins in it goes through the portals from volume to volume, and cuts the view down at each: what comes out are views, each into one volume (walk).
// 2. All things of the level lie in a tree of boxes. Its leaves that the whole view reaches are looked at box by box: beside the view, in which volumes, in which of the views into those (Look::piece).
// 3. A thing with meshes has a small program that says which of them are drawn, by distance (Steps). Each of those has a box of its own.
// 4. Three lists come out, the things, others (lamps), meshes, and how long each is; then the next task is started.
// Nothing is copied: the level's data is read where it lies, the lists are written where the next task reads them. Of a program (1.3 KB on average) only the nodes that are passed are looked at, so remembering what it came to the last
// time (KZ_QUALITY_KEEP) has nothing left to save.
//
// All numbers are big-endian, offsets hexadecimal, pointers in the level's data count from where they stand.
// The task's arguments: {the view, where the results go, the level, -}.
// The view (140): +0 planes, +C0 how many; +D0 the eye; +E0 1 the sun's (its rays are parallel), +E4 0 the picture (it begins where the eye is), +E8 1 no list of the others, +EC the angle of view, +F0 how far portals are seen, by their
//   size, +F4 the bits that a thing must have (200: a shadow's); +100 the eye that distances are taken from, +110 by what they are multiplied, +114 which meshes, +118 number of the frame, +11C all is new (no fading); +120 the task to start,
//   +130 its arguments.
// Results (30): +0 how many things, +4 where, +8 room; +C, +10, +14 others; +18, +1C, +20 meshes; +24 1 when all is there.
// The level (30): +0, +4 tree of boxes, address and size; +8, +C volumes that hide what is in them; +10, +14 volumes and portals.
// Volumes: +8 how many, +C -> the first, A0 each: +0 middle and radius, +10 planes, +70 how many, +80 its level (small rooms lie in large ones), +84 how many portals, +88 not to be entered, +90 how many it is joined to, +94 -> those, +98 -> its
//   portals. A portal: +0 plane, +10 middle, +20 how many corners, +24 -> those, +28 how large, +2C closed, +34, +38 -> the volumes on either side.
// Tree of boxes, 10 each: +0 where it is cut, +4, +6 the lower and the upper part (-1: none), +8 how many boxes, +C where they are; the lowest two bits: across which axis it is cut.
// A box, 20: lowest corner, +C record + 4, highest corner, +1C bits; the top four say which kind: 0 a thing with meshes, 1 a lamp (with bit 16 set its place counts, not its box).
// A record: +14 bits, +18 number of the update that last did it, +1C of the frame that last saw it, +20, +24 for the distances, +28 -> its program, +2C twice its size, +30 a lamp's place.
// A program: +14 it does not fade, +20 its first node. A node: +4 how many, +6 its kind, +7 bit 0 the meshes note the step, bit 1 the thing's box and not its own, +C -> the next, +10 -> the first below it. Kinds: 1, 4, 7, 8 draw: +20 -> meshes, C
//   each: {mesh, -, which}; 2, 6 all below; 5 one of them: +14 which; 3 by distance: +20 box, +40 state (step 7 bits, the step before 7, a step that is forced 7, how far it is faded 5), +44 from which distance on, for each.
// A mesh: +0 matrix, +80 box, +B4 the step it is drawn at.
#include "before.h"
#include "gcm.h"
#include "hzb.h"
#include "native.h"
#include "runtime.h"
#include "spurs.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <kz/spu_ops.h>
namespace spu = kz::spu;

namespace {
using native::Job; using V = __m128i; // four words, the first in the highest place, as the SPU's registers lie in spu_ops.h
constexpr u32 IN_FILE = 1024, VOLUMES = 256, VIEWS = 192, SIDES = 12, CORNERS = 11, FILE_MOST = 0x40000, DEEP = 48, BATCH = 256, NONE = ~0u;
inline u32 w(const u8* p) { return ld32((u8*)p); }
inline s32 h(const u8* p) { return (s16)ld16((u8*)p); }
inline V quad(const u8* p) { return spu::rev(_mm_loadu_si128((const V*)p)); }
inline __m128 floats(const u8* p) { return native::Call::quad(p); } // the first in the lowest place

// ---- the program's arithmetic, in its order
inline V all(V a, u32 k) { switch (k) { case 0: return _mm_shuffle_epi32(a, 0xFF); case 1: return _mm_shuffle_epi32(a, 0xAA); case 2: return _mm_shuffle_epi32(a, 0x55); default: return _mm_shuffle_epi32(a, 0); } }
inline V number(float f) { return _mm_castps_si128(_mm_set1_ps(f)); }
const V SIGN = _mm_set1_epi32(INT32_MIN), NOTHING = _mm_setzero_si128(), XYZ = _mm_set_epi32(-1, -1, -1, 0);
inline V sum(V a) { return all(spu::fa(spu::fa(a, _mm_shuffle_epi32(a, 0x93)), _mm_shuffle_epi32(a, 0x4E)), 0); } // x + y + z
inline V yzx(V a) { return _mm_shuffle_epi32(a, _MM_SHUFFLE(2, 1, 3, 3)); }
inline V cross(V a, V b) { return yzx(spu::fnms(b, yzx(a), spu::fm(a, yzx(b)))); }
inline V dot(V a, V b) { // sum(fm(a, b)); without the care for numbers beyond the host's range, unless one is near it
    const V p = spu::fm_x(a, b); if (_mm_movemask_ps(_mm_castsi128_ps(_mm_cmpgt_epi32(spu::mag(p), _mm_set1_epi32(0x71000000))))) [[unlikely]] return sum(spu::fm(a, b)); const V x = spu::fa_x(p, _mm_shuffle_epi32(p, 0x93)); return all(spu::fa_x(x, _mm_shuffle_epi32(p, 0x4E)), 0);
}
inline V before_plane(V plane, V point) { return spu::fa(dot(plane, point), all(plane, 3)); } // > 0: in front of it
inline bool over(V a, V b) { return _mm_cvtsi128_si32(spu::fcgt(a, b)) != 0; } // of four equal numbers
inline bool negative(V a) { return (u32)_mm_cvtsi128_si32(a) > 0x807FFFFF; } inline bool positive(V a) { return _mm_cvtsi128_si32(a) > 0x7FFFFF; } // over(0, a), over(a, 0)
inline V root_below(V s) { const V e = spu::rsqrt(s); return spu::fma(spu::fnms(s, spu::fm(e, e), spu::fone()), spu::fm(e, number(.5f)), e); } // 1 / sqrt(s)
inline V one_long(V a) { return spu::fm(a, root_below(sum(spu::fm(a, a)))); }
inline V part_of(V by, V of) { const V r = spu::recip(by); return spu::fm(spu::fma(spu::fnms(r, by, spu::fone()), r, r), of); } // of / by
inline V area(const V* p, u32 n) { V a = NOTHING; for (u32 i = 0, last = n - 1; i < n; last = i++) a = spu::fa(a, cross(p[last], p[i])); return spu::fm(a, number(.5f)); }
u32 cut(const V* from, u32 n, V* to, u32 room, V plane) { // a polygon at a plane: what lies in front of it. Where there is no room for the corners it stays whole
    if (!n) return 0; auto side = [](V d) { return positive(d) ? 0 : negative(d) ? 2 : 1; }; V last = from[n - 1], before_ = before_plane(plane, last); int was = side(before_); u32 m = 0;
    for (u32 i = 0; i < n; i++) {
        if (i && m >= room) { memcpy(to, from, n * 16); return n; } const V p = from[i], d = before_plane(plane, p); const int now = side(d);
        if (now == 0) { if (was == 2) { to[m++] = spu::fma(part_of(spu::fs(d, before_), d), spu::fs(last, p), p); if (m >= room) { memcpy(to, from, n * 16); return n; } } to[m++] = p; was = 0; }
        else if (now == 1) { to[m++] = p; was = 1; } else { if (was == 0) to[m++] = spu::fma(part_of(spu::fs(before_, d), before_), spu::fs(p, last), last); was = 2; }
        last = p; before_ = d;
    }
    return m;
}

// ---- 1. from volume to volume
struct View { V plane[SIDES]; u32 n, volume; };
struct Level { // the volumes and portals. What the program notes in its copy of them is noted beside them
    const u8* at; u32 size, first, count; bool odd = false; // odd: something is not as it always is, and the program shall do it
    u8 closed[IN_FILE], used[FILE_MOST / 16];
    u32 to(u32 p) { if (p + 4 > size) { odd = true; return 0; } const u32 d = w(at + p); if (!d) return 0; const u32 q = p + d; if (q >= size || q & 15) { odd = true; return 0; } return q; }
    u32 list(u32 p) { const u32 d = w(at + p), q = p + d; if (!d || q >= size) { odd = true; return 0; } return q; }
    u32 volume(u32 p) { const u32 k = (p - first) / 0xA0; if (!p || p < first || k >= count || (p - first) % 0xA0) { odd = true; return 0; } return k; }
    const u8* operator[](u32 v) const { return at + first + v * 0xA0; }
    s32 level(u32 v) const { return (s32)w((*this)[v] + 0x80); }
};
struct Walk {
    Level& l; const bool sun; const V eye, ahead, sine, reach; View* const views; u32 n = 0, steps = 0;
    u32 other_side(u32 portal, u32 volume_) { const u32 here = l.first + volume_ * 0xA0, a = l.to(portal + 0x34), b = a == here ? l.to(portal + 0x38) : a; return l.volume(b); }
    // the edges of the opening as planes through the eye (or along the sun's rays), the opening itself in front of them
    u32 through(const V* p, u32 count, V plane, V* to) {
        const V one_w = _mm_set_epi32(0, 0, 0, 0x3F800000); const V d = sun ? sum(spu::fm(plane, ahead)) : before_plane(plane, eye); const bool back = negative(d); const V front = back == sun ? spu::fneg(plane) : plane; const u32 n_ = std::min(count, CORNERS); to[0] = front;
        const bool turned = negative(sum(spu::fm(front, area(p, count)))); u32 m = 1; const V* last = p + n_ - 1;
        for (const V* q = p; q < p + n_; last = q++) {
            const V along = spu::fs(*q, *last); if (!over(sum(spu::fm(along, along)), number(9.99999997e-07f))) continue; const V at = sun ? spu::fa(*q, ahead) : eye;
            const bool forward = turned == sun; const V a = spu::fs(forward ? *last : *q, at), b = forward ? along : spu::fs(*last, *q), v = _mm_and_si128(one_long(cross(a, b)), XYZ), at_ = _mm_or_si128(_mm_and_si128(at, XYZ), one_w);
            to[m++] = _mm_or_si128(v, _mm_andnot_si128(XYZ, spu::fneg(sum(spu::fm(v, at_)))));
        }
        return m;
    }
    void go(const V* planes, u32 count, u32 volume, u32 depth) {
        if (l.closed[volume] || n >= VIEWS || l.odd) return; if (depth > DEEP) { l.odd = true; return; } View& v = views[n++]; memcpy(v.plane, planes, count * 16); v.n = count; v.volume = volume;
        l.closed[volume] = 1; const u8* const here = l[volume]; const s32 level = l.level(volume), portals = (s32)w(here + 0x84); const u32 list = portals > 0 ? l.list((u32)(here - l.at) + 0x98) : 0;
        for (s32 i = 0; i < portals && !l.odd; i++) {
            if (++steps > 200000) { l.odd = true; break; } const u32 p = l.to(list + (u32)i * 4); if (l.odd || !p || p + 0x40 > l.size) { l.odd = true; break; } const u8* const g = l.at + p; const u32 next = other_side(p, volume); if (l.odd) break;
            if (g[0x2C] || l.used[p >> 4] || l.closed[next]) continue; const V plane = quad(g), slope = sum(spu::fm(ahead, plane)), d = sun ? spu::fneg(slope) : before_plane(plane, eye); const bool back = negative(d);
            if (!back && !((s32)((u32)level - w(l[next] + 0x80)) > -1)) continue; // from outside: only into a smaller room
            if (!over(sine, spu::fm(back ? number(-1.f) : spu::fone(), slope))) continue;
            const s32 corners = (s32)w(g + 0x20); const u32 points = l.to(p + 0x24); if (l.odd || (u32)corners > 4096 || (corners > 0 && (!points || points + (u32)corners * 16 > l.size))) { l.odd = true; break; }
            if (sun) { bool any = false; for (s32 k = 0; k < corners && !any; k++) any = !negative(spu::fa(sum(spu::fm(planes[0], quad(l.at + points + k * 16))), all(planes[0], 3))); if (!any) continue; }
            else { const V to = spu::fs(quad(g + 0x10), eye), s = sum(spu::fm(to, to)), far_ = over(s, _mm_set1_epi32(0x00800000)) ? spu::fm(root_below(s), s) : NOTHING; if (over(spu::fm(far_, reach), _mm_set1_epi32((int)w(g + 0x28)))) continue; }
            l.used[p >> 4] = 1; if (over(number(0.00999999978f), spu::mag(d)) || corners > (s32)CORNERS) go(planes, count, next, depth + 1); // it stands in the opening
            else if (corners > 0) {
                V poly[2][CORNERS + 1]; for (s32 k = 0; k < corners; k++) poly[1][k] = quad(l.at + points + k * 16); u32 m = cut(poly[1], (u32)corners, poly[0], CORNERS, planes[1]), at = 0;
                for (u32 k = 2; k < count && m >= 3; k++, at ^= 1) m = cut(poly[at], m, poly[at ^ 1], CORNERS, planes[k]);
                if (m >= 3) { V to[SIDES]; if (positive(sum(spu::fm(plane, area(poly[at], m))))) { if (const u32 k = through(poly[at], m, plane, to); k > 1) go(to, k, next, depth + 1); } else if (count > 1) go(planes, count, next, depth + 1); }
            }
            l.used[p >> 4] = 0;
        }
        l.closed[volume] = 0;
    }
};
// The view's own mouth, for one that does not begin at a point inside: its first plane, cut at the others
u32 mouth(const V* planes, u32 n, V* out) {
    V room[2][SIDES + 4]; const V p0 = planes[0], on = spu::fm(p0, spu::fneg(all(p0, 3))), a = one_long(p0), x = all(a, 0), y = all(a, 1), z = all(a, 2); const bool flat = over(spu::mag(z), spu::mag(y));
    const V b = flat ? _mm_unpackhi_epi64(_mm_unpackhi_epi32(x, x), _mm_unpackhi_epi32(NOTHING, spu::fneg(z))) : _mm_unpackhi_epi64(NOTHING, _mm_unpackhi_epi32(x, spu::fneg(y)));
    const V c = one_long(b), s = cross(a, c), t = cross(a, s), far_ = number(16384.f), l = spu::fma(s, number(-16384.f), on), r = spu::fma(s, far_, on), down = spu::fm(t, number(-16384.f)), up = spu::fm(t, far_);
    V* p = room[0]; p[0] = spu::fa(l, down); p[1] = spu::fa(r, down); p[2] = spu::fa(r, up); p[3] = spu::fa(l, up); u32 m = 4, at = 0; const u32 most = std::max(n, 4u);
    for (u32 i = 1; i < n; i++, at ^= 1) { m = cut(room[at], m, room[at ^ 1], most, planes[i]); if (m < 3) { m = 0; break; } }
    if (m && positive(sum(spu::fm(p0, area(room[at], m))))) { memcpy(out, room[at], m * 16); return m; }
    const V o = number(0.049999997f), so = spu::fm(s, o), to = spu::fm(t, o), l_ = spu::fs(on, so), r_ = spu::fa(on, so); out[3] = spu::fa(l_, to); out[2] = spu::fa(r_, to); out[0] = spu::fs(l_, to); out[1] = spu::fs(r_, to);
    if (negative(sum(spu::fm(area(out, 4), p0)))) std::swap(out[1], out[3]); return 4; // nothing is left of it: something small
}

struct Batch { u32 ea, n; bool inside; };
struct Tree { // of all boxes: the leaves that the view reaches
    const u8* at; u32 nodes; const V* planes; u32 n; Batch* to; u32 count = 0, most; bool odd = false;
    int side(V least, V largest) const { // 0 outside, 1 cut, 2 inside
        bool cut_ = false; for (u32 i = 0; i < n; i++) { const V p = planes[i], neg = spu::fcgt(NOTHING, p); if (negative(spu::fa(sum(spu::fm(p, spu::selb(largest, least, neg))), all(p, 3)))) return 0; }
        for (u32 i = 0; i < n && !cut_; i++) { const V p = planes[i], neg = spu::fcgt(NOTHING, p); cut_ = negative(spu::fa(sum(spu::fm(p, spu::selb(least, largest, neg))), all(p, 3))); } return cut_ ? 1 : 2;
    }
    void go(u32 node, V least, V largest, int in, u32 depth) {
        if (node >= nodes || depth > DEEP || odd) { odd = true; return; } const u8* const p = at + node * 16; if (in != 2 && !(in = side(least, largest))) return;
        const u32 where = w(p + 12), axis = where & 3; u32 ea = where & ~3u; for (u32 left = (u32)h(p + 8) & 0xFFFF; left;) { const u32 k = std::min(left, BATCH); if (count == most) { odd = true; return; } to[count++] = { ea, k, in == 2 }; ea += k * 32; left -= k; }
        alignas(16) u32 q[4]; const u32 split = w(p); if (const s32 a = h(p + 4); a != -1) { _mm_store_si128((V*)q, largest); q[3 - axis] = split; go((u32)a & 0xFFFF, least, _mm_load_si128((const V*)q), in, depth + 1); }
        if (const s32 b = h(p + 6); b != -1) { _mm_store_si128((V*)q, least); q[3 - axis] = split; go((u32)b & 0xFFFF, _mm_load_si128((const V*)q), largest, in, depth + 1); }
    }
};

// ---- memory
struct Hand { // what one worker reads and writes with. While the next update of the particles runs, their state before it is what is shown (before.h): what is there is taken first, then what is kept is put over it
    const u32 before; const bool dry; std::unordered_map<u32, u32> would; // dry: KZ_VISIBILITY_NATIVE=2, nothing is written
    bool kept(u32 ea, u32 n) const { return before >= before::READS && before::any(ea, n); }
    const u8* see(u32 ea, u32 n, u8* to) const { if (!kept(ea, n)) return g_mem + ea; memcpy(to, g_mem + ea, n); before::show_kept(to, ea, n); return to; }
    u32 look(u32 ea) const { u8 b[4]; memcpy(b, g_mem + ea, 4); if (kept(ea, 4)) before::show_kept(b, ea, 4); return ld32(b); }
    u32 exchange(u32 ea, u32 v) { // puts v there, returns what was there. Others change the same line: other runs, the update
        if (dry) { const auto [i, first] = would.try_emplace(ea, v); const u32 was = first ? look(ea) : i->second; i->second = v; return was; }
        const bool old = kept(ea & ~127u, 128); if (!old && ld32(g_mem + ea) == v) return v; u8 now[4], was[4]; st32(now, v); const u32 at = ea & 127; // (so already: another view of this frame has seen it)
        line_update(ea & ~127u, [&](u8* l) { memcpy(was, l + at, 4); if (old) { before::show_kept(was, ea, 4); for (u32 i = 0; i < 4; i++) if (now[i] != was[i]) l[at + i] = now[i]; } else memcpy(l + at, now, 4); return true; });
        if (before >= before::READS) before::add_kept(ea, now, old ? was : nullptr, 4); return ld32(was);
    }
};

// ---- 2. the boxes
struct Box8 { // a box against eight planes: for each the corner that lies furthest along it (behind: all of the box is), or the nearest (cut)
    __m256 lo[3], hi[3];
    Box8(__m128 l, __m128 h_) { for (u32 k = 0; k < 3; k++) { const __m128i i = _mm_set1_epi32((int)k); lo[k] = _mm256_broadcastss_ps(_mm_permutevar_ps(l, i)); hi[k] = _mm256_broadcastss_ps(_mm_permutevar_ps(h_, i)); } }
};
struct Eight { // planes side by side. The sums are made in the program's order and with its rounding
    __m256 a, b, c, d;
    static __m256 along(const Eight& p, const __m256* neg, const __m256* pos) {
        const __m256 x = _mm256_mul_ps(p.a, _mm256_blendv_ps(pos[0], neg[0], p.a)), y = _mm256_mul_ps(p.b, _mm256_blendv_ps(pos[1], neg[1], p.b)), z = _mm256_mul_ps(p.c, _mm256_blendv_ps(pos[2], neg[2], p.c));
        return _mm256_cmp_ps(_mm256_add_ps(_mm256_add_ps(_mm256_add_ps(x, y), z), p.d), _mm256_setzero_ps(), _CMP_LT_OQ);
    }
    u32 behind(const Box8& q) const { return (u32)_mm256_movemask_ps(along(*this, q.lo, q.hi)); }
    u32 cut(const Box8& q) const { return (u32)_mm256_movemask_ps(along(*this, q.hi, q.lo)); }
    void set(u32 k, V p) { alignas(16) float f[4]; _mm_store_si128((V*)f, p); ((float*)&a)[k] = f[3]; ((float*)&b)[k] = f[2]; ((float*)&c)[k] = f[1]; ((float*)&d)[k] = f[0]; }
    void none() { a = b = c = _mm256_setzero_ps(); d = _mm256_set1_ps(1); } // everything is in front of these
};
struct Planes { // of one view
    Eight e[2]; u32 groups;
    void set(const V* p, u32 n) { groups = (n + 7) / 8; for (auto& q : e) q.none(); for (u32 i = 0; i < n; i++) e[i / 8].set(i & 7, p[i]); }
    bool behind(const Box8& q) const { return groups && (e[0].behind(q) || (groups > 1 && e[1].behind(q))); }
    bool cut(const Box8& q) const { return groups && (e[0].cut(q) || (groups > 1 && e[1].cut(q))); }
};
inline bool upside_down(__m128 lo, __m128 hi) { return _mm_movemask_ps(_mm_cmpgt_ps(lo, hi)) & 7; }
template <class T> struct Rows { std::unique_ptr<T[]> p; u32 n = 0, room = 0; void add(const T& v) { if (n == room) [[unlikely]] grow(); p[n++] = v; } __declspec(noinline) void grow() { room = room ? room * 2 : 1024; auto q = std::make_unique<T[]>(room); if (n) memcpy(q.get(), p.get(), n * sizeof(T)); p = std::move(q); } };
using Row = Rows<u32>;
struct Found { Row things, others, meshes; u32 behind = 0, parts = 0; void clear() { things.n = others.n = meshes.n = behind = parts = 0; } };
struct Candidate { __m128 lo, hi; u32 kind, record; }; // a box that the whole view reaches

// ---- 3. the small program of a thing with meshes. It goes on node by node, so that several can take turns while the next node of each is on its way from memory
struct Steps {
    const u8* mem; u32 node, option, detail, depth, first, last; float times, plus; const Candidate* thing; struct { u32 at; u8 detail; bool alone; } stack[16]; // mem: where address 0 is. option: bit 0 the picture's, steps are faded; bit 1 not this time. first, last: what it draws
    u32 to(u32 p) const { const u32 d = w(mem + p); return d ? p + d : 0; }
    void push(u32 at, u32 detail_, bool alone) { if (depth < 15) stack[depth++] = { at, (u8)(detail_ & 127), alone }; }
    void back() { // to what waits
        if (!depth) { node = 0; return; } const auto e = stack[--depth]; detail = e.detail; node = e.at; if (!e.alone) if (const u32 n = to(node + 12)) push(n, detail, false);
    }
    u32 below(u32 k) const { u32 p = to(node + 16); for (; k && p; k--) p = to(p + 12); return p; }
    static s32 order(u32 v) { const u32 m = v & 0x7FFFFFFF; return m <= 0x7FFFFF ? 0 : v >> 31 ? -(s32)m : (s32)m; } // numbers as the SPU compares them
    s32 step(const u8* p, __m128 eye, u32 state) const { // which one by distance; -1: none
        const s32 n = h(p + 4); const u8* const t = p + 0x44; const bool own = !(p[7] & 2); const __m128 lo = own ? floats(p + 0x20) : thing->lo, hi = own ? floats(p + 0x30) : thing->hi; if (upside_down(lo, hi)) return INT32_MIN;
        const __m128 near_ = _mm_max_ps(eye, lo), d = _mm_sub_ps(_mm_min_ps(near_, hi), eye), q = _mm_mul_ps(d, d), s = _mm_add_ss(_mm_add_ss(q, _mm_movehdup_ps(q)), _mm_movehl_ps(q, q)), one = _mm_set_ss(1); __m128 far_ = _mm_setzero_ps();
        if (_mm_comigt_ss(s, _mm_set_ss(1.17549435e-38f))) { const __m128 e = _mm_div_ss(one, _mm_sqrt_ss(s)); far_ = _mm_mul_ss(_mm_fmadd_ss(_mm_fnmadd_ss(s, _mm_mul_ss(e, e), one), _mm_mul_ss(e, _mm_set_ss(.5f)), e), s); }
        const s32 at = std::max(order((u32)_mm_cvtsi128_si32(_mm_castps_si128(_mm_fmadd_ss(_mm_set_ss(times), far_, _mm_set_ss(plus))))), 0); auto mark = [&](s32 k) { return w(t + (s64)k * 4); };
        if (order(mark(0)) > at || !(order(mark(n)) > at) || n < 1) return -1;
        if ((option & 3) != 1) { for (s32 k = 1; k <= n; k++) if (order(mark(k)) > at) return k - 1; return -1; }
        const V wide = _mm_set_epi32(0, 0, 0x3F866666, 0x3F733333); // 5 % either way, so that a step does not come and go
        for (s32 k = 1; k <= n; k++) { const V m = spu::fm(wide, _mm_set1_epi32((int)mark(k))); if (order((u32)_mm_cvtsi128_si32(m)) > at) return k - 1; if (order((u32)_mm_extract_epi32(m, 1)) > at) return (s32)state >> 25; }
        return -1;
    }
    void by_distance(const u8* p, __m128 eye, Hand& hand) {
        u32 state = w(p + 0x40); if (hand.dry) [[unlikely]] if (const auto i = hand.would.find(node + 0x40); i != hand.would.end()) state = i->second; s32 now = step(p, eye, state); if (now == INT32_MIN) now = -1; else if (const s32 forced = (s32)(state << 14) >> 25; forced > -2) now = forced;
        if (!(option & 1)) { if (now == -1) back(); else { node = below((u32)now); detail = 31; } return; }
        const s32 was = (s32)state >> 25; const u32 fade = state >> 6 & 31, seven = (u32)now & 127; auto set = [&](u32 other, u32 f) { state = (state & 0x3F83F) | seven << 25 | (other & 127) << 18 | f << 6; hand.exchange(node + 0x40, state); };
        if ((s32)(detail & ~16u) <= 14) set(seven, detail & 31); // it fades with what it is part of
        else if (now != was) set((u32)was, option & 2 ? 31 : 16); else if ((fade & ~16u) <= 14) set(state >> 18, option & 2 ? 31 : fade + 1 & 31);
        const s32 a = (s32)state >> 25, b = (s32)(state << 7) >> 25, large = std::max(a, b); s32 one = std::min(a, b), two = large; const u32 f = state >> 6 & 31;
        if (one == -1 || (one == a ? f : f ^ 16) == 15) { one = large; two = -1; if (one == -1) { back(); return; } }
        const u32 much = one == a ? f : f ^ 16; if (much == 15) { back(); return; } const u32 p1 = below((u32)one);
        if (two != -1 && two != one && (much ^ 16) != 15) { u32 q = p1; for (s32 k = one; k < two && q; k++) q = to(q + 12); if (q) push(q, much ^ 16, true); }
        node = p1; detail = much;
    }
    // on to the next node; true: the one it was at draws
    bool go(__m128 eye, Hand& hand) {
        const u8* const p = mem + node;
        switch (p[6]) {
        case 3: by_distance(p, eye, hand); return false;
        case 5: if (const s32 k = (s32)w(p + 0x14); k < 0) back(); else node = below((u32)k); return false;
        case 2: case 6: if (const u32 c = to(node + 16)) { if (const u32 n = to(c + 12)) push(n, detail, false); node = c; } else back(); return false;
        case 1: case 4: case 7: case 8: back(); return true;
        default: back(); return false;
        }
    }
};

// What does not change while the boxes of a run are looked at: workers with nothing to do may take pieces of them (KZ_VIEW_SHARE)
struct Look {
    Planes whole; bool sun, only_things, fresh; u32 bits, wanted, frame, before; __m128 eye, scale; const hzb::Hide* hide; bool dry;
    u32 volumes; u16 level_start[VOLUMES], level_end[VOLUMES]; Eight volume[(VOLUMES + 7) / 8][6], walls[VOLUMES]; u8 full[(VOLUMES + 7) / 8]; struct Set { alignas(32) u64 b[4]; } into[VOLUMES]; // the volumes that the view reaches, larger levels first; for each the views into it
    u32 views; Planes view[VIEWS];

    void gather(const u8* p, u32 n, bool inside, Candidate*& to) const {
        const __m256i turn = _mm256_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12), largest = _mm256_set1_epi32(0x7F7FFFFF);
        for (const u8* const end = p + n * 32; p < end; p += 32) {
            const u32 kind = w(p + 28); if ((kind & bits) != bits) continue; __m256i v = _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)p), turn);
            if (const __m256i endless = _mm256_cmpgt_epi32(_mm256_and_si256(v, _mm256_set1_epi32(INT32_MAX)), largest); _mm256_movemask_ps(_mm256_castsi256_ps(endless)) & 0x77) [[unlikely]] v = _mm256_blendv_epi8(v, _mm256_or_si256(_mm256_and_si256(v, _mm256_set1_epi32(INT32_MIN)), largest), _mm256_and_si256(endless, _mm256_setr_epi32(-1, -1, -1, 0, -1, -1, -1, 0))); // (the SPU knows no infinity: 0 times that is 0)
            const __m256 b = _mm256_castsi256_ps(v); const __m128 lo = _mm256_castps256_ps128(b), hi = _mm256_extractf128_ps(b, 1);
            if (upside_down(lo, hi) || (!inside && whole.behind(Box8(lo, hi)))) continue; const u32 r = (u32)_mm_extract_epi32(_mm_castps_si128(lo), 3); *to++ = { lo, hi, kind, r ? r - 4 : 0 };
        }
    }
    // Which views into its volumes a thing may be seen by. Once a volume holds all of it, none of a lower level is asked, and of those that hold a part only the ones of a higher level count
    bool reaches(const Box8& where, Set& s) const {
        u64 holds[VOLUMES / 64] = {}, part[VOLUMES / 64] = {}; u32 end = VOLUMES, start = VOLUMES; // of the level at which one holds it
        for (u32 i = 0; i < volumes && i < end; i += 8) {
            u32 out = 0; for (const Eight& e : volume[i / 8]) out |= e.behind(where); const u32 in = ~out & full[i / 8]; if (!in) continue; u32 some = 0; for (u32 q = in; q; q &= q - 1) { const u32 k = _tzcnt_u32(q); some |= (u32)(walls[i + k].cut(where) != 0) << k; } // most are out: only the others are asked for more
            part[i / 64] |= (u64)some << (i & 63); if (const u32 all_of = in & ~some) { holds[i / 64] |= (u64)all_of << (i & 63); if (end == VOLUMES) { const u32 k = i + _tzcnt_u32(all_of); start = level_start[k]; end = level_end[k]; } }
        }
        __m256i to = _mm256_setzero_si256(); auto add = [&](const u64* from, u32 below) { for (u32 q = 0; q * 64 < volumes && q * 64 < below; q++) for (u64 v = from[q]; v; v &= v - 1) if (const u32 k = q * 64 + (u32)_tzcnt_u64(v); k < below) to = _mm256_or_si256(to, _mm256_load_si256((const __m256i*)into[k].b)); else break; }; add(holds, end); add(part, start);
        _mm256_store_si256((__m256i*)s.b, to); return !_mm256_testz_si256(to, to);
    }
    // Leaves in s the views that its meshes are to be held against; false: none sees the box
    bool seen(const Box8& box, Set& s, bool& inside) const {
        auto lowest = [&] { for (u32 q = 0; q < std::size(s.b); q++) if (s.b[q]) return q * 64 + (u32)_tzcnt_u64(s.b[q]); return NONE; }; auto take = [&](u32 k) { s.b[k / 64] &= ~(1ull << (k & 63)); };
        u32 k = lowest(); if (k == NONE) return false;
        if (sun) { for (; k != NONE; take(k), k = lowest()) if (!view[k].behind(box)) { inside = !view[k].cut(box); return true; } return false; }
        if (!view[k].behind(box)) return true; take(k); for (u32 q = std::size(s.b); q--;) while (s.b[q]) { k = q * 64 + 63 - (u32)_lzcnt_u64(s.b[q]); if (!view[k].behind(box)) return true; take(k); } return false; // the program puts the last one in the place of the first
    }
    void piece(const Candidate* c, u32 n, Found& f, Hand& hand) const;
};

void Look::piece(const Candidate* c, u32 n, Found& f, Hand& hand) const {
    constexpr u32 MANY = 32; struct Thing { Set views; bool inside; const Candidate* c; }; struct Drawn { u32 node, detail, next; }; struct Part { u32 mesh; u8 thing, detail; bool remember; };
    static thread_local Rows<Drawn> drawn; static thread_local Rows<Part> parts; static thread_local std::vector<std::unique_ptr<u8[]>> copies; // (a task does not give its thread away in here)
    for (const Candidate* const end = c + n; c < end;) {
        Thing things[MANY]; u32 m = 0; const Candidate* const stop = std::min(c + MANY, end); for (const Candidate* q = c; q < stop; q++) if (q->record) { const char* const r = (const char*)g_mem + q->record; _mm_prefetch(r + 0x14, _MM_HINT_T0); _mm_prefetch(r + 0x3F, _MM_HINT_T0); }
        for (; c < stop; c++) {
            if (hide && !(c->kind >> 28) && hide->hidden(c->lo, c->hi)) { f.behind++; hzb::gone(*hide, c->lo, c->hi); continue; } // KZ_HZB
            const Box8 box(c->lo, c->hi); Thing& t = things[m]; bool some; if (c->kind >> 28 == 1 && c->kind >> 16 & 1) { u8 b[16]; const __m128 at = floats(hand.see(c->record + 0x30, 16, b)); some = reaches(Box8(at, at), t.views); } else some = reaches(box, t.views);
            t.inside = false; if (!some || !seen(box, t.views, t.inside)) continue; if (c->kind >> 28) { if (!only_things) f.others.add(c->record); continue; } t.c = c; f.things.add(c->record); m++;
        }
        // ---- their records, then their programs in turns
        Steps steps[MANY]; u8 going[MANY]; u32 on = 0; drawn.n = parts.n = 0; copies.clear(); u32 programs[MANY];
        auto run = [&] { while (on) { u32 left = 0; for (u32 k = 0; k < on; k++) { Steps& s = steps[going[k]]; const u32 node = s.node, detail = s.detail; if (s.go(eye, hand)) { const u32 d = drawn.n; drawn.add({ node, detail, NONE }); if (s.first == NONE) s.first = d; else drawn.p[s.last].next = d; s.last = d; _mm_prefetch((const char*)s.mem + node + 0x20 + w(s.mem + node + 0x20), _MM_HINT_T0); }
            if (s.node) { _mm_prefetch((const char*)s.mem + s.node, _MM_HINT_T0); _mm_prefetch((const char*)s.mem + s.node + 0x40, _MM_HINT_T0); going[left++] = going[k]; } } on = left; } };
        for (u32 k = 0; k < m; k++) {
            Steps& s = steps[k]; s.first = NONE; programs[k] = 0; const u32 record = things[k].c->record; u8 b[64]; const u8* r = g_mem + record; if (hand.before >= before::READS) { memcpy(b, r, 64); if (before::any(record, 64)) before::show_kept(b, record, 64); before::stamp(b, record); r = b; }
            const u32 flags = w(r + 0x14), update = w(r + 0x18), code = w(r + 0x28), size = w(r + 0x2C) >> 1; const V by = spu::fm(_mm_setr_epi32((int)w(r + 0x20), (int)w(r + 0x24), 0, 0), _mm_castps_si128(scale)); const u32 was = hand.exchange(record + 0x1C, frame);
            if ((!(flags & 0x200000) && !(flags & 0x400000 && update == frame)) || !code) continue; s.option = (!fresh && frame - 1 == was ? 0u : 2u) | (bits & 0x200 ? 0u : 1u); s.thing = things[k].c; _mm_storel_epi64((V*)&s.times, by);
            programs[k] = code; s.last = size; const char* const p = (const char*)g_mem + code; _mm_prefetch(p, _MM_HINT_T0); _mm_prefetch(p + 0x40, _MM_HINT_T0);
        }
        for (u32 k = 0; k < m; k++) if (const u32 code = programs[k]) {
            Steps& s = steps[k]; if (s.option & 1) for (u32 q = 0; q < k; q++) if (programs[q] == code) { run(); break; } // the same program twice: its state changes
            s.mem = g_mem; if (const u32 from = code & ~127u, n_ = (code + s.last + 127 & ~127u) - from; hand.kept(from, n_)) { auto& q = copies.emplace_back(std::make_unique<u8[]>(n_)); memcpy(q.get(), g_mem + from, n_); before::show_kept(q.get(), from, n_); s.mem = q.get() - from; } // (a program of the particles)
            if ((s32)w(s.mem + code + 0x14) > 0) s.option &= ~1u; s.node = code + 0x20; s.detail = 31; s.depth = 0; if (const u32 next = s.to(code + 0x2C)) s.push(next, 31, false); going[on++] = (u8)k;
        }
        run();
        // ---- what they draw
        for (u32 k = 0; k < m; k++) if (programs[k]) {
            const Steps& s = steps[k]; const bool look = !things[k].inside || hide; for (u32 at = s.first; at != NONE;) { const Drawn d = drawn.p[at]; at = d.next;
                const u8* const p = s.mem + d.node; const u32 list = s.to(d.node + 0x20); const bool remember = p[7] & 1 && s.option & 1; for (s32 e = 0, count = h(p + 4); e < count; e++) {
                    const u8* const q = s.mem + list + (u32)e * 12; if (!(w(q + 8) & wanted)) continue; const u32 mesh = w(q); const char* const g = (const char*)g_mem + mesh; if (look) { _mm_prefetch(g, _MM_HINT_T0); _mm_prefetch(g + 0x3F, _MM_HINT_T0); _mm_prefetch(g + 0x80, _MM_HINT_T0); } if (look || remember) _mm_prefetch(g + 0xB4, _MM_HINT_T0);
                    parts.add({ mesh, (u8)k, (u8)d.detail, remember }); } } }
        for (u32 at = 0; at < parts.n; at++) { const Part p = parts.p[at];
            const Thing& t = things[p.thing]; if (p.remember) { const u32 old = hand.look(p.mesh + 0xB4), now = (old & 0x07FFFFFF) | (p.detail & 31u) << 27; if (now != old) hand.exchange(p.mesh + 0xB4, now); if (p.detail == 15) continue; } // (nearly always so already: other cores are reading that line)
            if (t.inside && !hide) { f.meshes.add(p.mesh); continue; }
            u8 b0[64], b1[32]; const u8 *const q = hand.see(p.mesh, 64, b0), *const x = hand.see(p.mesh + 0x80, 32, b1); const __m128 a = floats(x), b = floats(x + 16); __m128 lo = a, hi = b; const bool none = upside_down(a, b); // its own box, turned into the world
            if (!none) {
                const __m128 r0 = floats(q), r1 = floats(q + 16), r2 = floats(q + 32), o = floats(q + 48);
                const __m128 x0 = _mm_mul_ps(r0, _mm_shuffle_ps(a, a, 0)), x1 = _mm_mul_ps(r0, _mm_shuffle_ps(b, b, 0)), y0 = _mm_mul_ps(r1, _mm_shuffle_ps(a, a, 0x55)), y1 = _mm_mul_ps(r1, _mm_shuffle_ps(b, b, 0x55)), z0 = _mm_mul_ps(r2, _mm_shuffle_ps(a, a, 0xAA)), z1 = _mm_mul_ps(r2, _mm_shuffle_ps(b, b, 0xAA));
                hi = _mm_add_ps(_mm_add_ps(_mm_add_ps(o, _mm_max_ps(x0, x1)), _mm_max_ps(y0, y1)), _mm_max_ps(z0, z1)); lo = _mm_add_ps(_mm_add_ps(_mm_add_ps(o, _mm_min_ps(x0, x1)), _mm_min_ps(y0, y1)), _mm_min_ps(z0, z1));
            }
            if (!t.inside) { const Box8 own(lo, hi); bool in = false; for (u32 g = 0; g < std::size(t.views.b) && !in; g++) for (u64 s = t.views.b[g]; s && !in; s &= s - 1) in = !view[g * 64 + (u32)_tzcnt_u64(s)].behind(own); if (!in) continue; }
            if (hide && !none) { alignas(16) float v[6][4], y[4][3]; for (u32 i = 0; i < 4; i++) _mm_store_ps(v[i], floats(q + i * 16)); _mm_store_ps(v[4], a); _mm_store_ps(v[5], b); // as it lies: middle and half sides, turned
                for (u32 i = 0; i < 3; i++) { y[0][i] = v[3][i]; for (u32 k = 0; k < 3; k++) { y[0][i] += v[k][i] * (v[4][k] + v[5][k]) / 2; y[k + 1][i] = v[k][i] * (v[5][k] - v[4][k]) / 2; } } if (hide->hidden(y)) { f.parts++; hzb::gone(*hide, y); continue; } }
            f.meshes.add(p.mesh);
        }
    }
}

// ---- the run
constexpr u32 BLOCK = 0x140, RESULTS = 0x30, LEAVES = 1024, PIECE = 64, ENOUGH = 256; const int mode = [] { const char* e = getenv("KZ_VISIBILITY_NATIVE"); return e ? atoi(e) : 0; }();
struct Rounding { const u32 was = _mm_getcsr(); Rounding() { _mm_setcsr(kz::kSpuMxcsr); } ~Rounding() { _mm_setcsr(was); } };
struct Run final : Sights { // of one worker, used again and again
    Level level; View views[VIEWS]; Look look; Batch leaves[LEAVES]; std::vector<Candidate> candidates; std::vector<std::unique_ptr<Found>> found; std::vector<u8> own_level, own_tree, own_boxes; u32 n_views = 0, n_candidates = 0, pieces = 0;
    u8 block[BLOCK], results[RESULTS], where[0x30];

    // The program's sort of the views: by level, larger first, then by volume. Several into one volume may come in any order, and which is the first counts: so it is the same sort, with the same numbers drawn
    u32 order[VIEWS]; bool ahead(u32 a, u32 b) const { const s32 x = level.level(views[a].volume), y = level.level(views[b].volume); return x > y || (x == y && views[a].volume < views[b].volume); }
    void sort(s32 first, s32 last, u32& seed) {
        if (last <= first) return; seed = seed * 0x19660D + 0x3C6EF35F; std::swap(order[first], order[first + (s32)((seed >> 8) % (u32)(last - first))]); s32 up = first - 1, down = last;
        while (down > up) { if (ahead(order[++up], order[last])) continue; if (down <= up) break; bool swap = false; while (--down, swap = !ahead(order[last], order[down]), !swap && down > up) {} if (!swap || down <= up) break; std::swap(order[up], order[down]); }
        std::swap(order[up], order[last]); sort(first, up - 1, seed); sort(up + 1, last, seed);
    }
    const char* why = nullptr; bool no(const char* what) { why = what; return false; } // for the log
    bool begin(const Hand& hand), whole(const V* planes, u32 n, V eye, V ahead_), prepare(const Hand& hand);
    u32 starts(const V* planes, u32 n, V eye, V ahead_, u32* start); void look_all(SpuThread& t, Hand& hand);
    void piece(SpuThread&, SightsAt&, u32 first, u32 n, bool other) override; bool more() const override { return false; } // KZ_VIEW_SHARE
};

bool Run::begin(const Hand& hand) { // false: something that the program shall do
    n_views = n_candidates = pieces = 0; const u32 n = w(block + 0xC0), size = w(where + 0x14); if (w(where + 8) || !n || n > SIDES || !w(where + 4) || !size || size > FILE_MOST) return no(w(where + 8) ? "volumes that hide what is in them" : "a view or a level of an unusual size");
    if (own_level.size() < size) own_level.resize(size); level.at = hand.see(w(where + 0x10), size, own_level.data()); level.size = size; level.odd = false; level.count = w(level.at + 8); level.first = level.count ? level.list(0xC) : 0; if (level.odd || level.count > IN_FILE || level.first + (u64)level.count * 0xA0 > size) return no("a level of an unusual form");
    for (u32 v = 0; v < level.count; v++) { level.closed[v] = w(level[v] + 0x88) != 0; if (w(level[v] + 0x70) > 6) return no("a volume with more than six sides"); } memset(level.used, 0, size / 16 + 1);
    V planes[SIDES]; for (u32 i = 0; i < n; i++) planes[i] = quad(block + i * 16); const V eye = quad(block + 0xD0), towards = one_long(planes[0]); return whole(planes, n, eye, towards) && (!n_views || prepare(hand));
}
// The volumes that the view begins in: the smallest around the eye, or those that its mouth lies in
u32 Run::starts(const V* planes, u32 n, V eye, V towards, u32* start) {
    const bool sun = w(block + 0xE0); u32 m = 0; auto plane = [&](u32 v, u32 k) { return quad(level[v] + 0x10 + k * 16); };
    if (!w(block + 0xE4)) for (u32 v = 0; v < level.count && !(m && level.level(start[m - 1]) > level.level(v)); v++) { bool in = true; for (u32 k = 0; k < w(level[v] + 0x70) && in; k++) in = !negative(before_plane(plane(v, k), eye)); if (in && m < VOLUMES) start[m++] = v; }
    else {
        V p[SIDES]; const u32 corners = mouth(planes, n, p); u8 all_in[VOLUMES + 1]; s32 best = INT32_MIN; bool any = false;
        for (u32 v = 0; v < level.count; v++) {
            const V ball = quad(level[v]); if (over(spu::mag(before_plane(planes[0], ball)), all(ball, 3))) continue; bool reaches = true, holds = true;
            for (u32 k = 0; k < w(level[v] + 0x70) && reaches; k++) { u32 in = 0; for (u32 i = 0; i < corners; i++) in += !negative(before_plane(plane(v, k), p[i])); reaches = in != 0; holds &= in == corners; }
            if (!reaches) continue; if (holds) { any = true; best = std::max(best, level.level(v)); } if (m == VOLUMES) { level.odd = true; return 0; } all_in[m] = holds; start[m++] = v;
        }
        if (m > 1 && any) for (u32 i = m; i--;) if (const s32 l = level.level(start[i]); l <= best && !(all_in[i] && l == best)) start[i] = start[--m];
    }
    // and the smaller ones beyond their portals whose opening the view has behind it
    for (u32 i = 0; i < m; i++) level.closed[start[i]] = 1; Walk walk{ level, sun, eye, towards, NOTHING, NOTHING, views };
    for (u32 i = 0, first = m; i < first && !level.odd; i++) {
        const u32 v = start[i], here = level.first + v * 0xA0; const s32 portals = (s32)w(level[v] + 0x84); const u32 list = portals > 0 ? level.list(here + 0x98) : 0;
        for (s32 k = 0; k < portals && !level.odd; k++) {
            const u32 q = level.to(list + (u32)k * 4); if (level.odd || !q || q + 0x40 > level.size) { level.odd = true; break; } const u32 a = level.to(q + 0x34), next = walk.other_side(q, v); if (level.odd) break; if (level.closed[next] || !((s32)(w(level[v] + 0x80) - w(level[next] + 0x80)) > 0)) continue;
            const V plane_ = quad(level.at + q), d = sun ? spu::fneg(sum(spu::fm(plane_, towards))) : before_plane(plane_, eye); if (negative(d) != (a == here)) continue; if (m == VOLUMES) { level.odd = true; break; } start[m++] = next; level.closed[next] = 1;
        }
    }
    for (u32 i = 0; i < m; i++) level.closed[start[i]] = 0; return m;
}
bool Run::whole(const V* planes, u32 n, V eye, V towards) { // all views
    const bool sun = w(block + 0xE0); V sine = NOTHING; if (!sun) { // of half the angle, as the cosine of what is left to 90 degrees
        const V a = spu::fnms(_mm_set1_epi32((int)w(block + 0xEC)), number(.5f), number(1.57079625f)), q = spu::fm(a, number(0.636619747f)), k = spu::cflts<0>(spu::fa(q, spu::selb(number(.5f), q, SIGN))), kf = spu::csflt<0>(k), r = spu::fnms(kf, number(7.54978942e-08f), spu::fnms(kf, number(1.57079613f), a)), s = spu::fm(r, r);
        const u32 turn = ((u32)_mm_cvtsi128_si32(k) & 3) + 1; sine = turn & 1 ? spu::fma(spu::fma(spu::fma(s, number(-0.00136022479f), number(0.0416566916f)), s, number(-0.499999017f)), s, spu::fone()) : spu::fma(spu::fma(spu::fma(s, number(-0.000195072687f), number(0.00833207555f)), s, number(-0.166666523f)), spu::fm(s, r), r);
        if (turn & 2) sine = spu::fneg(sine); }
    u32 start[VOLUMES]; const u32 m = starts(planes, n, eye, towards, start); Walk walk{ level, sun, eye, towards, sine, _mm_set1_epi32((int)w(block + 0xF0)), views };
    for (u32 i = 0; i < m && !level.odd; i++) {
        const u32 v = start[i]; for (u32 k = 0; k < m; k++) level.closed[start[k]] = k != i; const s32 joined = (s32)w(level[v] + 0x90); const u32 list = joined > 0 ? level.list(level.first + v * 0xA0 + 0x94) : 0; if (joined > (s32)VOLUMES) level.odd = true;
        auto close = [&](u8 on) { for (s32 k = 0; k < joined && !level.odd; k++) level.closed[level.volume(level.to(list + (u32)k * 4))] = on; }; close(1); walk.go(planes, n, v, 0); close(0);
    }
    for (u32 i = 0; i < m; i++) level.closed[start[i]] = 0; n_views = walk.n; if (level.odd) return no("an unusual way through the volumes");
    for (u32 i = 0; i < n_views; i++) order[i] = i; u32 seed = 0; sort(0, (s32)n_views - 1, seed); return true;
}
bool Run::prepare(const Hand& hand) { // what the boxes are held against, and the boxes that the whole view reaches
    Look& k = look; const u32 n = w(block + 0xC0); V planes[SIDES]; for (u32 i = 0; i < n; i++) planes[i] = quad(block + i * 16); k.whole.set(planes, n); k.sun = w(block + 0xE0); k.only_things = w(block + 0xE8); k.fresh = block[0x11C]; k.bits = w(block + 0xF4); k.wanted = w(block + 0x114); k.frame = w(block + 0x118);
    k.before = hand.before; k.dry = hand.dry; k.eye = floats(block + 0x100); k.scale = _mm_castsi128_ps(_mm_set1_epi32((int)w(block + 0x110))); k.hide = hzb::on && k.bits == 0x100 && !k.sun ? hzb::find(k.frame) : nullptr;
    u16 as[IN_FILE]; k.volumes = k.views = 0; s32 last = INT32_MAX; u32 first = 0; for (u32 v = 0; v < level.count; v++) { // the volumes that the whole view reaches, by their radius
        const V ball = quad(level[v]), out = spu::fneg(all(ball, 3)); bool in = true; for (u32 i = 0; i < n && in; i++) in = !over(out, before_plane(planes[i], ball)); as[v] = 0xFFFF; if (!in) continue;
        if (k.volumes == VOLUMES) return no("more than 256 volumes in view"); const u32 at = k.volumes++; as[v] = (u16)at; const s32 l = level.level(v); if (l > last) return no("volumes that are not sorted by level"); if (l != last) { for (u32 i = first; i < at; i++) k.level_end[i] = (u16)at; first = at; last = l; } k.level_start[at] = (u16)first; k.into[at] = {}; if (!(at & 7)) { k.full[at / 8] = 0; for (Eight& e : k.volume[at / 8]) e.none(); } k.full[at / 8] |= 1 << (at & 7); k.walls[at].none(); for (u32 i = 0; i < w(level[v] + 0x70); i++) { const V p = quad(level[v] + 0x10 + i * 16); k.volume[at / 8][i].set(at & 7, p); k.walls[at].set(i, p); }
    }
    for (u32 i = first; i < k.volumes; i++) k.level_end[i] = (u16)k.volumes;
    for (u32 i = 0; i < n_views; i++) { const View& v = views[order[i]]; const u32 at = as[v.volume]; if (at == 0xFFFF) { if (level.closed[v.volume]) return no("a view into a closed volume"); continue; } k.view[k.views].set(v.plane, v.n); k.into[at].b[k.views / 64] |= 1ull << (k.views & 63); k.views++; } // (into a volume that is not in view: nothing is seen by it)
    const u32 size = w(where + 4); if (own_tree.size() < size) own_tree.resize(size); Tree tree{ hand.see(w(where), size, own_tree.data()), size / 16, planes, n, leaves, 0, LEAVES }; tree.go(0, number(-1e+10f), number(1e+10f), 1, 0); if (tree.odd) return no("an unusual tree of boxes");
    u32 boxes = 0; for (u32 i = 0; i < tree.count; i++) boxes += leaves[i].n; if (candidates.size() < boxes) candidates.resize(boxes); Candidate* to = candidates.data(); own_boxes.resize(BATCH * 32);
    const u32 full = tree.count & ~3u, late = tree.count > 4 ? tree.count - 4 : 0; auto take = [&](u32 i) { const Batch& b = leaves[i]; k.gather(hand.see(b.ea, b.n * 32, own_boxes.data()), b.n, b.inside, to); }; // the program has four buffers. The last four it goes through in the order of the buffers, not in that of the leaves
    for (u32 i = 0; i < late; i++) take(i); for (u32 b = 0; b < 4; b++) { const u32 i = full + b < tree.count ? full + b : full >= 4 ? full - 4 + b : tree.count; if (i < tree.count) take(i); }
    n_candidates = (u32)(to - candidates.data()); return true;
}

void put(Job& j, const Hand& hand, u32 ea, const u8* from, u32 n) { if (from) memcpy(g_mem + ea, from, n); j.wrote(ea, n); if (hand.before >= before::READS) before::add_kept(ea, g_mem + ea, nullptr, n); }
template <Row Found::* WHICH> u32 store(Job& j, const Hand& hand, const Run& r, u32 ea, u32 most, u32 room) { // one list. The program's last transfer is filled up to 16 bytes with what its buffer held before: 0, or what went out of it
    u32 n = 0; for (u32 i = 0; i < r.pieces; i++) { const Row& f = (*r.found[i]).*WHICH; const u32 k = std::min(f.n, (s32)most > (s32)n ? most - n : 0); for (u32 q = 0; q < k; q++) st32(g_mem + ea + (n + q) * 4, f.p[q]); n += k; }
    const u32 full = n / room * room; u32 end = n; if (n > full) for (; end & 3; end++) st32(g_mem + ea + end * 4, full ? w(g_mem + ea + (end - room) * 4) : 0); if (end) put(j, hand, ea, nullptr, end * 4); return n;
}
const kz::SpuProgram* program() { static const kz::SpuProgram* const p = [] { using namespace kz; for (u32 i = 0; i < kSpuProgramCount; i++) if (!strcmp(kSpuPrograms[i]->name, "elf13")) return kSpuPrograms[i]; return (const kz::SpuProgram*)nullptr; }(); return p; }
void next_task(Job& j, const u8* what) { // with the program's own function, which is in the local store
    auto& c = j.t.c; const u32 sp = j.word(1) & kz::kSpuLsMask, set = j.ls32(0x2FB8) + 0xB8; u32 r; do { // AGAIN: 128 tasks
        for (auto& v : c.r) v = _mm_setzero_si128(); c.r[0] = kz::spu_pref(Job::HERE); c.r[1] = kz::spu_pref(sp - 0x200); c.r[3] = _mm_set_epi32((int)j.ls32(set), (int)j.ls32(set + 4), 0, 0); c.r[4] = kz::spu_pref(sp - 0x100); c.r[5] = _mm_set_epi32(0, (int)w(what), 0, 0); c.r[9] = quad(what + 0x10);
        kz::spu_run(c, *program(), program()->link_base, 0xE120, Job::HERE); r = kz::spu_word0(c.r[3]); } while (r == 0x80410901);
}

// The boxes in pieces: workers with nothing to do take some (spurs.cpp), each needs only what is in look and has lists of its own, which are put together in the order of the pieces. Nobody is woken for a short run: ENOUGH boxes are
// some 30 us of work here, a few times as much on a Steam Deck.
struct { std::atomic<u64> runs, pieces, helped; } shared_tally; const int share_how = [] { const char* e = getenv("KZ_VIEW_SHARE"); return e ? atoi(e) : 1; }();
void Run::piece(SpuThread&, SightsAt&, u32 first, u32 n, bool other) {
    Rounding toward_zero; for (u32 i = first; i < first + n; i++) { Hand hand{ look.before, false, {} }; look.piece(candidates.data() + i * PIECE, std::min(PIECE, n_candidates - i * PIECE), *found[i], hand); } if (other) shared_tally.helped += n;
}
void Run::look_all(SpuThread& t, Hand& hand) {
    const bool share = n_candidates > PIECE * 2 && t.owner && !hand.dry && (share_how == 1 || (share_how == 3 && gcm_time_ns() / 2000000000 % 2)); pieces = share ? (n_candidates + PIECE - 1) / PIECE : 1; while (found.size() < pieces) found.push_back(std::make_unique<Found>()); for (u32 i = 0; i < pieces; i++) found[i]->clear();
    if (!share) look.piece(candidates.data(), n_candidates, *found[0], hand); else {
        Shared s((Sights*)this, 0, pieces, 1); sights_offer(t, s, std::min(n_candidates / ENOUGH, 3u)); sights_work(t, s); Shares::wait(s); shared_tally.pieces += pieces;
        if (const u64 n = ++shared_tally.runs; n >= 1024 && !(n & (n - 1))) kz_log("KZ_VIEW_SHARE: %llu runs shared natively, %.1f pieces each, %.1f of them by others", (unsigned long long)n, (double)shared_tally.pieces / n, (double)shared_tally.helped / n); }
    if (look.hide && !hand.dry) { u32 behind = 0, parts = 0; for (u32 i = 0; i < pieces; i++) behind += found[i]->behind, parts += found[i]->parts; hzb::tested(n_candidates, behind, parts); }
}

// KZ_VISIBILITY_NATIVE=2: each run here first, without writing anything, then by the program, and the lists compared. What other runs do between the two can make a difference: a thing that the sun's run of the same frame sees in that
// moment does not fade. The three lists and nothing else: what is written into the things is on the tapes (kb, visibility-native).
void compare(Job& j, Run& r, u32 results) {
    static struct { std::atomic<u64> runs, wrong, length; } tally; auto& c = j.t.c; Rounding as_it_was; kz::spu_run(c, *program(), program()->link_base, 0x3078, kz::spu_word0(c.r[0]) & kz::kSpuLsMask); static const char* const name[] = { "things", "others", "meshes" }; static constexpr u32 at[3][3] = { { 0, 4, 8 }, { 0xC, 0x10, 0x14 }, { 0x18, 0x1C, 0x20 } };
    bool same = true; if (r.n_views) for (u32 k = 0; k < 3; k++) { if (k == 1 && w(r.block + 0xE8) == 1) continue; const Found& f = *r.found[0]; const Row& mine = k == 0 ? f.things : k == 1 ? f.others : f.meshes; const u32 list = w(r.results + at[k][1]), n = std::min(mine.n, (u32)std::max((s32)w(r.results + at[k][2]), 0)), theirs = w(g_mem + results + at[k][0]); u32 i = 0; while (i < n && i < theirs && w(g_mem + list + i * 4) == mine.p[i]) i++; tally.length += n;
        if (i < n || i < theirs) { same = false; if (const u64 q = tally.wrong + 1; q <= 20 || !(q & (q - 1))) kz_log("KZ_VISIBILITY_NATIVE=2: a run for %X, frame %X: %u %s, the program %u; number %u is %08X, not %08X", w(r.block + 0xF4), w(r.block + 0x118), n, name[k], theirs, i, i < n ? mine.p[i] : 0, i < theirs ? w(g_mem + list + i * 4) : 0); } }
    if (!same) tally.wrong++; if (const u64 n = ++tally.runs; n >= 256 && !(n & (n - 1))) kz_log("KZ_VISIBILITY_NATIVE=2: %llu runs compared, %llu differ; %.0f entries each", (unsigned long long)n, (unsigned long long)tally.wrong.load(), (double)tally.length / n);
}

bool visibility(Job& j) {
    SpuThread& t = j.t; if (t.touch || t.dma) return false; alignas(16) u32 a[4]; _mm_store_si128((__m128i*)a, _mm_shuffle_epi32(t.c.r[3], 0x1B)); static thread_local std::unique_ptr<Run> own; if (!own) own = std::make_unique<Run>(); Run& r = *own;
    Rounding toward_zero; Hand hand{ t.before, mode == 2, {} }; auto copy = [&](u8* to, u32 ea, u32 n) { if (const u8* p = hand.see(ea, n, to); p != to) memcpy(to, p, n); }; copy(r.block, a[0], BLOCK); copy(r.results, a[1], RESULTS); copy(r.where, a[2], 0x30); if (!r.begin(hand)) { static std::atomic<u64> back; if (const u64 n = ++back; n <= 5 || !(n & (n - 1))) kz_log("KZ_VISIBILITY_NATIVE: %llu runs left to the program, this one for %X: %s", (unsigned long long)n, w(r.block + 0xF4), r.why); return false; } if (hand.dry) { if (r.n_views) r.look_all(t, hand); compare(j, r, a[1]); return true; }
    if (r.n_views) {
        r.look_all(t, hand);
        const u8* const o = r.results; const u32 others_ = w(r.block + 0xE8); u8 n[4]; auto count = [&](u32 at, u32 v) { st32(n, v); put(j, hand, a[1] + at, n, 4); };
        const u32 x = store<&Found::things>(j, hand, r, w(o + 4), w(o + 8), 1024); count(0, x); if (others_ != 1) { const u32 y = store<&Found::others>(j, hand, r, w(o + 0x10), w(o + 0x14), 256); count(0xC, y); } const u32 z = store<&Found::meshes>(j, hand, r, w(o + 0x1C), w(o + 0x20), 1024); count(0x18, z);
    }
    hand.exchange(a[1] + 0x24, 1); if (w(r.block + 0x120)) next_task(j, r.block + 0x120); st32(t.ls + 0x2FD0, 0); return true;
}
const native::AddJob mine({ "elf13", 0x78, "KZ_VISIBILITY_NATIVE", "what each view shows", visibility, mode == 2 ? 0u : 0xE700u, mode == 2 ? ~0u : 0xE740u }); // (of the image: constants of 0E120)
}
