// The light at the place of an object: wws05 (Gfx.LightProbes, some 550 jobs a frame in the second level) as a whole. KZ_PROBES_NATIVE=1; 2: also without jobs, see probes.h.
//
// The level has some 2,000 points where the light was measured, nine colours each (spherical harmonics). For a place the four nearest are mixed by 1 / distance and turned into the camera's space. An object that is drawn gets a picture of
// 8 x 8 texels of that, the light from 64 directions; particles get the nine colours. All numbers are big-endian, offsets hexadecimal.
//   the job, B0: +0 commands for the job manager; in them +34 where the turning lies and +4C the points, and before each how long it is (/ 10, << 12); from +60 what the program reads: +8 one more than there are points, +C how far to look
//     (squared), +10 r and +14 s: a point nearer than the root of r * r * s counts alone; +18 a counter of all such jobs, taken down by one at the end; +20 the place; +30 where the result goes, bit 0: the nine colours (90), else the picture
//     (100); +44 a word that goes up by one when it is done (the particles' vertices wait for it), or 0: then +40 is the gate of a block of commands (geometry.cpp)
//   the turning, DA0: +4 and +28 a matrix for the second and the third band of colours, 3 x 3 and 5 x 5; +90 how far from here the 64 directions are, 34 each: +10 nine factors
//   a point, 60, the first is not used: +0 where, +C along which axis its children lie on either side, +10 its nine colours, four 16-bit numbers each, 1000 for 1. They are a heap: the children of i are 2i and 2i + 1
//
// The program's order of operations and its estimates are kept, so the results are the same to the last bit.
#include "probes.h"
#include "kz/spu_ops.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
using namespace kz;

namespace {
using F = __m128; using I = __m128i; using W = __m256;
constexpr u32 PARAMS = 0x60, POINT = 0x60, DIRECTION = 0x34, DIRECTIONS = 0x90, TURNING = 0xDA0, PICTURE = 0x100;
u32 word(const u8* p) { return ld32((u8*)p); }
float num(const u8* p) { return std::bit_cast<float>(word(p)); }
F quad(const u8* p) { return native::Call::quad(p); }
F all(float v) { return _mm_set1_ps(v); }
W all8(float v) { return _mm256_set1_ps(v); }
F bits(u32 v) { return _mm_castsi128_ps(_mm_set1_epi32((int)v)); }
bool usual(F v) { return !_mm_movemask_ps(_mm_cmp_ps(_mm_andnot_ps(all(-0.f), v), all(0x1p30f), _CMP_NLT_UQ)); } // far from where the numbers of the SPU go on and ours end

// The turning and the directions in our order of bytes, laid out for eight texels at a time. Each worker has its own; the matrices follow the camera, so it is held against what lies there.
struct Turning { alignas(32) u8 raw[TURNING]; bool good = false; alignas(32) float one[3][8], two[5][8], of[9][64]; };
const Turning* turning(const u8* at) {
    static_assert(TURNING % 32 == 0); static thread_local Turning t; __m256i other = _mm256_setzero_si256(); for (u32 i = 0; i < TURNING; i += 32) other = _mm256_or_si256(other, _mm256_xor_si256(_mm256_load_si256((const __m256i*)(t.raw + i)), _mm256_loadu_si256((const __m256i*)(at + i))));
    if (_mm256_testz_si256(other, other)) [[likely]] return t.good ? &t : nullptr; memcpy(t.raw, at, TURNING); const u8* p = t.raw; bool good = word(p + DIRECTIONS) == 0x10; auto get = [&](u32 o) { const float v = num(p + o); good &= std::fabs(v) < 65536; return v; };
    memset(t.one, 0, sizeof t.one); memset(t.two, 0, sizeof t.two); for (u32 y = 0; y < 3; y++) for (u32 x = 0; x < 3; x++) t.one[y][x] = get(4 + (y * 3 + x) * 4); for (u32 y = 0; y < 5; y++) for (u32 x = 0; x < 5; x++) t.two[y][x] = get(0x28 + (y * 5 + x) * 4);
    for (u32 i = 0; i < 64; i++) for (u32 k = 0; k < 9; k++) t.of[k][i] = get(DIRECTIONS + 0x10 + i * DIRECTION + 0x10 + k * 4); t.good = good; return good ? &t : nullptr;
}

struct Nearest { alignas(16) float d2[4]; alignas(16) u32 at[4]; u32 n; }; // at: 0 for none
float distance2(F a, const u8* point) { const F d = _mm_sub_ps(a, quad(point)), q = _mm_mul_ps(d, d); return _mm_cvtss_f32(_mm_add_ss(_mm_add_ss(q, _mm_movehdup_ps(q)), _mm_movehl_ps(q, q))); }
// The four nearest, as the program finds them: of points equally far the first that it comes to.
void nearest(const u8* points, u32 count, float reach, F place, Nearest& b) {
    static const I up_from[5] = { _mm_setr_epi32(0, 0, 1, 2), _mm_setr_epi32(0, 1, 1, 2), _mm_setr_epi32(0, 1, 2, 2), _mm_setr_epi32(0, 1, 2, 3), _mm_setr_epi32(0, 1, 2, 3) }, only[5] = { _mm_setr_epi32(-1, 0, 0, 0), _mm_setr_epi32(0, -1, 0, 0), _mm_setr_epi32(0, 0, -1, 0), _mm_setr_epi32(0, 0, 0, -1), _mm_setzero_si128() };
    alignas(16) float p[4]; _mm_store_ps(p, place); F d = all(reach), at = _mm_setzero_ps(); const u32 half = (count - 1) >> 1; struct { u32 child; float gap; } way[32]; u32 deep = 0, i = 1;
    auto visit = [&](u32 k) { // it goes before those that are farther
        const F r = all(distance2(place, points + k * POINT)); const u32 from = _tzcnt_u32((u32)_mm_movemask_ps(_mm_cmpgt_ps(d, r)) | 16); const F it = _mm_castsi128_ps(only[from]);
        d = _mm_blendv_ps(_mm_permutevar_ps(d, up_from[from]), r, it); at = _mm_blendv_ps(_mm_permutevar_ps(at, up_from[from]), bits(k), it);
    };
    for (;;) {
        while (i <= half) { const u8* q = points + i * POINT; const u32 axis = q[15] & 3; const float gap = p[axis] - num(q + axis * 4); i = i * 2 + (gap > 0); way[deep++] = { i, gap * gap }; } // down to where the place is
        if (i < count) visit(i); u32 up = i >> 1; const float farthest = _mm_cvtss_f32(_mm_permute_ps(d, 0xFF));
        for (;;) { // and up again, until something nearer may be on the other side
            deep--; if ((way[deep].child == i) & (farthest > way[deep].gap)) break; i = up; up >>= 1; if (!up) { _mm_store_ps(b.d2, d); _mm_store_ps((float*)b.at, at); b.n = (u32)_mm_popcnt_u32((u32)_mm_movemask_ps(_mm_castsi128_ps(_mm_cmpgt_epi32(_mm_castps_si128(at), _mm_setzero_si128())))); return; }
        }
        visit(up); i ^= 1; deep++;
    }
}

// Most objects stand still, and the search is two thirds of the work: what was found for a place is kept, for all workers. It counts when the four points are where they were then, to the last bit (sum); that none of the others has come nearer
// is looked up now and then only, as the points of a level lie still: they are loaded and freed as a whole.
struct alignas(32) Found { float place[3]; u32 sum; u16 at[4]; u32 points, count; }; constexpr u32 MOST = 2048; Found found[MOST];
void nearest_kept(const u8* points, u32 count, float reach, F place, Nearest& b) {
    alignas(32) Found f; alignas(16) float p[4]; _mm_store_ps(p, place); const u32 from = (u32)(points - g_mem), key = (u32)_mm_crc32_u64(_mm_crc32_u32(from, std::bit_cast<u32>(p[2])), std::bit_cast<u64>(std::array{ p[0], p[1] })); Found& slot = found[key % MOST];
    auto sum = [&](const Nearest& n) { u64 s = _mm_crc32_u32(key ^ count, std::bit_cast<u32>(reach)); for (u32 i = 0; i < 4; i += 2) { u64 v; memcpy(&v, n.d2 + i, 8); s = _mm_crc32_u64(s, v); memcpy(&v, n.at + i, 8); s = _mm_crc32_u64(s, v); } return (u32)s; };
    _mm256_store_si256((__m256i*)&f, _mm256_load_si256((const __m256i*)&slot)); // (two may write there at once: a mixture of theirs does not have the right sum)
    if (f.points == from && f.count == count && !memcmp(f.place, p, 12)) { for (u32 i = 0; i < 4; i++) b.at[i] = f.at[i], b.d2[i] = distance2(place, points + f.at[i] * POINT); b.n = 4; if (sum(b) == f.sum) [[likely]] {
        static thread_local u32 hits; if (++hits % 256) return; Nearest again; nearest(points, count, reach, place, again); if (!memcmp(again.at, b.at, 16)) return;
        static std::atomic<bool> said; if (!said.exchange(true)) kz_log("KZ_PROBES_NATIVE: points for the light have been moved in their place"); memset((void*)found, 0, sizeof found); b = again; return; } }
    nearest(points, count, reach, place, b); if (b.n < 4) return; memcpy(f.place, p, 12); f.sum = sum(b); for (u32 i = 0; i < 4; i++) f.at[i] = (u16)b.at[i]; f.points = from; f.count = count; _mm256_store_si256((__m256i*)&slot, _mm256_load_si256((const __m256i*)&f));
}

template <class A, u32... K> __forceinline void in_order(A f, std::integer_sequence<u32, K...>) { (f(K), ...); }
// What the program works out: to gets the picture or the colours. false: not known here, and nothing has been written
bool light(const u8* params, const Turning& t, const u8* points, u8* to) {
    const u8* q = params; const u32 count = word(q + 8); const float reach = num(q + 12); const F place = quad(q + 0x20); if (count < 2 || count > 65536 || !(reach > 0 && reach <= 0x1.fffffep127f) || !usual(place)) return false;
    float inner2, inner; { // r * r * s and its root, the program's way. (With the two numbers behind them: if one is beyond our range the estimate is another)
        using namespace spu; const V v = _mm_shuffle_epi32(_mm_castps_si128(quad(q + 0x10)), 0x1B), r2 = fm(v, fm(v, rotqbyi(v, 4))), e = rsqrt(r2), x = fm(e, r2), y = fma(fnms(e, x, spu::s32(0x3F800001)), fm(x, spu::s32(0x3F000000)), x);
        inner2 = std::bit_cast<float>(w0(r2)); inner = std::bit_cast<float>(w0(y)); if (!(inner2 >= 0 && inner2 < 0x1p60f)) return false; }
    Nearest b; if (count > 5) nearest_kept(points, count, reach, place, b); else { b.n = count - 1; for (u32 i = 0; i < 4; i++) { b.at[i] = i < b.n ? i + 1 : 0; b.d2[i] = i < b.n ? distance2(place, points + (i + 1) * POINT) : 1; } }
    const u32 n = b.n; if (!n) return false; u32 alone = n; for (u32 i = n; i--;) if (!(b.d2[i] > inner2)) alone = i;
    auto colour = [&](u32 i, u32 k) { return _mm_mul_ps(_mm_cvtepi32_ps(_mm_srai_epi32(_mm_shuffle_epi8(_mm_loadl_epi64((const I*)(points + b.at[i] * POINT + 0x10 + k * 8)), _mm_setr_epi8(-1, -1, 1, 0, -1, -1, 3, 2, -1, -1, 5, 4, -1, -1, 7, 6)), 16)), all(0x1p-12f)); };
    alignas(16) float c[9][4]; if (alone < n) for (u32 k = 0; k < 9; k++) _mm_store_ps(c[k], colour(alone, k));
    else { // the weights are worked out together, but the last bits are those of one after the other
        const F one = all(1), d2 = _mm_load_ps(b.d2), e = _mm_castsi128_ps(spu::fi(_mm_castps_si128(d2), spu::frsqest(_mm_castps_si128(d2)))), x = _mm_mul_ps(e, d2), far_ = _mm_sub_ps(_mm_fmadd_ps(_mm_fnmadd_ps(e, x, bits(0x3F800001)), _mm_mul_ps(x, all(.5f)), x), all(inner));
        const F r = _mm_div_ps(one, far_), w = _mm_fmadd_ps(_mm_fnmadd_ps(r, far_, one), r, r); alignas(16) float weight[4]; _mm_store_ps(weight, w); float sum = 0; for (u32 i = 0; i < n; i++) { if (!(std::fabs(weight[i]) < 0x1p30f)) return false; sum += weight[i]; }
        if (!(std::fabs(sum) > 0x1p-30f)) return false; const F s = all(sum), o = _mm_div_ps(one, s), y = _mm_mul_ps(w, o); _mm_store_ps(weight, _mm_fmadd_ps(_mm_fnmadd_ps(y, s, w), o, y));
        const F first = all(weight[0]), second = all(weight[1]), third = all(weight[2]), fourth = all(weight[3]);
        for (u32 k = 0; k < 9; k++) { F v = _mm_mul_ps(colour(0, k), first); if (n > 1) v = _mm_fmadd_ps(colour(1, k), second, v); if (n > 2) v = _mm_fmadd_ps(colour(2, k), third, v); if (n > 3) v = _mm_fmadd_ps(colour(3, k), fourth, v); _mm_store_ps(c[k], v); }
    }
    // Turned, each band by its matrix: a row for red, green, blue and the fourth one, so that the colours of a band are next to each other
    alignas(32) float in[4][16]; for (u32 x = 0; x < 4; x++) {
        const W l = _mm256_fmadd_ps(all8(c[3][x]), _mm256_load_ps(t.one[2]), _mm256_fmadd_ps(all8(c[2][x]), _mm256_load_ps(t.one[1]), _mm256_mul_ps(all8(c[1][x]), _mm256_load_ps(t.one[0]))));
        const W m = _mm256_fmadd_ps(all8(c[8][x]), _mm256_load_ps(t.two[4]), _mm256_fmadd_ps(all8(c[7][x]), _mm256_load_ps(t.two[3]), _mm256_fmadd_ps(all8(c[6][x]), _mm256_load_ps(t.two[2]), _mm256_fmadd_ps(all8(c[5][x]), _mm256_load_ps(t.two[1]), _mm256_mul_ps(all8(c[4][x]), _mm256_load_ps(t.two[0]))))));
        in[x][0] = c[0][x]; _mm256_storeu_ps(in[x] + 1, l); _mm256_storeu_ps(in[x] + 4, m);
    }
    if (word(q + 0x30) & 1) { for (u32 k = 0; k < 9; k++) native::Call::store(to + k * 16, _mm_add_ps(_mm_setr_ps(in[0][k], in[1][k], in[2][k], in[3][k]), _mm_setzero_ps())); return true; } // (no -0 on the SPU)
    const W full = all8(256), top = all8(255), none = _mm256_setzero_ps(); __m256i texel[8]; for (auto& v : texel) v = _mm256_setzero_si256();
    for (u32 x = 0; x < 4; x++) {
        W v[9]; for (u32 k = 0; k < 9; k++) v[k] = all8(in[x][k]); const I by = _mm_cvtsi32_si128((int)x * 8);
        for (u32 i = 0; i < 8; i++) {
            W s = _mm256_mul_ps(v[1], _mm256_load_ps(t.of[1] + i * 8)); in_order([&](u32 k) { s = _mm256_fmadd_ps(v[k], _mm256_load_ps(t.of[k] + i * 8), s); }, std::integer_sequence<u32, 0, 2, 3, 4, 5, 6, 7, 8>()); // (after the second comes the first)
            texel[i] = _mm256_or_si256(texel[i], _mm256_sll_epi32(_mm256_cvttps_epi32(_mm256_max_ps(_mm256_min_ps(_mm256_mul_ps(s, full), top), none)), by));
        }
    }
    memcpy(to, texel, PICTURE); return true;
}
// The job itself. What the program asks the job manager for besides (where its buffers are, a tag for its transfer) nobody misses.
bool probe(native::Job& j) {
    const u32 mode = _mm_getcsr(); _mm_setcsr(kSpuMxcsr); struct Back { u32 m; ~Back() { _mm_setcsr(m); } } back{ mode }; // numbers are cut off, not rounded
    alignas(16) u8 p[0x50]; memcpy(p, j.at(j.ls32(j.context + 0x20)), sizeof p); const u32 count = word(p + 8), to = word(p + 0x30) & ~1u, bytes = word(p + 0x30) & 1 ? 0x90 : PICTURE, gate = word(p + 0x40), done = word(p + 0x44); if (to & 15 || (!done && !gate) || count < 2) return false;
    const u32 turning_ = j.buffer(1), points = j.buffer(4); if (turning_ + TURNING > kSpuLsSize || count > kSpuLsSize / POINT || points + count * POINT > kSpuLsSize) return false;
    const Turning* t = turning(j.input(turning_, TURNING)); alignas(32) u8 result[PICTURE]; if (!t || !light(p, *t, j.input(points, count * POINT), result)) return false;
    j.c.int_enabled = 0; j.manager(0x44, { j.context + 0x44, 0x44 }); j.c.int_enabled = 1; if (j.c.int_pending) { j.c.r[0] = spu_pref(native::Job::HERE); spu_interrupts_enabled(j.c, native::Job::HERE); } // it has its input: the next job's is fetched
    memcpy(j.out(to, bytes), result, bytes); j.wrote(to, bytes);
    auto count_by = [](u32 ea, int by) { u32 was = 0; line_update(ea, [&](u8* l) { u8* q = l + (ea & 127); was = ld32(q); st32(q, was + by); return true; }); return was; };
    if (done) count_by(done, 1); else if (count_by(gate + 4, -1) == 1) { alignas(64) u8 l[128]; native::Job::look(gate + 8, l); const u32 on = ld32(l + (gate + 8 & 127)); line_update(gate, [&](u8* q) { st32(q + (gate & 127), on); return true; }); } // the last one that writes behind a gate opens it for the card
    count_by(word(p + 0x18), -1); return true;
}
const native::AddJob mine({ "wws05", 0x30, "KZ_PROBES_NATIVE", "the light at a place", probe });
}

namespace probes {
const u32 how = [] { const char* e = getenv("KZ_PROBES_NATIVE"); return e ? (u32)std::max(atoi(e), 0) : 0u; }();
bool Here::light(const u8* job) {
    const u32 to = place(job), bytes = size(job); if (to & 15) return false;
    if (!turning || memcmp(job, asked, 0x80)) {
        // Its commands: five buffers (the program, the turning, the result, room, the points), what is loaded into them, all given back, and run. Only where things lie and how long they are differs.
        constexpr u32 ALL = ~0u, FLAGS = 0x3FFFF; static constexpr u32 COMMANDS[24][2] = { { 0x200, ALL }, { 0x10060100, ALL }, { 0x220, ALL }, { 0x16040100, ALL }, { 0x240, ALL }, { 0x1A010100, ALL }, { 0x260, ALL }, { 0x1B010100, ALL }, { 0x280, ALL }, { 0x1C000100, 0xFF00FFFF }, { 0xA400, FLAGS }, { 0, 0 },
            { 0xA420, FLAGS }, { 0, 15 }, { 0x440, ALL }, { 0, ALL }, { 0x460, ALL }, { 0, ALL }, { 0xA480, FLAGS }, { 0, 15 }, { 0x600, ALL }, { 0x1F, ALL }, { 0xA00, ALL }, { 0, ALL } };
        turning = nullptr; last = 0; bool known = (word(job + 0x30) >> 18) * 16 == TURNING && (word(job + 0x48) >> 18) * 16 >= (u64)word(job + PARAMS + 8) * POINT; for (u32 k = 0; k < 24; k++) known &= (word(job + k * 4) & COMMANDS[k][1]) == COMMANDS[k][0];
        static std::atomic<u32> said; if (const u32 b = 1u << known; !(said.fetch_or(b, std::memory_order_relaxed) & b)) kz_log(known ? "KZ_PROBES_NATIVE=2: the light at a place, without jobs" : "KZ_PROBES_NATIVE=2: another kind of job for light, left to wws05"); if (!known) return false;
        if (!(turning = ::turning(g_mem + word(job + 0x34)))) return false; memcpy(asked, job, 0x80);
    }
    if (last != bytes || memcmp(job + 0x80, asked + 0x80, 16)) { last = 0; if (!::light(job + PARAMS, *(const Turning*)turning, g_mem + word(job + 0x4C), result)) return false; last = bytes; memcpy(asked + 0x80, job + 0x80, 16); }
    memcpy(g_mem + to, result, bytes); return true;
}
}
