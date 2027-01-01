// The physics' lock (sync_lock.h): threads that take it natively, threads that draw a number and wait as the library and the game's own thread do, one counter that only the lock protects. Nobody is in there together, nobody is lost, and the
// words are what so many turns make them. Then how long a turn takes when other programs want the cores, each way.
#include <sync_lock.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>
#include <windows.h>
#pragma comment(lib, "synchronization.lib")
u8* g_mem; void (*line_others)(u32, u32); void kz_log(const char*, ...) {}
using Clock = std::chrono::steady_clock; static double since(Clock::time_point t) { return std::chrono::duration<double, std::micro>(Clock::now() - t).count(); }
static const u32 EA = 0x1010C; // not at the line's start
// The library's way, as the translated program does it: load the line with its version, draw a number, store if nothing came between; then look until it is served.
static bool store_if(u32 ea, u32 seen, u32 at, u32 v) { auto& w = kz::res_word(ea & ~127u); if (!kz::res_lock_if(w, seen)) return false; sync_lock::half(g_mem + at, v); kz::res_unlock(w, seen, true); return true; }
static void old_lock(u32 ea) {
    auto& w = kz::res_word(ea & ~127u); u32 mine;
    for (;;) { const u32 seen = kz::res_version(w); mine = sync_lock::half(g_mem + ea + 2); if (store_if(ea, seen, ea + 2, mine + 1)) break; }
    for (u32 n = 0, last = 0;;) { const u32 seen = kz::res_version(w); if (sync_lock::half(g_mem + ea) == mine) return; if (seen != last) n = 0, last = seen; if (++n > 64) { if (n < 1024) for (int i = 0; i < 16; i++) _mm_pause(); else { u32 v = seen;
        if ((v & kz::kResWaiters) || w.compare_exchange_strong(v, v | kz::kResWaiters)) { v |= kz::kResWaiters; WaitOnAddress(&w, &v, 4, 1); } } } }
}
static void old_unlock(u32 ea) { auto& w = kz::res_word(ea & ~127u); for (;;) { const u32 seen = kz::res_version(w), v = sync_lock::half(g_mem + ea); if (store_if(ea, seen, ea, v + 1)) return; } }

static volatile u64 inside, count; static std::atomic<u64> wrong; static std::atomic<bool> stop;
static int held = 20, between = 200;
static void work(int n) { for (int i = 0; i < n; i++) _mm_pause(); }
static void turn(bool native, std::vector<float>* took) {
    const auto t = Clock::now(); native ? (void)sync_lock::lock(EA) : old_lock(EA); if (took) took->push_back((float)since(t));
    if (inside) wrong++; inside = 1; count = count + 1; work(held); inside = 0; old_unlock(EA); work(between);
}
static void round(int native, int old, int busy, double seconds, bool say) {
    stop = false; count = inside = 0; sync_lock::half(g_mem + EA, 65000); sync_lock::half(g_mem + EA + 2, 65000); // over the end of 16 bits
    std::vector<std::thread> all, others; std::vector<std::vector<float>> took(native + old); std::vector<u64> turns(native + old);
    for (int i = 0; i < busy; i++) others.emplace_back([] { while (!stop) _mm_pause(); });
    for (int i = 0; i < native + old; i++) all.emplace_back([&, i] { while (!stop) { turn(i < native, &took[i]); turns[i]++; } });
    std::this_thread::sleep_for(std::chrono::duration<double>(seconds)); stop = true; for (auto& t : all) t.join(); for (auto& t : others) t.join();
    u64 sum = 0, least = ~0ull; for (u64 x : turns) sum += x, least = std::min(least, x); std::vector<float> w; for (auto& x : took) w.insert(w.end(), x.begin(), x.end()); std::sort(w.begin(), w.end());
    const u32 a = sync_lock::half(g_mem + EA), b = sync_lock::half(g_mem + EA + 2); const bool ok = !wrong && sum == count && a == b && a == ((65000 + sum) & 0xFFFF) && least; if (!ok) wrong++;
    printf("%d native, %d old, %d busy: %llu turns%s; the wait us: median %.1f, p99 %.1f, longest %.0f; over 1 ms %zu\n", native, old, busy, sum, ok ? "" : " WRONG", w[w.size() / 2], w[w.size() * 99 / 100], w.back(), (size_t)(w.end() - std::upper_bound(w.begin(), w.end(), 1000.f))); fflush(stdout);
}
int main(int argc, char** argv) {
    const double s = argc > 1 ? atof(argv[1]) : 1.5; g_mem = (u8*)VirtualAlloc(nullptr, 1 << 20, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    kz::res_wake = [](kz::ResWord& w) { WakeByAddressAll(&w); }; kz::res_yield = [] { SwitchToThread(); };
    const int cores = (int)std::thread::hardware_concurrency();
    round(1, 0, 0, s / 3, true); round(4, 0, 0, s, true); round(0, 4, 0, s, true); round(8, 4, 0, s, true); round(3, 1, 0, s, true); round(24, 8, 0, s, true);
    held = 250; between = 600; puts("held for some 4 us, as the physics does; four workers and the game's own thread:"); round(0, 5, 0, s, true); round(4, 1, 0, s, true);
    puts("the same with other programs on every core:"); for (int i = 0; i < 2; i++) { round(0, 5, cores, s * 2, true); round(4, 1, cores, s * 2, true); }
    printf("lock: %s\n", wrong ? "WRONG" : "passed"); return wrong != 0;
}
