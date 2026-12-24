// The particle update (1.29). The main thread starts it in every frame (sub_4E0750) and later waits for it. Some 435 small jobs move the particles, and one program on one SPU (wws03) hands them out: it goes
// through the list of particle systems (some 340) and takes 1.2 of the 1.6 ms, while less than half of the workers have something to do.
// KZ_PARTICLE_FEEDERS=n (an experiment, off unless set; 2 to 6): the list is cut into n parts, and the engine's job is added once for each. A job reads its parameters (288 bytes; +30 the list, +34 its length)
// from the address it was added with when it starts, so each has a copy of its own. The count of what still runs (+30164 of the manager) goes up for each, as the engine does it for the one.
// What the program makes for the jobs, blocks of 464 bytes, goes one after the other into this frame's half of a buffer of 4 MB. Where the next goes is in a record of 32 bytes (+4 of the parameters: +0 the half of
// the frame before, +8 this frame's, +C the next place), read at the start and written back at the end. So each gets a record of its own too, and a part of the half to begin in. The last one has the engine's record.
// Nothing stops a program at the end of its part. In the frames seen one fills a sixth to a third of it; should it have filled more than half, the engine's single program does the next 200 frames.
#include "hle.h"
#include "runtime.h"
#include "spurs.h"
#include <algorithm>

static const u32 feeders = [] { const char* e = getenv("KZ_PARTICLE_FEEDERS"); return e ? (u32)std::clamp(atoi(e), 1, 6) : 1u; }();
static constexpr u32 PARAMS = 0x120, APART = 0x180, HALF = 0x200000;
PPU_FUNC(orig_004DF560);
PPU_FUNC(sub_004DF560) { // adds a job: (its parameters, 48 bytes into the manager when it is the update's)
    const u32 job = A32(0), list = ld32(P(job + 0x30)), n = ld32(P(job + 0x34)), part = (n / feeders + 31) & ~31u; // whole lines of the list
    static u32 alone, began[6], had; // frames to do with one program; where each began in the last frame, and what each had
    if (alone && (u32)ctx.lr == 0x4E0B7C) { alone--; had = 0; orig_004DF560(ctx, base); return; }
    if (feeders < 2 || (u32)ctx.lr != 0x4E0B7C || n < 64 || n > 0x10000 || list & 15) { orig_004DF560(ctx, base); return; }
    static const u32 copies = mem_alloc(0x10000, 0x10000); if (!copies) { orig_004DF560(ctx, base); return; } // the main thread waits for all of an update before it starts the next
    if (had) for (u32 i = 0; i + 1 < feeders; i++) if (const u32 used = began[i] ? ld32(P(copies + i * APART + PARAMS + 12)) - began[i] : 0; used > had / 2) {
        static u32 times; if (times++ < 5) kz_log("KZ_PARTICLE_FEEDERS: a program has filled %u KB of its %u: one program for the next frames", used >> 10, had >> 10);
        alone = 200; had = 0; orig_004DF560(ctx, base); return; }
    static bool said; if (!said) { said = true; kz_log("KZ_PARTICLE_FEEDERS=%u: a list of %u in parts of %u", feeders, n, part); }
    const u32 count = job - 48 + 0x30164, record = ld32(P(job + 4)), room = HALF / ((n + part - 1) / part) & ~0xFFFu, begin = ld32(P(record + 12)); u32 k = 0; memset(began, 0, sizeof began); had = room;
    for (u32 at = 0; at < n; at += part, k++) {
        const bool last = at + part >= n; const u32 own = copies + k * APART; memcpy(P(own), P(job), PARAMS); st32(P(own + 0x30), list + at * 4); st32(P(own + 0x34), last ? n - at : part);
        if (!last) { st32(P(own + 4), own + PARAMS); memcpy(P(own + PARAMS), P(record), 32); st32(P(own + PARAMS + 12), began[k] = begin + k * room); } else st32(P(record + 12), begin + k * room);
        if (!last) line_update(count & ~127u, [&](u8* l) { st32(l + (count & 127), ld32(l + (count & 127)) + 1); return true; }); // before the job can end
        PPUContext c = ctx; c.r[1] -= 0x200; c.r[3] = own; orig_004DF560(c, base);
    }
}
