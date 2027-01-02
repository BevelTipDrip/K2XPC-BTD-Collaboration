// The game's logic tick (15 a second, 1.29), spread over the frames until the next one. The scheduler (sub_002578D0, once a frame) works through a tick in pieces: the tick itself when its time has come
// (sub_00253FB8), a second part of the logic one frame later (the byte +288 says that it is still to do), and two physics steps of 1/30 s, one a frame (the word +336 counts those done). At the console's 30 frames
// a second these come 33 and 67 ms after the tick; at 240 all four fall into 8 ms, some 6 ms of extra work in three frames in a row, and the frames after them have nothing extra at all.
// The engine does not mind when a piece comes later: before the next tick it does what is still missing, in the same order.
// KZ_TICK_SPREAD=ms (an experiment, off unless set; 16 puts the pieces a quarter of a tick apart): the second part waits until that long after the tick, the physics steps until two and three times that long.
// By the clock, not by the game's time, so that a piece also comes when the game's time stands still. Counted from the start of the tick's frame to the start of this one, and half a frame early is early enough: at 60 frames a second there
// are just three between two ticks, one for each piece, and one that comes a little too soon must not cost a piece its place. And never so long that the frames left do not suffice: what is still missing when the next tick is due is done
// in the same frame as that (it was in nearly every tick at 60: Steam Deck, 896 of 900).
#include "hle.h"
#include "runtime.h"
#include "gcm.h"
#include "audit.h"
#include "minds.h"
#include "replace.h"
#include "spurs.h"
#include <kz/game_link.h>
#include <algorithm>
#include <bit>
#include <vector>

static const u64 gap = [] { const char* e = getenv("KZ_TICK_SPREAD"); const int ms = e ? atoi(e) : 0; return ms > 0 ? u64(std::min(ms, 20)) * 1000000 : 0; }();
enum : u32 { TIME = 176, TICK = 292, NEXT = 296, LOGIC = 288, STEPS = 336 }; // of the scheduler's object: the game's time (us), the last tick's and the next one's (s), and the two above
constexpr u32 SNAPSHOT = 0xF24A48; // Havok's picture of the world that ray queries search (a pointer): a physics step throws it away and makes the next one, so a new world has none until its first step
static struct { u32 game; bool frame, logic, steps; u8 logic_was; u32 steps_were, last; u64 tick, began, length, piece; u32 ticks, caught_up; } s; // (the main thread's) began: this frame; length: of a frame, by the last eight or so; piece: the frame in which soldiers were last done

static void show_again() { // what was held back is there for the engine again
    if (s.logic) st8(g_mem + s.game + LOGIC, s.logic_was);
    if (s.steps) st32(g_mem + s.game + STEPS, s.steps_were);
    s.logic = s.steps = false;
}
static void look(u32 game) { // was there a tick since the last look?
    const u32 tick = ld32(g_mem + game + TICK); if (tick == s.last) return show_again();
    if (s.logic || s.steps) kz_log("KZ_TICK_SPREAD: a tick came while parts of the one before were held back"); // (never: the comparison below is the scheduler's own)
    s.logic = s.steps = false; s.last = tick; s.tick = s.began;
    if (!s.ticks++) kz_log("KZ_TICK_SPREAD: the parts of a logic tick %.0f ms apart", gap / 1e6);
    if (s.ticks % 900 == 0) kz_log("KZ_TICK_SPREAD: %u ticks, %u of them after catching up", s.ticks, s.caught_up);
}
PPU_FUNC(orig_00255028);
PPU_FUNC(sub_00255028) { // (the scheduler's object): called right before the scheduler looks at the tick, once for each time round its loop
    const u32 game = A32(0); const bool mine = gap && s.frame && ctx.lr == 0x257D00;
    orig_00255028(ctx, base);
    if (!mine) return;
    look(game); s.game = game; u8* o = g_mem + game;
    const u8 logic = ld8(o + LOGIC); const u32 done = ld32(o + STEPS);
    const float now = float(double(s64(ld64(o + TIME)))) * 1e-6f, next = std::bit_cast<float>(ld32(o + NEXT)); // (as the scheduler works it out)
    // The second part is for the most the minds of the AI soldiers, and those can be spread over frames (minds.cpp). Then it starts in the first frame after the tick, and the physics steps wait until all soldiers are done: the engine's own order.
    // How many frames there are: those until the next tick, but for two, one for each step. Under three as before (60 frames a second and less): all in one.
    const bool due = !(now < next), apart = minds_apart(); const int frames = due || !apart ? 1 : int((next - now) * 1e9f / float(std::max<u64>(s.length, 1)) + .25f) - (kz_mind_start ? 1 : 2); kz_mind_frames = 1; // (later: the first step may come in the frame of the last soldiers, behind them)
    if (minds_left() && s.piece != s.began) { s.piece = s.began; minds_go(ctx, base, frames); }
    if (due) { if (logic || done < 2) s.caught_up++; return; } // the next tick is due: the scheduler does all that is missing, then the tick
    if (!ld32(g_mem + SNAPSHOT)) return; // a world's first step is never held back: the queries of its first tick would find no snapshot (a crash in sub_00509148)
    const u64 since = s.began - s.tick + s.length / 2; const s64 left = s64((next - now) * 1e9f); const auto waits = [&](u32 piece) { return (since < gap * (piece + 1) || (piece && s.piece == s.began)) && left > s64(s.length * 9 / 8 * (3 - piece)); };
    if (apart) kz_mind_frames = frames; const bool starts = logic && !(apart ? (s.began == s.tick && frames > 1) || (since < kz_mind_start && left > s64(s.length * 9 / 8 * 3)) : waits(0)); if (starts && apart) s.piece = s.began;
    if (logic && !starts) { s.logic = true; s.logic_was = logic; st8(o + LOGIC, 0); }
    if (done < 2 && (minds_left() || (apart && logic && (!starts || frames > 1)) || waits(1 + done))) { s.steps = true; s.steps_were = done; st32(o + STEPS, 2); }
}
// The game's clocks. The scheduler has two (at +160 and +224: one stops with the game), and once a frame each goes on by the time since it was last asked (sub_0066D468: +8 that time in us, +16 its own time, +24 the
// step, +32 how fast it runs). When frames are shown at an even pace, that step has to be as even, or what moves does so unevenly on an even picture. So the clock goes on by the pace, and by a tenth of what it
// is further behind the real time than half a frame, or less. Never ahead of it: after a hitch frames come in quick succession, and the next step would go backwards (found by dodoflump, reading the code).
PPU_FUNC(orig_0066D468);
PPU_FUNC(sub_0066D468) {
    const u32 lr = (u32)ctx.lr, clock = A32(0); const s64 pace = kz_pace_us.load(std::memory_order_relaxed); if (!pace || !(lr == 0x257AA0 || lr == 0x257AA8 || lr == 0x257B2C || lr == 0x257B34)) return orig_0066D468(ctx, base);
    u8* const c = g_mem + clock; const u64 last = ld64(c + 8), time = ld64(c + 16); orig_0066D468(ctx, base);
    const s64 real = (s64)(ld64(c + 8) - last), step = (s64)ld64(c + 24); if (ld8(c + 56) || ld8(c + 57) || real <= 0 || real > pace * 4 || step <= 0) return; // stopped, a fixed step, or a hitch: as it is
    const s64 even = std::min(real, pace + (real - pace * 3 / 2) / 10), scaled = step * even / real; if (even <= 0) return; st64(c + 8, last + even); st64(c + 24, scaled); st64(c + 16, time + scaled);
}
PPU_FUNC(orig_002578D0);
PPU_FUNC(sub_002578D0) { // the scheduler; from the main loop (it is also called from elsewhere, and left alone there)
    if (ctx.lr == 0x25D6A4) kz_frame_no++; if (kz_step_note && ctx.lr == 0x25D6A4) kz_step_note(ld64(g_mem + A32(0) + TIME));
    if (!gap || ctx.lr != 0x25D6A4) return orig_002578D0(ctx, base);
    const u64 t = gcm_time_ns(); s.length = s64(s.length) + (s64(std::clamp<u64>(t - s.began, 1000000, 50000000)) - s64(s.length)) / 8; s.began = t;
    const u32 game = A32(0); s.frame = true; orig_002578D0(ctx, base); s.frame = false; kz_mind_frames = 1; look(game);
}

// The tick itself. It updates every object of the game in a piece of work of its own, five of them in turns (fiber.cpp): one that needs an animation starts the job (wws24, workload jm_anim; some 25 a tick) and
// lets the next one go on until its job has reported. 1.5 to 1.8 ms at the checkpoint of Corinth Sands.
PPU_FUNC(orig_00253FB8);
PPU_FUNC(sub_00253FB8) { if (minds_left()) minds_go(ctx, base, 1); minds_tick(); const audit::Span span(audit::TICK); orig_00253FB8(ctx, base); }

// The engine empties a job list once all its jobs are done. It finds out by reading how far each worker has come, again and again, with no system call: a wait that a sampler takes for work (kb, main-thread-waits).
PPU_FUNC(orig_000622C0);
PPU_FUNC(sub_000622C0) { // (which list: 4 jm_gfx, 5 jm_particles, 6 jm_havok)
    const u32 list = A32(0); const bool first = physics_first && list == 4; if (!audit::on && !first) return orig_000622C0(ctx, base);
    if (first) spurs_first(true); const u64 t0 = gcm_time_ns(); orig_000622C0(ctx, base); if (first) spurs_first(false); // KZ_PHYSICS_FIRST: the graphics jobs before the particles', while somebody waits for them
    if (const u64 t = gcm_time_ns(); audit::on && t - t0 > 15000) audit::put(audit::MAIN_WAIT, t0, t, 0x622C0, list);
}

// KZ_SOUND_RAYS=ms (an experiment, off unless set; 33: a frame of the console). For every sound the game casts rays through the level, from the ear to the sound and from both to the open, to know what muffles it: some 145
// rays in the second level, 40 us each. Four SPU tasks (elf04) take 1.4 ms each to answer, 5.5 of the 37 ms that all SPU work of a frame takes. Three steps, once per drawn frame each:
//   sub_652B30 at the end of a frame lists the ways that each sound can take, all without an answer, and asks the rays along them;
//   sub_653988 at the start of the next one waits for the answers, writes them into that list and moves the values of the whole towards them;
//   sub_9E3780 then goes through the list and opens, closes or ends the ways.
// With this all three happen when so much time has passed since the last time, and none of them in between. The first and the second get the time of all frames since the last.
// And at once when there is a new sound (KZ_SOUND_RAYS_NEW=0: not). The engine asks for it at the end of the frame in which it begins and has the answer at the start of the next, so it is never heard without one. If it has to wait, it is
// heard as if nothing stood between it and the ear: each distant impact of a bullet began as a small loud pop, 25 in 37 s standing still (2027-01-02, heard by the user; in the releases 0.1.0 to 0.2.0).
// All rays of the game go through one queue: sub_507B60 waits for those under way and gives out their answers, sub_507FA8 sends what has gathered since, but only when the last answers have been given out. Others ask as well, and
// they rely on the sounds, who do both in every frame: something that hovers looks whether its ray to the ground has an answer, and stops its dust and its sound when it has none. Without the two calls it began anew 25 times a
// second (2026-12-26: 800 finished effects in two minutes). So they stay, also when the sounds ask nothing.
static constexpr u32 ASKED = 116; // of their object: the list that was asked for; 0: nothing
static const u64 rays_apart = [] { const char* e = getenv("KZ_SOUND_RAYS"); return e ? (u64)std::clamp(atoi(e), 0, 200) * 1000000 : 0; }();
static const bool new_at_once = [] { const char* e = getenv("KZ_SOUND_RAYS_NEW"); return !e || *e != '0'; }();
static struct { u64 last; double listing, taking; bool left_out; std::vector<u32> known, now; u32 due, for_new, left; } sound_rays; // (main thread) known: the sounds of the last frame
static std::atomic<bool> sound_begun; static PPUFunc* begin_sound;
static PPU_FUNC(begins) { begin_sound(ctx, base); sound_begun.store(true, std::memory_order_relaxed); } // sub_0064D0F8. The list below is not enough: a new sound may lie where another has just ended, and then it looks as before
static bool new_sound(u32 object) { // in the list of sounds: +44 how many, +48 where, of the object that theirs is a part of (at +444)
    auto& r = sound_rays; const u32 n = std::min(ld32(P(object - 444 + 44)), 1024u), list = ld32(P(object - 444 + 48)); r.now.clear(); for (u32 i = 0; i < n && list; i++) r.now.push_back(ld32(P(list + i * 4)));
    std::sort(r.now.begin(), r.now.end()); const bool listed = !std::includes(r.known.begin(), r.known.end(), r.now.begin(), r.now.end()); r.known.swap(r.now); return sound_begun.exchange(false, std::memory_order_relaxed) || listed;
}
void sound_rays_start() {
    if (!rays_apart || !new_at_once) return; for (u32 i = 0; i < kz_func_count; i++) if (kz_func_entries[i].addr == 0x64D0F8) begin_sound = (PPUFunc*)kz::replace_function((void*)kz_func_entries[i].fn, (void*)&begins);
    if (!begin_sound) kz_log("KZ_SOUND_RAYS: the beginning of a sound could not be hooked; new ones are found by their list alone");
}
PPU_FUNC(sub_00507B60); PPU_FUNC(sub_00507FA8); PPU_FUNC(orig_00652B30); PPU_FUNC(orig_00653988); PPU_FUNC(orig_009E3780);
PPU_FUNC(sub_00652B30) { // (their object, the ear, where it looks; the time since the last frame, in seconds)
    auto& r = sound_rays; if (!rays_apart) return orig_00652B30(ctx, base);
    const u64 now = gcm_time_ns(); if (static bool said; !said) { said = true; kz_log("KZ_SOUND_RAYS: the rays for the sounds every %llu ms", (unsigned long long)(rays_apart / 1000000)); }
    const bool due = now - r.last >= rays_apart, fresh = new_at_once && new_sound(A32(0)); r.listing += ctx.f[1].d; r.left_out = !due && !fresh; (r.left_out ? r.left : due ? r.due : r.for_new)++;
    if ((r.due + r.left + r.for_new) % 65536 == 0) kz_log("KZ_SOUND_RAYS: asked in %u frames, in %u more for a new sound, left out in %u", r.due, r.for_new, r.left);
    if (r.left_out) { st32(g_mem + A32(0) + ASKED, 0); PPUContext c = ctx; c.r[1] -= 0x200; sub_00507B60(c, base); c = ctx; c.r[1] -= 0x200; c.r[3] = 0; sub_00507FA8(c, base); return; }
    r.last = now; ctx.f[1].d = std::min(r.listing, .25); r.listing = 0; orig_00652B30(ctx, base);
}
PPU_FUNC(sub_00653988) { // (their object; the time since the last frame)
    auto& r = sound_rays; if (rays_apart) { r.taking += ctx.f[1].d; if (r.left_out) { PPUContext c = ctx; c.r[1] -= 0x200; sub_00507B60(c, base); return; } ctx.f[1].d = std::min(r.taking, .25); r.taking = 0; }
    orig_00653988(ctx, base);
}
PPU_FUNC(sub_009E3780) { if (rays_apart && sound_rays.left_out) return; orig_009E3780(ctx, base); } // (the ways of the sounds)
