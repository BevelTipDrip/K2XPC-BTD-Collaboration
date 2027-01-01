// sync_lock.h: the PS3 library's lock for SPU programs (cellSyncMutex), taken natively. Four bytes of the game's memory: who is served now, and the number the next one will draw.
//
// The library draws a number and waits until it is served: first come, first served. On the console every SPU program had a processor to itself. Here a worker can lose its core to another program, and then not only the one that holds the lock
// stops everybody: one that merely waits does too, as soon as its number is up. Here a number is drawn only when it is served at once. So a waiting worker stops nobody, and the words in memory are what they were: the game's own
// thread, and programs that still do it the old way, draw numbers and wait beside us.
// Used by sync_native.cpp; tests/lock plays it against the old way.
#pragma once
#include "spu.h"
#include <immintrin.h>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace sync_lock {
inline u32 half(const u8* p) { return _byteswap_ushort(std::atomic_ref<u16>(*(u16*)p).load(std::memory_order_acquire)); }
inline void half(u8* p, u32 v) { std::atomic_ref<u16>(*(u16*)p).store(_byteswap_ushort((u16)v), std::memory_order_release); }
inline bool take(u32 ea) { // free, and now ours?
    return half(g_mem + ea) == half(g_mem + ea + 2) && line_update(ea & ~127u, [&](u8* l) { u8* const p = l + (ea & 124); const u32 n = half(p + 2); if (half(p) != n) return false; half(p + 2, n + 1); return true; });
}
// Waits for it: looks for a few microseconds, then sleeps until the line changes. Every change of the lock goes through the line's version (PUTLLC, STWCX), so whoever gives it back wakes the sleepers.
inline u32 lock(u32 ea, u32 looks = 256) { // how often it had to sleep
    auto& w = kz::res_word(ea & ~127u); u32 slept = 0;
    for (u32 n = 0;;) {
        const u32 seen = kz::res_version(w); if (take(ea)) return slept;
        if ((kz::res_load(w) ^ seen) & ~kz::kResWaiters) { _mm_pause(); n++; continue; } // changed meanwhile: look again
        if (n++ < looks) { for (int i = 0; i < 4; i++) _mm_pause(); continue; }
        u32 v = seen; if (!(v & kz::kResWaiters) && !w.compare_exchange_strong(v, v | kz::kResWaiters)) continue;
        v |= kz::kResWaiters; WaitOnAddress(&w, &v, 4, 1); slept++; n = 0;
    }
}
inline void unlock(u32 ea) { line_update(ea & ~127u, [&](u8* l) { u8* const p = l + (ea & 124); half(p, half(p) + 1); return true; }); }
}
