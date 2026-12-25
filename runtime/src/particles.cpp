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
#include "gcm.h"
#include "audit.h"
#include "before.h"
#include <algorithm>

static const u32 feeders = [] { const char* e = getenv("KZ_PARTICLE_FEEDERS"); return e ? (u32)std::clamp(atoi(e), 1, 6) : 1u; }();
static constexpr u32 PARAMS = 0x120, APART = 0x180, HALF = 0x200000;

// KZ_PARTICLES_BEFORE=1, 2 or 3 (an experiment, off unless set): the draw lists show the particles as the update before left them, so nobody waits for this one. The engine finishes the update (sub_4E0E00: waits for the
// last job, then does what was put off meanwhile, such as deleting systems and freeing their memory) and then starts the draw lists. Here they start at once and read what before.h keeps for them, and the update is
// finished when they are done (sub_50580): not earlier, as they read what finishing frees. Between the two is the game's logic. It asks for the end of the update at its start as well, but does not need it: while the
// engine's own mark says that an update runs (+30174), what the logic wants of particles is put off. 1: it gets what it asks for, and so waits for the draw lists too; 2: it waits for the last job only; 3: for nothing.
// Whoever else asks (sub_25B958, sub_2C5D08, sub_6AE478) waits for the lists, then for the update.
// The vertices drawn are an update older, so the card needs them a frame longer. They are in blocks of 256 KB, each with a mark that says how far the card has to be before the block is free (table at +301A8: frame << 28 |
// place in the frame). For the particles' it is the end of the frame in +301BC, which the engine sets at the start of an update; here it is the frame after.
static const int before_mode = [] { const char* e = getenv("KZ_PARTICLES_BEFORE"); const int m = e ? std::clamp(atoi(e), 0, 3) : 0; before::on = m > 0; return m; }();
static constexpr u32 COUNT = 0x30164, RUNS = 0x30174, AT_DRAWING = 0x2770A0, AT_LOGIC = 0x257974, FRAME = 0x301BC, NUMBER = 0x30170;
static u32 owed, with; // main thread: the manager whose update is still to be finished, and the call's second argument
PPU_FUNC(orig_004E0E00); PPU_FUNC(orig_00050580);
static void last_job(u32 manager) {
    const u64 t0 = gcm_time_ns(); while (ld32(g_mem + manager + COUNT) && gcm_time_ns() - t0 < 1000000000) for (int i = 0; i < 8; i++) _mm_pause(); // (the engine's own loop follows and waits on, if need be)
    std::atomic_thread_fence(std::memory_order_seq_cst); if (const u64 t = gcm_time_ns(); audit::on && t - t0 > 15000) audit::put(audit::MAIN_WAIT, t0, t, 0x4E0E00);
}
static void update_starts(u32 manager) {
    if (!before_mode) return; if (audit::on) audit::count(audit::PARTICLES_KEPT, 0, before::kept());
    st32(g_mem + manager + FRAME, ld32(g_mem + manager + FRAME) + 0x10000000); before::begin(ld32(g_mem + manager + NUMBER));
}
// The jobs of an update leave requests in a queue of the manager (96 bytes each from +160 on, their number at +30160). The engine carries them out in sub_4E0E00, before the game's logic. Here the logic comes first, and when it
// takes a system out, the system's blocks are freed at once, mostly the system too: a request about it would follow freed memory (seen as a crash in sub_4DE7D8, 2026-12-25). So they are struck out before it goes.
// Kinds, by sub_4DF230: +16 is the system for 0 (throw away empty blocks), 1 (its box from those of its blocks), 4 (its time), 6 (a mark), 8 (its place); 5 (start systems from particles): +16 is a block, whose +20 is the
// system; 7: a child, +20, leaves the system at +16. 2 frees something and 3 gives back a reference: those stay.
static constexpr u32 QUEUE = 0x160, REQUEST = 96, QUEUED = 0x30160, NOTHING = 99; // NOTHING: a kind the engine passes over
static void strike_out(u32 manager, u32 system) {
    const u32 n = std::min(ld32(P(manager + QUEUED)), 2048u);
    for (u32 i = 0; i < n; i++) {
        const u32 e = manager + QUEUE + i * REQUEST, kind = ld32(P(e)), of = ld32(P(e + 16)); if (kind > 8 || kind == 2 || kind == 3 || !of) continue; const bool child = kind == 7 && ld32(P(e + 20)) == system;
        if (!child && (kind == 5 ? ld32(P(of + 20)) : of) != system) continue; st32(P(e), NOTHING); if (!child) continue;
        const u32 count = ld32(P(of + 548)), list = ld32(P(of + 552)); for (u32 k = 0; k < count; k++) if (ld32(P(list + k * 4)) == system) { memmove(P(list + k * 4), P(list + k * 4 + 4), (count - 1 - k) * 4); st32(P(of + 548), count - 1); break; } // out of the parent's list
    }
}
PPU_FUNC(orig_004DFDF0);
PPU_FUNC(sub_004DFDF0) { // (manager, system): takes a system out of the manager
    if (const u32 m = A32(0), system = A32(1); m && m == owed && system && ld8(g_mem + m + RUNS)) { static u32 times; if (times++ < 3) kz_log("KZ_PARTICLES_BEFORE: the game took out particle system %08X before the end of the update", system); last_job(m); strike_out(m, system); }
    orig_004DFDF0(ctx, base);
}
PPU_FUNC(sub_004E0E00) { // (manager, renderer)
    const u32 m = A32(0), lr = (u32)ctx.lr;
    if (before_mode && !owed && lr == AT_DRAWING && ld8(g_mem + m + RUNS)) {
        static bool said; if (!said) { said = true; kz_log("KZ_PARTICLES_BEFORE=%d: on", before_mode); }
        owed = m; with = A32(1); audit::count(audit::PARTICLES_LATE); return;
    }
    if (m == owed && lr == AT_LOGIC && before_mode > 1) { if (before_mode == 2) last_job(m); return; }
    if (m == owed) { // before the lists are done
        owed = 0; audit::count(audit::PARTICLES_FORCED); static u32 times; if (times++ < 8) kz_log("KZ_PARTICLES_BEFORE: finished early for %08X", lr);
        PPUContext c = ctx; c.r[1] -= 0x200; const u64 t = gcm_time_ns(); orig_00050580(c, base); if (const u64 n = gcm_time_ns(); audit::on && n - t > 15000) audit::put(audit::MAIN_WAIT, t, n, 0x50580);
    }
    last_job(m); orig_004E0E00(ctx, base); if (before_mode) before::end();
}
PPU_FUNC(sub_00050580) { // waits for the draw lists of the frame; returns how long, in microseconds
    orig_00050580(ctx, base);
    if (const u32 m = owed; m) { owed = 0; if (ld8(g_mem + m + RUNS)) { PPUContext c = ctx; c.r[1] -= 0x200; c.r[3] = m; c.r[4] = with; c.lr = 0; sub_004E0E00(c, base); } }
}

PPU_FUNC(orig_004DF560);
PPU_FUNC(sub_004DF560) { // adds a job: (its parameters, 48 bytes into the manager when it is the update's)
    if ((u32)ctx.lr == 0x4E0B7C) update_starts(A32(0) - 48);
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
