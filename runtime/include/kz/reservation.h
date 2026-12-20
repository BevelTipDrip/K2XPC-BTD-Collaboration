// Load-and-reserve / store-conditional shared by PPU threads (4 and 8 bytes) and SPUs (128-byte lines). See docs/SPURS.md.
//
// Every 128-byte guest line hashes to a 32-bit version word: bit 0 = a conditional store is in progress, bit 1 = somebody
// sleeps on the line, the rest counts successful conditional stores. A conditional store succeeds only if the version is the
// one seen when the reservation was taken AND memory still holds the value seen then. The version catches every change made
// by another conditional store, including A-B-A; the comparison catches plain stores. Two lines that share a word can make a
// conditional store fail for no reason, which both architectures allow.
#pragma once
#include "base.h"
#if defined(KZ_RUNTIME)
#include <atomic>
#endif

namespace kz {

// A version word. The runtime uses it as std::atomic; the game module, built without a C++ library, as a plain word. Both
// change it only through the atomic built-ins below (the same instructions std::atomic uses).
#if defined(KZ_RUNTIME)
using ResWord = std::atomic<uint32_t>;
#else
struct ResWord { uint32_t v; };
#endif
static_assert(sizeof(ResWord) == 4);

constexpr uint32_t kResBits = 16, kResLocked = 1, kResWaiters = 2, kResStep = 4;
// One table for the runtime and the game module: the runtime owns it and hands it over in kz_game_link (game_link.h)
#if defined(KZ_RUNTIME)
inline ResWord res_storage[1u << kResBits];
inline ResWord* res_table = res_storage;
#else
inline ResWord* res_table = nullptr;
#endif
inline void (*res_wake)(ResWord&) = nullptr; // set by the runtime before anything can sleep
inline void (*res_yield)() = nullptr;        // gives up the time slice; same

__forceinline uint32_t* res_raw(ResWord& w) { return reinterpret_cast<uint32_t*>(&w); }
__forceinline uint32_t res_load(ResWord& w) { return __atomic_load_n(res_raw(w), __ATOMIC_ACQUIRE); }
__forceinline void res_store(ResWord& w, uint32_t v) { __atomic_store_n(res_raw(w), v, __ATOMIC_RELEASE); }

inline ResWord& res_word(uint32_t ea) { return res_table[((ea >> 7) * 0x9E3779B1u) >> (32 - kResBits)]; }

__declspec(noinline) inline uint32_t res_version_slow(ResWord& w) {
    for (uint32_t n = 0;; n++) {
        uint32_t v = res_load(w);
        if (!(v & kResLocked)) return v;
        if (n > 200 && res_yield) res_yield(); else _mm_pause();  // the holder may have lost its time slice
    }
}
// Current version, never while a store is in progress.
__forceinline uint32_t res_version(ResWord& w) {
    uint32_t v = res_load(w);
    return v & kResLocked ? res_version_slow(w) : v;
}
// Takes the line if its version is still v. Sleepers coming or going do not count as a change.
__forceinline bool res_lock_if(ResWord& w, uint32_t& v) {
    uint32_t cur = v;
    while (!__atomic_compare_exchange_n(res_raw(w), &cur, cur | kResLocked, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) if ((cur ^ v) & ~kResWaiters) return false;
    v = cur; return true;
}
__forceinline void res_unlock(ResWord& w, uint32_t v, bool changed) {
    if (!changed) { res_store(w, v); return; }
    res_store(w, (v + kResStep) & ~kResWaiters);
    if (v & kResWaiters) [[unlikely]] res_wake(w);
}
// Unconditional access for native code and PUTLLUC.
inline uint32_t res_lock(ResWord& w) { for (;;) { uint32_t v = res_version(w); if (res_lock_if(w, v)) return v; } }

} // namespace kz
