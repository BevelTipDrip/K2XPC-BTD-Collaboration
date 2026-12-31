// The particle update (1.29). The main thread starts it in every frame (sub_4E0750) and later waits for it. Some 435 small jobs move the particles, and one program on one SPU (wws03) hands them out: it goes
// through the list of particle systems (some 340) and takes 1.2 of the 1.6 ms, while less than half of the workers have something to do.
// KZ_PARTICLE_FEEDERS=n (an experiment, off unless set; 2 to 5): the list is cut into n parts, and the engine's job is added once for each. A job reads its parameters (288 bytes; +30 the list, +34 its length)
// from the address it was added with when it starts, so each has a copy of its own. The count of what still runs (+30164 of the manager) goes up for each, as the engine does it for the one.
// What the program makes for the jobs, blocks of 464 bytes and the particles in them, goes one after the other into this update's half of a buffer of 4 MB; the systems then point there, and the next update reads it. Where the next
// goes is in a record of 32 bytes (+4 of the parameters: +0 the half of the update before, +8 this one's, +C the next place), read at the start and written back at the end. Nothing stops a program at the end of a half. So each but
// the last, which has the engine's record, gets a record and two halves of its own, as large as those the engine gives to one program for all systems. (They shared the engine's half at first. A list of 385 then went into three parts,
// not two, a third of the half was too small for one of them, and its last blocks lay over the first of the next one's: the game ended in sub_4DE1A8 when it followed the newest system's list of blocks.)
#include "hle.h"
#include "runtime.h"
#include "spurs.h"
#include "gcm.h"
#include "audit.h"
#include "before.h"
#include <algorithm>

static const u32 feeders = [] { const char* e = getenv("KZ_PARTICLE_FEEDERS"); return e ? (u32)std::clamp(atoi(e), 1, 5) : 1u; }();
static constexpr u32 PARAMS = 0x120, APART = 0x180, HALF = 0x200000, AREAS = 0x2C000000; // AREAS: at the top of the game's heap; four programs' fit below what halves.cpp takes

// KZ_PARTICLES_BEFORE=1, 2 or 3 (an experiment, off unless set): the draw lists show the particles as the update before left them, so nobody waits for this one. The engine finishes the update (sub_4E0E00: waits for the
// last job, then does what was put off meanwhile, such as deleting systems and freeing their memory) and then starts the draw lists. Here they start at once and read what before.h keeps for them, and the update is
// finished when they are done (sub_50580): not earlier, as they read what finishing frees. Between the two is the game's logic. It asks for the end of the update at its start as well, but does not need it: while the
// engine's own mark says that an update runs (+30174), what the logic wants of particles is put off. 1: it gets what it asks for, and so waits for the draw lists too; 2: it waits for the last job only; 3: for nothing.
// Whoever else asks (sub_25B958, sub_2C5D08, sub_6AE478) waits for the lists, then for the update.
// The vertices drawn are an update older, so the card needs them a frame longer. They are in blocks of 256 KB, each with a mark that says how far the card has to be before the block is free (table at +301A8: frame << 28 |
// place in the frame). For the particles' it is the end of the frame in +301BC, which the engine sets at the start of an update; here it is the frame after.
static const int before_mode = [] { const char* e = getenv("KZ_PARTICLES_BEFORE"); const int m = e ? std::clamp(atoi(e), 0, 3) : 0; before::on = m > 0; return m; }();
static constexpr u32 COUNT = 0x30164, RUNS = 0x30174, AT_DRAWING = 0x2770A0, AT_LOGIC = 0x257974, FRAME = 0x301BC, NUMBER = 0x30170;
static u32 first_record; // of the first program, if there are two (KZ_PARTICLE_FEEDERS)
static u32 owed, with; // main thread: the manager whose update is still to be finished, and the call's second argument
// KZ_PARTICLES_HALF=1 (an experiment, off unless set; needs KZ_PARTICLES_BEFORE): an update in every second frame, with the time of both, and two frames for it. The one before is shown for two frames, then.
// So the work of an update is spread over two frames instead of coming in every other one. An update that has to be finished sooner (forced) is followed by the next at once, and nothing is shown that is not whole.
// Only while frames are short: 1: from about 120 frames a second on, 2: from about 60. The console worked the particles out 30 times a second, and slower than that they never are here; at 60 a keen eye may see it.
static const int half_mode = [] { const char* e = getenv("KZ_PARTICLES_HALF"); return before_mode && e ? std::clamp(atoi(e), 0, 2) : 0; }(); static const bool half_rate = half_mode > 0;
static bool frames_short(float step) { // the time since the last start, s: the middle of the last twenty or so, and a tenth more to come back than to go
    static float usual; static bool on; if (step > 0 && step < .25f) usual = usual > 0 ? usual + (step - usual) * .05f : step; const float most = half_mode == 2 ? 1 / 50.f : 1 / 100.f;
    const bool now = usual > 0 && usual < (on ? most : most * .9f); if (now != on) { on = now; static u32 told; if (told++ < 20) kz_log("KZ_PARTICLES_HALF=%d: %.1f ms a frame, an update in every %s", half_mode, usual * 1e3f, on ? "second frame" : "frame"); } return on;
}
static struct { bool second, cut; u32 left, last; float behind; u32 starts, skips; } half; // second: this is the running update's second frame. cut: it gets none. left: how often its end was put off. behind: time that no update has had yet (s)
PPU_FUNC(orig_004E0E00); PPU_FUNC(orig_00050580);
// The particles' own vertex memory. All vertices and commands of a frame go into 90 blocks of 256 KB that everybody shares (a pointer at ED1340, there +960: how many, +16; their size, a table with a mark for each, their
// address, their place for the card; +40 the address of the card's label; +44 this frame's mark). A mark is frame << 28 | place, a block is free when the label has passed it. At the start of a frame (sub_44D10) marks ahead
// of that frame are thrown away, and 60 to 76 blocks are in use then. Vertices that are drawn 2 and 3 frames after their update began do not fit into that. But an update gets a description of the blocks when it starts
// (+301A0 of the manager), so it can have others: memory at the top of the game's heap, that the card sees with the same distance between the two addresses as the engine's, and a table and a label of ours that count updates, not frames.
// An update is drawn from the start of the next one until the start of the one after that.
static struct { u32 count, table, label, of, n, freed, most, at; u32 last[16]; bool on; } own; // n: updates; freed: the card needs none up to this one; at: the frame of the last start
static void own_advance(u32 frame) { // which updates the card has done with
    const u32 behind = ((ld32(P(own.of + 44)) >> 28) - (ld32(P(ld32(P(own.of + 40)))) >> 28)) & 15, f = own.freed;
    while (own.freed + 2 < own.n && (s32)(frame - behind - own.last[(own.freed + 1) & 15]) > 0) own.freed++;
    if (own.freed != f) st32(P(own.label), (own.freed & 15) << 28 | 0xFFFFFFF);
}
static bool own_blocks(u32 manager, u32 frame) { // at the start of an update; false: the engine's, as ever
    const u32 of = own.of = ld32(P(ld32(P(0xED1340)) + 960)), size = ld32(P(of + 20)), apart = ld32(P(of + 28)) - ld32(P(of + 32)); // what the card's address is less
    if (!own.count) {
        if (size != 0x40000 || !gcm_map_extra(before::OWN, before::OWN - apart, before::OWN_SIZE)) { static bool said; if (!said) { said = true; kz_log("KZ_PARTICLES_HALF: no memory for it, left as it is"); } return false; }
        own.table = mem_alloc(0x10000, 0x10000); own.label = own.table + 0x400; if (!own.table) return false; own.count = before::OWN_SIZE / size; own.on = true; st32(P(own.label), 0xFFFFFFF);
        kz_log("KZ_PARTICLES_HALF: %u blocks of their own at %08X, for the card %08X", own.count, before::OWN, before::OWN - apart);
    }
    if ((s32)(frame - own.at) <= 0) for (u32& l : own.last) l = frame - 1; // the engine counts its frames anew
    own.at = frame; if (++own.n > 2) own.last[(own.n - 2) & 15] = frame - 1;
    const u64 t0 = gcm_time_ns(); own_advance(frame); while (own.n - own.freed > 5 && gcm_time_ns() - t0 < 1000000000) { _mm_pause(); own_advance(frame); } // (as many as marks can tell apart)
    if (const u64 t = gcm_time_ns(); audit::on && t - t0 > 15000) audit::put(audit::MAIN_WAIT, t0, t, 0x4E0750);
    u32 busy = 0; for (u32 i = 0; i < own.count; i++) { u8* t = P(own.table + i * 4); const u32 k = ((ld32(t) >> 28) - own.freed) & 15; if (k && k < own.n - own.freed) busy++; else st32(t, (own.freed & 15) << 28); } // no mark may grow old
    if (busy > own.most) { own.most = busy; if (busy > own.count / 2) kz_log("KZ_PARTICLES_HALF: %u of %u blocks in use", busy, own.count); }
    const u32 d = manager + 0x301A0; st32(P(d), own.count); st32(P(d + 8), own.table); st32(P(d + 12), before::OWN); st32(P(d + 16), before::OWN - apart); st32(P(d + 24), own.label); st32(P(d + 28), (own.n & 15) << 28);
    return true;
}
static u32 frame_now;
static void last_job(u32 manager) {
    const u64 t0 = gcm_time_ns(); while (ld32(g_mem + manager + COUNT) && gcm_time_ns() - t0 < 1000000000) { for (int i = 0; i < 8; i++) _mm_pause(); if (own.on) own_advance(frame_now); } // (the engine's own loop follows and waits on, if need be)
    std::atomic_thread_fence(std::memory_order_seq_cst); if (const u64 t = gcm_time_ns(); audit::on && t - t0 > 15000) audit::put(audit::MAIN_WAIT, t0, t, 0x4E0E00);
}
// The card's commands of a frame stop at a jump to themselves until everybody who writes what they need is done: a lock of three words (the jump; how many still write; what takes the jump's place), +30168 of the manager for the
// particles. The engine gives its share back when the update is finished. Here the frame draws an earlier update, so it does when the draw lists start, no later than the engine would. The jobs get a lock of ours, which nobody waits for.
static constexpr u32 LOCK = 0x30168, JOBS_LOCK = 72; static u32 no_lock;
static void lock_of_ours(u32 manager) { // before the jobs start
    if (!no_lock && !(no_lock = mem_alloc(0x10000, 0x10000))) return;
    st32(P(no_lock), 0); st32(P(no_lock + 4), 1); st32(P(no_lock + 8), 0); st32(P(manager + JOBS_LOCK), no_lock);
}
static void let_go(u32 manager) {
    const u32 k = ld32(P(manager + LOCK)); if (!no_lock || !k || k == no_lock) return;
    line_update(k & ~127u, [&](u8* l) { u8* w = l + (k & 127); const u32 n = ld32(w + 4); st32(w + 4, n - 1); if (n == 1) { std::atomic_thread_fence(std::memory_order_release); st32(w, ld32(w + 8)); } return true; });
    st32(P(manager + LOCK), no_lock);
}
static void update_starts(u32 manager) {
    if (!before_mode) return; lock_of_ours(manager); if (audit::on) audit::count(audit::PARTICLES_KEPT, 0, before::kept());
    const u32 n = ld32(g_mem + manager + NUMBER); if (!half_rate || !own_blocks(manager, n)) st32(g_mem + manager + FRAME, ld32(g_mem + manager + FRAME) + 0x10000000); before::begin(n, half_rate ? half.last : n - 1); half.last = n;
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
// Kind 4 is not about a system: +16 is something that moves its particles (an attractor or the like, class FA9074), and the request sets its clock on: +12 += the time * +16, and so for those below it. It goes with its system, and strike_out does
// not know it by the system. So a request about it followed freed memory (seen as a crash in sub_4DF230 in a cut scene, 2026-12-31: the game took a system out, and two of three such things that still had a request went with it). It only
// writes that one number, so it need not wait for the draw lists: it is carried out as soon as the jobs are done, before the game's logic can take anything out. Kind 8 (a place) likewise, where +16 is no system of the manager.
static void carry_out(PPUContext& ctx, u32 manager) { // the jobs are done
    const u32 n = std::min(ld32(P(manager + QUEUED)), 2048u), have = ld32(P(manager + 0x30190)), list = ld32(P(manager + 0x30194)); static PPUFunc* const does = kz_func_table[(0x4DF230 - kz_text_begin) / 4];
    for (u32 i = 0; i < n; i++) {
        const u32 e = manager + QUEUE + i * REQUEST, kind = ld32(P(e)), of = ld32(P(e + 16)); if ((kind != 4 && kind != 8) || !of) continue;
        if (kind == 8) { bool system = false; for (u32 k = 0; k < have && !system; k++) system = ld32(P(list + k * 4)) == of; if (system) continue; }
        PPUContext c = ctx; c.r[1] -= 0x200; c.r[3] = e; c.r[4] = manager; c.lr = 0; does(c, g_mem); st32(P(e), NOTHING);
    }
}
PPU_FUNC(orig_004DFDF0);
PPU_FUNC(sub_004DFDF0) { // (manager, system): takes a system out of the manager
    if (const u32 m = A32(0), system = A32(1); before_mode && m && system && ld8(g_mem + m + RUNS)) { static u32 times; if (times++ < 3) kz_log("KZ_PARTICLES_BEFORE: the game took out particle system %08X before the end of the update", system); last_job(m); carry_out(ctx, m); strike_out(m, system); if (m == owed) half.cut = true; } // (its memory is used again at once, and old bytes of it must not show through in what lies there then: the kept ones go before the next lists)
    orig_004DFDF0(ctx, base);
}
static void note_size(u32 m) { // every quarter of a minute or so: how many systems there are, how much their blocks take of 2 MB, and how many requests an update leaves; the most of each since the last line
    static u32 n, systems, first, last, asked; const u32 now = ld32(P(m + 0x30190)), rec = ld32(P(m + 336)); systems = std::max(systems, now); asked = std::max(asked, ld32(P(m + QUEUED))); if (rec) last = std::max(last, ld32(P(rec + 12)) - ld32(P(rec + 8)));
    if (first_record) first = std::max(first, ld32(P(first_record + 12)) - ld32(P(first_record + 8)));
    if (++n % 2048 == 0) { kz_log("particles: up to %u systems, %u KB and %u KB of 2048 used, %u requests in an update; %u systems now", systems, first >> 10, last >> 10, asked, now); systems = first = last = asked = 0; }
}
PPU_FUNC(sub_004E0E00) { // (manager, renderer)
    const u32 m = A32(0), lr = (u32)ctx.lr;
    if (before_mode && !owed && lr == AT_DRAWING && ld8(g_mem + m + RUNS)) {
        static bool said; if (!said) { said = true; kz_log("KZ_PARTICLES_BEFORE=%d: on", before_mode); }
        owed = m; with = A32(1); let_go(m); audit::count(audit::PARTICLES_LATE); return;
    }
    if (own.on && m == owed && (lr == AT_DRAWING || (lr == AT_LOGIC && !half.second))) { if (lr == AT_LOGIC && !ld32(g_mem + m + COUNT)) carry_out(ctx, m); return; } // it has another frame
    if (m == owed && lr == AT_LOGIC && before_mode > 1) { if (before_mode == 2) last_job(m); if (!ld32(g_mem + m + COUNT)) carry_out(ctx, m); return; }
    if (m == owed) { // before the lists are done
        owed = 0; audit::count(audit::PARTICLES_FORCED); static u32 times; if (times++ < 8) kz_log("KZ_PARTICLES_BEFORE: finished early for %08X", lr);
        PPUContext c = ctx; c.r[1] -= 0x200; const u64 t = gcm_time_ns(); orig_00050580(c, base); if (const u64 n = gcm_time_ns(); audit::on && n - t > 15000) audit::put(audit::MAIN_WAIT, t, n, 0x50580);
    }
    last_job(m); note_size(m); orig_004E0E00(ctx, base); if (before_mode) before::end(); half.second = half.cut = false; half.left = 0;
}
PPU_FUNC(sub_00050580) { // waits for the draw lists of the frame; returns how long, in microseconds
    orig_00050580(ctx, base);
    if (own.on && owed && !half.second && !half.cut && half.left++ < 2) return; // (the third time: no frame has begun since, so there is nothing to wait for)
    if (const u32 m = owed; m) { owed = 0; if (ld8(g_mem + m + RUNS)) { PPUContext c = ctx; c.r[1] -= 0x200; c.r[3] = m; c.r[4] = with; c.lr = 0; sub_004E0E00(c, base); } }
}

PPU_FUNC(orig_004E0750);
PPU_FUNC(sub_004E0750) { // starts an update: (manager, about the frame: +4 its number, +20 the time since the last one)
    if (!half_rate) return orig_004E0750(ctx, base);
    const u32 m = A32(0), about = A32(1), n = ld32(P(about + 4)); const float step = ldf32(P(about + 20));
    const bool brief = frames_short(step); frame_now = n; if (brief && own.on && owed == m && !half.second && !half.cut && ctx.lr == 0x27C2A0) { half.second = true; half.behind += step; half.skips++; before::shown_in(n); return; }
    if (owed) { PPUContext c = ctx; c.r[1] -= 0x200; c.r[3] = owed; c.r[4] = with; c.lr = 0; sub_004E0E00(c, base); }
    if (half.starts++ % 4096 == 0) kz_log("KZ_PARTICLES_HALF: %u updates, %u frames without a start", half.starts, half.skips);
    stf32(P(about + 20), step + half.behind); half.behind = 0; orig_004E0750(ctx, base); stf32(P(about + 20), step);
}

PPU_FUNC(orig_004DF560);
PPU_FUNC(sub_004DF560) { // adds a job: (its parameters, 48 bytes into the manager when it is the update's)
    if ((u32)ctx.lr == 0x4E0B7C) update_starts(A32(0) - 48);
    const u32 job = A32(0), list = ld32(P(job + 0x30)), n = ld32(P(job + 0x34)), part = ((n + feeders - 1) / feeders + 31) & ~31u; // whole lines of the list, and never more parts than programs
    if (feeders < 2 || (u32)ctx.lr != 0x4E0B7C || n < 64 || n > 0x10000 || list & 15) { orig_004DF560(ctx, base); return; }
    static const u32 copies = mem_alloc_at(AREAS, (feeders - 1) * 2 * HALF) ? mem_alloc(0x10000, 0x10000) : 0; static u32 turn; // the main thread waits for all of an update before it starts the next
    static bool said; if (!said) { said = true; if (copies) kz_log("KZ_PARTICLE_FEEDERS=%u: a list of %u in parts of %u", feeders, n, part); else kz_log("KZ_PARTICLE_FEEDERS=%u: no memory for it, one program as ever", feeders); }
    if (!copies) { orig_004DF560(ctx, base); return; }
    first_record = copies + PARAMS; const u32 count = job - 48 + 0x30164, record = ld32(P(job + 4)); u32 k = 0; turn ^= 1;
    for (u32 at = 0; at < n; at += part, k++) {
        const bool last = at + part >= n; const u32 own = copies + k * APART, area = AREAS + k * 2 * HALF; memcpy(P(own), P(job), PARAMS); st32(P(own + 0x30), list + at * 4); st32(P(own + 0x34), last ? n - at : part);
        if (!last) { u8* const r = P(own + PARAMS); st32(P(own + 4), own + PARAMS); memcpy(r, P(record), 32); st32(r, area + (turn ^ 1) * HALF); st32(r + 8, area + turn * HALF); st32(r + 12, area + turn * HALF); }
        if (!last) line_update(count & ~127u, [&](u8* l) { st32(l + (count & 127), ld32(l + (count & 127)) + 1); return true; }); // before the job can end
        PPUContext c = ctx; c.r[1] -= 0x200; c.r[3] = own; orig_004DF560(c, base);
    }
}
