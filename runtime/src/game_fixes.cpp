// Faults of the game itself that the console never showed, mended here.
#include "runtime.h"
#include <atomic>

// ---- animation jobs that work with the skeleton of the figure before (v1.29; The Cruiser's Landing Bay above 30 frames a second, docs/STATUS.md 19 December 2026)
// The engine sends animation work to the SPUs as command lists (EDGE animation, job wws24, run by the WWS job manager). sub_006C9C70 queues a list's job
// and tells the job manager what to load for it: the job's code, and into buffer set 2 the 0x30 bytes of [list+70] followed by the skeleton [list+74], by
// way of a two-entry transfer list that it puts at list+80. It asks for that input to be kept (sub_007A84E0 with r8 = 2): the job manager then loads
// nothing if the job before on that SPU asked for the same address and size. But the address it compares is that of the transfer list, list+80, not what
// the list names. And the engine builds the list of a single figure in one fixed buffer per thread (sub_00640118: 0x01007DD0 + 0x7400 * thread), so the
// figures a thread works through one after the other all have their transfer list at the same address.
// Whenever one SPU ran the jobs of two such figures in a row, the second worked with the skeleton of the first. With the same skeleton, or one of as many
// joints, nothing or a wrong pose for a frame came of it. After the one figure of 102 joints in that cut scene, a figure of 91 had 102 joints and matrices
// written into its pose: the rest landed on whatever the heap had put behind, and the game stopped somewhere else a little later. Found with a page
// that cannot be written behind every pose and a record of each SPU's transfers (KZ_FREE_TRACE, tools/debug): the job before had loaded 35A91490 (0x1B00
// bytes), the job that stopped had loaded no skeleton, its list named 300CF080 (0x1890).
// Here that one input is not kept (r8 = 0, as the engine itself asks for the same kind of input in sub_00528E58), so every animation job loads the
// skeleton its list names: 6 KB more per job. KZ_ANIM_SKELETON=0: as the engine has it.
PPU_FUNC(orig_007A84E0); PPU_FUNC(sub_007A84E0);
static const bool skeleton_fix = [] { const char* e = getenv("KZ_ANIM_SKELETON"); return !e || *e != '0'; }();
static bool plain(u32 a) { return ((a >= 0x10000 && a < 0x01200000) || (a >= 0x20000000 && a < 0x2FFFFF00)) && !(a & 15); } // the image and main memory
PPU_FUNC(sub_007A84E0) { // (commands, buffer set, buffer, transfer list, its size, 2 = keep for the next job / 1 / 0, tag): "use buffer, filled by a transfer list"
    if ((u32)ctx.lr == 0x6C9E30 && (u32)ctx.r[7] == 0x10 && plain((u32)ctx.r[6])) { // from sub_006C9C70: the skeleton of an animation list
        // How often it mattered: lists whose transfer list is where the one before in that buffer was, with another skeleton.
        static std::atomic<u32> lists{ 0 }, other{ 0 }; struct Last { std::atomic<u32> at{ 0 }, skeleton{ 0 }; }; static Last last[16];
        const u32 at = (u32)ctx.r[6], skeleton = ld32(g_mem + at + 12), n = ++lists; Last* l = nullptr;
        for (Last& x : last) if (x.at.load(std::memory_order_relaxed) == at) { l = &x; break; }
        if (!l) { static std::atomic<u32> next{ 0 }; l = &last[next++ & 15]; l->at = at; l->skeleton = 0; }
        if (const u32 was = l->skeleton.exchange(skeleton); was && was != skeleton) other++;
        if (n == 1) kz_log(skeleton_fix ? "animation jobs: each loads the skeleton its list names" : "animation jobs: skeletons are kept from job to job, as the engine has it (KZ_ANIM_SKELETON=0)");
        if (n == 20000) kz_log("animation jobs: %u of %u lists had another skeleton than the list before at the same address", other.load(), n);
        if (skeleton_fix) ctx.r[8] &= ~2ull;
    }
    orig_007A84E0(ctx, base);
}
