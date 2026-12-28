// The game's decals (marks of bullets and explosions; 1.29). Some 11 small jobs (wws00, Gfx.DecalUpdate, 0.1 to 0.2 ms together) work on them at the start of a frame, in the workload jm_gfx. Before the draw lists
// the main thread waits for them (sub_45AA00, called for each set of decals: its state, +256, is 1 while they run and 2 when they are done). About half of the jobs run at once; the rest was left until the particle
// update was done, as jm_particles has the higher priority on the same workers: the main thread stood still for 0.9 ms of every frame, for 0.1 ms of work.
// So while it waits here, jm_gfx goes first (spurs_first). KZ_DECALS_FIRST=0 turns this off.
#include "at_load.h"
#include "hle.h"
#include "runtime.h"
#include "gcm.h"
#include "spurs.h"
#include <atomic>

static const bool decals_first = [] { const char* e = getenv("KZ_DECALS_FIRST"); return !e || *e != '0'; }();
static PPUFunc* orig_0045AA00;
AT_LOAD(0045AA00) { // (a set of decals, ..)
    const u32 state = A32(0) + 256;
    if (decals_first && ld32(g_mem + state) == 1) {
        spurs_first(true); const u64 t0 = gcm_time_ns(); while (std::atomic_ref<u32>(*(u32*)(g_mem + state)).load(std::memory_order_acquire) == __builtin_bswap32(1) && gcm_time_ns() - t0 < 20000000) for (int i = 0; i < 8; i++) _mm_pause();
        spurs_first(false); // (longer than 20 ms: the engine's own loop goes on)
    }
    orig_0045AA00(ctx, base);
}
