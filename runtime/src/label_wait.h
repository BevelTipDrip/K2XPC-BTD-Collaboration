// The label that the engine's main thread sleeps on (label_wait.cpp). Whoever has written a label calls label_written.
#pragma once
#include <atomic>
#include "runtime.h"
inline std::atomic<u32> label_awaited{ 0 }; inline void (*label_told)(u32 ea);
inline void label_written(u32 ea) { if (label_awaited.load(std::memory_order_seq_cst) == ea) label_told(ea); }
bool label_sleep(); void label_wait(u32 ea, u32 raw); void label_pause(u32 ea);
