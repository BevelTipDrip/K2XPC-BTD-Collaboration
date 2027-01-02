// The copy of the card's registers that the thread which reads the commands keeps (KZ_QUEUE_STAGES, gcm.cpp): a command that changes nothing goes no further. Apart from gcm.cpp so that tests/reader can put the quick way beside the plain one.
#pragma once
#include <cstdint>
#include <cstring>
#include <immintrin.h>
struct RegisterCopy {
    static constexpr uint32_t COUNT = 0x800; enum : uint32_t { SET = 1, CONSTANTS, METHOD, METHODS, METHODS_SAME }; // the items, as in gcm.cpp
    alignas(64) uint32_t value[COUNT]; uint8_t known[COUNT] = {}, plain[COUNT] = {}; // plain: 1 and 2 the copy has them (2: not handed on the first time), 3 constants, 0 anything else
    uint16_t before[COUNT + 1] = {}; bool eight = false;                 // before: how many of the registers below are ones the copy has
    void ready() { for (uint32_t k = 0; k < COUNT; k++) before[k + 1] = before[k] + (plain[k] == 1 || plain[k] == 2); }
    bool any(uint32_t k, uint32_t n) const { return before[k + n] != before[k]; }
    template <class Pipe> void one(Pipe& to, uint32_t m, uint32_t v) {
        if (m < COUNT * 4) { const uint32_t k = m >> 2; if (const uint8_t p = plain[k]; p == 1 || p == 2) { if (known[k] && value[k] == v) return; const bool first = !known[k]; known[k] = 1; value[k] = v; if (p == 1 || !first) { to.pair(SET, m, v); return; } } }
        to.item(METHOD, m, v);
    }
    // n registers from m on (or all to m), as the engine wrote them: the other way round. Only for m and the last one below COUNT * 4.
    template <class Pipe> void many(Pipe& to, uint32_t m, const uint32_t* w, uint32_t n, bool same) {
        const uint32_t k = m >> 2; const uint8_t p = plain[k];
        if (p == 3 && !same && plain[k + n - 1] == 3) { to.group = ~0ull; uint32_t* d = to.room(n + 1); d[0] = CONSTANTS << 24 | n; for (uint32_t i = 0; i < n; i++) d[1 + i] = __builtin_bswap32(w[i]); to.done(n + 1); return; }
        if (same ? p == 1 || p == 2 : any(k, n)) {                       // any of those the copy has goes through the copy
            uint32_t i = 0;
            if (eight && !same) for (; i + 8 <= n; i += 8) {             // mostly nothing is new: eight at once
                const __m256i turn = _mm256_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12), now = _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)(w + i)), turn);
                uint32_t as_was = (uint32_t)_mm256_movemask_ps(_mm256_castsi256_ps(_mm256_cmpeq_epi32(now, _mm256_loadu_si256((const __m256i*)(value + k + i))))); uint64_t have; memcpy(&have, known + k + i, 8);
                if (as_was == 0xFF && have == 0x0101010101010101ull) continue; // (known: only those the copy has ever are)
                alignas(32) uint32_t v[8]; _mm256_store_si256((__m256i*)v, now); for (uint32_t j = 0; j < 8; j++) if (!(as_was >> j & 1) || !known[k + i + j]) one(to, m + (i + j) * 4, v[j]);
            }
            for (; i < n; i++) one(to, same ? m : m + i * 4, __builtin_bswap32(w[i])); return;
        }
        to.group = ~0ull; uint32_t* d = to.room(n + 2); d[0] = (same ? METHODS_SAME : METHODS) << 24 | (n + 1); d[1] = m; memcpy(d + 2, w, n * 4); to.done(n + 2);
    }
};
