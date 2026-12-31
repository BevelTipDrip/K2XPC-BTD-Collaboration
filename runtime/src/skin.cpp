// See skin.h. What a job has: {bones, place of its list in room 1, address of its counter} (+20 of the context); rooms 2 to 5: the bones' matrices of this frame, of the frame before, the inverse of the pose the
// mesh was made in, and one to work in. The list: meshes, each with a scale and an offset (for positions stored as 16-bit numbers), where the vertices are and go, what they have, how many, and what is added to
// them first (faces: "morphs", for every 256 vertices a list of moves). A vertex goes with three bones. It comes out as 32 bytes: position, how far it has moved since the frame before, normal, and for some two
// more directions packed into 11, 11 and 10 bits.
#include "skin.h"
#include "native.h"
#include "audit.h"
#include "skin_card.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <immintrin.h>
#include <memory>
using kz::kSpuLsMask; using kz::kSpuLsSize;

const int skin_mode = [] { const char* e = getenv("KZ_SKIN"); return e ? atoi(e) : 0; }();
static std::atomic<u64> meshes, moved_meshes, two_dirs; // KZ_SKIN_CHECK
static const bool check = [] { const char* e = getenv("KZ_SKIN_CHECK"); return e && *e == '1'; }();
static const u32 groups = [] { const char* e = getenv("KZ_SKIN_GROUPS"); return e && !check ? (u32)std::clamp(atoi(e), 0, 64) : 0u; }();

namespace {
struct Matrix { __m256 a, b; };                    // columns 0 and 1, 2 and 3
struct Mesh { __m128 scale, offset; u32 src, dst, type, count, morphs; const u8* table; };
struct Morph { float weight; u32 left; const u8* at; }; // left: moves for these 256 vertices; bit 31: the last list

const __m256i SWAP = _mm256_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
__m256 big(const u8* p) { return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)p), SWAP)); }
__m128 big4(const u8* p) { return _mm_castsi128_ps(_mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)p), _mm256_castsi256_si128(SWAP))); }
Matrix matrix(const u8* p) { return { big(p), big(p + 32) }; }
__m128 col(const Matrix& m, int k) { const __m256& v = k < 2 ? m.a : m.b; return k & 1 ? _mm256_extractf128_ps(v, 1) : _mm256_castps256_ps128(v); }
Matrix times(const Matrix& x, const Matrix& y) { // x * y, columns
    const __m256 c0 = _mm256_broadcast_ps((const __m128*)&x.a), c1 = _mm256_permute2f128_ps(x.a, x.a, 0x11), c2 = _mm256_broadcast_ps((const __m128*)&x.b), c3 = _mm256_permute2f128_ps(x.b, x.b, 0x11);
    auto two = [&](__m256 v) { return _mm256_fmadd_ps(c3, _mm256_permute_ps(v, 0xFF), _mm256_fmadd_ps(c2, _mm256_permute_ps(v, 0xAA), _mm256_fmadd_ps(c1, _mm256_permute_ps(v, 0x55), _mm256_mul_ps(c0, _mm256_permute_ps(v, 0))))); };
    return { two(y.a), two(y.b) };
}
__m128 unit(__m128 v) { // of length 1; 0 stays 0
    const __m128 d = _mm_max_ps(_mm_dp_ps(v, v, 0x7F), _mm_set1_ps(1e-30f)), r = _mm_rsqrt_ps(d);
    return _mm_mul_ps(v, _mm_mul_ps(_mm_mul_ps(_mm_set1_ps(.5f), r), _mm_fnmadd_ps(_mm_mul_ps(d, r), r, _mm_set1_ps(3.f))));
}
__m128i fixed(__m128 v) { return _mm_cvttps_epi32(_mm_mul_ps(_mm_min_ps(v, _mm_set1_ps(0.99999994f)), _mm_set1_ps(2147483648.f))); } // -1 to 1 as 32 bits, and no more
__m128 dir(const u8* p) { return _mm_mul_ps(_mm_cvtepi32_ps(_mm_cvtepi8_epi32(_mm_cvtsi32_si128((int)((u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16)))), _mm_set1_ps(0.00787401571869850159f)); }
u32 packed(__m128 v) { alignas(16) u32 f[4]; _mm_store_si128((__m128i*)f, fixed(_mm_mul_ps(v, _mm_setr_ps(0.99951171875f, 0.99951171875f, 0.9990234375f, 0)))); return f[0] >> 21 | (f[1] >> 10 & 0x3FF800) | (f[2] & 0xFFC00000); }

template <bool DIRECTIONS> void skin(u8* out, const u8* in, const __m128* pos, u32 n, const Matrix* now, const Matrix* old) {
    constexpr u32 STEP = DIRECTIONS ? 20 : 14;
    for (u32 i = 0; i < n; i++, in += STEP, out += 32) {
        const float a = in[6] * (1.f / 255), b = in[7] * (1.f / 255); const __m256 w0 = _mm256_set1_ps(a), w1 = _mm256_set1_ps(b), w2 = _mm256_set1_ps(1.f - (a + b)); const u32 x = in[11], y = in[12], z = in[13];
        auto mix = [&](const Matrix* m) { return Matrix{ _mm256_fmadd_ps(m[z].a, w2, _mm256_fmadd_ps(m[y].a, w1, _mm256_mul_ps(m[x].a, w0))), _mm256_fmadd_ps(m[z].b, w2, _mm256_fmadd_ps(m[y].b, w1, _mm256_mul_ps(m[x].b, w0))) }; };
        const Matrix m = mix(now), o = mix(old); const __m256 p = _mm256_broadcast_ps(&pos[i]);
        const __m256 xy = _mm256_permutevar_ps(p, _mm256_setr_epi32(0, 0, 0, 0, 1, 1, 1, 1)), z1 = _mm256_blend_ps(_mm256_permute_ps(p, 0xAA), _mm256_set1_ps(1.f), 0xF0);
        auto place = [&](const Matrix& t) { const __m256 v = _mm256_fmadd_ps(t.b, z1, _mm256_mul_ps(t.a, xy)); return _mm_add_ps(_mm256_castps256_ps128(v), _mm256_extractf128_ps(v, 1)); };
        const __m128 c0 = col(m, 0), c1 = col(m, 1), c2 = col(m, 2);
        auto turn = [&](const u8* d) { const __m128 v = dir(d); return unit(_mm_fmadd_ps(c2, _mm_permute_ps(v, 0xAA), _mm_fmadd_ps(c1, _mm_permute_ps(v, 0x55), _mm_mul_ps(c0, _mm_permute_ps(v, 0))))); };
        const __m128 at = place(m); const __m128i moved = fixed(_mm_sub_ps(at, place(o))), normal = fixed(turn(in + 8));
        // big endian: x y z as floats, then the upper halves of moved.x .y .z and normal.x .y .z
        const __m128i halves = _mm_packs_epi32(_mm_srai_epi32(moved, 16), _mm_srai_epi32(normal, 16)); // mx my mz - nx ny nz -
        const __m128i first = _mm_shuffle_epi8(_mm_castps_si128(at), _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, -1, -1, -1, -1)), h = _mm_shuffle_epi8(halves, _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 1, 0, 3, 2));
        __m128i second = _mm_shuffle_epi8(halves, _mm_setr_epi8(5, 4, 9, 8, 11, 10, 13, 12, -1, -1, -1, -1, -1, -1, -1, -1));
        if constexpr (DIRECTIONS) second = _mm_insert_epi32(_mm_insert_epi32(second, (int)_byteswap_ulong(packed(turn(in + 14))), 2), (int)_byteswap_ulong(packed(turn(in + 17))), 3);
        _mm_storeu_si128((__m128i*)out, _mm_or_si128(first, h)); _mm_storeu_si128((__m128i*)(out + 16), second);
    }
}
void mesh_run(const Mesh& e, u8* out, const Matrix* now, const Matrix* old) {
    const u32 step = e.type == 1 ? 20 : 14; const u8* in = g_mem + e.src; alignas(32) __m128 pos[256]; Morph morphs[64];
    for (u32 i = 0; i < e.morphs; i++) { const u8* t = e.table + i * 16; const u32 w = ld32((u8*)t); memcpy(&morphs[i].weight, &w, 4); morphs[i].at = g_mem + ld32((u8*)t + 4) + 16; morphs[i].left = ld32((u8*)t + 8); }
    for (u32 done = 0; done < e.count;) {
        const u32 n = std::min(e.count - done, 256u); const __m128i order = _mm_setr_epi8(1, 0, 3, 2, 5, 4, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1);
        for (u32 i = 0; i < n; i++) { u64 v; memcpy(&v, in + i * step, 8); pos[i] = _mm_fmadd_ps(_mm_cvtepi32_ps(_mm_cvtepi16_epi32(_mm_shuffle_epi8(_mm_cvtsi64_si128((long long)v), order))), e.scale, e.offset); }
        for (u32 k = 0; k < e.morphs; k++) { Morph& m = morphs[k]; if (m.left == 0x80000000) continue; const u32 c = m.left & 0x7FFFFFFF; const __m128 w = _mm_set1_ps(m.weight);
            for (u32 i = 0; i < c; i++) { __m128& p = pos[m.at[i * 16 + 15]]; p = _mm_fmadd_ps(big4(m.at + i * 16), w, p); }
            if (m.left >> 31) m.left = 0x80000000; else { m.left = ld32((u8*)m.at + c * 16); m.at += c * 16 + 16; } }
        if (e.type == 1) skin<true>(out, in, pos, n, now, old); else skin<false>(out, in, pos, n, now, old);
        done += n; in += n * step; out += n * 32;
    }
}
// The list of meshes of a job, in l[0 to size). false: not one that is known, and why
struct Odd { const char* what = nullptr; u32 v = 0; };
bool meshes_of(const u8* l, u32 size, u32 list, Mesh (&all)[64], u32& n, Odd& odd) {
    auto no = [&](const char* what, u32 v) { odd = { what, v }; return false; }; const auto w = [&](u32 at) { return ld32((u8*)l + at); }; n = 0; if (list & 15 || size < 32 || list > size - 32) return no("list", list);
    if (const u32 first = w(list + 20)) for (u32 at = list + 20 + first;;) {
        if (at & 15 || at > size || size - at < 64) return no("list", at); if (n == std::size(all)) return no("meshes", n);
        const u8* p = l + at; Mesh& e = all[n++]; e.scale = big4(p); e.offset = big4(p + 16); e.dst = w(at + 36); e.type = w(at + 40); e.src = w(at + 44); e.count = w(at + 48); e.morphs = w(at + 52);
        const u32 t = w(at + 56); e.table = t ? l + ((at + 56 + t) & kSpuLsMask) : nullptr;
        if (e.type > 1) return no("type", e.type); if (e.morphs > 64 || (e.morphs && (!e.table || e.table + e.morphs * 16 > l + size))) return no("morphs", e.morphs); if (e.count > 0x20000 || (int)e.count < 0) return no("vertices", e.count);
        const u32 next = w(at + 60); if (!next) break; at += 60 + next;
    }
    return true;
}
struct Bones { alignas(32) Matrix now[256], old[256]; const u8* of[3] = {}; u32 n = 0; u64 rows = 0; bool handed = false; }; // of: what they were made from. handed: they are in the card's memory, at rows
void bones_of(Bones& b, const u8* now, const u8* old, const u8* pose, u32 n) { for (u32 i = 0; i < n; i++) { const Matrix c = matrix(pose + i * 64); b.old[i] = times(matrix(old + i * 64), c); b.now[i] = times(matrix(now + i * 64), c); } b.of[0] = now; b.of[1] = old; b.of[2] = pose; b.n = n; b.handed = false; }
void meshes_done(const Mesh* all, u32 n, Bones& b) {
    if (skin_card.map && n && b.n && (skin_card.mode != 3 || audit::now() / 2000000000 % 2)) { // KZ_SKIN_CARD: only what the card needs. Faces (moves) stay here
        if (!b.handed) { b.handed = true; b.rows = skin_card.room(b.n * SkinCard::BONE); float* to = (float*)(skin_card.map + b.rows % skin_card.size); for (u32 i = 0; i < b.n; i++) for (const Matrix* m : { &b.now[i], &b.old[i] }) { __m128 x = col(*m, 0), y = col(*m, 1), z = col(*m, 2), w = col(*m, 3); _MM_TRANSPOSE4_PS(x, y, z, w); _mm_storeu_ps(to, x); _mm_storeu_ps(to + 4, y); _mm_storeu_ps(to + 8, z); to += 12; } }
        for (u32 i = 0; i < n; i++) { const Mesh& e = all[i]; if (e.morphs || !e.count || skin_card.mode == 2) mesh_run(e, g_mem + e.dst, b.now, b.old); if (e.morphs || !e.count) continue;
            SkinMesh m; _mm_storeu_ps(m.scale, e.scale); _mm_storeu_ps(m.offset, e.offset); m.dst = e.dst; m.src = e.src; m.type = e.type; m.count = e.count; m.bones = b.n; m.rows = b.rows; skin_card.hand(m, g_mem); }
    } else for (u32 i = 0; i < n; i++) mesh_run(all[i], g_mem + all[i].dst, b.now, b.old);
}

// ---- KZ_SKIN_GROUPS: whole jobs. All is read where it lies, and as long as the next job on the list is one of these, too, it is done as well. Several in a row often belong to one body: its bones are worked out once.
// A job is 128 bytes: commands for the job manager (its program, and what goes into rooms 1 to 4: the list, the matrices of now, of before and of the pose), behind them at +70 how many bones, where in room 1 its list begins, and the lock on
// which the card waits: {the jump that holds it, how many are still at work, what takes its place}. All skinning of a frame has the same.
constexpr u32 COMMANDS = 0x80, ARGUMENTS = 0x70;
struct Next { u32 program; Mesh all[64]; u32 n; };
u32 size_of(const u8* c, u32 at) { return (ld32((u8*)c + at) >> 18) * 16; }
const u8* place_of(const u8* c, u32 room) { return g_mem + ld32((u8*)c + 0x34 + room * 8); }
bool wanted(const u8* c, u32 size, void* what) {
    static constexpr u32 SAME[32][2] = { { 0x200, ~0u }, { 0x10330100, ~0u }, { 0x220, ~0u }, { 0x100, 0xFFFF }, { 0x240, ~0u }, { 0x100, 0xFFFF }, { 0x260, ~0u }, { 0x100, 0xFFFF }, { 0x280, ~0u }, { 0x100, 0xFFFF }, { 0x2A0, ~0u }, { 0x100, 0xFFFF }, // rooms: which pages, and how large, is for the job manager
        { 0xA400, 0x3FFFF }, { 0, 0 }, { 0xA420, 0x3FFFF }, { 0, 15 }, { 0xA440, 0x3FFFF }, { 0, 15 }, { 0xA460, 0x3FFFF }, { 0, 15 }, { 0x8480, 0x3FFFF }, { 0, 15 }, { 0x4A0, ~0u }, { 0, ~0u }, { 0x600, ~0u }, { 0x3F, ~0u }, { 0xA00, ~0u }, { 0, ~0u }, { 0, 0 }, { 0, 0 }, { 0, 3 }, { 0, 0 } };
    Next& next = *(Next*)what; if (size != COMMANDS || ld32((u8*)c + 0x34) != next.program) return false; for (u32 k = 0; k < 32; k++) if ((ld32((u8*)c + k * 4) & SAME[k][1]) != SAME[k][0]) return false;
    const u32 bones = ld32((u8*)c + ARGUMENTS), need = bones * 64; if (!bones || bones > 256 || !ld32((u8*)c + ARGUMENTS + 8) || size_of(c, 0x40) < need || size_of(c, 0x48) < need || size_of(c, 0x50) < need) return false;
    Odd odd; return meshes_of(place_of(c, 1), size_of(c, 0x38), ld32((u8*)c + ARGUMENTS + 4), next.all, next.n, odd); // (if not, the job manager starts it, and it says why)
}
struct Locks { struct { u32 ea, n; } of[4]; u32 count = 0; // given back at the end, all of one lock at once
    void add(u32 ea) { for (u32 i = 0; i < count; i++) if (of[i].ea == ea) { of[i].n++; return; } if (count == std::size(of)) all(); of[count++] = { ea, 1 }; }
    void all() { for (u32 i = 0; i < count; i++) { const u32 ea = of[i].ea, n = of[i].n; u32 left = 0; line_update(ea + 4, [&](u8*) { std::atomic_ref<u32> w(*(u32*)(g_mem + ea + 4)); u32 was = w.load(); do left = _byteswap_ulong(was) - n; while (!w.compare_exchange_weak(was, _byteswap_ulong(left))); return true; }); if (left) continue; // the last one lets the card go on
        alignas(64) u8 l[128]; native::Job::look(ea + 8, l); const u32 on = ld32(l + (ea + 8 & 127)); line_update(ea, [&](u8* q) { st32(q + (ea & 127), on); return true; }); } count = 0; } };
bool whole(native::Job& j) {
    const auto odd_one = [](const char* what, u32 v) { static std::atomic<u32> told{ 0 }; if (told++ < 10) kz_log("KZ_SKIN_GROUPS: a job is left to its program: %s %X", what, v); return false; };
    const u8* a = j.at(j.ls32(j.context + 0x20)); const u32 bones = ld32((u8*)a), first = ld32((u8*)a + 4), lock = ld32((u8*)a + 8), set = 0xDF0 + (j.ls32(0x12E0) & 3) * 64; const auto entry = [&](u32 k) { return 0xEB0 + (j.ls32(set + k * 4) & 0xFF) * 8; }; const auto bytes = [&](u32 k) { return (j.ls32(entry(k)) & 0x3FFF00) >> 4; };
    if (!bones || bones > 256 || !lock || lock & 3) return odd_one("bones", bones); for (u32 k = 2; k < 5; k++) if (bytes(k) < bones * 64) return odd_one("matrices", bytes(k));
    static thread_local std::unique_ptr<Bones> own(new Bones); Bones& b = *own; Next next; Odd odd; next.program = j.ls32(entry(0) + 4) & ~15u; if (!meshes_of(j.input(j.buffer(1), bytes(1)), bytes(1), first, next.all, next.n, odd)) return odd_one(odd.what, odd.v);
    const u32 mode = _mm_getcsr(); _mm_setcsr(kz::kSpuMxcsr); struct Back { u32 m; ~Back() { _mm_setcsr(m); } } back{ mode };
    bones_of(b, j.input(j.buffer(2), bones * 64), j.input(j.buffer(3), bones * 64), j.input(j.buffer(4), bones * 64), bones); meshes_done(next.all, next.n, b); for (const u8*& p : b.of) if ((u64)(p - g_mem) >> 32) p = nullptr; // (what lies in the local store is another job's soon)
    Locks locks; locks.add(lock); u32 jobs = 1, same = 0;
    for (; jobs < groups; jobs++) {
        const u32 ea = j.next(wanted, &next); if (!ea) break; const u8* c = j.in(ea); const u8 *now = place_of(c, 2), *old = place_of(c, 3), *pose = place_of(c, 4); const u32 n = ld32((u8*)c + ARGUMENTS);
        if (b.n == n && b.of[0] == now && b.of[1] == old && b.of[2] == pose) same++; else bones_of(b, now, old, pose, n); meshes_done(next.all, next.n, b); locks.add(ld32((u8*)c + ARGUMENTS + 8));
    }
    j.manager(0x44, { j.context + 0x44, 0x44 }); locks.all();
    static std::atomic<u64> runs, done, once; const u64 d = done += jobs, o = once += same, r = ++runs; if (r >= 1024 && !(r & r - 1)) kz_log("KZ_SKIN_GROUPS=%u: %llu runs with %.1f skinning jobs each; %.0f %% had the bones of the one before", groups, (unsigned long long)r, (double)d / r, 100. * o / d); return true;
}
const native::AddJob mine({ "wws23", 0x30, "KZ_SKIN_GROUPS", "skinning", whole });
}

SkinJob::SkinJob(SpuThread& s, const kz::SpuProgram& p, u32 offset) : s(s) { if (skin_mode && !groups && offset == 0x30 && !strcmp(p.name, "wws23")) { cx = kz::spu_word0(s.c.r[3]) & kSpuLsMask; if (cx & 15 || cx > kSpuLsSize - 0x80) cx = 0; } }

void SkinJob::work() {
    static std::atomic<u32> odd{ 0 }; auto strange = [&](const char* what, u32 v) { if (odd++ < 10) kz_log("KZ_SKIN: a job is left to its program: %s %X", what, v); };
    const u32 sp = kz::spu_word0(s.c.r[1]) & kSpuLsMask; const u32 bones = ls32(s, sp + 80), list = room[1] + ls32(s, sp + 84); // the program's own copy of its parameters
    if (const u32 given = ls32(s, cx + 0x20) & kSpuLsMask; given > kSpuLsSize - 16 || sp > kSpuLsSize - 96 || memcmp(s.ls + given, s.ls + sp + 80, 8)) return strange("parameters", given);
    for (u32 k = 1; k < 6; k++) if (!room[k] && (k == 1 || bones)) return strange("no room", k);
    if (bones > 256 || list & 15 || list > kSpuLsSize - 64) return strange("bones", bones);
    if (room[2] + bones * 64 > kSpuLsSize || room[3] + bones * 64 > kSpuLsSize || room[4] + bones * 64 > kSpuLsSize) return strange("matrices", room[4]);
    Mesh all[64]; u32 n = 0; Odd bad; if (!meshes_of(s.ls, kSpuLsSize, list, all, n, bad)) return strange(bad.what, bad.v);
    static thread_local std::unique_ptr<Bones> own(new Bones); Bones& b = *own; bones_of(b, s.ls + room[2], s.ls + room[3], s.ls + room[4], bones); const Matrix *now = b.now, *old = b.old;
    static bool said; if (!said) { said = true; kz_log("KZ_SKIN=%d%s", skin_mode, check ? ", checked" : ""); }
    if (check) { for (u32 i = 0; i < n; i++) { moved_meshes += all[i].morphs != 0; two_dirs += all[i].type; meshes++; } u32 size = 0; for (u32 i = 0; i < n; i++) size += all[i].count * 32; made.resize(size); u32 to = 0; for (u32 i = 0; i < n; i++) { mesh_run(all[i], made.data() + to, now, old); parts.push_back({ all[i].dst, all[i].count * 32 | all[i].type << 31 }); to += all[i].count * 32; } return; }
    meshes_done(all, n, b);
    ls_w32(s, sp + 80, 0); ls_w32(s, list + 20, 0); // no bones, no meshes: only the end is left
}

SkinJob::~SkinJob() {
    if (parts.empty()) return;
    static std::atomic<u64> vertices, wrong_pos, wrong_move, wrong_normal, wrong_dir, jobs; static std::atomic<u32> worst_pos, worst_move, worst_normal, worst_dir, shown; const u8* a = made.data();
    auto worst = [](std::atomic<u32>& w, u32 v) { u32 o = w.load(); while (v > o && !w.compare_exchange_weak(o, v)); };
    for (auto [ea, size_] : parts) { const u32 size = size_ & 0x7FFFFFFF; const u8* b = g_mem + ea; for (u32 i = 0; i < size; i += 32, a += 32, b += 32) {
        u32 dp = 0, dm = 0, dn = 0, dd = 0; float big_ = 0;
        for (u32 k = 0; k < 3; k++) { const u32 x = ld32((u8*)a + k * 4), y = ld32((u8*)b + k * 4); float f, g; memcpy(&f, &x, 4); memcpy(&g, &y, 4); big_ = std::max(big_, std::fabs(g)); const float d = std::fabs(f - g) * 1e6f; dp = std::max(dp, d < 4e9f ? (u32)d : ~0u); }
        for (u32 k = 0; k < 6; k++) { const int x = (s16)ld16((u8*)a + 12 + k * 2), y = (s16)ld16((u8*)b + 12 + k * 2); (k < 3 ? dm : dn) = std::max(k < 3 ? dm : dn, (u32)std::abs(x - y)); }
        for (u32 k = 0; k < 2; k++) { const u32 x = ld32((u8*)a + 24 + k * 4), y = ld32((u8*)b + 24 + k * 4); auto part = [](u32 v, int shift, int bits) { return (int)(v << (32 - bits - shift)) >> (32 - bits); }; dd = std::max({ dd, (u32)std::abs(part(x, 0, 11) - part(y, 0, 11)), (u32)std::abs(part(x, 11, 11) - part(y, 11, 11)), (u32)std::abs(part(x, 22, 10) - part(y, 22, 10)) }); }
        vertices++; worst(worst_pos, dp); worst(worst_move, dm); worst(worst_normal, dn); worst(worst_dir, dd); const bool bad = dp > 100 || dm > 8 || dn > 8 || dd > 1; wrong_pos += dp > 100; wrong_move += dm > 8; wrong_normal += dn > 8; wrong_dir += dd > 1;
        if (bad && shown++ < 12) { char t[200]; int n = 0; for (u32 k = 0; k < 32; k += 4) n += snprintf(t + n, sizeof t - n, " %08X/%08X", ld32((u8*)a + k), ld32((u8*)b + k)); kz_log("KZ_SKIN: vertex %u of %u, type %u, ours/theirs:%s", i / 32, size / 32, size_ >> 31, t); }
    } }
    if (const u64 j = ++jobs; j == 100 || j % 50000 == 0) kz_log("KZ_SKIN: %llu jobs, %llu meshes (%llu with moves, %llu with two directions), %llu vertices compared; differ: position %llu (at most %.6f), movement %llu (%u of 32768), normal %llu (%u), directions %llu (%u of 1024)", j, meshes.load(), moved_meshes.load(), two_dirs.load(), vertices.load(), wrong_pos.load(), worst_pos.load() / 1e6, wrong_move.load(), worst_move.load(), wrong_normal.load(), worst_normal.load(), wrong_dir.load(), worst_dir.load());
}
