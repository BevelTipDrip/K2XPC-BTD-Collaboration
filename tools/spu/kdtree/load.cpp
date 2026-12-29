#include <immintrin.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>
int main() { const unsigned F = 0x16b80, M = 0x37580; char* src = (char*)_aligned_malloc(F, 4096), * ls = (char*)_aligned_malloc(0x40000, 4096); memset(src, 1, F); memset(ls, 1, 0x40000);
  for (int mode = 0; mode < 3; mode++) for (int part = 0; part < 2; part++) { unsigned long long best = ~0ull, sum = 0; for (int k = 0; k < 300; k++) { if (mode) { for (unsigned i = 0; i < F; i += 64) _mm_clflush(src + i); if (mode == 2) for (unsigned i = 0; i < 0x40000; i += 64) _mm_clflush(ls + i); _mm_mfence(); } const auto t = __rdtsc(); if (!part) { memcpy(ls + 0x3000, src, F); memset(ls + 0x3000 + F, 0, M - F); } else { memcpy(ls + 0x3000, src, F); memset(ls + 0x3000 + F, 0, 0x1c580 - 0x3000 - F); } const auto d = __rdtsc() - t; best = std::min(best, d); sum += d; } printf("%s, %s: %.1f us, mean %.1f\n", mode == 0 ? "all in the cache" : mode == 1 ? "image not in the cache" : "nothing in the cache", part ? "without the free room" : "as now", best / 4.2e3, sum / 300 / 4.2e3); } }
