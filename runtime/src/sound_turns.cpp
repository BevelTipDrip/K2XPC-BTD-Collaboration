// KZ_SOUND_TURNS=ms (33: a frame of the console; 0 or not set: as it was). Once a frame the engine goes through the sounds that can be heard (sub_0065A870) and brings each up to date (sub_0064CE38: how fast it moves, then the sound's own
// update: volume, filters, direction), with the time since the last frame. On the console that was 30 times a second; here it is every frame, 1 ms of the main thread on the Steam Deck. With this each sound has its turn when so much time
// has passed, and gets all of it at once: the event that says the time (+28, seconds) is changed for the call and put back. The sounds do not take their turns in the same frame: the first one comes after a part of the time.
// As before in every frame: which sounds can be heard, and where they are (sub_0065A280). At once: a sound that begins (sub_0064D0F8 brings it up to date itself), and one that was not in the list in the frame before.
#include "audit.h"
#include "replace.h"
#include "runtime.h"
#include <kz/game_link.h>
#include <kz/ppu_context.h>
#include <bit>
constexpr u32 UPDATE = 0x64CE38, IN_TURN = 0x65A920 /* back in the loop of 0x65A870 */, FRAME = 12, PASSED = 28;
static PPUFunc* original; static float apart; struct Turn { u32 sound, frame; float held, wait; }; static Turn turns[2048]; static u64 ran, left_out; static void (*before)(); static u64 spent; static u32 pictures, last_picture;
static void at_exit() { kz_log("sounds: %llu updates, %llu left out between two turns; %.3f ms a frame in them", (unsigned long long)ran, (unsigned long long)left_out, pictures ? spent / 1e6 / pictures : 0.); if (before) before(); }
static float seconds(u8* base, u32 at) { return std::bit_cast<float>(ld32(base + at)); }
static void run(PPUContext& ctx, u8* base) { ran++; if (!audit::on) { original(ctx, base); return; } const u64 t = audit::now(); original(ctx, base); spent += audit::now() - t; } // (the recorder's builds say what they take)
static PPU_FUNC(update) {
    const u32 sound = (u32)ctx.r[3], event = (u32)ctx.r[4], from = (u32)ctx.lr; static const GuestThread* const own = thread_self(); if (thread_self() != own) { original(ctx, base); return; } // (the engine has one thread for them)
    const u32 mixed = (sound >> 4) * 0x9E3779B1u; Turn& t = turns[mixed >> 21];
    if (from != IN_TURN) { if (t.sound == sound) t.sound = 0; original(ctx, base); return; } // it begins: in the list it is a new one
    const float now = seconds(base, event + PASSED); const u32 frame = ld32(base + event + FRAME); if (!(now > 0)) { original(ctx, base); return; } // (then it does nothing)
    if (frame != last_picture) { last_picture = frame; if (!pictures++) { before = kz_at_exit; kz_at_exit = at_exit; } } // (here and not at the start: others set theirs without calling the one before)
    if (!(apart > 0)) { run(ctx, base); return; } // only measured
    if (t.sound != sound || frame - t.frame > 1) { t = { sound, frame, 0, apart * (float)(1 + (mixed >> 8 & 7)) / 8 }; run(ctx, base); return; }
    t.frame = frame; t.held += now; if (t.held + now / 2 < t.wait) { left_out++; return; }
    const u32 was = ld32(base + event + PASSED); st32(base + event + PASSED, std::bit_cast<u32>(t.held)); t.held = 0; t.wait = apart; run(ctx, base); st32(base + event + PASSED, was);
}
void sound_turns_start() {
    const char* e = getenv("KZ_SOUND_TURNS"); const int ms = e ? atoi(e) : 0; if (ms <= 0 && !(e && *e && audit::on)) return; // 0 with the recorder on: as it was, but measured
    apart = (float)(ms > 100 ? 100 : ms < 0 ? 0 : ms) / 1000;
    for (u32 i = 0; i < kz_func_count; i++) if (kz_func_entries[i].addr == UPDATE) original = (PPUFunc*)kz::replace_function((void*)kz_func_entries[i].fn, (void*)&update);
    kz_log("KZ_SOUND_TURNS: %s", original ? "each sound is brought up to date in turn" : "the update of a sound could not be replaced");
}
