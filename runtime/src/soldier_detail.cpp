// CHARACTER DETAIL (GRAPHICS): how far from the eye soldiers keep their finer models, in per cent of the console's (issue 173). A soldier's parts exist in up to four versions, for most of them from 0, 5, 10 and 15 m on;
// LEVEL OF DETAIL does not reach them, it belongs to the program that chooses the scenery (spurs.cpp, detail_view).
//  - sub_004654A0 chooses: r3 the distances of a part's record (+44; its flags are at +7, 2: it is animated and measured by the box of the whole soldier), r4 how many, v2 the eye, v3 {scale, addend}. The version is that of
//    distance * scale + addend. Drawing, the shadows and the job that moves the vertices all take what it chose. So the scale is all there is to change, and nothing of the game's memory is.
//  - Finer models are more vertices to move, and they go to memory that is as large as on the console: 90 pieces of 256 KB, for the commands and vertices of all frames under way. With none free the engine waits until the
//    graphics card is through with a frame, and a frame that needed all 90 would wait for ever. On the beach of Corinth Sands one frame takes up to 51 at 100 %, in the yard of the flood gate about 20, 30 at 300 %. So the option
//    steps back towards the console's distances while a frame needs more than the largest of the console's own.
#include "port_settings.h"
#include "replace.h"
#include "runtime.h"
#include "services.h"
#include <kz/game_link.h>
#include <kz/ppu_context.h>
#include <algorithm>
#include <atomic>
#include <chrono>
constexpr u32 PICK = 0x4654A0, RENDERER = 0xED1340; // the renderer: +3C0 the writer of commands, with +10 how many pieces, +18 the frame each is needed for, +28 where the frame that the card has done stands
constexpr int FEW = 52, MANY = 68, WHOLE = 256;     // pieces of one frame: from FEW on the option gives way, at MANY nothing is left of it
static bool ok(u32 a) { return a >= 0x10000 && a < 0xF0000000 && !(a & 3); }
static int taken() { // by the frame that has most; as sub_000457B0 looks for a free piece: the frames are counted in the top four bits, which go round
    const u32 r = ld32(P(RENDERER)); if (!ok(r)) return 0; const u32 w = ld32(P(r + 0x3C0)); if (!ok(w)) return 0; const u32 n = ld32(P(w + 0x10)), list = ld32(P(w + 0x18)), at = ld32(P(w + 0x28)); if (n > 256 || !ok(list) || !ok(at)) return 0;
    const u32 done = ld32(P(at)); int t[16]{}; for (u32 i = 0; i < n; i++) { const u32 x = ld32(P(list + 4 * i)), behind = ((done >> 28) - (x >> 28)) & 15; t[x >> 28] += behind ? behind > 10 : x > done; } return *std::max_element(t, t + 16);
}
static std::atomic<int> share{ WHOLE }, least{ WHOLE }; // how much of what the option adds is given, of WHOLE; the least since the tests asked
static void look() { // every 2 ms at most, whichever thread comes by
    static std::atomic<s64> next{ 0 }; const s64 t = std::chrono::steady_clock::now().time_since_epoch().count() / 1000; s64 n = next; if (t < n || !next.compare_exchange_strong(n, t + 2000)) return;
    const int most = std::clamp((MANY - taken()) * WHOLE / (MANY - FEW), 0, WHOLE), now = share; static std::atomic<s64> back{ 0 }; // away at once, back slowly and only after a while, or soldiers would change their model to and fro
    if (most < now) { share = most; if (most < least) least = most; } if (most <= now) { if (now < WHOLE) back = t + 4000000; } else if (t >= back) { share = std::min(now + 4, most); back = t + 100000; }
}
static PPUFunc* pick_orig;
static void pick(PPUContext& __restrict ctx, u8* base) {
    const int percent = character_percent(); if (percent == 100 || !(ld8(base + (u32)ctx.r[3] - 0x44 + 7) & 2)) return pick_orig(ctx, base);
    look(); const float far_ = 100 + (percent - 100) * (float)share / WHOLE; const auto v = ctx.v[3].i;
    ctx.v[3].i = _mm_castps_si128(_mm_mul_ps(_mm_castsi128_ps(v), _mm_set_ps(100 / far_, 1, 1, 1))); pick_orig(ctx, base); ctx.v[3].i = v;
}
void soldier_detail_init() {
    PPUFunc* f = nullptr; for (u32 i = 0; i < kz_func_count; i++) if (kz_func_entries[i].addr == PICK) f = kz_func_entries[i].fn;
    if (f && ld32(P(PICK)) == 0xF821FD21) pick_orig = (PPUFunc*)kz::replace_function((void*)f, (void*)&pick); if (!pick_orig) kz_log("soldiers: %06X could not be replaced: CHARACTER DETAIL does nothing", PICK);
}
int soldier_share() { return least.exchange(share) * 100 / WHOLE; } // tests
