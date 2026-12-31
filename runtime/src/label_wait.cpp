// THE MAIN THREAD SLEEPS UNTIL THE CARD IS DONE (after build 162). The engine begins a frame when the graphics card has finished an earlier one: sub_00047A30 looks at a label (the frame's number, at [FE11BC]+8) every 30 us. That was 1 to 3.4 ms
// of every frame, right while geometry runs and all 16 processors are wanted, and each of the 30 to 100 looks gave the processor away. In a fight it came back late: 47 pauses of 0.3 to 1.1 ms in 67 frames, and in 5 of 46
// waits the label had been there for 0.17 to 0.71 ms before the main thread saw it. So it sleeps on the label itself now, and whoever writes that wakes it. It has the highest priority while it sleeps, so that it need not queue
// for a processor when it wakes, and its usual one from then on. KZ_LABEL_SLEEP=0: looks every 30 us, as before.
#include "gcm.h"
#include "label_wait.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdlib>
bool label_sleep() { static const bool on = [] { const char* e = getenv("KZ_LABEL_SLEEP"); return !e || *e != '0'; }(); return on; }
void label_wait(u32 ea, u32 raw) { // until it is no longer raw (as it stands in memory), 2 ms at most; only one thread may wait at a time, the main thread
    label_told = [](u32 a) { WakeByAddressAll(g_mem + a); }; const HANDLE me = GetCurrentThread();
    SetThreadPriority(me, THREAD_PRIORITY_HIGHEST); label_awaited.store(ea, std::memory_order_seq_cst); // the writer stores the label first and then looks here; WaitOnAddress compares once more after this
    WaitOnAddress(g_mem + ea, &raw, 4, 2); label_awaited.store(0, std::memory_order_relaxed); SetThreadPriority(me, THREAD_PRIORITY_NORMAL);
}
void label_pause(u32 ea) { // in place of the pause between two looks of sub_00047A30: the first time it lets the engine look again, for the label may have come since its last look
    static u32 at = 0, seen = 0; const u32 raw = std::atomic_ref<u32>(*(u32*)(g_mem + ea)).load(std::memory_order_seq_cst); if (ea != at || raw != seen) { at = ea; seen = raw; return; } label_wait(ea, raw);
}
