// The particle update (1.29). The main thread starts it in every frame (sub_4E0750) and later waits for it. Some 435 small jobs move the particles, and one program on one SPU (wws03) hands them out: it
// takes 1.2 of the 1.6 ms, while less than half of the workers have something to do. That program takes its part of the list of particle systems with an atomic counter, up to 256 at a time, as
// several of them at once would have to; the engine starts one.
// KZ_PARTICLE_FEEDERS=n (an experiment, off unless set; 2 to 6): it starts n. The count of what still runs (+30164 of the manager) goes up for each, as it does for the first.
#include "hle.h"
#include "runtime.h"
#include "spurs.h"
#include <algorithm>

static const int feeders = [] { const char* e = getenv("KZ_PARTICLE_FEEDERS"); return e ? std::clamp(atoi(e), 1, 6) : 1; }();
PPU_FUNC(orig_004DF560);
PPU_FUNC(sub_004DF560) { // adds a job: (its description, 48 bytes into the manager when it is the update's)
    if (feeders > 1 && (u32)ctx.lr == 0x4E0B7C) {
        static bool said; if (!said) { said = true; kz_log("KZ_PARTICLE_FEEDERS=%d", feeders); }
        const u32 count = A32(0) - 48 + 0x30164;
        for (int i = 1; i < feeders; i++) {
            line_update(count & ~127u, [&](u8* l) { st32(l + (count & 127), ld32(l + (count & 127)) + 1); return true; });
            PPUContext c = ctx; c.r[1] -= 0x200; orig_004DF560(c, base);
        }
    }
    orig_004DF560(ctx, base);
}
