// The particle update (1.29). The main thread starts it in every frame (sub_4E0750) and later waits for it. Some 435 small jobs move the particles, and one program on one SPU (wws03) hands them out: it goes
// through the list of particle systems (some 340) and takes 1.2 of the 1.6 ms, while less than half of the workers have something to do.
// KZ_PARTICLE_FEEDERS=n (an experiment, off unless set; 2 to 6): the list is cut into n parts, and the engine's job is added once for each. Its parameters, which adding copies, have the list at +30 and its length
// at +34. The count of what still runs (+30164 of the manager) goes up for each, as the engine does it for the one.
#include "hle.h"
#include "runtime.h"
#include "spurs.h"
#include <algorithm>

static const u32 feeders = [] { const char* e = getenv("KZ_PARTICLE_FEEDERS"); return e ? (u32)std::clamp(atoi(e), 1, 6) : 1u; }();
PPU_FUNC(orig_004DF560);
PPU_FUNC(sub_004DF560) { // adds a job: (its parameters, 48 bytes into the manager when it is the update's)
    const u32 job = A32(0), list = ld32(P(job + 0x30)), n = ld32(P(job + 0x34)), part = (n / feeders + 31) & ~31u; // whole lines of the list
    if (feeders < 2 || (u32)ctx.lr != 0x4E0B7C || n < 64 || n > 0x10000 || list & 15) { orig_004DF560(ctx, base); return; }
    static bool said; if (!said) { said = true; kz_log("KZ_PARTICLE_FEEDERS=%u: a list of %u in parts of %u", feeders, n, part); }
    const u32 count = job - 48 + 0x30164;
    for (u32 at = 0; at < n; at += part) {
        const bool last = at + part >= n; if (!last) line_update(count & ~127u, [&](u8* l) { st32(l + (count & 127), ld32(l + (count & 127)) + 1); return true; }); // before the job can end
        st32(P(job + 0x30), list + at * 4); st32(P(job + 0x34), last ? n - at : part); PPUContext c = ctx; c.r[1] -= 0x200; orig_004DF560(c, base);
    }
    st32(P(job + 0x30), list); st32(P(job + 0x34), n);
}
