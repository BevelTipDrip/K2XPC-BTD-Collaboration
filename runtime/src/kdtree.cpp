// The rays of the sounds, of the game's logic and of the physics, and the tree they go through: elf04 (KdTreeSpu, Havok's), natively. KZ_KDTREE_NATIVE=1 (native.h; kb, kdtree-native).
//
// elf04 is a task: it takes jobs from the physics' queue until that is empty, and sleeps on a line in between. The queue, its lock and the waiting are left as they are translated. What is done here is what lies between: a whole job
// each, called from the program where it calls its own function for it. The local store sees nothing of it: the job reads and writes the game's memory where it lies (54 KB for a job of rays; the program copies 700).
//   04A58   casts rays (up to 40 a job on tape). The job is that of the particles, word for word, so raycast_job.cpp does it; new are rays that want several answers
//   041B0   builds the tree over all things in the world. +10 how many things, +14 the nodes, +18 where to say how deep it became (or 0), +20 and +24 two arrays for the things' boxes; the first is full
// The other kinds of jobs (a tree that several build together; by its name, rays for simple particles) never came; the program does them, and a job of rays that meets a shape not known here.
#include "native.h"
#include "raycast_job.h"
#include "hle.h"
#include <algorithm>
#include <atomic>
#include <cstring>
using namespace kz;
using native::Call;

namespace {
bool cast(Call& a) { // r3: the job, in the local store. Its first 112 bytes are what raycast_job.cpp calls the parameters
    u8* const job = a.at(a.word(3)); const u32 rays = ld32(job + 20); const s32 n = (s32)ld32(job + 24), packets = (s32)ld32(job + 32); if (packets > 0 || n > 0x10000 || rays & 15) return false;
    if (n <= 0) return true; static thread_local std::vector<raycast::Answer> answers;
    if (!raycast::cast(job, g_mem + rays, (u32)n, answers, true)) { static std::atomic<u32> told{ 0 }; if (told.load(std::memory_order_relaxed) < 4 && told++ < 4) kz_log("KZ_KDTREE_NATIVE: a job of %d rays is left to the program", n); return false; }
    native::Job j(a.t, 0); raycast::write(j, rays, (u32)n, answers); return true;
}

// ---- the tree. What a node is: raycast.cpp. A box is eight 16-bit numbers: least x, y, z, half of the thing's name, most x, y, z, the other half. All boxes are cut into two parts by a plane across one axis, each part again, down to one
// box a part. The two parts may overlap: a node says where the second one begins and where the first one ends. With each cut the boxes go from the one array into the other, in their new order. What comes from a part of at most 256 boxes
// the program cuts in its local store, so the arrays keep what they had by then, and so here. Which plane it is follows from sums whose rounding counts (toward zero), and the order of the boxes from which end they are put at.
using I = __m128i;
struct Cut { u32 axis, at; u16 ends, begins; }; // at: the first box of the second part
struct Tree {
    u8* const nodes; u32 last = 1, end = 2; alignas(64) u8 near_[2][256 * 16]; // last: the last node given away; the box of a single thing takes the room of two. end: behind all that was written
    static I halves(I v) { return _mm_shuffle_epi8(v, _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14)); } // there and back
    static I box(const u8* p) { return halves(_mm_loadu_si128((const I*)p)); }

    static Cut cut(const u8* from, u8* to, u32 n, I bounds) { // n boxes, 2 at least
        alignas(16) u16 b[8]; _mm_store_si128((I*)b, bounds); u32 axis, first = 0; u32 plane = 0, side = 0; bool backwards = false; // side 0: a box that begins before the plane goes into the first part. 4: one that ends before it
        const auto widest = [&] { const u16 x = b[4] - b[0], y = b[5] - b[1], z = b[6] - b[2]; return x > y ? x > z ? 0u : 2u : y > z ? 1u : 2u; };
        if (n == 2) {
            axis = widest(); const I one = box(from), two = box(from + 16); alignas(16) u16 v[2][8]; _mm_store_si128((I*)v[0], one); _mm_store_si128((I*)v[1], two); const u32 k = v[0][axis] > v[1][axis];
            const I p = _mm_loadu_si128((const I*)(from + k * 16)), q = _mm_loadu_si128((const I*)(from + (k ^ 1) * 16)); _mm_storeu_si128((I*)to, p); _mm_storeu_si128((I*)(to + 16), q); return { axis, 1, v[k][axis + 4], v[k ^ 1][axis] };
        }
        if (n < 8) { // the mean of the boxes' middles
            axis = widest(); u32 sum = 0, before = 0, behind = 0; for (u32 i = 0; i < n; i++) sum += (ld16((u8*)from + i * 16 + axis * 2) + ld16((u8*)from + i * 16 + axis * 2 + 8)) >> 1; const u32 mean = sum / n;
            for (u32 i = 0; i < n; i++) { before += ld16((u8*)from + i * 16 + axis * 2) <= mean; behind += ld16((u8*)from + i * 16 + axis * 2 + 8) >= mean; }
            if (before && behind && !(before == n && behind == n)) { if (behind > before) { first = before; plane = mean + 1; } else { first = n - behind; plane = mean; side = 4; } }
        } else { // eight steps along each axis: at which of the seven planes between them are the parts smallest (how much surface, times how many boxes)? Of many boxes only every second to fifth counts
            u32 shift[3]; for (u32 k = 0; k < 3; k++) { const u32 size = b[k + 4] > b[k] ? b[k + 4] - b[k] : 0, z = _lzcnt_u32(size) - 16; shift[k] = z > 13 ? 0 : 13 - z; }
            alignas(16) u32 begin[16][4] = {}, stop[16][4] = {}; const u32 step = n > 10000 ? 5 : n > 1000 ? 4 : n > 100 ? 3 : n > 10 ? 2 : 1; const I base = _mm_unpacklo_epi64(bounds, bounds);
            const __m256i by = _mm256_setr_epi32(shift[0], shift[1], shift[2], 31, shift[0], shift[1], shift[2], 31), fifteen = _mm256_set1_epi32(15);
            for (u32 i = 0; i < n; i += step) { alignas(32) u32 at[8]; _mm256_store_si256((__m256i*)at, _mm256_min_epu32(_mm256_srlv_epi32(_mm256_cvtepu16_epi32(_mm_subs_epu16(box(from + i * 16), base)), by), fifteen)); for (u32 k = 0; k < 3; k++) { begin[at[k]][k]++; stop[at[k + 4]][k]++; } }
            const __m128 size = _mm_cvtepi32_ps(_mm_setr_epi32(b[4] - b[0], b[5] - b[1], b[6] - b[2], 0)), next = _mm_permute_ps(size, 0xC9), other = _mm_permute_ps(size, 0xD2), face = _mm_mul_ps(next, other), slice = _mm_mul_ps(_mm_add_ps(next, other), _mm_mul_ps(size, _mm_set1_ps(.125f)));
            const __m128 zero = _mm_setzero_ps(); const s32 counted = (s32)(n / step); __m128 near_face = face, far_face = _mm_fmadd_ps(slice, _mm_set1_ps(8), face), left = zero, right = _mm_cvtepi32_ps(_mm_set1_epi32(counted)), least = _mm_castsi128_ps(_mm_set1_epi32(0x7F7FFFED)), best_left = right, best_right = right; I which = _mm_setzero_si128();
            for (u32 k = 0; k < 7; k++) {
                near_face = _mm_add_ps(near_face, slice); far_face = _mm_sub_ps(far_face, slice); left = _mm_add_ps(left, _mm_cvtepi32_ps(_mm_load_si128((const I*)begin[k]))); right = _mm_sub_ps(right, _mm_cvtepi32_ps(_mm_load_si128((const I*)stop[k])));
                const __m128 cost = _mm_fmadd_ps(right, far_face, _mm_mul_ps(left, near_face)), better = _mm_and_ps(_mm_and_ps(_mm_cmpgt_ps(least, cost), _mm_cmpgt_ps(left, zero)), _mm_cmpgt_ps(right, zero));
                least = _mm_blendv_ps(least, cost, better); best_left = _mm_blendv_ps(best_left, left, better); best_right = _mm_blendv_ps(best_right, right, better); which = _mm_blendv_epi8(which, _mm_set1_epi32((int)k), _mm_castps_si128(better));
            }
            alignas(16) float cost[4], l[4], r[4]; alignas(16) u32 w[4]; _mm_store_ps(cost, least); _mm_store_ps(l, best_left); _mm_store_ps(r, best_right); _mm_store_si128((I*)w, which); axis = cost[0] > cost[2] ? 2 : 0; if (cost[axis] > cost[1]) axis = 1;
            if (const bool a = counted > (s32)l[axis], c = counted > (s32)r[axis]; a || c) { plane = ((w[axis] + 1) << shift[axis]) + b[axis]; side = a ? 0 : 4; backwards = true; }
        }
        const u32 lane = axis + side; I ends = _mm_set1_epi16((s16)b[axis]), begins = _mm_set1_epi16((s16)b[axis + 4]); u32 at;
        if (!plane) { // no plane is of use: half of them each
            at = n / 2; for (u32 i = 0; i < n; i++) { const I raw = _mm_loadu_si128((const I*)(from + i * 16)), v = halves(raw); _mm_storeu_si128((I*)(to + i * 16), raw); if (i < at) ends = _mm_max_epu16(ends, v); else begins = _mm_min_epu16(begins, v); }
        } else {
            const I limit = _mm_set1_epi16((s16)std::min(plane - 1, 0xFFFFu)), spread = _mm_set1_epi16((s16)(lane * 2 | (lane * 2 + 1) << 8)); const u32 bit = lane * 2; u8 *p = to, *q = backwards ? to + (n - 1) * 16 : to + first * 16;
            for (u32 i = 0; i < n; i++) { // backwards: both ends of what is still free are written each time, and only one of them stays. So there is nothing to guess for the processor
                const I raw = _mm_loadu_si128((const I*)(from + i * 16)), v = halves(raw), before = _mm_shuffle_epi8(_mm_cmpeq_epi16(_mm_min_epu16(v, limit), v), spread); const u32 one = (u32)_mm_movemask_epi8(before) >> bit & 1;
                ends = _mm_max_epu16(ends, _mm_and_si128(v, before)); begins = _mm_min_epu16(begins, _mm_or_si128(v, before));
                if (backwards) { _mm_storeu_si128((I*)p, raw); _mm_storeu_si128((I*)q, raw); p += one * 16; q -= (one ^ 1) * 16; } else { u8*& there = one ? p : q; _mm_storeu_si128((I*)there, raw); there += 16; }
            }
            at = (u32)(p - to) / 16;
        }
        alignas(16) u16 e[8], g[8]; _mm_store_si128((I*)e, ends); _mm_store_si128((I*)g, begins); return { axis, at, e[axis + 4], g[axis] };
    }
    // The part of n boxes that begins in the array from, as node self. to: the same place in the other array. beside: a second part, and the first is a single box. Returns how deep it became.
    u32 part(const u8* from, u8* to, u32 n, u32 self, I bounds, bool beside, bool here) {
        u8* const node = nodes + self * 8;
        if (n == 1) { // the thing's name, and its box behind the two nodes
            const u32 at = self & 1 ? self + 1 + 2 * beside : self + 2; alignas(16) u8 b[16]; memcpy(b, from, 16); const u32 name = ld16(b + 6) << 16 | ld16(b + 14); memset(b + 6, 0, 2); memset(b + 14, 0, 2);
            st32(node, name & 0x7FFFFFFF); st32(node + 4, (at - self) * 8); memcpy(nodes + at * 8, b, 16); end = std::max(end, at + 2); return 1;
        }
        const Cut c = cut(from, to, n, bounds); const u32 child = last + 1; last += 2 + 2 * ((c.at == 1) + (n - c.at == 1)); end = std::max(end, child + 2);
        st32(node, (child - self) * 8 | 0x80000000 | c.axis); st32(node + 4, (u32)c.begins << 16 | c.ends);
        alignas(16) u16 one[8], two[8]; _mm_store_si128((I*)one, bounds); _mm_store_si128((I*)two, bounds); one[c.axis + 4] = c.ends; two[c.axis] = c.begins; const u8* now = to; u8* then = const_cast<u8*>(from);
        if (!here && n <= 256) { memcpy(near_[0], to, n * 16); now = near_[0]; then = near_[1]; here = true; }
        const u32 a = part(now, then, c.at, child, _mm_load_si128((const I*)one), false, here), b = part(now + c.at * 16, then + c.at * 16, n - c.at, child + 1, _mm_load_si128((const I*)two), c.at == 1, here); return std::max(a, b) + 1;
    }
};
bool build(Call& a) {
    u8* const job = a.at(a.word(3)); const u32 n = ld32(job + 16), nodes = ld32(job + 20), depth = ld32(job + 24), one = ld32(job + 32), two = ld32(job + 36); if (n < 2 || n > 0x10000 || (nodes | one | two) & 15 || depth & 3 || !nodes || !one || !two) return false;
    const u32 mode = _mm_getcsr(); _mm_setcsr(kSpuMxcsr); Tree t{ g_mem + nodes }; const u32 deep = t.part(g_mem + one, g_mem + two, n, 0, _mm_setr_epi16(0, 0, 0, 0, -1, -1, -1, 0), false, false); _mm_setcsr(mode);
    spu_lines_written(nodes, t.end * 8); spu_lines_written(one, n * 16); spu_lines_written(two, n * 16); if (depth) { st32(g_mem + depth, deep); spu_lines_written(depth, 4); } return true;
}
const native::Add mine[] = { native::Function{ "elf04", 0x4A58, "KZ_KDTREE_NATIVE", "the world's rays, a job", cast }, native::Function{ "elf04", 0x41B0, "KZ_KDTREE_NATIVE", "the world's tree, a job", build } };
}
