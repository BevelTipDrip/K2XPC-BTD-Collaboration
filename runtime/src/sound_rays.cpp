// The rays that decide what muffles a sound.
#include "at_load.h"
#include "hle.h"
#include "runtime.h"
#include "gcm.h"
#include <algorithm>

// For every sound the game casts rays through the level, from the ear to the sound and from both to the open, to know what muffles it: some 145
// rays in the second level, 40 us each. Four SPU tasks (elf04) take 1.4 ms each to answer, 5.5 of the 37 ms that all SPU work of a frame takes. Three steps, once per drawn frame each:
//   sub_652B30 at the end of a frame lists the ways that each sound can take, all without an answer, and asks the rays along them;
//   sub_653988 at the start of the next one waits for the answers, writes them into that list and moves the values of the whole towards them;
//   sub_9E3780 then goes through the list and opens, closes or ends the ways.
// Here all three happen 30 times a second, as on the console, and none of them in between (KZ_SOUND_RAYS=ms: another time; 0: in every frame). The first and the second get the time of all frames since the last.
// All rays of the game go through one queue: sub_507B60 waits for those under way and gives out their answers, sub_507FA8 sends what has gathered since, but only when the last answers have been given out. Others ask as well, and
// they rely on the sounds, who do both in every frame: something that hovers looks whether its ray to the ground has an answer, and stops its dust and its sound when it has none. Without the two calls it began anew 25 times a
// second (800 finished effects in two minutes). So they stay, also when the sounds ask nothing.
static constexpr u32 ASKED = 116; // of their object: the list that was asked for; 0: nothing
static const u64 rays_apart = [] { const char* e = getenv("KZ_SOUND_RAYS"); return (u64)(e ? std::clamp(atoi(e), 0, 200) : 33) * 1000000; }();
static struct { u64 last; double listing, taking; bool left_out; } sound_rays; // (main thread)
CALLED(00507B60); CALLED(00507FA8); static PPUFunc* orig_00652B30; static PPUFunc* orig_00653988; static PPUFunc* orig_009E3780;
AT_LOAD(00652B30) { // (their object, the ear, where it looks; the time since the last frame, in seconds)
    auto& r = sound_rays; if (!rays_apart) return orig_00652B30(ctx, base);
    const u64 now = gcm_time_ns();
    r.listing += ctx.f[1].d; if ((r.left_out = now - r.last < rays_apart)) { st32(g_mem + A32(0) + ASKED, 0); PPUContext c = ctx; c.r[1] -= 0x200; sub_00507B60(c, base); c = ctx; c.r[1] -= 0x200; c.r[3] = 0; sub_00507FA8(c, base); return; }
    r.last = now; ctx.f[1].d = std::min(r.listing, .25); r.listing = 0; orig_00652B30(ctx, base);
}
AT_LOAD(00653988) { // (their object; the time since the last frame)
    auto& r = sound_rays; if (rays_apart) { r.taking += ctx.f[1].d; if (r.left_out) { PPUContext c = ctx; c.r[1] -= 0x200; sub_00507B60(c, base); return; } ctx.f[1].d = std::min(r.taking, .25); r.taking = 0; }
    orig_00653988(ctx, base);
}
AT_LOAD(009E3780) { if (rays_apart && sound_rays.left_out) return; orig_009E3780(ctx, base); } // (the ways of the sounds)
