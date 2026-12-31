// The main thread's sleep on a label (runtime/src/label_wait.cpp) with the engine's own way of asking: 40,000 frames, the label written at any moment, while other threads take every processor. run.sh builds and starts it for Windows.
#include "../../../runtime/src/gcm.h"
#include "../../../runtime/src/label_wait.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <random>
#include <thread>
#include <vector>
u8* g_mem; static std::atomic<u64> written_at{ 0 };
static u64 now() { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return (u64)(t.QuadPart * 1e9 / f.QuadPart); }
int main(int argc, char** argv) {
    const u32 N = argc > 1 ? atoi(argv[1]) : 40000; const int others = argc > 2 ? atoi(argv[2]) : 0; g_mem = (u8*)VirtualAlloc(nullptr, 1 << 16, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); const u32 ea = 0x48; std::atomic<bool> stop{ false }; std::atomic<u32> frame{ 0 };
    auto look = [&] { return __builtin_bswap32(std::atomic_ref<u32>(*(u32*)(g_mem + ea)).load()); };
    std::vector<std::thread> busy; for (int i = 0; i < others; i++) busy.emplace_back([&] { volatile u64 x = 0; while (!stop) x = x + 1; });
    std::thread card([&] { std::mt19937 r(7); for (u32 f = 1; f <= N; f++) { while (frame.load() < f) SwitchToThread(); const u64 until = now() + r() % 60000; while (now() < until) _mm_pause(); written_at = now(); std::atomic_ref<u32>(*(u32*)(g_mem + ea)).store(__builtin_bswap32(f), std::memory_order_seq_cst); label_written(ea); } });
    std::vector<double> late; u32 slept = 0, asleep_past = 0; const u64 t0 = now();
    for (u32 f = 1; f <= N; f++) { frame = f; u32 k = 0; while ((s32)(look() - f) < 0) { label_pause(ea); k++; } const double us = (now() - written_at.load()) / 1e3; late.push_back(us); slept += k > 1; asleep_past += us > 1500; if (look() != f) { printf("wrong label\n"); return 1; } }
    stop = true; card.join(); for (auto& t : busy) t.join(); std::sort(late.begin(), late.end());
    printf("%u frames in %.1f s, slept in %u; late by %.1f us (median), %.1f (99%%), %.1f at most; woken only by the clock: %u; priority afterwards %d, awaited %X\n", N, (now() - t0) / 1e9, slept, late[N / 2], late[N * 99 / 100], late.back(), asleep_past, GetThreadPriority(GetCurrentThread()), label_awaited.load()); return asleep_past > N / 1000;
}
