// The visible surfaces' plane tests written for the PC (Portals, runtime/include/kz/spu_native.h) against the program's own instructions in their exact form, on random planes and boxes: ordinary ones, zeros of both signs, denormals, numbers near and
// beyond the host's range. clang++ -std=c++20 -O2 -march=x86-64-v3 [-mavx512bw -mavx512vl -mavx512vbmi -mavx512bitalg -DKZ_ZEN4_SPU] -ffp-contract=off -frounding-math -fdenormal-fp-math=preserve-sign -fms-extensions -I runtime/include portals.cpp && ./a.out
#include "kz/spu_ops.h"
#include "kz/spu_native.h"
#include <cstdio>
#include <cstring>
#include <random>
using namespace kz; using namespace kz::spu; using kz::native::Portals;
namespace kz { [[noreturn]] void spu_fatal(SpuContext&, uint32_t, const char* s) { puts(s); exit(1); } }
alignas(64) static uint8_t ls[0x40000 + 256];
static std::mt19937 rnd(1);
static uint32_t num() { const uint32_t r = rnd(); switch (rnd() % 24) { case 0: return 0; case 1: return 0x80000000; case 2: return r & 0x807fffff; case 3: return r; case 4: return (r & 0x80000000) | 0x3f800000; case 5: return (r & 0x80ffffff) | 0x00000000 | (r % 40) << 23; case 6: return (r & 0x807fffff) | (170 + r % 25) << 23; default: return (r & 0x807fff00) | (120 + r % 18) << 23; } }
static void put(uint32_t a, uint32_t v) { v = __builtin_bswap32(v); memcpy(ls + a, &v, 4); }
static bool lt(uint32_t plane, uint32_t lo, uint32_t hi) { // the program's own test, with the exact forms; lo, hi: quadwords
    const V n = ld(ls, plane), a = ld(ls, lo), b = ld(ls, hi), z = _mm_setzero_si128(), m = fcgt(z, n), s = selb(b, a, m), p = fm(n, s), y = shufb(p, p, K(0x4050607, 0x8090a0b, 0xc0d0e0f, 0x10111213)), t = shufb(p, p, K(0x8090a0b, 0xc0d0e0f, 0x10111213, 0x14151617)), w = rotqbyi(n, 12), w4 = shufb(w, w, K(0x10203, 0x10203, 0x10203, 0x10203));
    const V x = fa(fa(p, y), t), x4 = shufb(x, x, K(0x10203, 0x10203, 0x10203, 0x10203)); return w0(fcgt(z, fa(x4, w4))) != 0; }
int main() {
    _mm_setcsr(kSpuMxcsr); static Portals::Set set; long used = 0, odd = 0, bad = 0, refused = 0;
    for (int round = 0; round < 40000; round++) {
        const uint32_t m = 1 + rnd() % 64, T = 0x3f570, D = 0x3f020, Z = 0x11080; const bool mild = rnd() % 3; put(D + 8, m); put(D + 12, T); put(D + 16, 0); put(D + 20, Z); put(D + 24, 0x10e00);
        for (uint32_t k = 0; k < m; k++) { const uint32_t p = 0x18000 + k * 160; put(T + 4 * k, p); for (int i = 0; i < 24; i++) { uint32_t v = num(); while (mild && (v >> 23 & 255) >= 189) v = num(); put(p + 16 + 4 * i, v); } put(p + 112, 6); put(p + 128, k); put(p + 136, 0); }
        const uint32_t I = 0x20000; for (int i = 0; i < 8; i++) put(I + 4 * i, num());
        set.n = set.refused = 0; Portals z{ ls, 0x3e8d0, D, I, 0, 1, 0, set }; z.box(); if (z.odd) { odd++; continue; }
        const bool l = set.learn(z); if (!l) refused++; uint64_t r = l ? set.reached(z) : 0;
        for (uint32_t k = 0; k < m; k++) { const uint32_t p = 0x18000 + k * 160 + 16; bool far = false, near = false; for (int q = 0; q < 6; q++) { far |= lt(p + 16 * q, I, I + 16); near |= lt(p + 16 * q, I + 16, I); }
            z.odd = 0; const uint32_t s = z.side(p, 6); const bool so = z.odd; z.odd = 0; const bool o = z.outside(p, 6), oo = z.odd; z.odd = 0; const bool w = z.within(p, 6), wo = z.odd; used++;
            if (!so && s != (far ? 0u : near ? 1u : 2u)) bad++; if (!oo && o != far) bad++; if (!wo && w != !near) bad++; if (l && (r >> k & 1) != !far) bad++; }
    }
    printf("%ld volumes compared, %ld boxes beyond the range, %ld sets left to the program, %ld differences\n", used, odd, refused, bad); return bad != 0;
}
