// The particle update (1.29). The main thread starts it in every frame (sub_4E0750) and later waits for it. Some 435 small jobs move the particles, and one program on one SPU (wws03) hands them out: it goes
// through the list of particle systems (some 340) and takes 1.2 of the 1.6 ms, while less than half of the workers have something to do.
// So the list is cut into n parts (KZ_PARTICLE_FEEDERS=n, 2; 1 to 5), and the engine's job is added once for each. A job reads its parameters (288 bytes; +30 the list, +34 its length)
// from the address it was added with when it starts, so each has a copy of its own. The count of what still runs (+30164 of the manager) goes up for each, as the engine does it for the one.
// What the program makes for the jobs, blocks of 464 bytes and the particles in them, goes one after the other into this update's half of a buffer of 4 MB; the systems then point there, and the next update reads it. Where the next
// goes is in a record of 32 bytes (+4 of the parameters: +0 the half of the update before, +8 this one's, +C the next place), read at the start and written back at the end. Nothing stops a program at the end of a half. So each but
// the last, which has the engine's record, gets a record and two halves of its own, as large as those the engine gives to one program for all systems. (A part of the engine's
// half is not enough: one program has been seen to use 1,052 KB, and what it writes behind its part lies over the first blocks of the next one's systems.)
#include "at_load.h"
#include "hle.h"
#include "runtime.h"
#include "spurs.h"
#include <algorithm>

static const u32 feeders = [] { const char* e = getenv("KZ_PARTICLE_FEEDERS"); return e ? (u32)std::clamp(atoi(e), 1, 5) : 2u; }();
static constexpr u32 PARAMS = 0x120, APART = 0x180, HALF = 0x200000, AREAS = 0x2C000000; // AREAS: at the top of the game's heap
static PPUFunc* orig_004DF560;
AT_LOAD(004DF560) { // adds a job: (its parameters, 48 bytes into the manager when it is the update's)
    const u32 job = A32(0), list = ld32(P(job + 0x30)), n = ld32(P(job + 0x34)), part = ((n + feeders - 1) / feeders + 31) & ~31u; // whole lines of the list, and never more parts than programs
    if (feeders < 2 || (u32)ctx.lr != 0x4E0B7C || n < 64 || n > 0x10000 || list & 15) { orig_004DF560(ctx, base); return; }
    static const u32 copies = mem_alloc_at(AREAS, (feeders - 1) * 2 * HALF) ? mem_alloc(0x10000, 0x10000) : 0; static u32 turn; // the main thread waits for all of an update before it starts the next
    if (!copies) { static bool said; if (!said) { said = true; kz_log("particle update: no memory for a second program"); } orig_004DF560(ctx, base); return; }
    const u32 count = job - 48 + 0x30164, record = ld32(P(job + 4)); u32 k = 0; turn ^= 1;
    for (u32 at = 0; at < n; at += part, k++) {
        const bool last = at + part >= n; const u32 own = copies + k * APART, area = AREAS + k * 2 * HALF; memcpy(P(own), P(job), PARAMS); st32(P(own + 0x30), list + at * 4); st32(P(own + 0x34), last ? n - at : part);
        if (!last) { u8* const r = P(own + PARAMS); st32(P(own + 4), own + PARAMS); memcpy(r, P(record), 32); st32(r, area + (turn ^ 1) * HALF); st32(r + 8, area + turn * HALF); st32(r + 12, area + turn * HALF); }
        if (!last) line_update(count & ~127u, [&](u8* l) { st32(l + (count & 127), ld32(l + (count & 127)) + 1); return true; }); // before the job can end
        PPUContext c = ctx; c.r[1] -= 0x200; c.r[3] = own; orig_004DF560(c, base);
    }
}
