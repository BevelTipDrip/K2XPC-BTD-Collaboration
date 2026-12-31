// How the work of a frame is spread over the threads and cores (threads.cpp).
#pragma once
#include "runtime.h"
#include "diag.h"
void threads_flip(float ms);                                           // the queue thread, once per frame: how long it took
// Cycles that the engine's main thread and the queue thread spend waiting: what is left of a frame is their own work.
extern std::atomic<u64> wait_main, wait_queue;
struct WaitClock { std::atomic<u64>* to; u64 t0; explicit WaitClock(std::atomic<u64>* w) : to(KZ_WATCHES ? w : nullptr), t0(to ? __rdtsc() : 0) {} ~WaitClock() { if (to) to->store(to->load(std::memory_order_relaxed) + (__rdtsc() - t0), std::memory_order_relaxed); } };
