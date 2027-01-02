// KZ_MIND_PIECES=n (the most pieces; 0, 1 or not set: as it was): the minds of the AI soldiers, spread over frames. Once in a tick of the game's logic (15 a second) the AI manager (sub_00326920 > sub_005877B0) goes through the list of them
// (sub_00B8A658) and calls for each: what he perceives (+64) and then a new plan (+68), both for a third of them at each tick, carrying the plan out (+72), how he walks (+76). On the console that had a frame of its own; on the Steam Deck it is
// 4.6 ms, and with 90 frames a second they all come in one of six. None of the soldiers takes long (25 of them, 0.07 ms in the middle, 1 in 25 over 0.5).
// Here the loop runs as ever, so the engine itself says whose turn it is, but what it calls for a soldier is only written down. Then it is done in the same order, a part in each frame until the physics steps (tick.cpp says how many frames
// there are), and never later than the next tick. What the engine does after the last soldier stays there: it deletes what was put off for the loop's sake (sub_00564450), and serves a queue that the plans fill as well (sub_0062A7A0).
// The manager works under a lock (sub_005878C0, sub_00587948); each part takes it anew. A soldier who leaves the list meanwhile (sub_00B8A1E4) is struck out; one who joins has his first turn with the next tick, as before.
// KZ_MIND_START=ms: not in the first frame after the tick, but so long after it. The two frames after a tick are the full ones (Steam Deck: 10.9 and 10.5 of 11.1 ms, those before the next tick 7), and the engine asks for no more than that all
// soldiers are done before the next tick. KZ_MIND_TURNS=s (a test): for so many seconds as it was, then as many with these switches, and so on; negative: the other way round. Two runs differ by more than this can gain.
#include "minds.h"
#include "replace.h"
#include "runtime.h"
#include "gcm.h"
#include <kz/game_link.h>
#include <kz/ppu_context.h>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <vector>

namespace {
enum Kind : u32 { SEE, PLAN, ACT, MOVE, LOOP, UPDATE, FREE, SERVE, GOES, EMPTIED, LOCK, UNLOCK, COMES, ALL };
constexpr u32 AT[ALL] = { 0x579280, 0x57A7B0, 0x57A8C8, 0x57B760, 0xB8A658, 0x326920, 0x564450, 0x62A7A0, 0xB8A1E4, 0x585DB0, 0x5878C0, 0x587948, 0xB89DCC };
constexpr u32 BACK[4] = { 0xB8A7DC, 0xB8A848, 0xB8A870, 0xB8A8F4 }; // where the loop calls them
constexpr u32 LOOP_BACK = 0x587854, FREE_BACK = 0x58787C, SERVE_BACK = 0x5878A0; // in sub_005877B0
constexpr u32 TO_FREE = 0x11F4758, LIST = 22640, DUE = 12, ROUND = 112, NOW = 120, FRAME = 192; // the lists of what was put off; the manager's list; a soldier's mark: it is his turn; the loop's own frame on the stack
PPUFunc* was[ALL]; PPUFunc* door[ALL]; int most, still; bool ready, active; float turns; u64 origin, tick_at; struct { u64 sum; u32 n; } after[2]; // (door: as everybody else calls it. still: in how many pieces the rest may be done)
struct Call { u32 kind, who; }; std::vector<Call> calls; size_t next; std::mutex lock; // (soldiers may go on another thread)
u32 list, manager; u64 round_, now_; PPUContext served; bool gathers, holds, to_free, to_serve; // what the calls are given: when this round began and how long it is; the tick's time and its step
float usual[4] = { 1e5f, 1e5f, 3e4f, 3e4f }; // ns, each kind, by the last ones
struct { u32 ticks, pieces, struck, again; std::vector<float> longest, whole; float piece, sum; } told; void (*before)(); bool asks; int test; u32 tested;

void at_exit() {
    auto say = [](std::vector<float>& v, const char* what) { if (v.empty()) return; std::sort(v.begin(), v.end()); kz_log("minds: %s: middle %.2f ms, 95 %% %.2f, longest %.2f", what, v[v.size() / 2] / 1e6, v[v.size() * 95 / 100] / 1e6, v.back() / 1e6); };
    kz_log("minds: %u ticks in %u pieces, %u soldiers went with a part to do, %u planned twice, %u taken out and put back (test)", told.ticks, told.pieces, told.struck, told.again, tested); for (int i = 0; i < 2; i++) if (after[i].n) kz_log("minds: %s: they start %.1f ms after the tick, %u ticks", i ? "changed" : "as it was", after[i].sum / 1e6 / after[i].n, after[i].n); say(told.whole, "a tick in all"); say(told.longest, "its longest piece"); if (before) before();
}
bool full() { return next < calls.size() || to_free || to_serve; }
void call(Kind k, PPUContext& ctx, u8* base, u32 sp, u32 who, u32 with, u32 lr) { ctx.r[1] = sp; ctx.r[3] = who; ctx.r[4] = with; ctx.lr = lr; was[k](ctx, base); }
void tail(PPUContext& ctx, u8* base, u32 sp) { // what comes after the last soldier
    if (to_free) { to_free = false; const u32 n = ld32(base + TO_FREE), at = ld32(base + TO_FREE + 4); for (u32 i = 0; i < n; i++) call(FREE, ctx, base, sp, ld32(base + at + i * 4), 0, FREE_BACK); }
    if (to_serve) { to_serve = false; for (u32 i = 3; i < 8; i++) ctx.r[i] = served.r[i]; ctx.r[1] = sp; ctx.lr = SERVE_BACK; was[SERVE](ctx, base); }
}
void one(Kind k, u32 who, PPUContext& ctx, u8* base, u32 sp) {
    { std::lock_guard g(lock); if (!who || (next && calls[next - 1].who != who)) return; } // struck out a moment ago
    const u64 t = gcm_time_ns(); call(k, ctx, base, sp, who, sp + (k < ACT ? ROUND : NOW), BACK[k]); usual[k] += (float(gcm_time_ns() - t) - usual[k]) / 32;
}
void part(PPUContext& ctx, u8* base, int pieces) {
    if (!full()) return; if (ld32(base + 0xF2A930) != manager) { std::lock_guard g(lock); calls.clear(); next = 0; to_free = to_serve = false; return; } // another level: its manager is gone
    const PPUContext kept = ctx; const u32 above = (u32)ctx.r[1], sp = (above - FRAME) & ~15u; st64(base + sp, above); st64(base + sp + ROUND, round_); st64(base + sp + NOW, now_);
    const u64 began = gcm_time_ns(); float left = 0; { std::lock_guard g(lock); for (size_t i = next; i < calls.size(); i++) if (calls[i].who) left += usual[calls[i].kind]; } const float share = left / float(std::max(pieces, 1));
    call(LOCK, ctx, base, sp, manager, 0, 0x32694C);
    if (test && pieces > 1 && told.ticks % 8 == 0 && told.ticks != tested * 8) { // the last one to come leaves the list and joins it again, as one does who dies or is made meanwhile
        u32 who = 0; { std::lock_guard g(lock); if (calls.size() - next > 4) who = calls.back().who; }
        if (who) { tested = told.ticks / 8; st32(base + who + 4, ld32(base + who + 4) + 1); ctx.r[1] = sp; ctx.r[3] = list; ctx.r[4] = who; ctx.lr = 0; door[GOES](ctx, base); st64(base + sp + 128, u64(who) << 32); ctx.r[1] = sp; ctx.r[3] = list; ctx.r[4] = 0; ctx.r[5] = sp + 128; was[COMES](ctx, base); st32(base + who + 4, ld32(base + who + 4) - 1); }
    }
    for (u32 last = 0; next < calls.size();) {
        Call c; { std::lock_guard g(lock); c = calls[next]; }
        if (pieces > 1 && (c.kind == SEE || c.who != last) && last && float(gcm_time_ns() - began) + usual[c.kind] / 2 > share) break; // (a soldier's turn stays in one piece)
        next++; last = c.who ? c.who : last; if (!c.who) continue; one((Kind)c.kind, c.who, ctx, base, sp);
        if (c.kind == ACT && calls[next - 1].who && ld8(base + c.who + DUE)) { st8(base + c.who + DUE, 0); told.again++; one(PLAN, c.who, ctx, base, sp); one(ACT, c.who, ctx, base, sp); } // his plan came to nothing: a new one at once (as the loop does)
    }
    if (next >= calls.size()) { { std::lock_guard g(lock); calls.clear(); next = 0; } tail(ctx, base, sp); }
    call(UNLOCK, ctx, base, sp, manager, 0, 0x3269FC); ctx = kept;
    const float took = float(gcm_time_ns() - began); told.pieces++; told.piece = std::max(told.piece, took); told.sum += took;
    if (!full()) { if (told.whole.size() < 200000) { told.whole.push_back(told.sum); told.longest.push_back(told.piece); } told.sum = told.piece = 0; }
}
template<u32 N> PPU_FUNC(noted) { // one of the four: in the loop it is only written down
    if (!gathers) { was[N](ctx, base); return; }
    (N < ACT ? round_ : now_) = ld64(base + (u32)ctx.r[4]); std::lock_guard g(lock); calls.push_back({ N, (u32)ctx.r[3] });
}
PPU_FUNC(loop) { const bool mine = holds && (u32)ctx.lr == LOOP_BACK; if (mine) { list = (u32)ctx.r[3]; gathers = true; } was[LOOP](ctx, base); gathers = false; }
PPU_FUNC(frees) { if (holds && (u32)ctx.lr == FREE_BACK) { to_free = true; return; } was[FREE](ctx, base); }
PPU_FUNC(serves) { if (holds && (u32)ctx.lr == SERVE_BACK) { to_serve = true; served = ctx; return; } was[SERVE](ctx, base); }
PPU_FUNC(goes) { { std::lock_guard g(lock); if ((u32)ctx.r[3] == list) { bool any = false; for (size_t i = next ? next - 1 : 0; i < calls.size(); i++) if (calls[i].who == (u32)ctx.r[4]) { any |= i >= next; calls[i].who = 0; } told.struck += any; } } was[GOES](ctx, base); }
PPU_FUNC(emptied) { { std::lock_guard g(lock); calls.clear(); next = 0; to_free = to_serve = false; } was[EMPTIED](ctx, base); } // the manager ends: it deletes what is left itself
PPU_FUNC(update) {
    if (full()) part(ctx, base, 1); manager = (u32)ctx.r[3]; const int pieces = active ? std::min(kz_mind_frames, most) : 1;
    if (!asks) { asks = true; before = kz_at_exit; kz_at_exit = at_exit; } // (here and not at the start: others set theirs without calling the one before)
    if (tick_at) { after[active].sum += gcm_time_ns() - tick_at; after[active].n++; } if (pieces <= 1) { was[UPDATE](ctx, base); return; }
    told.ticks++; holds = true; was[UPDATE](ctx, base); holds = false; still = pieces; part(ctx, base, pieces);
}
}
int kz_mind_frames = 1; u64 kz_mind_start;
bool minds_apart() { return active; }
void minds_tick() {
    active = ready; if (!ready) return; const u64 t = tick_at = gcm_time_ns(); if (!turns) return; if (!manager) { active = false; return; } // (nobody there yet: the turns begin with the first soldiers)
    if (!origin) { origin = t; kz_log("KZ_MIND_TURNS: from %llu on, %.1f s each, first %s", (unsigned long long)t, std::abs(turns), turns > 0 ? "as it was" : "changed"); }
    const bool odd = u64(double(t - origin) / 1e9 / std::abs(turns)) & 1; active = odd == (turns > 0);
}
bool minds_left() { return full(); }
void minds_go(PPUContext& ctx, u8* base, int pieces) { still = std::max(std::min(pieces, still - 1), 1); part(ctx, base, still); } // (one less each time, also while the game's time stands still)
void minds_start() {
    const char* e = getenv("KZ_MIND_PIECES"); most = e ? std::clamp(atoi(e), 0, 16) : 0; if (const char* t = getenv("KZ_MIND_START")) kz_mind_start = u64(std::clamp(atoi(t), 0, 50)) * 1000000; if (most < 1) return;
#ifndef KZ_PLAYER // tests; not in the list of player.h: what is in include/kz/ counts for the stamp of the game code, and everybody would have to build that again
    if (const char* t = getenv("KZ_MIND_TEST")) test = atoi(t); if (const char* t = getenv("KZ_MIND_TURNS")) turns = (float)atof(t);
#endif
    PPUFunc* const mine[ALL] = { &noted<SEE>, &noted<PLAN>, &noted<ACT>, &noted<MOVE>, &loop, &update, &frees, &serves, &goes, &emptied, nullptr, nullptr, nullptr }; u32 n = 0; calls.reserve(1024);
    for (u32 k = 0; k < ALL; k++) for (u32 i = 0; i < kz_func_count; i++) if (kz_func_entries[i].addr == AT[k]) { door[k] = (PPUFunc*)kz_func_entries[i].fn; was[k] = mine[k] ? (PPUFunc*)kz::replace_function((void*)kz_func_entries[i].fn, (void*)mine[k]) : (PPUFunc*)kz_func_entries[i].fn; n += was[k] != nullptr; }
    if (n < ALL) kz_fatal(nullptr, "KZ_MIND_PIECES: only %u of %u functions of the AI manager could be replaced", n, (u32)ALL); // (half of them would be worse than none)
    ready = true; active = !turns; kz_log("KZ_MIND_PIECES: the minds of the AI soldiers in up to %d frames a tick, %.0f ms after it%s", most, kz_mind_start / 1e6, test ? ", and one of them leaves and joins at every eighth (test)" : "");
}
