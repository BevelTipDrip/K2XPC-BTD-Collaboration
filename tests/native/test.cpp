// spu_native.h against the translated functions, with made-up skeletons and vertices: how far apart the results are, and how long each takes. Needs generated/spu/wws23_00.cpp (from the player's EBOOT).
//   clang++ -std=c++20 -O2 -fms-extensions -march=native -frounding-math -ffp-contract=off -Iruntime/include -I<generated/spu> tests/native/test.cpp <generated/spu>/wws23_*.cpp
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "kz/spu_ops.h"
#include "kz/spu_native.h"
#include "wws23.h"
using namespace kz;
namespace kz {
uint32_t spu_rdch(SpuContext&, uint32_t) { return 0; } uint32_t spu_rchcnt(SpuContext&, uint32_t) { return 0; } void spu_wrch(SpuContext&, uint32_t, uint32_t) {} void spu_mfc_command(SpuContext&, uint32_t) {} void spu_lines_written(uint32_t, uint32_t) {}
uint32_t spu_stop(SpuContext&, uint32_t, uint32_t, uint32_t n) { return n; } uint32_t spu_halt(SpuContext&, uint32_t) { return kSpuExit; } uint32_t spu_extern_branch(SpuContext&, uint32_t) { return kSpuExit; } uint32_t spu_interrupts_enabled(SpuContext&, uint32_t n) { return n; }
void spu_fatal(const SpuContext&, uint32_t pc, const char* w) { printf("fatal %x %s\n", pc, w); exit(1); }
}
static std::mt19937 g(5); static float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(g); }
static void put(uint8_t* p, float f) { uint32_t w; memcpy(&w, &f, 4); w = __builtin_bswap32(w); memcpy(p, &w, 4); } static float get(const uint8_t* p) { uint32_t w; memcpy(&w, p, 4); w = __builtin_bswap32(w); float f; memcpy(&f, &w, 4); return f; }
static uint32_t word(const uint8_t* p) { uint32_t w; memcpy(&w, p, 4); return __builtin_bswap32(w); }
static constexpr uint32_t POS = 0x6100, DIR = 0x7100, IN = 0x8106, NOW = 0x10000, OLD = 0x18000, OUT = 0x30000;
static void scene(uint8_t* ls, uint32_t n, int k) {
    for (uint32_t i = 0; i < 0x40000; i += 4) { uint32_t v = g(); memcpy(ls + i, &v, 4); }
    for (int b = 0; b < 256; b++) { float a[3] = { rnd(-3, 3), rnd(-3, 3), rnd(-3, 3) }; const float sx = sinf(a[0]), cx = cosf(a[0]), sy = sinf(a[1]), cy = cosf(a[1]), sz = sinf(a[2]), cz = cosf(a[2]); const float r[3][3] = { { cy * cz, cy * sz, -sy }, { sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy }, { cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy } };
        const float far = k % 3 == 0 ? 2000.f : 3.f; for (int c = 0; c < 4; c++) for (int w = 0; w < 4; w++) { const float v = w == 3 ? (c == 3) : c == 3 ? rnd(-far, far) : r[c][w]; put(ls + NOW + b * 64 + c * 16 + w * 4, v); put(ls + OLD + b * 64 + c * 16 + w * 4, k % 4 == 1 ? v : w == 3 ? v : c == 3 ? v + rnd(-.05f, .05f) : v + rnd(-.01f, .01f)); } }
    for (uint32_t i = 0; i < n; i++) { for (int w = 0; w < 3; w++) { put(ls + POS + i * 16 + w * 4, rnd(-1.5f, 1.5f)); put(ls + DIR + i * 16 + w * 4, rnd(-1, 1)); } uint8_t* s = ls + IN + i * 20; const int a = g() % 256, b = g() % (256 - a); s[0] = (uint8_t)a; s[1] = (uint8_t)b; if (g() % 5 == 0) s[0] = 255, s[1] = 0; }
}
int main() {
    auto mem = [] { return (uint8_t*)aligned_alloc(128, kSpuLsSize); }; uint8_t* a = mem(), * b = mem(), * start = mem(); static SpuContext x, y; _mm_setcsr(kSpuMxcsr);
    double worst_pos = 0, tn = 0, ts = 0; int worst16 = 0, worst11 = 0, worst10 = 0; uint64_t verts = 0, refused = 0, moved_when_still = 0, odd = 0;
    for (int k = 0; k < 3000; k++) {
        const uint32_t n = k % 10 ? 1 + g() % 256 : 256; scene(start, n, k); auto regs = [&](SpuContext& c, uint8_t* ls) { spu_context_init(c, ls, nullptr); const uint32_t v[10] = { 0x4e80, 0, 0, OUT, POS, DIR, IN - 6, NOW, OLD, n }; for (int r = 0; r < 10; r++) c.r[r] = _mm_set1_epi32((int)v[r]); };
        memcpy(a, start, kSpuLsSize); memcpy(b, start, kSpuLsSize); regs(x, a); regs(y, b);
        auto t0 = std::chrono::steady_clock::now(); for (int q = 0; q < 8; q++) { regs(x, a);
#ifdef HOOKED
            gen_wws23::f_054c0_steps(x, a, 0x54c0);
#else
            gen_wws23::f_054c0(x, a, 0x54c0);
#endif
        } auto t1 = std::chrono::steady_clock::now(); bool ok = true; for (int q = 0; q < 8; q++) { regs(y, b); ok &= native::skin3(y, b); } auto t2 = std::chrono::steady_clock::now();
        ts += std::chrono::duration<double, std::nano>(t1 - t0).count() / 8; tn += std::chrono::duration<double, std::nano>(t2 - t1).count() / 8; verts += n; refused += !ok;
        for (uint32_t i = 0; i < n; i++) { const uint8_t* p = a + OUT + i * 32, * q = b + OUT + i * 32; float big = k % 3 == 0 ? 2000.f : 3.f; for (int w = 0; w < 3; w++) big = fmaxf(big, fabsf(get(p + w * 4)));
            for (int w = 0; w < 3; w++) worst_pos = fmax(worst_pos, fabs(get(p + w * 4) - get(q + w * 4)) / big);
            for (int h = 0; h < 6; h++) { const int u = (int16_t)(word(p + 12 + (h / 2) * 4) >> (h & 1 ? 0 : 16)), v = (int16_t)(word(q + 12 + (h / 2) * 4) >> (h & 1 ? 0 : 16)); if (h < 3 && k % 3 == 0) { if (k % 4 == 1) moved_when_still += v != 0; continue; } if (abs(u - v) > worst16) worst16 = abs(u - v); if (h < 3 && k % 4 == 1) moved_when_still += v != 0; }
            for (int w = 6; w < 8; w++) { auto part = [&](uint32_t t, int sh, int bits) { return (int)(t >> sh << (32 - bits)) >> (32 - bits); }; const uint32_t u = word(p + w * 4), v = word(q + w * 4); worst11 = std::max({ worst11, abs(part(u, 0, 11) - part(v, 0, 11)), abs(part(u, 11, 11) - part(v, 11, 11)) }); worst10 = std::max(worst10, abs(part(u, 22, 10) - part(v, 22, 10))); } }
        memset(a + OUT, 0, n * 32); memset(b + OUT, 0, n * 32); odd += memcmp(a, b, kSpuLsSize) != 0;
    }
    printf("%llu vertices: position at most %.2g of its size apart, 16-bit parts at most %d of 32768, directions %d of 1024 and %d of 512; moved though still %llu, refused %llu, wrote elsewhere %llu\n", (unsigned long long)verts, worst_pos, worst16, worst11, worst10, (unsigned long long)moved_when_still, (unsigned long long)refused, (unsigned long long)odd);
    printf("a vertex: %.1f ns translated, %.1f ns native, %.1f times as fast\n", ts / verts, tn / verts, ts / tn); return worst_pos > 1e-6 || worst11 > 1 || worst10 > 1 || worst16 > 4 || moved_when_still || odd || refused;
}
