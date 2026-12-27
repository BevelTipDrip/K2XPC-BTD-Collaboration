// What the engine's PortalZonesSPU (elf13) does with a batch of up to 256 objects of one zone, done natively. KZ_VISIBLE=1. It is half of that program's time, and the program is a quarter of the chain that sets the
// length of a frame (kb, gpu-starved). See native.h.
// An object is a box of 32 bytes: lowest corner and address of its record + 4, highest corner and bits. It is left out if a bit is missing, if it lies outside one of the planes that bound the view into its zone, or
// if it lies wholly inside a volume that is hidden. Then come the views that look into the zone (the picture, or the steps of the sun's shadow), each belonging to a volume. What is left goes into one of three lists.
// An object of type 0 has a small program that chooses its level of detail (the interpreter at 05A50, which stays the engine's) and names the meshes to draw.
// KZ_VISIBLE_CHECK=n: for every n-th batch this runs first, on a copy and without writing to the game's memory; then the engine's own function, and all that it made is compared.
#include "spu.h"
#include "before.h"
#include "runtime.h"
#include "gcm.h"
#include "hzb.h"
#include "native.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <immintrin.h>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
using namespace kz;

namespace {
constexpr u32 MOST = 512; // volumes, views or hidden volumes of one batch; with more the engine's own function does it. 192 views have been seen (lamps with shadows)
constexpr u32 FUNCTION = 0x8FD0, INTERPRET = 0x5A50, FRAME = 1664;
const int mode = [] { const char* e = getenv("KZ_VISIBLE"); return e ? atoi(e) : 0; }();
const u32 check = [] { const char* e = getenv("KZ_VISIBLE_CHECK"); return e ? (u32)atoi(e) : 0u; }();
thread_local bool original; // the engine's function runs for a comparison
struct Tally { std::atomic<u64> batches, boxes, in_view, hidden, records, meshes, wrong, undone, mine, theirs; } tally;

const __m128i SWAP = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
inline __m128 quad(const u8* p) { return _mm_castsi128_ps(_mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)p), SWAP)); }

// Up to 16 planes side by side. A box is outside a plane if even the corner that lies furthest along it is behind it, and cut by it if the nearest is.
// The sums are made in the program's order and with its rounding (the thread's MXCSR), so the answers are the same to the last bit.
struct Planes {
    u32 n = ~0u, groups = 0; __m256 a[2], b[2], c[2], d[2];
    void load(const u8* p, u32 count) {
        n = count; groups = (n + 7) / 8; alignas(32) float v[4][16] = {}; for (u32 i = n; i < groups * 8; i++) v[3][i] = 1; // one that everything is in front of
        for (u32 i = 0; i < n; i++) { alignas(16) float q[4]; _mm_store_ps(q, quad(p + i * 16)); for (u32 k = 0; k < 4; k++) v[k][i] = q[k]; }
        for (u32 g = 0; g < groups; g++) { a[g] = _mm256_load_ps(v[0] + g * 8); b[g] = _mm256_load_ps(v[1] + g * 8); c[g] = _mm256_load_ps(v[2] + g * 8); d[g] = _mm256_load_ps(v[3] + g * 8); }
    }
};
struct Box {
    __m256 lo[3], hi[3];
    void set(__m128 l, __m128 h) {
        lo[0] = _mm256_broadcastss_ps(l); lo[1] = _mm256_broadcastss_ps(_mm_shuffle_ps(l, l, 0x55)); lo[2] = _mm256_broadcastss_ps(_mm_shuffle_ps(l, l, 0xAA));
        hi[0] = _mm256_broadcastss_ps(h); hi[1] = _mm256_broadcastss_ps(_mm_shuffle_ps(h, h, 0x55)); hi[2] = _mm256_broadcastss_ps(_mm_shuffle_ps(h, h, 0xAA));
    }
};
inline bool behind(const Planes& p, const __m256* neg, const __m256* pos) { // neg: the coordinate where the plane's is negative, pos: elsewhere
    for (u32 g = 0; g < p.groups; g++) {
        const __m256 x = _mm256_mul_ps(p.a[g], _mm256_blendv_ps(pos[0], neg[0], p.a[g])), y = _mm256_mul_ps(p.b[g], _mm256_blendv_ps(pos[1], neg[1], p.b[g])), z = _mm256_mul_ps(p.c[g], _mm256_blendv_ps(pos[2], neg[2], p.c[g]));
        if (_mm256_movemask_ps(_mm256_cmp_ps(_mm256_add_ps(_mm256_add_ps(_mm256_add_ps(x, y), z), p.d[g]), _mm256_setzero_ps(), _CMP_LT_OQ))) return true;
    }
    return false;
}
inline bool outside(const Planes& p, const Box& b) { return behind(p, b.lo, b.hi); }
inline bool cut(const Planes& p, const Box& b) { return behind(p, b.hi, b.lo); }
inline bool upside_down(__m128 lo, __m128 hi) { return _mm_movemask_ps(_mm_cmpgt_ps(lo, hi)) & 7; }

// What an object's program came to the last time (KZ_QUALITY_KEEP; the card quality-keep). The program is a tree. Its nodes choose by what stands in them, only those of kind 3 by something else: the distance from the camera to a
// box, held against a list of distances (05E60; as they are, and 5 % less and more, so that a level does not come and go). So while no byte of the tree has changed and each distance lies between the same two of those marks, the
// program does the same. In 99.9 % of the cases it does. A tree that is on its way from one level to another counts in itself, and is run.
// KZ_QUALITY_KEEP=0: always run; 2: both, and compared; 3 (for measuring): by turns of two seconds.
namespace quality {
const int how = [] { const char* e = getenv("KZ_QUALITY_KEEP"); return e ? atoi(e) : 1; }();
constexpr u32 LEVELS = 160, STOPS = 224, PLACES = 1 << 14; constexpr float NEVER = 1e30f; // most programs have four of each; the few that have dozens are most of the work
struct Level { float from, to; u32 at; }; struct Stop { u16 at; u8 detail, flags; }; static_assert(sizeof(Level) == 12 && sizeof(Stop) == 4);
struct Result { // of one program with one option: the nodes that asked for a distance, and those that draw
    u64 sum; u32 code, option, levels, stops; Level level[LEVELS]; Stop stop[STOPS];
    Result() : sum(0), code(0), option(0), levels(0), stops(0) {}
    bool same(const Result& o) const { return stops == o.stops && !memcmp(stop, o.stop, stops * sizeof(Stop)); }
};
struct alignas(64) Place { std::atomic<u32> turn{ 0 }; u32 code = 0, option = 0, levels = 0, stops = 0, room = 0; u64 sum = 0; std::atomic<u8*> what{ nullptr }; } places[PLACES]; // an odd turn: somebody is writing. what: the levels, then the stops
std::atomic<u64> asked, found, wrong, not_kept;
inline Place& place(u32 code, u32 option) { return places[(code / 4 * 0x9E3779B1u ^ option * 0x85EBCA6Bu) >> 18]; }
bool recall(u32 code, u32 option, u64 sum, Result& r) {
    Place& p = place(code, option); const u32 t = p.turn.load(std::memory_order_acquire); if (t & 1 || p.code != code || p.option != option || p.sum != sum) return false;
    const u32 levels = p.levels, stops = p.stops; const u8* const from = p.what.load(std::memory_order_acquire); if (!from || levels > LEVELS || stops > STOPS || levels * sizeof(Level) + stops * sizeof(Stop) > p.room) return false;
    r.levels = levels; r.stops = stops; memcpy(r.level, from, levels * sizeof(Level)); memcpy(r.stop, from + levels * sizeof(Level), stops * sizeof(Stop)); std::atomic_thread_fence(std::memory_order_acquire); return p.turn.load(std::memory_order_relaxed) == t;
}
void keep(const Result& r) {
    Place& p = place(r.code, r.option); u32 t = p.turn.load(std::memory_order_relaxed); if (t & 1 || !p.turn.compare_exchange_strong(t, t + 1, std::memory_order_acquire)) return;
    std::atomic_thread_fence(std::memory_order_release); const u32 a = r.levels * sizeof(Level), b = r.stops * sizeof(Stop);
    if (a + b > p.room) { const u32 room = std::max(128u, (a + b) * 3 / 2 + 63 & ~63u); p.what.store(new u8[room], std::memory_order_release); p.room = room; } // (the smaller one stays: somebody may be reading it. It happens once or twice to a place)
    u8* const to = p.what.load(std::memory_order_relaxed); memcpy(to, r.level, a); memcpy(to + a, r.stop, b); p.code = r.code; p.option = r.option; p.sum = r.sum; p.levels = r.levels; p.stops = r.stops; p.turn.store(t + 2, std::memory_order_release);
}
u64 sum_of(const u8* p, u32 n) { // four times 32 bytes side by side; each product takes in two halves of the data, the data itself is added crosswise, and the key goes on with the place
    const __m256i step = _mm256_set1_epi64x(0x9E3779B97F4A7C15), odd = _mm256_set1_epi64x(0x9E3779B1); __m256i a[4], k = _mm256_set_epi64x(0xB8FE6C3923A44BBE, 0x7C01812CF721AD1C, 0xDED46DE9839097DB, 0x7240A4A4B7B3671F);
    for (int i = 0; i < 4; i++) a[i] = _mm256_set_epi64x(0x9E3779B185EBCA87 + i, 0xC2B2AE3D27D4EB4F * (i + 1), 0x165667B19E3779F9 ^ i, 0x27D4EB2F165667C5 - i);
    const auto take = [&](const u8* q) { for (int i = 0; i < 4; i++) { const __m256i d = _mm256_loadu_si256((const __m256i*)(q + i * 32)), x = _mm256_xor_si256(d, k); k = _mm256_add_epi64(k, step); a[i] = _mm256_add_epi64(_mm256_add_epi64(a[i], _mm256_mul_epu32(x, _mm256_srli_epi64(x, 32))), _mm256_shuffle_epi32(d, 0x4E)); } };
    u32 i = 0; for (; i + 128 <= n; i += 128) take(p + i); if (i < n) { alignas(32) u8 rest[128] = {}; memcpy(rest, p + i, n - i); take(rest); }
    u64 h = n * 0x9E3779B185EBCA87ull; for (__m256i& v : a) { v = _mm256_xor_si256(v, _mm256_srli_epi64(v, 29)); v = _mm256_add_epi64(_mm256_mul_epu32(v, odd), _mm256_slli_epi64(_mm256_mul_epu32(_mm256_srli_epi64(v, 32), odd), 32)); alignas(32) u64 q[4]; _mm256_store_si256((__m256i*)q, v); for (u64 w : q) { h = (h ^ w) * 0xC2B2AE3D27D4EB4Full; h ^= h >> 31; } }
    return h;
}
struct Eye { // where the distances are taken from, and what is made of them
    __m128 at; float times, plus;
    float distance(__m128 lo, __m128 hi, float& margin) const { // margin: more than the program's square root (one step from an estimate) and ours can differ
        const __m128 d = _mm_sub_ps(_mm_min_ps(_mm_max_ps(lo, at), hi), at); const float away = _mm_cvtss_f32(_mm_sqrt_ss(_mm_dp_ps(d, d, 0x71))); margin = 1e-4f * (std::fabs(times) * away + std::fabs(plus)); return std::max(0.f, times * away + plus);
    }
};
}

struct Box8 { __m128 lo, hi; };
struct Work {
    SpuContext& c; SpuThread& t; u8* const ls; const bool dry; // dry: nothing is written to the game's memory
    std::unordered_map<u32, u32> swapped; std::vector<std::pair<u32, std::vector<u8>>> sent; // dry: what would have been
    u32 w(u32 a) const { return ld32(ls + (a & kSpuLsMask)); }
    void w(u32 a, u32 v) { st32(ls + (a & kSpuLsMask), v); }

    // The program's lists: number of all entries; {most, entries in the buffer, address, entries sent}; buffer
    struct List {
        Work& k; const u32 count_at, state_at, buffer, room; u32 count, most, used, base, gone;
        List(Work& k, u32 count_at, u32 buffer, u32 room) : k(k), count_at(count_at), state_at(buffer + room * 4), buffer(buffer), room(room), count(k.w(count_at)), most(k.w(state_at)), used(k.w(state_at + 4)), base(k.w(state_at + 8)), gone(k.w(state_at + 12)) {}
        void add(u32 v) {
            if ((s32)most <= (s32)count) return; k.w(buffer + used * 4, v); count++; if (++used != room) return;
            k.put(buffer, base + gone * 4, room * 4); gone += room; used = 0;
        }
        void done() { k.w(count_at, count); k.w(state_at + 4, used); k.w(state_at + 12, gone); }
    } objects{ *this, 0xE810, 0xE820, 1024 }, others{ *this, 0xF840, 0xF850, 256 }, meshes{ *this, 0xFC70, 0xFC80, 1024 };

    Work(SpuContext& c, SpuThread& t, bool dry) : c(c), t(t), ls(t.ls), dry(dry) {}
    void command(u32 op, u32 lsa, u32 ea, u32 size, u32 tag) { c.mfc = { lsa, 0, ea, size, tag }; spu_mfc_command(c, op); }
    void put(u32 lsa, u32 ea, u32 size) { if (dry) sent.push_back({ ea, std::vector<u8>(ls + lsa, ls + lsa + size) }); else command(0x20, lsa, ea, size, 6); }
    void get(u8* to, u32 ea, u32 size) { // as transfer() in spu.cpp does it
        memcpy(to, g_mem + ea, size); if (t.before < before::READS) return;
        if (before::any(ea, size)) before::show_kept(to, ea, size); if (t.before == before::READS_ALL && size == 64) before::stamp(to, ea);
    }
    void read(u8* to, u32 ea, u32 size) { memcpy(to, g_mem + ea, size); if (t.before >= before::READS && before::any(ea, size)) before::show_kept(to, ea, size); } // part of something that the program gets as a whole
    bool kept(u32 ea) const { return (t.before >= before::READS && before::any(ea & ~127u, 128)) || (ea & ~127u) == t.watch_line; } // its line needs the long way
    u32 look(u32 ea) { // atomic read
        if (dry) if (auto i = swapped.find(ea); i != swapped.end()) return i->second;
        if (!kept(ea)) return ld32(g_mem + ea); command(0xD0, 0x2FA80, ea & ~127u, 128, 0); return w(0x2FA80 + (ea & 124));
    }
    u32 exchange(u32 ea, u32 v) { // puts v there, returns what was there
        if (dry) { const u32 was = look(ea); swapped[ea] = v; return was; }
        if (kept(ea)) for (;;) { command(0xD0, 0x2FA80, ea & ~127u, 128, 0); const u32 was = w(0x2FA80 + (ea & 124)); w(0x2FA80 + (ea & 124), v); command(0xB4, 0x2FA80, ea & ~127u, 128, 0); if (!spu_rdch(c, 27)) return was; }
        u32 was = 0; line_update(ea & ~127u, [&](u8* p) { was = ld32(p + (ea & 124)); st32(p + (ea & 124), v); return true; });
        if (t.before >= before::READS) { u8 b[4]; st32(b, v); before::add_kept(ea, b, nullptr, 4); } return was;
    }

    SpuFn interpreter = nullptr;
    void step(u32 frame) { // the object's program goes on to its next node
        c.r[0] = spu_pref(0x9DF0); c.r[3] = spu_pref(frame + 48);
        if (const u32 pc = spu_call_flow(c, ls, interpreter, INTERPRET, 0x9DF0); pc != 0x9DF0) spu_die(t, "KZ_VISIBLE: the interpreter came back to %X", pc);
    }
    bool to_draw(u32 frame, u32 node) const { // is this node one the program was to stop at?
        const u32 want = w(frame + 48), kind = ls[node + 6 & kSpuLsMask]; return !want || (want == 9 ? kind == 1 || kind == 4 || kind == 7 || kind == 8 : kind == want);
    }

    void run();

    // For quality::Result: the marks on either side of the distance that the node at hand (kind 3) asks for. False: it cannot be kept
    bool marks(quality::Result& r, const quality::Eye& eye, u32 node, u32 head, const Box8& object) const {
        u8* const p = ls + (node & kSpuLsMask); const s32 n = (s16)(p[4] << 8 | p[5]); if (n < 0 || n > 64) return false;
        const bool own = !(p[7] & 2); const __m128 lo = own ? quad(p + 32) : object.lo, hi = own ? quad(p + 48) : object.hi; if (upside_down(lo, hi)) return true; // no distance then
        float margin; const float d = eye.distance(lo, hi, margin); float from = -quality::NEVER, to = quality::NEVER; if (!(d < quality::NEVER) || r.levels == quality::LEVELS) return false;
        for (s32 i = 0; i <= n; i++) { const u32 v = ld32(p + 68 + i * 4); float mark; memcpy(&mark, &v, 4); if (!(mark > 0)) continue; for (const float m : { mark, mark * .95f, mark * 1.05f }) if (m > d) to = std::min(to, m); else from = std::max(from, m); }
        if (d - from < margin || to - d < margin) return false; const u32 q = r.levels++; r.level[q] = { from, to, node - head }; return true;
    }
    bool holds(const quality::Result& r, const quality::Eye& eye, u32 head, const Box8& object) const {
        for (u32 q = 0; q < r.levels; q++) {
            const u8* const p = ls + (head + r.level[q].at & kSpuLsMask); const bool own = !(p[7] & 2); float margin; const float d = eye.distance(own ? quad(p + 32) : object.lo, own ? quad(p + 48) : object.hi, margin);
            if (!(d - r.level[q].from >= margin && r.level[q].to - d >= margin)) return false;
        }
        return true;
    }
};

void Work::run() {
    // ---- arguments: the description of the zone, the boxes, how many, whether the view has been tested for all of them
    const u32 z = spu_word0(c.r[3]) & kSpuLsMask, boxes = spu_word0(c.r[4]), number = spu_word0(c.r[5]); const bool all_in = spu_word0(c.r[6]) & 255;
    const u32 bits = w(z), only_count = w(z + 4), volumes_n = w(z + 8), volumes_at = w(z + 12), views_n = w(z + 16), views_at = w(z + 20), way = w(z + 24), cx = w(z + 28), hidden_n = w(z + 32), hidden_at = w(z + 36);
    static thread_local std::unique_ptr<Planes[]> room; if (!room) room.reset(new Planes[MOST * 3]); // (no task gives its thread away in here)
    Planes way_planes, *const volume_planes = room.get(), *const view_planes = volume_planes + MOST, *const hidden_planes = view_planes + MOST; for (u32 i = 0; i < volumes_n; i++) volume_planes[i].n = ~0u; for (u32 i = 0; i < views_n; i++) view_planes[i].n = ~0u; for (u32 i = 0; i < hidden_n; i++) hidden_planes[i].n = ~0u;
    auto planes = [&](Planes& p, u32 at, u32 count_at) -> const Planes& { if (p.n == ~0u) { const u32 n = w(count_at); if (n > 16) spu_die(t, "KZ_VISIBLE: %u planes", n); p.load(ls + (at & kSpuLsMask), n); } return p; };
    u32 volume[MOST], result[MOST], first[MOST]; s32 level[MOST];
    for (u32 i = 0; i < volumes_n; i++) { volume[i] = w(volumes_at + i * 4) & kSpuLsMask; level[i] = (s32)w(volume[i] + 128); result[i] = w(volume[i] + 136); first[i] = i; for (u32 q = 0; q < i; q++) if (volume[q] == volume[i]) { first[i] = q; break; } }
    u32 parent[MOST], parent_result[MOST]; s32 parent_level[MOST]; // of each view: its volume here, or what stands in one that is not in the list
    for (u32 j = 0; j < views_n; j++) { const u32 v = w(views_at + j * 224 + 208) & kSpuLsMask; parent[j] = ~0u; for (u32 i = 0; i < volumes_n; i++) if (volume[i] == v) { parent[j] = i; break; } parent_result[j] = w(v + 136); parent_level[j] = (s32)w(v + 128); }

    const __m128i caller = c.r[1]; const u32 old_sp = spu_word0(caller), sp = old_sp - FRAME; _mm_store_si128((__m128i*)(ls + (sp & kSpuLsMask & ~15u)), _mm_shuffle_epi8(caller, _mm_setr_epi8(15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0)));
    c.r[1] = _mm_add_epi32(caller, _mm_set1_epi32(-(int)FRAME)); interpreter = c.program->fns[c.program->index[(INTERPRET - c.program->text_base) / 4] - 1];
    u64 in_view = 0, in_hidden = 0, records = 0, drawn = 0; const u32 meshes_before = meshes.count;

    // ---- first only the test that most boxes fail, for all of them; the records of the others are fetched meanwhile
    u16 left[4096]; u32 n_left = 0; if (number > 4096) spu_die(t, "KZ_VISIBLE: %u boxes", number);
    const Planes& way_in = planes(way_planes, way + 32, way + 224);
    for (u32 i = 0; i < number; i++) {
        u8* const p = ls + (boxes + i * 32 & kSpuLsMask); if ((ld32(p + 28) & bits) != bits) continue; const __m128 lo = quad(p), hi = quad(p + 16); if (upside_down(lo, hi)) continue;
        if (!all_in && way_in.n) { Box b; b.set(lo, hi); if (outside(way_in, b)) continue; }
        if (const u32 r = ld32(p + 12)) _mm_prefetch((const char*)g_mem + (r - 4), _MM_HINT_T0); left[n_left++] = (u16)i;
    }
    in_view = n_left; const hzb::Hide* hide = hzb::on && !check && bits == 0x100 && !w(way) ? hzb::find(w(cx + 20)) : nullptr; u32 behind_something = 0, parts_behind = 0; // for the picture only, not for shadow maps
    for (u32 q = 0; q < n_left; q++) {
        u8* const p = ls + (boxes + left[q] * 32 & kSpuLsMask); const __m128 lo = quad(p), hi = quad(p + 16); Box box; box.set(lo, hi); const u32 kind = ld32(p + 28), record = ld32(p + 12) ? ld32(p + 12) - 4 : 0;

        if (hide && !(kind >> 28) && hide->hidden(lo, hi)) { behind_something++; hzb::gone(*hide, lo, hi); continue; } // KZ_HZB

        // ---- wholly inside something hidden?
        bool gone = false; for (u32 i = 0; i < hidden_n && !gone; i++) { const Planes& h = planes(hidden_planes[i], hidden_at + i * 208, hidden_at + i * 208 + 192); gone = !h.n || !cut(h, box); }
        if (gone) { in_hidden++; continue; }

        // ---- the volumes, highest level first: outside 0, cut 1, inside 2. Below the level at which one holds it, none is asked
        alignas(64) u8 rec[64]; const Box* where = &box; Box point;
        if (kind >> 28 == 1 && kind >> 16 & 1) { get(rec, record, 64); const __m128 at = quad(rec + 48); point.set(at, at); where = &point; } // a lamp: the place itself counts
        bool held = false; s32 last = INT32_MIN;
        for (u32 i = 0; i < volumes_n; i++) {
            if (held && last > level[i]) break; const Planes& v = planes(volume_planes[i], volume[i] + 16, volume[i] + 112);
            const u32 r = !v.n ? 2 : outside(v, *where) ? 0 : cut(v, *where) ? 1 : 2; result[first[i]] = r; held |= r == 2; last = level[i];
        }
        u32 seen[MOST], n = 0;
        for (u32 j = 0; j < views_n; j++) { const u32 r = parent[j] == ~0u ? parent_result[j] : result[parent[j]]; if (r && (!held || r == 2 || (parent[j] == ~0u ? parent_level[j] : level[parent[j]]) > last)) seen[n++] = j; }
        for (u32 i = 0; i < volumes_n; i++) result[i] = 0;

        // ---- the views' own planes. inside: whole in a view, so none of its meshes need a test of their own
        auto view = [&](u32 j) -> const Planes& { return planes(view_planes[j], views_at + j * 224, views_at + j * 224 + 192); };
        bool inside = false;
        if (w(way) == 1) { for (; n; n--, memmove(seen, seen + 1, n * 4)) { const Planes& v = view(seen[0]); if (v.n && outside(v, box)) continue; inside = !v.n || !cut(v, box); break; } }
        else for (; n; seen[0] = seen[--n]) { const Planes& v = view(seen[0]); if (!v.n || !outside(v, box)) break; }
        if (!n) continue;

        if (kind >> 28) { if (!only_count) others.add(record); continue; }

        // ---- an object with meshes
        get(rec, record, 64); objects.add(record); records++;
        const u32 now = w(cx + 20), was = exchange(record + 28, now), flags = ld32(rec + 20);
        if (!(flags & 0x200000) && !(flags & 0x400000 && ld32(rec + 24) == now)) continue;
        const u32 code = ld32(rec + 40), code_end = code + (ld32(rec + 44) >> 1); if (!code) continue;
        const u32 option = (!ls[way + 0x214 & kSpuLsMask] && now - 1 == was ? 0u : 2u) | (bits & 0x200 ? 0u : 1u);

        // its program: 05A50's state at +48 of the frame, the code from 2FC00 on
        const u32 f = sp + 48, from = code & ~127u, upto = code_end + 127 & ~127u, size = std::min<s32>((s32)(upto - from), 0x39C80 - 0x2FC00);
        w(f, 9); w(f + 72, 0);
        _mm_storeu_si128((__m128i*)(ls + (f + 80 & kSpuLsMask)), _mm_loadu_si128((const __m128i*)p)); _mm_storeu_si128((__m128i*)(ls + (f + 96 & kSpuLsMask)), _mm_loadu_si128((const __m128i*)(p + 16)));
        _mm_storeu_si128((__m128i*)(ls + (f + 112 & kSpuLsMask)), _mm_loadu_si128((const __m128i*)(ls + (cx & kSpuLsMask))));
        const __m128 scale = _mm_castsi128_ps(_mm_cvtsi32_si128((int)w(cx + 24))); auto scaled = [&](u32 v) { return (u32)_mm_cvtsi128_si32(_mm_castps_si128(_mm_mul_ss(scale, _mm_castsi128_ps(_mm_cvtsi32_si128((int)v))))); };
        w(f + 128, scaled(ld32(rec + 32))); w(f + 132, scaled(ld32(rec + 36))); w(f + 136, 0); w(f + 140, 0);
        w(f + 144, 5); w(f + 148, 0x2FC00); w(f + 152, 0x39C80); w(f + 156, code); w(f + 160, code_end); w(f + 164, from); w(f + 168, from + size); memset(ls + (f + 180 & kSpuLsMask), 0, 16);
        if (quality::how) read(ls + 0x2FC00, from, size); else for (u32 done = 0; done < size;) { const u32 part = std::min(size - done, 0x4000u); command(0x40, 0x2FC00 + done, from + done, part, 5); done += part; }
        const u32 head = 0x2FC00 + (code - from), inner = w(head + 44); w(f + 176, 31); w(f + 172, option & ((s32)w(head + 20) > 0 ? ~1u : ~0u));
        if (inner && head + 44 + inner) { w(f + 4, from + (head + 44 + inner - 0x2FC00)); ls[f + 180 & kSpuLsMask] = 0x3E; w(f + 68, 1); } else w(f + 68, 0);
        w(f + 72, head + 32);

        const u32 wanted = w(cx + 16);
        auto draw = [&](u32 node, u32 detail, u32 flags) { // a node that draws: entries of 12 bytes {mesh, .., bits}
            const s32 entries = (s16)(ls[node + 4 & kSpuLsMask] << 8 | ls[node + 5 & kSpuLsMask]); const u32 list = w(node + 32) ? node + 32 + w(node + 32) : 0; const bool remember = ls[node + 7 & kSpuLsMask] & 1 && flags & 1;
            if (!inside || hide) for (s32 e = 0; e < entries; e++) if (w(list + (u32)e * 12 + 8) & wanted) { const char* const mesh = (const char*)g_mem + w(list + (u32)e * 12); _mm_prefetch(mesh, _MM_HINT_T0); _mm_prefetch(mesh + 128, _MM_HINT_T0); }
            for (s32 e = 0; e < entries; e++) {
                const u32 at = list + (u32)e * 12, mesh = w(at); if (!(w(at + 8) & wanted)) continue;
                if (remember) { const u32 old = look(mesh + 180), now_so = (old & 0x00FFFFFF) | ((old >> 24 & 7) | (detail & 31) << 3) << 24; if (now_so != old || !quality::how) exchange(mesh + 180, now_so); if (detail == 15) continue; } // (nearly always so already: other cores are reading that line)
                if (!inside || hide) { // its own box, turned into the world
                    alignas(64) u8 m[160]; read(m, mesh, 64); read(m + 128, mesh + 128, 32); const __m128 a = quad(m + 128), b = quad(m + 144); __m128 l = a, h = b;
                    if (!upside_down(a, b)) {
                        const __m128 r0 = quad(m), r1 = quad(m + 16), r2 = quad(m + 32), o = quad(m + 48);
                        const __m128 x0 = _mm_mul_ps(r0, _mm_shuffle_ps(a, a, 0)), x1 = _mm_mul_ps(r0, _mm_shuffle_ps(b, b, 0)), y0 = _mm_mul_ps(r1, _mm_shuffle_ps(a, a, 0x55)), y1 = _mm_mul_ps(r1, _mm_shuffle_ps(b, b, 0x55)), z0 = _mm_mul_ps(r2, _mm_shuffle_ps(a, a, 0xAA)), z1 = _mm_mul_ps(r2, _mm_shuffle_ps(b, b, 0xAA));
                        h = _mm_add_ps(_mm_add_ps(_mm_add_ps(o, _mm_max_ps(x0, x1)), _mm_max_ps(y0, y1)), _mm_max_ps(z0, z1)); l = _mm_add_ps(_mm_add_ps(_mm_add_ps(o, _mm_min_ps(x0, x1)), _mm_min_ps(y0, y1)), _mm_min_ps(z0, z1));
                    }
                    if (!inside) { Box own; own.set(l, h); bool in = false; for (u32 k = 0; k < n && !in; k++) { const Planes& v = view(seen[k]); in = !v.n || !outside(v, own); } if (!in) continue; }
                    if (hide) { float x[4][3]; if (upside_down(a, b)) goto drawn; { alignas(16) float q[7][4]; for (int i = 0; i < 4; i++) _mm_store_ps(q[i], quad(m + i * 16)); _mm_store_ps(q[4], a); _mm_store_ps(q[5], b); // as it lies: middle and half sides, turned
                        for (int i = 0; i < 3; i++) { x[0][i] = q[3][i]; for (int k = 0; k < 3; k++) { x[0][i] += q[k][i] * (q[4][k] + q[5][k]) / 2; x[k + 1][i] = q[k][i] * (q[5][k] - q[4][k]) / 2; } } }
                        if (hide->hidden(x)) { parts_behind++; hzb::gone(*hide, x); continue; } }
                    drawn:; // an object that can be seen may have parts that cannot
                }
                meshes.add(mesh);
            }
        };
        const u32 bytes = code_end - code; const bool may = quality::how && from + size == upto && bytes < 0x10000 && (quality::how != 3 || gcm_time_ns() / 2000000000 % 2); const u32 with = w(f + 172); u64 sum = 0; quality::Result known_as, now_is; bool known = false;
        const Box8 object{ lo, hi }; quality::Eye eye{}; if (may) {
            const u32 a = w(f + 128), b = w(f + 132); memcpy(&eye.times, &a, 4); memcpy(&eye.plus, &b, 4); eye.at = quad(ls + (cx & kSpuLsMask)); sum = quality::sum_of(ls + head, bytes);
            known = quality::recall(code, with, sum, known_as) && holds(known_as, eye, head, object); if (known && quality::how != 2) { for (u32 i = 0; i < known_as.stops; i++) draw(head + known_as.stop[i].at, known_as.stop[i].detail, known_as.stop[i].flags); continue; }
        }
        bool can = may; now_is.sum = sum; now_is.code = code; now_is.option = with;
        for (u32 node = head + 32; node; node = w(f + 72)) {
            if (can && ls[node + 6 & kSpuLsMask] == 3) can = marks(now_is, eye, node, head, object);
            if (to_draw(sp, node)) {
                const u32 detail = w(f + 176), flags = w(f + 172); if (can && now_is.stops < quality::STOPS && detail < 256 && flags < 256) now_is.stop[now_is.stops++] = { (u16)(node - head), (u8)detail, (u8)flags }; else can = false;
                draw(node, detail, flags);
            }
            step(sp);
        }
        if (may) {
            can = can && quality::sum_of(ls + head, bytes) == sum; // (else a level is on its way in or out)
            if (quality::how == 2) {
                const u64 n = ++quality::asked; if (known) { quality::found++; if (!can || !known_as.same(now_is)) if (const u64 bad = ++quality::wrong; bad <= 20) kz_log("KZ_QUALITY_KEEP: the program at %X came to something else: %u nodes, not %u%s", code, now_is.stops, known_as.stops, can ? "" : ", and is not to be kept"); } if (!can) quality::not_kept++;
                if (n % 2000000 == 0) kz_log("KZ_QUALITY_KEEP: %llu programs, %llu known, %llu wrong; %llu not to be kept", (unsigned long long)n, (unsigned long long)quality::found.load(), (unsigned long long)quality::wrong.load(), (unsigned long long)quality::not_kept.load());
            }
            if (can && !known) quality::keep(now_is);
        }
    }
    for (u32 i = 0; i < volumes_n; i++) w(volume[i] + 136, result[first[i]]);
    objects.done(); others.done(); meshes.done(); c.r[1] = caller; if (hide) hzb::tested(n_left, behind_something, parts_behind);
    if (dry) { drawn = meshes.count - meshes_before; tally.boxes += number; tally.in_view += in_view; tally.hidden += in_hidden; tally.records += records; tally.meshes += drawn; }
}

// The occluders that the scene has: the words at 27718 and 2771C of the local store are the address and the size of their block (0: none), which 08110 turns into the hidden volumes of the arguments, as many as are in view.
void occluders(SpuThread& t, u32 z) {
    static std::mutex m; struct Scene { u32 size = 0, most = 0; u64 calls = 0, with = 0; }; static std::map<std::pair<u32, u32>, Scene> scenes; static u64 calls; const u32 block = ls32(t, 0x27718), n = ls32(t, z + 32);
    std::lock_guard g(m); Scene& q = scenes[{ block, ls32(t, z) }]; q.calls++; q.size = std::max(q.size, ls32(t, 0x2771C)); q.most = std::max(q.most, n); q.with += n != 0;
    if (++calls % 50000 == 0) { std::string l; for (auto& [k, v] : scenes) { char b[120]; snprintf(b, sizeof b, " {block %08X of %u bytes, bits %X: %llu batches, at most %u hidden volumes, any in %.0f %%}", k.first, v.size, k.second, (unsigned long long)v.calls, v.most, 100. * v.with / v.calls); if (l.size() < 1200) l += b; } kz_log("occluders:%s", l.c_str()); }
}
void compare(SpuContext& c, SpuThread& t) {
    static thread_local std::vector<u8> was(kSpuLsSize), mine(kSpuLsSize); SpuVec r[128]; memcpy(r, c.r, sizeof r); memcpy(was.data(), t.ls, kSpuLsSize); const u32 ret = spu_word0(c.r[0]) & kSpuLsMask & ~3u;
    std::vector<std::pair<u32, std::array<u8, 256>>> undo; t.undo = &undo; u64 a = __rdtsc(); Work k(c, t, true); k.run(); u64 b = __rdtsc(); t.undo = nullptr; tally.undone += undo.size();
    for (size_t i = undo.size(); i--;) { // the interpreter remembers the level of detail of each object
        const u32 ea = undo[i].first; const u8* was = undo[i].second.data(); line_update(ea, [&](u8* p) { for (u32 q = 0; q < 128; q += 4) if (memcmp(was + q, was + 128 + q, 4) && !memcmp(p + q, was + 128 + q, 4)) memcpy(p + q, was + q, 4); return true; });
        if (t.before >= before::READS) before::add_kept(ea, was, was + 128, 128);
    }
    memcpy(mine.data(), t.ls, kSpuLsSize); memcpy(t.ls, was.data(), kSpuLsSize); memcpy(c.r, r, sizeof r); tally.mine += b - a;
    a = __rdtsc(); original = true; const u32 pc = spu_call_flow(c, t.ls, c.program->fns[c.program->index[(FUNCTION - c.program->text_base) / 4] - 1], FUNCTION, ret); original = false; tally.theirs += __rdtsc() - a; if (pc != ret) spu_die(t, "KZ_VISIBLE_CHECK: the function came back to %X", pc);
    u32 bad = 0, at = 0; for (u32 i = 0xE810; i < 0x10C90; i += 4) if (ld32(t.ls + i) != ld32(mine.data() + i)) { if (!bad++) at = i; } for (auto& [ea, what] : k.sent) if (memcmp(g_mem + ea, what.data(), what.size())) { bad++; at = ea; }
    if (bad) { if (const u64 n = ++tally.wrong; n <= 20 || !(n & n - 1)) kz_log("KZ_VISIBLE_CHECK: batch %llu: %u words differ, the first at %X: %08X, not %08X; lists %u %u %u, not %u %u %u", (unsigned long long)tally.batches.load(), bad, at, at < kSpuLsSize ? ld32(mine.data() + at) : 0, at < kSpuLsSize ? ld32(t.ls + at) : 0,
        ld32(mine.data() + 0xE810), ld32(mine.data() + 0xF840), ld32(mine.data() + 0xFC70), ls32(t, 0xE810), ls32(t, 0xF840), ls32(t, 0xFC70)); }
    if (const u64 n = ++tally.batches; n == 1 || n % 20000 == 0) { const double q = (double)n; kz_log("KZ_VISIBLE_CHECK: %llu batches, %llu differ; each: %.1f boxes, %.1f in view, %.2f of them hidden, %.1f objects, %.1f meshes, %.2f levels remembered; %.2f us, the program %.2f; sums %08X %08X", (unsigned long long)n, (unsigned long long)tally.wrong.load(), tally.boxes / q, tally.in_view / q, tally.hidden / q, tally.records / q, tally.meshes / q, tally.undone / q, tally.mine / q / 4200, tally.theirs / q / 4200, ls32(t, 0xE6B0), ls32(t, 0xE6C0)); }
}
}

static bool visible(native::Call& call) {
    if (original) return false; SpuContext& c = call.c; SpuThread& t = call.t;
    { const u32 z = spu_word0(c.r[3]) & kSpuLsMask, a = ls32(t, z + 8), b = ls32(t, z + 16), d = ls32(t, z + 32), n = spu_word0(c.r[5]); if (a > MOST || b > MOST || d > MOST || n > 4096) { static std::atomic<u32> many; if (many++ < 5) kz_log("KZ_VISIBLE: left to the engine: %u volumes, %u views, %u hidden ones, %u boxes", a, b, d, n); return false; } }
    static bool said; if (!said) { said = true; kz_log("KZ_VISIBLE=%d%s", mode, check ? ", checked" : ""); }
    const SpuVec back = c.r[0]; static std::atomic<u32> n; // the calls in between leave another return address there
    if (check) occluders(t, spu_word0(c.r[3]) & kSpuLsMask); if (check && n++ % check == 0) compare(c, t); else { Work k(c, t, false); k.run(); }
    c.r[0] = back; return true;
}
static const native::Add mine({ "elf13", FUNCTION, "KZ_VISIBLE", "which objects are to be seen", visible }); // (its check compares lists, and what it swaps in the game's memory: KZ_VISIBLE_CHECK)
