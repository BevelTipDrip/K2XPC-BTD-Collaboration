// The light at a place, without a job of its own: probes_native.cpp.
#pragma once
#include "native.h"

namespace probes {
extern const u32 how; // KZ_PROBES_NATIVE. 0: as the programs do it; 1: the jobs of wws05 are done natively; 2: and a native program that wants light at a place works it out itself, instead of making a job of it
// For one run of such a program: what it reads must not go away meanwhile. The engine waits until no job for light is left before it frees the points (0050F668), so whoever uses this counts itself as one (the counter at +78 of a job)
// while it does. The turning is set once a frame, before any list is begun (0050FF98), and nobody waits there: the lists of the frame before have to be done, with jobs as without.
// The numbers must be handled as on the SPU (kSpuMxcsr).
struct Here {
    // job: the B0 bytes that wws05 would get. Its result is written to where the job says. The gate and the counters are left alone, as nobody has raised them for it; Job::wrote is for the caller.
    // false: a kind of job that is not known here, and nothing has been written: make a job of it.
    bool light(const u8* job);
private:
    const void* turning = nullptr; u32 last = 0; alignas(16) u8 asked[0x90]; alignas(32) u8 result[0x100]; // the last one, as many objects are drawn more than once in a row
};
inline u32 place(const u8* job) { return ld32((u8*)job + 0x90) & ~1u; }             // where its result goes
inline u32 size(const u8* job) { return ld32((u8*)job + 0x90) & 1 ? 0x90 : 0x100; } // and how long that is
}
