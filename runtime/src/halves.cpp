// The geometry pass (1.29). One task, elf08, writes its commands: it reads the list of visible objects and a record of each, sorts them (0.1 to 0.2 ms, nothing is written), then goes through them and writes
// (1 to 2.5 ms). The frame waits for it.
// KZ_LIST_HALVES=1: two tasks. Both sort everything, so both have the same order; the first writes the first half of it, the second the rest (spu_entered: at the start of the part that writes, the
// queue of sorted objects is cut).
// Arguments: {list, its length, parameters | flags, description of where the commands go}. The description (144 bytes): +0 the blocks of memory for a frame's commands and vertices: their number, size, table of marks,
// address and offset for the card; +18 the label that says how far the card is, +1C the frame; +30 the gate; +34 where the card goes after the last command; +44 the first command's place, +48 the end of that block;
// +4C, +50, +54 the mark of that block, the lowest and the highest for this task (a block is free when the label has passed its mark).
// A gate: {a jump to itself, how many still write, the jump that replaces it, 0}. Each block that follows the first begins with one, so the card's queue can work on a block while the next is written.
// So the second task gets a block with a gate of its own; the first one's last command jumps there, and the second one's to where the first's would have. Each has its part of the marks: with the same ones, the card
// passing the first half's would free the second half's blocks.
// At its end a task counts down two counters (parameters +AD8 and +308), so they go up by one. The first also starts the lights (+ADC not 0), as it would alone.
#include "halves.h"
#include "gcm.h"
#include "audit.h"
#include <atomic>
#include <cstring>
#include <kz/spu_ops.h>

const bool halves_on = [] { const char* e = getenv("KZ_LIST_HALVES"); return e && *e == '1'; }();
static constexpr u32 PARAMS = 0xB00, DESC = 0x90, SLOTS = 16, FIRST = 0xC00, SECOND = 0xD00; static u32 room; // a slot: the second's parameters, both descriptions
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
static void add(u32 ea, int n) { line_update(ea & ~127u, [&](u8* l) { st32(l + (ea & 127), ld32(l + (ea & 127)) + n); return true; }); }

bool halves_make(const u8* args, u8* first, u8* second) {
    static std::atomic<u32> odd{ 0 }, count{ 0 }; auto strange = [&](const char* what, u32 v) { if (odd++ < 10) kz_log("KZ_LIST_HALVES: one task as always: %s %X", what, v); return false; };
    u32 a[4]; for (u32 k = 0; k < 4; k++) a[k] = ld32((u8*)args + k * 4);
    if (a[1] < 128) return false; if (a[2] & 15 || a[3] & 15) return strange("flags", a[2]); if (!in_memory(a[2], PARAMS) || !in_memory(a[3], DESC)) return strange("addresses", a[2]);
    const u32 p = a[2], d = a[3], gate = g32(d + 0x30), n = g32(d), size = g32(d + 4), base = g32(d + 0xC), start = g32(d + 0x44), low = g32(d + 0x50), high = g32(d + 0x54), ended = g32(p + 0xAD8), group = g32(p + 0x308);
    if (n > 256 || size != 0x40000 || !in_memory(base, n * size) || !in_memory(g32(d + 8), n * 4)) return strange("blocks", size);
    if (start - base >= n * size || (start - base) % size || g32(d + 0x48) != start + size) return strange("first block", start);
    if (!in_memory(gate, 16) || g32(d + 0x34) != gate + 12 || g32(gate + 4) != 1 || g32(gate + 8) != (0x20000000 | (start - base + g32(d + 0x10)))) return strange("gate", gate);
    if (g32(d + 0x4C) != low || high < low + 0x100 || high > 0x0FFFFF00) return strange("marks", high);
    if (!in_memory(ended, 4) || !in_memory(group, 4) || !g32(ended) || !g32(group)) return strange("counters", ended);
    static const u32 mem = [] { const u32 m = mem_alloc(0x10000, 0x10000); room = m; return m; }(); if (!mem) return strange("memory", 0);
    const u32 middle = low + (high - low) / 2, block = claim(d, (g32(d + 0x1C) & 0xF0000000) | middle); if (!block) return strange("no free block", 0);
    const u32 s = mem + count++ % SLOTS * 0x1000, d1 = s + FIRST, d2 = s + SECOND, off = block - base + g32(d + 0x10);
    memcpy(g_mem + s, g_mem + p, PARAMS); st32(g_mem + s + 0xADC, 0); // it does not start the lights
    memcpy(g_mem + d1, g_mem + d, DESC); st32(g_mem + d1 + 0x34, block); st32(g_mem + d1 + 0x54, middle - 1);
    memcpy(g_mem + d2, g_mem + d, DESC); st32(g_mem + d2 + 0x30, block); st32(g_mem + d2 + 0x44, block + 16); st32(g_mem + d2 + 0x48, block + size); st32(g_mem + d2 + 0x4C, middle); st32(g_mem + d2 + 0x50, middle);
    st32(g_mem + block, 0x20000000 | off); st32(g_mem + block + 4, 1); st32(g_mem + block + 8, 0x20000000 | (off + 16)); st32(g_mem + block + 12, 0);
    add(ended, 1); add(group, 1); std::atomic_thread_fence(std::memory_order_seq_cst);
    memcpy(first, args, 16); st32(first + 12, d1); memcpy(second, args, 16); st32(second + 8, s); st32(second + 12, d2);
    static bool said; if (!said) { said = true; kz_log("KZ_LIST_HALVES: the geometry pass in two halves (%u objects, marks %X to %X, %X to %X)", a[1], low, middle - 1, middle, high); }
    audit::count(audit::LIST_HALVES); return true;
}
int halves_part(const u8* args) { const u32 d = ld32((u8*)args + 12) - room; return !room || d >= SLOTS * 0x1000 ? 0 : (d & 0xFFF) == FIRST ? 1 : (d & 0xFFF) == SECOND ? 2 : 0; }
void halves_undo(const u8* first) { // its own way out of the gate again; the block stays marked for this frame
    const u32 d1 = ld32((u8*)first + 12), s = d1 - FIRST, gate = g32(d1 + 0x30); st32(g_mem + d1 + 0x34, gate + 12); add(g32(s + 0xAD8), -1); add(g32(s + 0x308), -1); st32(g_mem + d1 + 0x54, g32(s + SECOND + 0x54));
}

void kz::spu_entered(SpuContext& c, uint32_t pc) { // elf08, 0abc8: (.., the queue of sorted objects {address, room, next, end}, ..)
    SpuThread& t = spu_of(c); if (!t.half || pc != 0xABC8) return;
    const u32 q = spu_word0(c.r[4]) & kSpuLsMask, next = ls32(t, q + 8), end = ls32(t, q + 12); if (end < next || end - next > 0x4000) spu_die(t, "KZ_LIST_HALVES: a queue from %u to %u", next, end);
    const u32 middle = next + (end - next) / 2; ls_w32(t, q + (t.half == 1 ? 12 : 8), middle);
}
