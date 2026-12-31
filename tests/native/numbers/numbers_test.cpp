// The physics' lock with numbers (spu.cpp, Number), with the runtime's own code: six threads do what the tasks do (draw a number, wait, work for 3 us, give the lock back, now and then with an event for the engine), one does what the
// engine's thread does (try, and try again), and some more only want processors. Checked: nobody is ever in there with another one, no event is lost or comes while its sender has the lock. Shown: how long a step of 60 turns takes.
// run.sh builds it for Windows and starts it (wine does): with KZ_NUMBERS=0, as before, and without.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>
#include "../../../runtime/src/spu.h"
#include "../../../runtime/src/shares.h"
#include "../../../runtime/src/gcm.h"
#include <windows.h>
#include <timeapi.h>
using namespace kz;
constexpr u32 LINE = 0x22F4BB00, LOCK = LINE + 0x60; static std::atomic<u32> inside{ 0 }, wrong{ 0 }, sent{ 0 }, came{ 0 }, early{ 0 }; static thread_local bool have; static HANDLE bell;
static u32 atomic_op(SpuThread& t, u32 op) { t.c.mfc.lsa = 0x3F700; t.c.mfc.eah = 0; t.c.mfc.eal = LINE; t.c.mfc.size = 128; t.c.mfc.tag = 0; spu_mfc_command(t.c, op); return spu_rdch(t.c, 27); }
static u32 word(SpuThread& t) { return ld32(t.ls + 0x3F700 + (LOCK & 127)); }
static void lock(SpuThread& t) {
    u32 mine; do { atomic_op(t, 0xD0); const u32 w = word(t); mine = w & 0xFFFF; st32(t.ls + 0x3F700 + (LOCK & 127), (w & 0xFFFF0000) | ((w + 1) & 0xFFFF)); } while (atomic_op(t, 0xB4));
    do atomic_op(t, 0xD0); while (word(t) >> 16 != mine); atomic_op(t, 0xB4);
}
static void unlock(SpuThread& t) { do { atomic_op(t, 0xD0); st32(t.ls + 0x3F700 + (LOCK & 127), word(t) + 0x10000); } while (atomic_op(t, 0xB4)); }
static u32 event(SpuThread& t, u32, u32, u32 d1) { if (have && t.numbers && t.holds) early++; came += d1; SetEvent(bell); return 0; }
static void work(u64 ns) { for (const u64 t = gcm_time_ns(); gcm_time_ns() - t < ns;) _mm_pause(); }
int main(int argc, char** argv) {
    const int others = argc > 1 ? atoi(argv[1]) : 3, steps = argc > 2 ? atoi(argv[2]) : 400; timeBeginPeriod(1); bell = CreateEventW(nullptr, FALSE, FALSE, nullptr); setvbuf(stdout, nullptr, _IONBF, 0);
    VirtualAlloc(g_mem + (LINE & ~0xFFFFu), 0x20000, MEM_COMMIT, PAGE_READWRITE); number_seen(LOCK, NumberSeen::EXISTS); number_seen(LOCK, NumberSeen::GIVEN);
    std::atomic<int> step{ 0 }, done{ 0 }; std::atomic<bool> over{ false }; std::vector<std::thread> all; std::vector<u64> took;
    for (int i = 0; i < 6; i++) all.emplace_back([&, i] {
        SpuThread& t = *spu_new("elf00"); spu_bind(&t); for (int k = 1; k <= steps; k++) {
            while (step.load() < k) Sleep(0);
            spu_reset(t); t.name = "elf00"; t.event = event; t.numbers = true; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
            for (int n = 0; n < 10; n++) {
                lock(t); have = true; if (inside.fetch_add(1)) wrong++; work(3000);
                if (n % 5 == 0) { sent++; spu_wrch(t.c, 28, 1); spu_wrch(t.c, 30, 0x11000011); if (spu_rdch(t.c, 29)) wrong++; }
                inside--; have = false; unlock(t); work(4000);
            }
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL); done++;
        }
    });
    std::thread engine([&] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); auto& w = *(std::atomic<u32>*)(g_mem + LOCK); while (!over) { WaitForSingleObject(bell, 5); for (;;) { u32 cur = w.load(); const u32 v = _byteswap_ulong(cur); if (over) return;
        if (v >> 16 == (v & 0xFFFF) && guest_cas32(LOCK, cur, _byteswap_ulong((v & 0xFFFF0000) | ((v + 1) & 0xFFFF)))) break; work(1000); }
        number_seen(LOCK, NumberSeen::TAKEN); if (inside.fetch_add(1)) wrong++; work(2000); inside--; number_seen(LOCK, NumberSeen::GIVEN); u32 cur = w.load(); while (!guest_cas32(LOCK, cur, _byteswap_ulong(_byteswap_ulong(cur) + 0x10000))) {} } });
    std::vector<std::thread> load; for (int i = 0; i < others; i++) load.emplace_back([&] { while (!over) { work(300000); Sleep(1); } });
    for (int k = 1; k <= steps; k++) { done = 0; const u64 t = gcm_time_ns(); step = k; while (done.load() < 6) Sleep(0); took.push_back(gcm_time_ns() - t); Sleep(1); }
    over = true; for (auto& t : all) t.join(); engine.join(); for (auto& t : load) t.join(); std::sort(took.begin(), took.end()); double sum = 0; int slow = 0; for (u64 t : took) sum += t / 1e6, slow += t > 4000000;
    number_log(); printf("%d steps: %.2f ms on average, median %.2f, 95%% %.2f, longest %.2f; %d over 4 ms; together in there %u times; events: %u sent, %u came, %u too early\n", steps, sum / steps, took[steps / 2] / 1e6, took[steps * 95 / 100] / 1e6, took.back() / 1e6, slow, wrong.load(), sent.load(), came.load(), early.load());
    return wrong || sent != came || early || word(*spu_new("x")) ? 1 : 0;
}
