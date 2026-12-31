// See skin.h. What a job has: {bones, place of its list in room 1, address of its counter} (+20 of the context); rooms 2 to 5: the bones' matrices of this frame, of the frame before, the inverse of the pose the
// mesh was made in, and one to work in. The list: meshes, each with a scale and an offset (for positions stored as 16-bit numbers), where the vertices are and go, what they have, how many, and what is added to
// them first (faces: "morphs", for every 256 vertices a list of moves). A vertex goes with three bones. It comes out as 32 bytes: position, how far it has moved since the frame before, normal, and for some two
// more directions packed into 11, 11 and 10 bits.
#define NOMINMAX
#include <windows.h>
#include "thread_lr.inc"
#include "skin.h"
#include "audit.h"
#include "skin_card.h"
#include <algorithm>
#include <atomic>
#include <mutex>
#include <cmath>
#include <cstring>
#include <immintrin.h>
using kz::kSpuLsMask; using kz::kSpuLsSize;

const int skin_mode = [] { const char* e = getenv("KZ_SKIN"); return e ? atoi(e) : 0; }();
static std::atomic<u64> meshes, moved_meshes, two_dirs; // KZ_SKIN_CHECK
static const bool check = [] { const char* e = getenv("KZ_SKIN_CHECK"); return e && *e == '1'; }();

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
}

// TEST KZ_SKIN_READERS=1: who still reads where skinned vertices would be? The whole pages inside a mesh are closed until somebody touches them; each touch is told and opens the page.
namespace {
std::atomic<u8> closed[1u << 20]; std::atomic<u64> reads, writes, closings; struct Seen { std::atomic<u64> at; std::atomic<u32> n; }; Seen seen[256];
LONG CALLBACK touched_fault(EXCEPTION_POINTERS* x) {
    auto& r = *x->ExceptionRecord; if (r.ExceptionCode != STATUS_GUARD_PAGE_VIOLATION) return EXCEPTION_CONTINUE_SEARCH; const u64 a = r.ExceptionInformation[1] - (u64)g_mem; if (a >= 1ull << 32) return EXCEPTION_CONTINUE_SEARCH;
    const u32 pg = (u32)(a >> 12); if (!closed[pg].exchange(0)) return EXCEPTION_CONTINUE_EXECUTION;
    const bool w = r.ExceptionInformation[0] == 1; (w ? writes : reads)++;
    if (!w && reads.load() < 200) { HMODULE h = nullptr; GetModuleHandleExW(6, (LPCWSTR)r.ExceptionAddress, &h); PWSTR d = nullptr; GetThreadDescription(GetCurrentThread(), &d); void* f[12]{}; const int n = CaptureStackBackTrace(0, 12, f, nullptr); char t[300]; int m = 0; for (int i = 0; i < n; i++) m += snprintf(t + m, sizeof t - m, " %llX", (u64)f[i] - (u64)GetModuleHandleW(nullptr)); kz_log("SKIN READ: %08llX by %ls, module %llX + %llX, guest lr %08llX, stack%s; there now: %08X %08X %08X %08X", a, d ? d : L"?", (u64)h, (u64)r.ExceptionAddress - (u64)h, guest_lr(), t, ld32(g_mem + (a & ~15ull)), ld32(g_mem + (a & ~15ull) + 4), ld32(g_mem + (a & ~15ull) + 8), ld32(g_mem + (a & ~15ull) + 12)); }
    const u64 at = (u64)r.ExceptionAddress | (u64)w << 63; for (u32 k = (u32)((at * 0x9E3779B97F4A7C15ull) >> 56), t = 0; t < 256; t++, k = (k + 1) & 255) { u64 none = 0; if (seen[k].at.load() == at || seen[k].at.compare_exchange_strong(none, at)) { if (seen[k].n++ == 0) { HMODULE h = nullptr; GetModuleHandleExW(6, (LPCWSTR)r.ExceptionAddress, &h); wchar_t n[260] = L"?"; if (h) GetModuleFileNameW(h, n, 260); const wchar_t* b = wcsrchr(n, L'\\'); PWSTR d = nullptr; GetThreadDescription(GetCurrentThread(), &d);
        kz_log("SKIN TOUCHED: %s %08llX by %ls at %ls+%llX, guest lr %08llX", w ? "write" : "READ", a, d ? d : L"?", b ? b + 1 : n, (u64)r.ExceptionAddress - (u64)h, guest_lr()); } break; } }
    return EXCEPTION_CONTINUE_EXECUTION;
}
const bool readers = [] { const char* e = getenv("KZ_SKIN_READERS"); return e && *e == '1'; }();
void open_up(u32 ea, u32 size) { for (u32 p = ea >> 12; p <= (ea + size - 1) >> 12; p++) if (closed[p].exchange(0)) { DWORD old; VirtualProtect(g_mem + ((u64)p << 12), 4096, PAGE_READWRITE, &old); } }
void close_up(u32 ea, u32 size) { static std::once_flag first; std::call_once(first, [] { AddVectoredExceptionHandler(1, touched_fault); }); const u32 a = (ea + 32 + 4095) >> 12, e = (ea + size) >> 12; if (a >= e) return; DWORD old; for (u32 p = a; p < e; p++) closed[p] = 1; VirtualProtect(g_mem + ((u64)a << 12), (u64)(e - a) << 12, PAGE_READWRITE | PAGE_GUARD, &old); if (const u64 n = closings += e - a; n / 200000 != (n - (e - a)) / 200000) { kz_log("SKIN TOUCHED: %llu pages closed, %llu reads, %llu writes", n, reads.load(), writes.load()); for (auto& q : seen) if (q.n) kz_log("SKIN TOUCHED:   %s at %llX: %u times", q.at >> 63 ? "write" : "READ", q.at & ~(1ull << 63), q.n.load()); } }
}
SkinJob::SkinJob(SpuThread& s, const kz::SpuProgram& p, u32 offset) : s(s) { if (skin_mode && offset == 0x30 && !strcmp(p.name, "wws23")) { cx = kz::spu_word0(s.c.r[3]) & kSpuLsMask; if (cx & 15 || cx > kSpuLsSize - 0x80) cx = 0; } }

void SkinJob::work() {
    static std::atomic<u32> odd{ 0 }; auto strange = [&](const char* what, u32 v) { if (odd++ < 10) kz_log("KZ_SKIN: a job is left to its program: %s %X", what, v); };
    const u32 sp = kz::spu_word0(s.c.r[1]) & kSpuLsMask; const u32 bones = ls32(s, sp + 80), list = room[1] + ls32(s, sp + 84); // the program's own copy of its parameters
    if (const u32 given = ls32(s, cx + 0x20) & kSpuLsMask; given > kSpuLsSize - 16 || sp > kSpuLsSize - 96 || memcmp(s.ls + given, s.ls + sp + 80, 8)) return strange("parameters", given);
    for (u32 k = 1; k < 6; k++) if (!room[k] && (k == 1 || bones)) return strange("no room", k);
    if (bones > 256 || list & 15 || list > kSpuLsSize - 64) return strange("bones", bones);
    if (room[2] + bones * 64 > kSpuLsSize || room[3] + bones * 64 > kSpuLsSize || room[4] + bones * 64 > kSpuLsSize) return strange("matrices", room[4]);
    Mesh all[64]; u32 n = 0; if (const u32 first = ls32(s, list + 20)) for (u32 at = list + 20 + first;;) {
        if (at & 15 || at > kSpuLsSize - 64) return strange("list", at); if (n == std::size(all)) return strange("meshes", n);
        const u8* p = s.ls + at; Mesh& e = all[n++]; e.scale = big4(p); e.offset = big4(p + 16); e.dst = ls32(s, at + 36); e.type = ls32(s, at + 40); e.src = ls32(s, at + 44); e.count = ls32(s, at + 48); e.morphs = ls32(s, at + 52);
        const u32 t = ls32(s, at + 56); e.table = t ? s.ls + ((at + 56 + t) & kSpuLsMask) : nullptr;
        if (e.type > 1) return strange("type", e.type); if (e.morphs > 64 || (e.morphs && !e.table)) return strange("morphs", e.morphs); if (e.count > 0x20000 || (int)e.count < 0) return strange("vertices", e.count);
        const u32 next = ls32(s, at + 60); if (!next) break; at += 60 + next;
    }
    alignas(32) Matrix now[256], old[256]; for (u32 i = 0; i < bones; i++) { const Matrix c = matrix(s.ls + room[4] + i * 64); old[i] = times(matrix(s.ls + room[3] + i * 64), c); now[i] = times(matrix(s.ls + room[2] + i * 64), c); }
    static bool said; if (!said) { said = true; kz_log("KZ_SKIN=%d%s", skin_mode, check ? ", checked" : ""); }
    if (check) { for (u32 i = 0; i < n; i++) { moved_meshes += all[i].morphs != 0; two_dirs += all[i].type; meshes++; } u32 size = 0; for (u32 i = 0; i < n; i++) size += all[i].count * 32; made.resize(size); u32 to = 0; for (u32 i = 0; i < n; i++) { mesh_run(all[i], made.data() + to, now, old); parts.push_back({ all[i].dst, all[i].count * 32 | all[i].type << 31 }); to += all[i].count * 32; } return; }
    if (skin_card.map && n && bones) { // KZ_SKIN_CARD: only what the card needs. Faces (moves) stay here
        const u64 at = skin_card.room(bones * SkinCard::BONE); float* to = (float*)(skin_card.map + at % skin_card.size); for (u32 i = 0; i < bones; i++) for (const Matrix* m : { &now[i], &old[i] }) { __m128 a = col(*m, 0), b = col(*m, 1), c = col(*m, 2), d = col(*m, 3); _MM_TRANSPOSE4_PS(a, b, c, d); _mm_storeu_ps(to, a); _mm_storeu_ps(to + 4, b); _mm_storeu_ps(to + 8, c); to += 12; }
        for (u32 i = 0; i < n; i++) { const Mesh& e = all[i]; if (e.morphs || !e.count || skin_card.mode == 2) mesh_run(e, g_mem + e.dst, now, old); if (e.morphs || !e.count) continue;
            if (readers) open_up(e.dst, e.count * 32);
            SkinMesh m; _mm_storeu_ps(m.scale, e.scale); _mm_storeu_ps(m.offset, e.offset); m.dst = e.dst; m.src = e.src; m.type = e.type; m.count = e.count; m.bones = bones; m.rows = at; skin_card.hand(m, g_mem); if (readers) close_up(e.dst, e.count * 32); }
    } else
    for (u32 i = 0; i < n; i++) mesh_run(all[i], g_mem + all[i].dst, now, old);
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
