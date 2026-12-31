// How long the calling thread stood without a processor, whether it had asked to wait or not. For the log only.
#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "gcm.h"
#ifdef _WIN32
inline u64 thread_out() { ULONG64 ran = 0; QueryThreadCycleTime(GetCurrentThread(), &ran); return __rdtsc() - ran; } // in cycles since the start: of use is what it grows by
#else
inline u64 thread_out() { return 0; }
#endif
inline double cycles_us() { static const u64 c0 = __rdtsc(), t0 = gcm_time_ns(); const u64 t = gcm_time_ns() - t0; return t > 100000000 ? (double)(__rdtsc() - c0) / (double)t * 1e3 : 4e3; } // how many make a microsecond
