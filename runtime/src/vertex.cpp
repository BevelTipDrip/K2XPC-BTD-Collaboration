// The vertices of the particles: wws01 (Gfx.Particles.VertexJob, 200 runs and 5 ms of worker time a frame in the second level) calls its function 050F8 for each of them, four to a particle, and spends 45 % of its time there and in
// the copying that it calls. The function lights the vertex if the job says so, packs what the vertex format asks for behind the position, and puts the vertex into a buffer of 16 KB that goes to memory when it is full. This does the
// same (KZ_PARTICLE_VERTEX=1; kb, particle-vertex). spurecomp.py's REPLACED makes the translated function ask here first (spu_replaced).
//
// The arguments: r3 the format (its third word: 200 a direction, 20 the normal, 10 the colour, 400 four bytes as they are, 7 how many places in a texture), r6 position, r7 normal, r8 colour, r9 place in the texture, r10 where the four
// bytes are, r11 the direction. Directions are packed into 11, 11 and 10 bits, everything else into bytes.
// The light: nine coefficients (spherical harmonics) with the normal turned by a matrix, more of them for what faces up, and a lamp or the sun with a soft edge, dimmed by a grid of 8 x 8 x 8 values around the effect (kind 2) or by the
// place in its box (kind 1). The program works with squares of colours and takes the root at the end, which for one light is the product itself; its root is a little too small, so a byte can be one higher here.
#include "vertex.h"
#include "hle.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <immintrin.h>
#include <string>
using namespace kz;

namespace {
const int mode = [] { const char* e = getenv("KZ_PARTICLE_VERTEX"); return e ? atoi(e) : 0; }();
const bool check = [] { const char* e = getenv("KZ_PARTICLE_VERTEX_CHECK"); return e && *e == '1'; }();
thread_local bool original; // the program's own function runs, for a comparison
enum : u32 { MATRIX = 0x8800, LAMP = 0x8890, TOWARDS = 0x8880, HARMONICS = 0x1BA00, SUN = 0x1BB60, GRID_FROM = 0x1BB40, GRID_BY = 0x1BB50, GRID = 0x19B00, BOX = 0x1A730, LIT = 0x1B26C, SHADE = 0x1B270, TONE = 0x1B280,
             BUFFERS = 0x1FB80, BUFFER = 0x4000, STATE = 0x27B80 }; // in the local store; STATE: which buffer, bytes in it, where it goes, and the tag of each

const __m128i SWAP = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
__m128 quad(const u8* p) { return _mm_castsi128_ps(_mm_shuffle_epi8(_mm_load_si128((const __m128i*)p), SWAP)); }
__m128 vec(__m128i r) { return _mm_castsi128_ps(_mm_shuffle_epi32(r, 0x1B)); } // a register: its first word comes first
__m128 x(__m128 v) { return _mm_shuffle_ps(v, v, 0); }
__m128 y(__m128 v) { return _mm_shuffle_ps(v, v, 0x55); }
__m128 z(__m128 v) { return _mm_shuffle_ps(v, v, 0xAA); }
__m128 all(float f) { return _mm_set1_ps(f); }
__m128 add(__m128 a, __m128 b) { return _mm_add_ps(a, b); }
__m128 sub(__m128 a, __m128 b) { return _mm_sub_ps(a, b); }
__m128 mul(__m128 a, __m128 b) { return _mm_mul_ps(a, b); }
__m128 fma(__m128 a, __m128 b, __m128 c) { return _mm_fmadd_ps(a, b, c); }
__m128 clamp(__m128 v) { return _mm_max_ps(_mm_min_ps(v, all(1)), _mm_setzero_ps()); }
float sum3(__m128 v) { return _mm_cvtss_f32(_mm_add_ss(_mm_add_ss(v, y(v)), z(v))); }

float shade(u8* ls, u32 kind, __m128 pos) { // how much of the lamp gets there
    if (kind == 1) {
        const __m128 a = quad(ls + BOX), b = quad(ls + BOX + 16), half = all(.5f), way = sub(b, a), off = sub(pos, mul(add(a, b), half)); const float size = std::sqrt(sum3(mul(way, way)));
        const float soft = _mm_cvtss_f32(y(quad(ls + SHADE))) * 4, at = size > 0 ? sum3(mul(off, quad(ls + TOWARDS))) * (soft / size) * .5f + .5f : 1, in = std::clamp(at, 0.f, 1.f); return 1 - in * in;
    }
    const __m128 at = mul(sub(pos, quad(ls + GRID_FROM)), quad(ls + GRID_BY)); const __m128i cell = _mm_max_epi32(_mm_min_epi32(_mm_cvttps_epi32(at), _mm_set1_epi32(7)), _mm_setzero_si128());
    const __m128 part = sub(at, _mm_cvtepi32_ps(cell)), rest = sub(all(1), part); const u32 i = (u32)_mm_cvtsi128_si32(cell), j = (u32)_mm_extract_epi32(cell, 1), k = (u32)_mm_extract_epi32(cell, 2);
    const u32 o = i + 8 * (j + 8 * k), dx = i != 7, dy = j != 7 ? 8 : 0, dz = k != 7 ? 64 : 0; auto four = [&](u32 o) { auto g = [&](u32 n) { return (int)ld32(ls + GRID + n * 4); }; return _mm_castsi128_ps(_mm_setr_epi32(g(o), g(o + dx), g(o + dy), g(o + dy + dx))); };
    const __m128 v = fma(four(o), z(rest), mul(four(o + dz), z(part))), w = fma(v, y(rest), mul(_mm_movehl_ps(v, v), y(part))); // (its first two)
    return std::clamp(1 - _mm_cvtss_f32(_mm_fmadd_ss(w, rest, _mm_mul_ss(y(w), part))), 0.f, 1.f);
}
__m128 lit(u8* ls, __m128 pos, __m128 normal, __m128 colour) {
    const __m128 one = all(1), half = all(.5f), n = fma(quad(ls + MATRIX + 32), z(normal), fma(quad(ls + MATRIX + 16), y(normal), mul(quad(ls + MATRIX), x(normal)))), nx = x(n), ny = y(n), nz = z(n); auto h = [&](u32 i) { return quad(ls + HARMONICS + i * 16); };
    __m128 light = fma(h(3), nx, fma(h(2), nz, fma(h(1), ny, h(0)))); light = fma(mul(h(4), nx), ny, light); light = fma(mul(h(5), ny), nz, light); light = fma(h(6), _mm_fmsub_ps(mul(nz, all(3)), nz, one), light);
    light = fma(mul(h(7), nx), nz, light); light = fma(h(8), _mm_fmsub_ps(nx, nx, mul(ny, ny)), light);
    const __m128 tone = quad(ls + TONE), up = z(tone); if (_mm_cvtss_f32(up) > 0) { const __m128 more = mul(sub(fma(h(6), all(-1), add(h(0), h(1))), h(8)), up); light = add(light, fma(y(normal), more, more)); }
    __m128 lamp = clamp(fma(all(sum3(mul(n, quad(ls + SUN)))), half, half)); if (const u32 kind = ld32(ls + SHADE)) lamp = mul(fma(lamp, all(std::bit_cast<float>(0x3F4CCCCCu)), all(std::bit_cast<float>(0x3E4CCCCCu))), all(shade(ls, kind, pos)));
    light = fma(quad(ls + LAMP), lamp, light); const __m128 grey = all(sum3(mul(light, _mm_castsi128_ps(_mm_setr_epi32(0x3E991687, 0x3F1645A1, 0x3DE978D4, 0)))));
    return mul(_mm_max_ps(fma(sub(light, grey), y(tone), grey), _mm_setzero_ps()), _mm_andnot_ps(all(-0.f), colour));
}
u32 packed(__m128 v) { // 11, 11 and 10 bits
    alignas(16) u32 f[4]; _mm_store_si128((__m128i*)f, _mm_cvttps_epi32(mul(_mm_min_ps(mul(v, _mm_setr_ps(0.99951171875f, 0.99951171875f, 0.9990234375f, 0)), all(0.99999994f)), all(2147483648.f))));
    return f[0] >> 21 | (f[1] >> 10 & 0x3FF800) | (f[2] & 0xFFC00000);
}
u8 whole(float v) { const long long i = _mm_cvttss_si64(_mm_set_ss(v)); return i < 0 ? 0 : i > 0xFFFFFFFFll ? 255 : (u8)i; } // as the program's conversion: nothing below 0, else the lowest byte

u32 make(u8* ls, const SpuVec* r, u8* to) { // returns its size
    u8* const from = to; const __m128 pos = vec(r[6]), normal = vec(r[7]), given = vec(r[8]); __m128 colour = given; const u32 format = ld32(ls + (spu_word0(r[3]) & kSpuLsMask & ~15u) + 8);
    _mm_storeu_si128((__m128i*)to, _mm_shuffle_epi8(_mm_castps_si128(pos), SWAP)); to += 12;
    if (format & 0x200) { st32(to, packed(vec(r[11]))); to += 4; }
    if (format & 0x20) { st32(to, packed(normal)); to += 4; }
    if (format & 0x10) {
        if (ls[LIT]) colour = lit(ls, pos, normal, colour); const __m128i b = _mm_cvttps_epi32(mul(clamp(_mm_blend_ps(colour, given, 8)), all(255)));
        const u32 four = (u32)_mm_cvtsi128_si32(_mm_shuffle_epi8(b, _mm_setr_epi8(0, 4, 8, 12, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1))); memcpy(to, &four, 4); to += 4;
    }
    if (format & 0x400) { memcpy(to, ls + (spu_word0(r[10]) & kSpuLsMask & ~15u), 4); to += 4; }
    if ((format & 7) == 1) { const __m128 at = mul(vec(r[9]), all(255)); to[0] = whole(_mm_cvtss_f32(at)); to[1] = whole(_mm_cvtss_f32(y(at))); to += 2; }
    return (u32)(to - from);
}
void put(SpuContext& c, u8* ls, const u8* from, u32 size) {
    while (size) {
        const u32 which = ld32(ls + STATE), used = ld32(ls + STATE + 4), part = std::min(size, BUFFER - used); memcpy(ls + BUFFERS + which * BUFFER + used, from, part); from += part; size -= part;
        if (used + part < BUFFER) { st32(ls + STATE + 4, used + part); continue; }
        const u32 ea = ld32(ls + STATE + 8); c.mfc = { BUFFERS + which * BUFFER, 0, ea, BUFFER, ld32(ls + STATE + 12 + which * 4) }; spu_mfc_command(c, 0x20); // it is done when this returns: no tag to wait for
        st32(ls + STATE, which ^ 1); st32(ls + STATE + 4, 0); st32(ls + STATE + 8, ea + BUFFER);
    }
}
std::atomic<u64> made, one_off, wrong;
}

bool particle_vertex(SpuContext& c, SpuThread& t) {
    if (!mode || original) return false; static bool said; if (!said) { said = true; kz_log("KZ_PARTICLE_VERTEX=%d%s", mode, check ? ", checked" : ""); }
    alignas(16) u8 v[48]; const u32 size = make(t.ls, c.r, v); if (!check) { put(c, t.ls, v, size); return true; }
    // The program's own function makes the vertex at +32 of a frame 272 bytes below its caller's, where it still is afterwards.
    const u32 at = (spu_word0(c.r[1]) - 272 + 32) & kSpuLsMask, format = ld32(t.ls + (spu_word0(c.r[3]) & kSpuLsMask & ~15u) + 8); const SpuVec back = c.r[0]; const bool is_lit = t.ls[LIT]; const u32 kind = ld32(t.ls + SHADE);
    original = true; const u32 pc = spu_call_flow(c, t.ls, c.program->fns[c.program->index[(PARTICLE_VERTEX - c.program->text_base) / 4] - 1], PARTICLE_VERTEX, spu_word0(back) & kSpuLsMask & ~3u); original = false; (void)pc; c.r[0] = back;
    int most = 0; for (u32 i = 0; i < size; i++) most = std::max(most, std::abs((int)v[i] - (int)t.ls[at + i])); const u64 n = ++made; if (most == 1) one_off++; else if (most) {
        if (static std::atomic<u32> told; ++wrong, told++ < 12) { std::string a, b; char h[4]; for (u32 i = 0; i < size; i++) { snprintf(h, sizeof h, "%02X", v[i]); a += h; snprintf(h, sizeof h, "%02X", t.ls[at + i]); b += h; } kz_log("KZ_PARTICLE_VERTEX_CHECK: format %X, lit %d, shade %u: %s, not %s", format, is_lit, kind, a.c_str(), b.c_str()); } }
    if (n % 2000000 == 0) kz_log("KZ_PARTICLE_VERTEX_CHECK: %llu vertices, %llu with a byte one off, %llu wrong", (unsigned long long)n, (unsigned long long)one_off.load(), (unsigned long long)wrong.load());
    return true;
}
