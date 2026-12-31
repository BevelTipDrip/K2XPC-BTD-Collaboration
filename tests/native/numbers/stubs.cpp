// What spu.cpp and shares.cpp need from the rest of the runtime.
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include "../../../runtime/src/spu.h"
#include "../../../runtime/src/gcm.h"
#include <kz/game_link.h>
#include <windows.h>
KzGameInfo kz_game{};
u8* g_mem = (u8*)VirtualAlloc(nullptr, (1ull << 32) + 0x10000, MEM_RESERVE, PAGE_NOACCESS);
u32 cpu_count() { return 16; }
u64 gcm_flips() { return 5000; }
u64 gcm_time_ns() { static const double k = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1e9 / (double)f.QuadPart; }(); LARGE_INTEGER t; QueryPerformanceCounter(&t); return (u64)((double)t.QuadPart * k); }
u64 kz_timebase() { return (u64)((double)gcm_time_ns() * .0798); }
void kz_log(const char* f, ...) { va_list v; va_start(v, f); vprintf(f, v); va_end(v); putchar('\n'); }
void kz_fatal(PPUContext*, const char* f, ...) { va_list v; va_start(v, f); printf("FATAL: "); vprintf(f, v); va_end(v); putchar('\n'); fflush(stdout); TerminateProcess(GetCurrentProcess(), 9); abort(); }
void timeline(const char*, u32, u32) {}
std::string host_place(const void*) { return "?"; } bool host_read(const void*, void*, size_t) { return false; } // runtime.cpp
