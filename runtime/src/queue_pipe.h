// One thread writes items, one reads them, in the same order (gcm.cpp, KZ_QUEUE_STAGES). An item is a word, its type << 24 | the number of words after it, and those words, side by side in memory.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>
#include <immintrin.h>

struct QueuePipe {
    static constexpr uint32_t WORDS = 1u << 20, SKIP = 0;                 // SKIP: nothing more before the end of the ring
    static constexpr uint32_t MOST = 1u << 14;                            // words of one item
    alignas(64) std::atomic<uint64_t> head{ 0 };                          // published by the writer
    alignas(64) std::atomic<uint64_t> tail{ 0 };                          // read to here
    alignas(64) std::atomic<bool> waiting{ false };                       // the writer has nothing to write for now: the reader may finish what it has open
    // the writer's own
    alignas(64) uint64_t at = 0, shown = 0, free_to = WORDS, group = ~0ull; // group: an item that may still grow
    // the reader's own
    alignas(64) uint64_t from = 0, seen = 0;
    alignas(64) uint32_t ring[WORDS];

    // ---- writer
    void publish() { group = ~0ull; if (shown != at) { shown = at; head.store(at, std::memory_order_release); } }
    uint32_t* room(uint32_t n) {                                          // for n words side by side, header included
        const uint32_t i = (uint32_t)(at & (WORDS - 1)); const uint64_t skip = i + n > WORDS ? WORDS - i : 0;
        if (at + skip + n > free_to) wait_for(at + skip + n - WORDS);
        if (skip) { ring[i] = SKIP << 24; at += skip; group = ~0ull; }
        return ring + (at & (WORDS - 1));
    }
    void wait_for(uint64_t pos) {                                         // until the reader has read everything before pos
        if (tail.load(std::memory_order_acquire) < pos) { publish(); waiting.store(true, std::memory_order_release); for (uint32_t k = 0; tail.load(std::memory_order_acquire) < pos; k++) { if (k < looks) _mm_pause(); else nap(); } waiting.store(false, std::memory_order_release); }
        free_to = tail.load(std::memory_order_acquire) + WORDS;
    }
    void done(uint32_t n) { at += n; if (at - shown >= 256) publish(); }
    void item(uint32_t type, const uint32_t* w, uint32_t n) { group = ~0ull; uint32_t* p = room(n + 1); p[0] = type << 24 | n; for (uint32_t k = 0; k < n; k++) p[1 + k] = w[k]; done(n + 1); }
    void item(uint32_t type, uint32_t a) { item(type, &a, 1); }
    void item(uint32_t type, uint32_t a, uint32_t b) { const uint32_t w[2] = { a, b }; item(type, w, 2); }
    // Pairs that go into one item as long as nothing else comes between
    void pair(uint32_t type, uint32_t a, uint32_t b) {
        if (group != ~0ull) { const uint32_t h = (uint32_t)(group & (WORDS - 1)), n = (uint32_t)(at - group); if (h + n + 2 <= WORDS && n + 2 <= MOST && at + 2 <= free_to) { uint32_t* p = ring + h; p[n] = a; p[n + 1] = b; p[0] = type << 24 | (n + 1); at += 2; if (at - shown >= 256) publish(); return; } }
        uint32_t* p = room(3); group = at; p[0] = type << 24 | 2; p[1] = a; p[2] = b; at += 3;
    }
    bool drained() const { return tail.load(std::memory_order_acquire) == at; }
    void (*nap)() = [] { _mm_pause(); }; uint32_t looks = 20000;         // so often before the first nap

    // ---- reader
    bool any() { if (from != seen) return true; seen = head.load(std::memory_order_acquire); return from != seen; }
    template <class F> void read(F f) {                                   // all that is there: f(type, words, number)
        uint64_t told = from;
        while (from != seen) {
            const uint32_t i = (uint32_t)(from & (WORDS - 1)), h = ring[i], type = h >> 24, n = h & 0xFFFFFF;
            if (type == SKIP) { from += WORDS - i; continue; }
            f(type, ring + i + 1, n); from += n + 1;
            if (from - told >= 1024 || type >= 0x80) { told = from; tail.store(from, std::memory_order_release); } // types from 80 on: somebody may wait for this one
        }
        tail.store(from, std::memory_order_release);
    }
};
