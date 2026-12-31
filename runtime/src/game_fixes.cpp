// Faults of the game itself that the console never showed, mended here.
#include "runtime.h"
#include "gcm.h"
#include "label_wait.h"
#include "threads.h"
#include "room.h"
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>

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

// ---- particles that live for less than a frame of the console: the muzzle flashes (v1.29; docs/STATUS.md 21 December 2026)
// A shot restarts the weapon's FireParticles, FirstPersonFireParticles or FirstPersonZoomedFireParticles (sub_001F8710 -> sub_001F6E98 -> sub_004DCD38). Of
// the layers of such an effect the smoke lives 0.1 to 0.4 s, but the flash itself (the arms, the core, the sparks) 0.01 to 0.03 s. A particle is drawn once
// with the age 0 and is gone at the first step in which it is older than its life. On the console a step is 1/30 s, so every flash was seen for one whole
// frame, 1/30 s, as it is at the age 0. At 120 frames a second it is seen for 1/120 s, and the rest of the shot is only the glow of the fire light.
// So a layer that lives less than 1/30 s gets a life of 0.0285 s (short enough that steps of uneven length do not add a frame), with the size and the
// colour it has at the age 0 all along (the speed must stay: the arms are drawn out along it, slowed down they are blobs): one frame at 30, two
// at 60, four at 120. At 30 frames a second the picture stays what it is. Every effect goes through here when it starts, so this holds for all weapons.
// The layers: the resource [system+130] and its [+C9C] others at [+CA0]. In each: +18 the life, +1C its variation, +28 the speed; +B0 and +240 24 times
// {life, speed, size, limit} and their variations; +A4C the size over the life, 7 pieces of {value, slope, end} and the last value; +AAC the colour over
// the life, 32 times. KZ_FLASH_HOLD=0: as the engine has it.
PPU_FUNC(orig_004DCD38); PPU_FUNC(sub_004DCD38);
static float guest_f(u32 a) { const u32 v = ld32(g_mem + a); float f; memcpy(&f, &v, 4); return f; }
static void guest_f(u32 a, float f) { u32 v; memcpy(&v, &f, 4); st32(g_mem + a, v); }
static void hold_layer(u32 r) {
    constexpr float FRAME = 1.0f / 30, LIFE = 0.0285f; const float life = guest_f(r + 0x18), var = guest_f(r + 0x1C); if (!(life > 0 && var >= 0 && life + var < FRAME) || life == LIFE) return;
    const float size = guest_f(r + 0xA4C); for (u32 i = 0; i < 7; i++) { guest_f(r + 0xA4C + i * 12, size); guest_f(r + 0xA50 + i * 12, 0); } guest_f(r + 0xAA0, size);
    const u32 colour = ld32(g_mem + r + 0xAAC); for (u32 i = 1; i < 32; i++) st32(g_mem + r + 0xAAC + i * 4, colour);
    for (u32 i = 0; i < 24; i++) { guest_f(r + 0xB0 + i * 16, LIFE); guest_f(r + 0x240 + i * 16, 0); }
    guest_f(r + 0x1C, 0); guest_f(r + 0x18, LIFE);
    static std::atomic<u32> n{ 0 }; if (const u32 k = ++n; k == 1 || getenv("KZ_FLASH_LOG")) kz_log("muzzle flashes: %.3f s of life made 1/30 s, layer %08X (%u so far)", life, r, k);
}
PPU_FUNC(sub_004DCD38) { // (particle system): starts it anew
    static const bool on = [] { const char* e = getenv("KZ_FLASH_HOLD"); return !e || *e != '0'; }();
    const auto object = [](u32 a) { return a >= 0x20000000 && a < 0x40000000 && !(a & 3); };
    if (const u32 res = on ? ld32(g_mem + (u32)ctx.r[3] + 0x130) : 0; object(res)) {
        hold_layer(res); const u32 count = ld32(g_mem + res + 0xC9C), list = ld32(g_mem + res + 0xCA0);
        if (object(list) && count <= 64) for (u32 i = 0; i < count; i++) if (const u32 r = ld32(g_mem + list + i * 4); object(r)) hold_layer(r);
    }
    orig_004DCD38(ctx, base);
}

// ---- the main thread waited for the renderer longer than it had to (v1.29; docs/SPEED.md)
// Having built a frame (sub_0053DBB8), the engine waits at the end (sub_00048AE8) until the renderer has let go of the frame before (label 0E00104B0): two frames share what the renderer reads,
// and the next one will be written over the older. That was 0.8 to 3.9 ms of doing nothing in every frame of 22 December's timeline. But first comes the game's own work on the next frame, scripts,
// animation and physics, which writes nothing the renderer reads: the first jobs that do (jm_default, jm_particles, jm_gfx) were sent off 4.3 to 7.3 ms after the frame, in all seven frames.
// So the wait happens there, or before the next frame is built, whichever comes first; mostly nothing is left of it by then. One wait at most is ever put off.
PPU_FUNC(orig_00048AE8); PPU_FUNC(sub_00048AE8); PPU_FUNC(orig_0053DBB8); PPU_FUNC(sub_0053DBB8);
std::atomic<bool> late_wait{ true }; static struct { u32 label = 0, value = 0; } put_off; // put_off: the main thread's own
void late_wait_now() { // on the main thread
    if (!put_off.label) return; const u32 ea = put_off.label, v = put_off.value; put_off.label = 0; if (ld32(g_mem + ea) >= v) return;
    WaitClock clock(&wait_main); const u64 t0 = gcm_time_ns(); while (ld32(g_mem + ea) < v) if (const u32 raw = std::atomic_ref<u32>(*(u32*)(g_mem + ea)).load(std::memory_order_seq_cst); !label_sleep()) sleep_us(30); else if (__builtin_bswap32(raw) < v) label_wait(ea, raw); timeline("late wait", v, (u32)(gcm_time_ns() - t0));
}
PPU_FUNC(sub_00048AE8) { // (renderer, number of the label, value)
    static const bool allowed = [] { const char* e = getenv("KZ_LATE_WAIT"); return !e || *e != '0'; }(); late_wait_now();
    if (!allowed || !late_wait || !thread_self() || thread_self()->name != "main") return orig_00048AE8(ctx, base);
    put_off = { ld32(base + 0xFE1194) + (u32)ctx.r[4] * ld32(base + 0xFE1198), (u32)ctx.r[5] };
}

// ---- whom to wake when a body goes (v1.29; docs/SPEED.md)
// sub_006ABD98 takes a body out of the world. Whatever lies on it or against it has to wake up, so it asks which entities touch a box around it (sub_004E7178, called from there alone), and wakes those of them that can move (+1C is 1). Havok
// answers with every triangle that the box touches, and the level is one body with all of its triangles: in the big fight that was one frame of 12 to 14 ms each time it was played, 6 of them here, on the main thread. The level does not
// move, so nothing is done with the answer. Bodies that would not be woken anyway are not looked at now. How the entity is found is taken from the engine's own collector (sub_00B5A66C, its table of functions at FB0F78).
PPU_FUNC(orig_004E7178); PPU_FUNC(sub_004E7178); PPU_FUNC(orig_00856248); PPU_FUNC(sub_00856248);
static thread_local bool to_wake = false; static std::atomic<u32> not_searched{ 0 };
static bool can_wake(u8* base, u32 body) { // a collidable: its parents, the outermost one's kind and owner, the owner's entity
    for (int i = 0; i < 8; i++) { const u32 up = ld32(base + body + 12); if (!up) break; body = up; } if (ld8(base + body + 24) != 1) return false;
    const u32 owner = body + (u32)(s32)(s8)ld8(base + body + 16), entity = owner ? ld32(base + owner + 12) : 0; return entity && ld32(base + entity + 0x1C) == 1;
}
PPU_FUNC(sub_004E7178) {
    static const bool on = [] { const char* e = getenv("KZ_WAKE_SKIP"); return !e || *e != '0'; }(); const bool was = to_wake; to_wake = on && (u32)ctx.lr == 0x6ABEF0; orig_004E7178(ctx, base); to_wake = was;
}
PPU_FUNC(sub_00856248) { // (body, another one made of many shapes, -, collector {functions, .., +C: the box})
    if (to_wake) if (const u32 to = (u32)ctx.r[6], other = (u32)ctx.r[4]; ld32(base + to) == 0xFB0F78 && ld32(base + to + 12) != other && !can_wake(base, other)) { if (KZ_WATCHES && not_searched++ < 20) kz_log("physics: a body goes; one that cannot move (%08X) is not searched for what touches it", other); return; }
    orig_00856248(ctx, base);
}

// ---- more tasks for a step of the physics (v1.29; docs/SPEED.md; spurs.cpp, physics_tasks)
// sub_004E2380 sets them up with the number 4 in five places: the task set, an array with four words for each task {the world's data, the queue of work, a stream for measurements, the helper thread}, that array's length,
// the number of tasks, and (sub_004E2B90 after it) the same for questions to the world, sub_004FB978. All that comes later goes by these: starting them, and waiting for as many to end. Only the stream belongs to one task; the
// engine makes four (sub_004E5570). Nothing is measured in the finished game, a task only reads its 48 bytes and writes 8 back, so the others get copies.
PPU_FUNC(orig_0080B880); PPU_FUNC(sub_0080B880); PPU_FUNC(orig_0080B500); PPU_FUNC(sub_0080B500); PPU_FUNC(orig_0080B298); PPU_FUNC(sub_0080B298); PPU_FUNC(orig_004FB978); PPU_FUNC(sub_004FB978);
u32 physics_tasks(); static constexpr u32 STREAM = 0x30;
static u32 physics_page(u32 streams) { // [0] an array's head, [10] six times four words, [100] the addresses of six streams, [200] the copies. streams: the engine's four addresses, or 0
    static u32 page = 0; if (!page) { page = mem_alloc(0x10000, 0x10000); if (!page) kz_fatal(nullptr, "no memory for the tasks of the physics"); mem_charge(-0x10000); }
    if (streams) for (u32 i = 0; i < 6; i++) { u32 at = ld32(g_mem + streams + (i & 3) * 4); if (i > 3 && at) { memcpy(g_mem + page + 0x200 + i * 0x80, g_mem + at, STREAM); at = page + 0x200 + i * 0x80; } st32(g_mem + page + 0x100 + i * 4, at); }
    return page;
}
PPU_FUNC(sub_0080B880) { if ((u32)ctx.lr == 0x4E2444 && (u32)ctx.r[4] == 4) ctx.r[4] = physics_tasks(); orig_0080B880(ctx, base); } // (task set, how many at a time, program, name)
PPU_FUNC(sub_0080B500) { // (task set, array of arguments {address, length, room}, program)
    const u32 n = physics_tasks(), a = (u32)ctx.r[4];
    if (n > 4 && (u32)ctx.lr == 0x4E253C && ld32(base + a + 4) == 4) {
        const u32 have = ld32(base + 0x01007288) >= 4 ? ld32(base + 0x0100728C) : 0, page = physics_page(have), from = ld32(base + a);
        for (u32 i = 0; i < n; i++) { memcpy(base + page + 0x10 + i * 16, base + from + (i & 3) * 16, 16); if (i > 3) st32(base + page + 0x18 + i * 16, have ? ld32(base + page + 0x100 + i * 4) : 0); }
        st32(base + page, page + 0x10); st32(base + page + 4, n); st32(base + page + 8, 0x80000000 | n); ctx.r[4] = page; kz_log("physics: %u tasks for a step instead of 4", n);
    }
    orig_0080B500(ctx, base);
}
PPU_FUNC(sub_0080B298) { if ((u32)ctx.lr == 0x4E2548 && (u32)ctx.r[4] == 4) ctx.r[4] = physics_tasks(); orig_0080B298(ctx, base); } // (task set, how many tasks)
PPU_FUNC(sub_004FB978) { // (queue, {world, -, number of tasks at +8, .., task set, addresses of the streams at +18}, new)
    const u32 a = (u32)ctx.r[4]; if (physics_tasks() > 4 && (u32)ctx.lr == 0x4FBAC4 && ld32(base + a + 8) == 4) { const u32 s = ld32(base + a + 0x18), page = physics_page(s); st32(base + a + 8, physics_tasks()); if (s) st32(base + a + 0x18, page + 0x100); }
    orig_004FB978(ctx, base);
}

// ---- memory to build frames in (v1.29; docs/SPEED.md)
// Commands, patched programs and particle vertices of the frames under way share 90 blocks of 256 KB. Each block has a word that says from which value of the label E0010480 on it is free again. Whoever finds none
// (sub_00A59C14, and the same loop in the SPU programs) looks again until the renderer has moved on. At 30 frames a second that is plenty. Here, in a fight, 0 to 10 of the 90 were free (recordings of
// 22 December), the particle manager looked up to 1055 times, and some 25 times in ten minutes it, its workers and the main thread all stood still for 10 ms. So there are twice as many, in memory of the runtime's own:
// the engine's 150 MB have no room for them. All programs take number, size, address and table from the pool's head, so nothing else changes. KZ_BLOCKS=90: as the engine has it.
PPU_FUNC(orig_000450C0); PPU_FUNC(sub_000450C0); u32 gcm_more_memory(u32 size); static u32 blocks_at; // the pool: [+4] address, [+8] the GPU's address, [+C] label, [+10] number, [+14] size, [+0] table
PPU_FUNC(sub_000450C0) { // (pool, number, size, address, label): sets it up
    const u32 pool = (u32)ctx.r[3]; if ((u32)ctx.r[4] == 90 && (u32)ctx.r[5] == 0x40000) {
        static const u32 want = [] { const char* e = getenv("KZ_BLOCKS"); return e ? std::clamp((u32)atoi(e), 90u, 400u) & ~3u : 180u; }();
        if (const u32 ea = want > 90 ? gcm_more_memory(want << 18) : 0) { ctx.r[4] = want; ctx.r[6] = ea; }
        blocks_at = pool; kz_log("frame memory: %u blocks of 256 KB at %08X", (u32)ctx.r[4], (u32)ctx.r[6]);
    }
    orig_000450C0(ctx, base);
}
static void blocks_watch(u8* base) { // how full it gets, looked at whenever a frame is begun
    static u32 most = 0, frames = 0; static u64 sum = 0; if (!blocks_at || !KZ_WATCHES) return; const u32 n = ld32(base + blocks_at + 16), table = ld32(base + blocks_at), label = ld32(base + 0xE0010480), l = label >> 28; if (!table || n > 400) return;
    u32 used = 0; for (u32 i = 0; i < n; i++) { const u32 v = ld32(base + table + i * 4), t = v >> 28, a = t > l ? l + 16 : l; used += a == t ? label < v : (s32)a - 10 > (s32)t; } // the test in sub_00A59C14
    most = std::max(most, used); sum += used; if (++frames == 3000) { kz_log("frame memory: %.0f of %u blocks in use when a frame is begun, at most %u", sum / 3000.0, n, most); most = frames = 0; sum = 0; }
}
PPU_FUNC(sub_0053DBB8) { late_wait_now(); blocks_watch(base); if (static bool joined; !joined && thread_self() && thread_self()->name == "main") joined = true, room_join(true); /* it keeps off the cores of geometry and the queue thread (room.cpp) */ orig_0053DBB8(ctx, base); }

// ---- surround sound: the channels of the mix (v1.29; docs/STATUS.md 21 December 2026)
// The synth ("Snd.NextSynth") keeps its output channels in a block of 256 bytes at 01092D80: +14 their number, +1C and +20 a mask (42 front left and right,
// E7 5.1, FF 7.1). Its SPU job reads the block when it starts and writes all of it back when it ends. The library starts in stereo with the first job, and
// right after that the game sets 5.1 or 7.1 (sub_00658B58 -> sub_009A6B60 -> sub_009BA668). Here that first job is still running then, and its old copy
// comes back over the new mask: sounds are panned around the listener, but only the two front channels are mixed. The library does remember the number of
// channels that was set (01092C80 +AC). So before a job starts, when none is running, the block is compared with it and set again if a job has undone it.
// KZ_SURROUND_FIX=0: as the engine has it.
PPU_FUNC(orig_009BC6C0); PPU_FUNC(sub_009BC6C0); PPU_FUNC(sub_009BA668);
PPU_FUNC(sub_009BC6C0) { // (): hands the prepared mix to the SPUs
    static const bool on = [] { const char* e = getenv("KZ_SURROUND_FIX"); return !e || *e != '0'; }();
    const u32 set = on ? ld32(g_mem + 0x01092C80 + 0xAC) : 0, mask = set == 8 ? 0xFF : set == 6 ? 0xE7 : set == 4 ? 0x66 : set == 2 ? 0x42 : 0;
    if (const u32 has = ld32(g_mem + 0x01092D80 + 0x20); mask && has != mask) {
        PPUContext c = ctx; c.r[3] = set / 2 - 1; sub_009BA668(c, base);
        kz_log("surround: the mix had channel mask %02X, set to %02X for %u channels", has, ld32(g_mem + 0x01092D80 + 0x20), set);
    }
    orig_009BC6C0(ctx, base);
}

// Online: when the host of a party is gone, the game waits 3 seconds and then joins another player's (0x4B21F0, 0x4B1388). If the network went
// down in between, the party is gone as well, and it read address 0. Without a party there is nobody to join: the network error follows by itself.
PPU_FUNC(orig_004B1118);
PPU_FUNC(sub_004B1118) {
    if (!ld32(base + ld32(base + (u32)ctx.r[3] + 8) + 24)) { kz_log("online: the party is gone, nobody to join"); return; }
    orig_004B1118(ctx, base);
}

// Closing the game from the menus after a match. When a level ends (sub_0025B958) the engine notes the name of the weapon in the player's hands, for the next level: a string at +5B28
// of the object at 011B0540 +576, with a count of its users in front of its letters. The string is a part of the weapon's data. When the whole game ends that memory is given back to
// the system first (sys_mmapper_unmap_memory), the object later (sub_0007ABD8), and its last act is to count the string down: in memory that is gone. This is the engine's own fault and
// not one of online play. On a console the program was being closed at that moment, so nobody saw it; here it ended in the message of a crash.
// Nobody needs the name any more: when its memory is gone the engine's empty string (its address is at 011B0830) takes its place.
PPU_FUNC(orig_00A6152C); PPU_FUNC(sub_00A6152C);
PPU_FUNC(sub_00A6152C) { // (object): its end
    const u32 at = (u32)ctx.r[3] + 0x5B28, name = ld32(base + at), empty = ld32(base + 0x011B0830);
    if (!readable(name) && readable(empty)) { kz_log("quit: the weapon's name for the next level was at %08X, where there is nothing any more", name); st32(base + empty, ld32(base + empty) + 1); st32(base + at, empty); }
    orig_00A6152C(ctx, base);
}
