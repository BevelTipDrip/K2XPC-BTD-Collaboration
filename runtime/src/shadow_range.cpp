// SHADOW DISTANCE (GRAPHICS): how far from the eye the sun's own shadows reach, in per cent of what the level says. They are drawn every frame into up to four maps ("steps", "cascades"), each for a longer stretch than the one
// before: most levels use three, to 8, 20 and 60 m. Soldiers, vehicles and loose things have a shadow only there; beyond it buildings and scenery keep the shadows of the level's own light. What a player sees of it is the border
// between two steps, where a shadow turns coarser and softer, a few metres away.
//  - The sun is an object of the engine (SunLight): +104 how many steps, +110 where each ends, metres. The PPU and the SPU programs that draw the maps and the light all read them from there, every frame.
//  - Longer: every step ends that much farther away, so the borders move out with the end (issue 160: at first only the end moved, and nobody saw a difference). A map then covers more ground with the same texels; gpu/pipeline.cpp
//    (sun_blur) keeps its blur as narrow on the ground as before, and SHADOW QUALITY AUTO takes larger maps (gpu/state.cpp, wanted_options). Shorter: only the last step ends earlier, and those that would begin behind the end are
//    not drawn; the near ones stay, or their borders would come closer.
//  - The level's own values are kept beside the changed ones. If the object holds neither (the level changed it, or another sun stands at that address), what it holds is the level's.
#include "port_settings.h"
#include "replace.h"
#include "runtime.h"
#include "services.h"
#include <kz/game_link.h>
#include <kz/ppu_context.h>
#include <algorithm>
#include <bit>
#include <mutex>
constexpr u32 LIGHTS = 0x5104A0, SUN = 0xFB211C; constexpr u32 STEPS = 0x104, ENDS = 0x110; // the renderer sorts the lights it is going to use; what a SunLight begins with
static bool ok(u32 a) { return a >= 0x10000 && a < 0xE0000000 && !(a & 3); }
struct Reach { u32 n; float end[4]; bool operator==(const Reach&) const = default; };
static Reach read(u32 sun) { Reach r; r.n = ld32(P(sun + STEPS)); for (int i = 0; i < 4; i++) r.end[i] = std::bit_cast<float>(ld32(P(sun + ENDS + i * 4))); return r; }
static void write(u32 sun, const Reach& r) { for (int i = 0; i < 4; i++) st32(P(sun + ENDS + i * 4), std::bit_cast<u32>(r.end[i])); st32(P(sun + STEPS), r.n); }
static Reach stretched(Reach r, int percent) {
    if (percent == 100 || r.n < 1 || r.n > 4 || !(r.end[r.n - 1] > 0 && r.end[r.n - 1] < 1e5f)) return r; const float end = r.end[r.n - 1] * percent / 100;
    if (percent > 100) { for (u32 i = 0; i < r.n; i++) r.end[i] = r.end[i] * percent / 100; return r; }
    while (r.n > 1 && r.end[r.n - 2] >= end * .999f) r.n--;
    r.end[r.n - 1] = end; return r;
}
static std::mutex m; static struct { u32 sun; Reach level, ours; } seen[16];
static void reach(u32 sun, int percent) {
    std::lock_guard g(m); static int next; const Reach now = read(sun); auto* s = std::find_if(seen, seen + 16, [&](auto& x) { return x.sun == sun; });
    if (s == seen + 16) { if (percent == 100) return; s = &seen[next++ & 15]; *s = { sun, now, now }; } else if (now != s->ours) s->level = s->ours = now;
    const Reach want = stretched(s->level, percent); if (want == now) return; write(sun, want); s->ours = want;
    kz_log("shadows: the sun's reach %.1f m in %u steps, the first to %.1f m (the level's own: %.1f m in %u, %.1f m)", want.end[want.n - 1], want.n, want.end[0], s->level.end[s->level.n - 1], s->level.n, s->level.end[0]);
}
static PPUFunc* lights_orig;
static void lights(PPUContext& __restrict ctx, u8* base) { // r3: +10 how many kinds of lights, +14 the kinds {+4 which, +8 how many, +C the lights}
    const int percent = shadow_percent(); static bool changed; // at 100 % nothing is looked at once every sun has the level's values again
    if (percent != 100 || changed) if (const u32 all = (u32)ctx.r[3]; ok(all)) {
        const u32 n = ld32(P(all + 16)), kinds = ld32(P(all + 20)); if (ok(kinds)) for (u32 k = 0; k < n && k < 64; k++) { const u32 kind = kinds + k * 20, count = ld32(P(kind + 8)), list = ld32(P(kind + 12)); if (!ok(list)) continue;
            for (u32 i = 0; i < count && i < 4096; i++) { const u32 l = ld32(P(list + i * 4)); if (!ok(l) || ld32(P(l)) != SUN) { if (!i) break; continue; } reach(l, percent); } }
        std::lock_guard g(m); changed = percent != 100; for (auto& s : seen) changed |= s.ours != s.level; // (a sun out of sight gets its own back when it is seen again; its memory is not looked at here, the level may be gone)
    }
    lights_orig(ctx, base);
}
void shadow_range_init() {
    PPUFunc* f = nullptr; for (u32 i = 0; i < kz_func_count; i++) if (kz_func_entries[i].addr == LIGHTS) f = kz_func_entries[i].fn;
    if (f && ld32(P(LIGHTS)) == 0xF821FE71) lights_orig = (PPUFunc*)kz::replace_function((void*)f, (void*)&lights); if (!lights_orig) kz_log("shadows: %06X could not be replaced: SHADOW DISTANCE does nothing", LIGHTS);
}
