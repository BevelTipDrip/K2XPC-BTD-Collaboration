// How the work of a frame is spread over the threads and cores: with 12 processors or more the queue thread has a core to itself (room.cpp), and two idle job workers and one idle task worker stay awake for a
// moment (spurs.cpp, kick). With fewer the SPUs need every thread there is. With KZ_SPEED_LOG, every 600 frames: which of the two threads that a frame rate depends on is the longer way round, and what the others did.
#include "beside.h"
#include "shares.h"
#include "threads.h"
#include "gcm.h"
#include "room.h"
#include "cpus.h"
#include <algorithm>
std::atomic<u64> wait_main{ 0 }, wait_queue{ 0 };
namespace rsx { extern std::atomic<u64> stat_recorder_cycles; }
extern std::atomic<u32> hot_workers[]; extern std::atomic<u64> spurs_kicks, spurs_wakes; // spurs.cpp
void spu_polls_log(), jobs_log(), anim_log(), help_log(), number_log();
void threads_flip(float ms) {
    if (static bool done; !done) {
        done = true;
#ifdef _WIN32
        if (cpu_count() >= 12) hot_workers[0] = 2, hot_workers[1] = 1; // queue_core: room.cpp knows whether there are cores enough
#endif
    }
    if (!KZ_WATCHES) return;
    struct Cycles { u64 all, main, queue, record; }; const auto now = [] { return Cycles{ __rdtsc(), wait_main.load(std::memory_order_relaxed), wait_queue.load(std::memory_order_relaxed), rsx::stat_recorder_cycles.load(std::memory_order_relaxed) }; };
    static Cycles last = now(); static double all; static u32 n; all += ms; if (++n < 600) return;
    const Cycles c = now(); const double k = all / n / std::max<double>(1, (double)(c.all - last.all)); static u64 k0, w0; const u64 k1 = spurs_kicks, w1 = spurs_wakes; kz_log("spurs: %.0f calls for workers a frame, %.0f threads woken", (double)(k1 - k0) / n, (double)(w1 - w0) / n); k0 = k1; w0 = w1;
    kz_log("frame: %.2f ms; the engine's main thread works %.2f ms and waits %.2f, the queue thread works %.2f ms and waits %.2f, the recorder works %.2f", all / n, ((c.all - last.all) - (double)(c.main - last.main)) * k, (c.main - last.main) * k, ((c.all - last.all) - (double)(c.queue - last.queue)) * k, (c.queue - last.queue) * k, (c.record - last.record) * k);
    spu_polls_log(); jobs_log(); second_log(); share_log(); anim_log(); number_log(); help_log(); last = c; all = 0; n = 0;
}
