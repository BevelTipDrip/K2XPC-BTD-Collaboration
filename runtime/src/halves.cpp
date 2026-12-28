// The geometry pass (1.29). One task, elf08, writes its commands: it reads the list of visible objects and a record of each, sorts them (0.1 to 0.2 ms, nothing is written), then goes through them and writes
// (1 to 2.5 ms). The frame waits for it.
// So up to four tasks (KZ_LIST_HALVES=n; 0: one). All sort everything, so all have the same order; with two the first writes the first half of it, the second the rest (part_begins: at the start of the part that writes, the
// queue of sorted objects is cut).
// Arguments: {list, its length, parameters | flags, description of where the commands go}. The description (144 bytes): +0 the blocks of memory for a frame's commands and vertices: their number, size, table of marks,
// address and offset for the card; +18 the label that says how far the card is, +1C the frame; +30 the gate; +34 where the card goes after the last command; +44 the first command's place, +48 the end of that block;
// +4C, +50, +54 the mark of that block, the lowest and the highest for this task (a block is free when the label has passed its mark).
// A gate: {a jump to itself, how many still write, the jump that replaces it, 0}. Each block that follows the first begins with one, so the card's queue can work on a block while the next is written.
// So the second task gets a block with a gate of its own; the first one's last command jumps there, and the second one's to where the first's would have. Each has its part of the marks: with the same ones, the card
// passing the first half's would free the second half's blocks.
// The blocks are shared by all that is made for a frame, and at a card some frames behind 60 to 76 of the 90 are in use: often there was none left for the second task, and one did it all, in frames that were long already. So all
// but the first task get a description of other blocks: memory at the top of the game's heap, which the card sees with the same distance between the two addresses, and a table of marks of its own. The label is the card's.
// At its end a task counts down two counters (parameters +AD8 and +308), so they go up by one. The first also starts the lights (+ADC not 0), as it would alone.
#include "halves.h"
#include "native.h"
#include "gcm.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <kz/spu_ops.h>

const u32 halves_on = [] { const char* e = getenv("KZ_LIST_HALVES"); const int v = e ? atoi(e) : 4; return v < 2 ? 0u : v > 4 ? 4u : (u32)v; }();
static constexpr u32 PARAMS = 0xB00, DESC = 0x90, SLOTS = 16, SLOT = 0x2000, DESCS = 0xC00; static u32 room; // a slot: the parameters of all but the first, then a description for each part
static u32 g32(u32 ea) { return ld32(g_mem + ea); }
static bool in_memory(u32 ea, u32 size) { return ea >= 0x10000 && ea < 0x40000000 && size < 0x40000000 - ea && !(ea & 3); }

static u32 claim(u32 d, u32 mark) { // a free block, as the engine's own code finds one
    const u32 n = g32(d), size = g32(d + 4), table = g32(d + 8), at = ld32(g_mem + g32(d + 0x18)), frame = at >> 28;
    for (u32 i = 0; i < n; i++) {
        const u32 ea = table + i * 4, e = g32(ea), f = e >> 28, lately = frame + (f > frame ? 16 : 0);
        if (!(f == lately ? e <= at : f + 10 >= lately)) continue; // (up to ten frames back; anything else is still to come)
        if (line_update(ea & ~127u, [&](u8* l) { if (ld32(l + (ea & 127)) != e) return false; st32(l + (ea & 127), mark); return true; })) return g32(d + 0xC) + i * size;
    }
    return 0;
}
static constexpr u32 OURS = 0x2D000000, OURS_SIZE = 0x1000000, BLOCK = 0x40000; static u32 ours; // our table of marks
static bool our_blocks(u32 d) { // before a frame's tasks; d: the engine's description. false: there are none
    static bool tried; const u32 apart = g32(d + 0xC) - g32(d + 0x10); if (!tried) { tried = true; 
        if (gcm_map_extra(OURS, OURS - apart, OURS_SIZE)) ours = mem_alloc(0x10000, 0x10000); kz_log(ours ? "KZ_LIST_HALVES: blocks of their own for the parts, %08X for the card" : "KZ_LIST_HALVES: no memory of their own for the parts", OURS - apart); }
    if (!ours) return false; const u32 now = g32(d + 0x1C) >> 28, card = g32(g32(d + 0x18)) >> 28, behind = (now - card) & 15; // the engine does this for its own table at the start of a frame: a mark that grows old would count as ahead
    for (u32 i = 0; i < OURS_SIZE / BLOCK; i++) if (const u32 e = ours + i * 4; ((now - (g32(e) >> 28)) & 15) > behind) st32(g_mem + e, card << 28);
    return true;
}
static void to_ours(u32 d) { const u32 apart = g32(d + 0xC) - g32(d + 0x10); st32(g_mem + d, OURS_SIZE / BLOCK); st32(g_mem + d + 8, ours); st32(g_mem + d + 0xC, OURS); st32(g_mem + d + 0x10, OURS - apart); }
static void add(u32 ea, int n) { line_update(ea & ~127u, [&](u8* l) { st32(l + (ea & 127), ld32(l + (ea & 127)) + n); return true; }); }

u32 halves_make(const u8* args, u8* all) {
    static std::atomic<u32> odd{ 0 }, count{ 0 }; auto strange = [&](const char* what, u32 v) { if (odd++ < 10) kz_log("KZ_LIST_HALVES: one task as always: %s %X", what, v); return 1u; };
    u32 a[4]; for (u32 k = 0; k < 4; k++) a[k] = ld32((u8*)args + k * 4); const u32 parts = std::min(halves_on, a[1] / 64);
    if (parts < 2) return 1; if (a[2] & 15 || a[3] & 15) return strange("flags", a[2]); if (!in_memory(a[2], PARAMS) || !in_memory(a[3], DESC)) return strange("addresses", a[2]);
    const u32 p = a[2], d = a[3], gate = g32(d + 0x30), n = g32(d), size = g32(d + 4), base = g32(d + 0xC), start = g32(d + 0x44), low = g32(d + 0x50), high = g32(d + 0x54), ended = g32(p + 0xAD8), group = g32(p + 0x308);
    if (n > 256 || size != 0x40000 || !in_memory(base, n * size) || !in_memory(g32(d + 8), n * 4)) return strange("blocks", size);
    if (start - base >= n * size || (start - base) % size || g32(d + 0x48) != start + size) return strange("first block", start);
    if (!in_memory(gate, 16) || g32(d + 0x34) != gate + 12 || g32(gate + 4) != 1 || g32(gate + 8) != (0x20000000 | (start - base + g32(d + 0x10)))) return strange("gate", gate);
    if (g32(d + 0x4C) != low || high < low + 0x100 || high > 0x0FFFFF00) return strange("marks", high);
    if (!in_memory(ended, 4) || !in_memory(group, 4) || !g32(ended) || !g32(group)) return strange("counters", ended);
    static const u32 mem = [] { const u32 m = mem_alloc(SLOTS * SLOT, 0x10000); room = m; return m; }(); if (!mem) return strange("memory", 0);
    static u32 other; if (!other && !(other = mem_alloc(0x10000, 0x10000))) return strange("memory", 1); memcpy(g_mem + other, g_mem + d, DESC); if (our_blocks(d)) to_ours(other); // where the blocks of the others come from
    const u32 step = (high - low) / parts; u32 block[4] = {}, got = 1; for (; got < parts; got++) if (!(block[got] = claim(other, (g32(d + 0x1C) & 0xF0000000) | (low + got * step)))) break;
    if (got < 2) return strange("no free block", 0); // (with fewer blocks than parts: fewer parts)
    const u32 s = mem + count++ % SLOTS * SLOT; memcpy(g_mem + s, g_mem + p, PARAMS); st32(g_mem + s + 0xADC, 0); // they do not start the lights
    for (u32 k = 0; k < got; k++) {
        const u32 e = s + DESCS + k * 0x100, off = block[k] - base + g32(d + 0x10); memcpy(g_mem + e, g_mem + (k ? other : d), DESC); st32(g_mem + e + 0xF0, got);
        if (k) { st32(g_mem + e + 0x30, block[k]); st32(g_mem + e + 0x44, block[k] + 16); st32(g_mem + e + 0x48, block[k] + size); st32(g_mem + e + 0x4C, low + k * step); st32(g_mem + e + 0x50, low + k * step);
            st32(g_mem + block[k], 0x20000000 | off); st32(g_mem + block[k] + 4, 1); st32(g_mem + block[k] + 8, 0x20000000 | (off + 16)); st32(g_mem + block[k] + 12, 0); }
        if (k + 1 < got) { st32(g_mem + e + 0x34, block[k + 1]); st32(g_mem + e + 0x54, low + (k + 1) * step - 1); }
        memcpy(all + k * 16, args, 16); if (k) st32(all + k * 16 + 8, s); st32(all + k * 16 + 12, e);
    }
    add(ended, (int)got - 1); add(group, (int)got - 1); std::atomic_thread_fence(std::memory_order_seq_cst);
    static bool said; if (!said) { said = true; kz_log("KZ_LIST_HALVES: the geometry pass in %u parts (%u objects, marks from %X to %X, %X each)", got, a[1], low, high, step); }
    return got;
}
int halves_part(const u8* args) { const u32 at = ld32((u8*)args + 12), d = at - room; if (!room || d >= SLOTS * SLOT) return 0; const u32 k = d % SLOT; return k < DESCS || (k - DESCS) & 0xFF ? 0 : (int)(((k - DESCS) / 0x100 + 1) << 8 | g32(at + 0xF0)); }
void halves_undo(const u8* all, u32 made, u32 parts) { // the last one made goes where the last of all would have gone, and may use the marks of the rest; their blocks stay marked for this frame
    const u32 e = ld32((u8*)all + (made - 1) * 16 + 12), l = ld32((u8*)all + (parts - 1) * 16 + 12), s = e & ~(SLOT - 1); st32(g_mem + e + 0x34, g32(l + 0x34)); st32(g_mem + e + 0x54, g32(l + 0x54));
    for (u32 k = 0; k < made; k++) st32(g_mem + ld32((u8*)all + k * 16 + 12) + 0xF0, made); add(g32(s + 0xAD8), (int)made - (int)parts); add(g32(s + 0x308), (int)made - (int)parts);
}

static bool part_begins(native::Call& a) { // elf08, 0abc8: the translated function goes on after this; (.., the queue of sorted objects {address, room, next, end}, ..)
    using namespace kz; SpuContext& c = a.c; SpuThread& t = a.t; if (!t.half) return false;
    const u32 q = spu_word0(c.r[4]) & kSpuLsMask, next = ls32(t, q + 8), end = ls32(t, q + 12); if (end < next || end - next > 0x4000) spu_die(t, "KZ_LIST_HALVES: a queue from %u to %u", next, end);
    const u32 k = (u32)t.half >> 8, parts = (u32)t.half & 255, n = end - next; ls_w32(t, q + 8, next + n * (k - 1) / parts); ls_w32(t, q + 12, next + n * k / parts); return false;
}
static const native::Add starts({ "elf08", 0xABC8, "KZ_LIST_HALVES", "geometry's list, the part that writes", part_begins });
