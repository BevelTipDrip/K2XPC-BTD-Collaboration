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
// The blocks are shared by all that is made for a frame, and at a card some frames behind 60 to 76 of the 90 are in use: often there was none left for the second task, and one did it all, in frames that were long already. So all
// but the first task get a description of other blocks: memory at the top of the game's heap, which the card sees with the same distance between the two addresses, and a table of marks of its own. The label is the card's.
// At its end a task counts down two counters (parameters +AD8 and +308), so they go up by one. The first also starts the lights (+ADC not 0), as it would alone.
#include "halves.h"
#include "gcm.h"
#include "audit.h"
#include "native.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <kz/spu_ops.h>

const u32 halves_on = [] { const char* e = getenv("KZ_LIST_HALVES"); const int v = e ? atoi(e) : 0; return v < 1 ? 0u : v == 1 ? 2u : v > 4 ? 4u : (u32)v; }();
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
static constexpr u32 OURS = 0x2D000000, OURS_SIZE = 0x1000000, BLOCK = 0x40000, FOR_LISTS = 40; static u32 ours; // our table of marks. The first 40 blocks are for the parts of the geometry pass, the rest for those of the shadows (below)
static bool our_blocks(u32 d, bool begins) { // d: the engine's description; begins: a frame's geometry pass does. false: there are none
    static bool tried; const u32 apart = g32(d + 0xC) - g32(d + 0x10); if (!tried) { tried = true; const bool on = [] { const char* e = getenv("KZ_LIST_BLOCKS"); return !e || *e != '0'; }();
        if (on && gcm_map_extra(OURS, OURS - apart, OURS_SIZE)) ours = mem_alloc(0x10000, 0x10000); if (on) kz_log(ours ? "KZ_LIST_HALVES: blocks of their own for the parts, %08X for the card" : "KZ_LIST_HALVES: no memory of their own for the parts", OURS - apart); }
    if (!ours) return false; if (!begins) return true; const u32 now = g32(d + 0x1C) >> 28, card = g32(g32(d + 0x18)) >> 28, behind = (now - card) & 15; // the engine does this for its own table at the start of a frame: a mark that grows old would count as ahead
    // Only if it still has that mark: a task may have taken the block since. (Without that, and when the shadows' parts did it too, in the middle of a frame, two tasks now and then got the same block. Job lists lie in them as well: written over, a job crashed.)
    for (u32 i = 0; i < FOR_LISTS; i++) { const u32 ea = ours + i * 4, e = g32(ea); if (((now - (e >> 28)) & 15) <= behind || e == card << 28) continue; line_update(ea & ~127u, [&](u8* l) { if (ld32(l + (ea & 127)) != e) return false; st32(l + (ea & 127), card << 28); return true; }); }
    return true;
}
static void to_ours(u32 d) { const u32 apart = g32(d + 0xC) - g32(d + 0x10); st32(g_mem + d, FOR_LISTS); st32(g_mem + d + 8, ours); st32(g_mem + d + 0xC, OURS); st32(g_mem + d + 0x10, OURS - apart); }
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
    static u32 other; if (!other && !(other = mem_alloc(0x10000, 0x10000))) return strange("memory", 1); memcpy(g_mem + other, g_mem + d, DESC); if (our_blocks(d, true)) to_ours(other); // where the blocks of the others come from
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
    audit::count(audit::LIST_HALVES); return got;
}
int halves_part(const u8* args) { const u32 at = ld32((u8*)args + 12), d = at - room; if (!room || d >= SLOTS * SLOT) return 0; const u32 k = d % SLOT; return k < DESCS || (k - DESCS) & 0xFF ? 0 : (int)(((k - DESCS) / 0x100 + 1) << 8 | g32(at + 0xF0)); }
void halves_undo(const u8* all, u32 made, u32 parts) { // the last one made goes where the last of all would have gone, and may use the marks of the rest; their blocks stay marked for this frame
    const u32 e = ld32((u8*)all + (made - 1) * 16 + 12), l = ld32((u8*)all + (parts - 1) * 16 + 12), s = e & ~(SLOT - 1); st32(g_mem + e + 0x34, g32(l + 0x34)); st32(g_mem + e + 0x54, g32(l + 0x54));
    for (u32 k = 0; k < made; k++) st32(g_mem + ld32((u8*)all + k * 16 + 12) + 0xF0, made); add(g32(s + 0xAD8), (int)made - (int)parts); add(g32(s + 0x308), (int)made - (int)parts);
}

// KZ_SHADOW_PARTS: the sun's shadow maps (1.29). One task, elf06 with {description, 0, parameters, counter}, writes all their commands and is the last that a frame waits for: 0.7 to 0.8 ms. It takes the list of what casts shadows
// (parameters +78: how many, +7C: where: at the beginning of a block, which is its first one; once it has read the list it writes its commands over it) from front to back, puts each into the lists of the steps it falls into (+590: how many steps, three), then writes the commands of one step after the other. For step k, +570 + 4k is a jump to
// itself among the card's commands, which the task replaces by a jump to what it has written, and +580 + 4k is where that goes on.
// In parts: each has its own piece of the list, at the beginning of a block of its own, for all steps. A step's commands are then in as many pieces, one behind the other in the list's order: what one part has written ends in a gate, 16 bytes with a jump to itself, which the
// next part takes for its +570. Each step begins with clearing its map (0B6C0): only the first part does that (shadows_later).
// The blocks: All but the last part write to blocks of their own: each of four frames in turn has five, and a table of marks in which only these are free. They have the lower marks: the card gets to a later part's
// commands of one step before an earlier part's of the next, so its label must never be past a mark of the engine's blocks that is still to come. The block with the list, which the last part goes on with,
// has a mark above all of the sun's (702 with 601 to 700): it is not free before the card is through with them. If it ever has not, one task does it all.
// 0: one task; 2 or 3 parts; 12, 13: the same, by turns of two seconds (for measuring).
const u32 shadow_parts = [] { const char* e = getenv("KZ_SHADOW_PARTS"); const int v = e ? atoi(e) : 0; return v == 2 || v == 3 || v == 12 || v == 13 ? (u32)v : 0u; }();
u64 gcm_time_ns();
static u32 shadow_mem; static constexpr u32 PART = 0x600, SUN_PLACE = 0x2000, SUN_PLACES = 4;
bool shadows_later(const u8* args) { const u32 at = ld32((u8*)args + 8) - shadow_mem; return shadow_mem && at < SUN_PLACES * SUN_PLACE && at % SUN_PLACE >= PART; } // is this a part after the first?
u32 shadows_make(const u8* args, u8* all) {
    static std::atomic<u32> odd{ 0 }; auto strange = [&](const char* what, u32 v) { if (odd++ < 10) kz_log("KZ_SHADOW_PARTS: one task as always: %s %X", what, v); return 1u; };
    static constexpr u32 SIZE = 0x5A0, PLACES = SUN_PLACES, PLACE = SUN_PLACE, FIRST = FOR_LISTS + 1, EACH = 5; // of a place: the parameters of up to three parts, two descriptions, two tables of marks. EACH: blocks for a place
    u32 a[4]; for (u32 k = 0; k < 4; k++) a[k] = ld32((u8*)args + k * 4); if (a[1]) return 1; const u32 d = a[0], p = a[2]; // (with a[1] it is a lamp's)
    if (!in_memory(d, DESC) || !in_memory(p, SIZE) || p & 15) return strange("addresses", p); u32& mem = shadow_mem; if (mem && p - mem < PLACES * PLACE) return 1; // one of ours
    const u32 n = g32(p + 0x78), list = g32(p + 0x7C), steps = g32(p + 0x590), low = g32(p + 0x18), high = g32(p + 0x1C), counter = a[3]; u32 parts = std::min(shadow_parts % 10, n / 64); if (parts < 2 || (shadow_parts > 10 && gcm_time_ns() / 2000000000 % 2 == 0)) return 1;
    if ((g32(p) & 15) != 15 || g32(p + 4) || g32(p + 8) || g32(p + 12) || g32(p + 16)) return strange("a gate of its own", g32(p)); if (n > 0x1000 || !in_memory(list, BLOCK) || (list - g32(d + 0xC)) % BLOCK) return strange("list", list); if (!steps || steps > 4) return strange("steps", steps);
    if (g32(p + 0x14) != low || high < low + 0x60 || high > 0x0FFFFF00) return strange("marks", high); if (!in_memory(counter, 4) || !g32(counter)) return strange("counter", counter); if (g32(d + 4) != BLOCK) return strange("blocks", g32(d + 4));
    for (u32 k = 0; k < steps; k++) if (const u32 at = g32(p + 0x570 + k * 4), on = g32(p + 0x580 + k * 4); !in_memory(at, 4) || !in_memory(on, 4)) return strange("no place in the commands for step", k);
    if (!our_blocks(d, false)) return strange("memory", 0); if (!mem && !(mem = mem_alloc(PLACES * PLACE, 0x10000))) return strange("memory", 1);
    const u32 now = g32(d + 0x1C) >> 28, card = g32(g32(d + 0x18)) >> 28; static u32 before = ~0u; if (((now - card) & 15) > 2 || now == before) return 1; before = now; // what was written four frames ago is done; one sun to a frame
    const u32 entry = g32(d + 8) + (list - g32(d + 0xC)) / BLOCK * 4, had = g32(entry); if (had >> 28 != now || (had & 0x0FFFFFFF) <= high) return strange("the list's block has the mark", had);
    static u32 most = 3; if (parts > most) parts = most; const u32 apart = g32(d + 0xC) - g32(d + 0x10), slot = now % PLACES, s = mem + slot * PLACE, gates = OURS + FOR_LISTS * BLOCK + slot * 0x100;
    static struct { u32 parts = 0; } was[PLACES]; if (const u32 w = was[slot].parts) for (u32 j = 0; j + 1 < w; j++) { // what the parts took four frames ago: only their own, and was there one left?
        const u32 table = s + 0x1400 + j * 0x100, each = EACH / (w - 1), first = FIRST + slot * EACH + j * each; u32 left = 0; for (u32 i = 0; i < OURS_SIZE / BLOCK; i++) { const u32 e = g32(table + i * 4) & 0x0FFFFFFF; if (i > first && i < first + each) left += !e; else if (e != 0x0FFFFFFF) strange("a part took a block that is not its own", i); }
        if (!left && most > w - 1 && w > 2) { most = w - 1; kz_log("KZ_SHADOW_PARTS: the blocks of %u parts are all in use: %u from here on", w, most); if (parts > most) parts = most; } }
    const u32 blocks = EACH / (parts - 1), range = 0x20 / (parts - 1); was[slot].parts = parts;
    for (u32 j = 0; j < parts; j++) {
        const u32 q = s + j * PART, from = n * j / parts & ~3u, to = j + 1 < parts ? n * (j + 1) / parts & ~3u : n; memcpy(g_mem + q, g_mem + p, SIZE); const u32 mine = FIRST + slot * EACH + j * blocks, own = j + 1 < parts ? OURS + mine * BLOCK : list; memmove(g_mem + own, g_mem + list + from * 4, (to - from) * 4); st32(g_mem + q + 0x78, to - from); st32(g_mem + q + 0x7C, own); // (the last part's goes to the front of the old place, when the others have theirs)
        for (u32 k = 0; k < steps; k++) { // the gate behind part j of step k: gates + j * 40 + k * 10
            if (j) st32(g_mem + q + 0x570 + k * 4, gates + (j - 1) * 0x40 + k * 16);
            if (j + 1 < parts) { const u32 g = gates + j * 0x40 + k * 16; for (u32 i = 4; i < 16; i += 4) st32(g_mem + g + i, 0); st32(g_mem + g, 0x20000000 | (g - apart)); st32(g_mem + q + 0x580 + k * 4, g); }
        }
        memcpy(all + j * 16, args, 16); st32(all + j * 16 + 8, q); if (j + 1 == parts) { st32(g_mem + q + 0x14, low + 0x20); st32(g_mem + q + 0x18, low + 0x20); break; } // the engine's blocks, the higher marks
        const u32 e = s + 0x1200 + j * 0x100, table = s + 0x1400 + j * 0x100, mark = low + j * range; st32(g_mem + q + 0x14, mark); st32(g_mem + q + 0x18, mark); st32(g_mem + q + 0x1C, mark + range - 1);
        memcpy(g_mem + e, g_mem + d, DESC); to_ours(e); st32(g_mem + e, OURS_SIZE / BLOCK); st32(g_mem + e + 8, table); st32(all + j * 16, e); for (u32 i = 0; i < OURS_SIZE / BLOCK; i++) st32(g_mem + table + i * 4, i > mine && i < mine + blocks ? card << 28 : now << 28 | 0x0FFFFFFF); // (the first is taken: the list is there)
    }
    add(counter, (int)parts - 1); std::atomic_thread_fence(std::memory_order_seq_cst);
    static bool said; if (!said) { said = true; kz_log("KZ_SHADOW_PARTS: the sun's shadow maps in %u parts (%u things that cast shadows, %u steps, marks from %X to %X)", parts, n, steps, low, high); } return parts;
}

static bool no_clear(native::Call& c) { return c.t.half == SHADOW_LATER; } // (the original clears)
static const native::Add clears({ "elf06", 0xB6C0, "KZ_SHADOW_PARTS", "clearing a shadow map once", no_clear });

void kz::spu_entered(SpuContext& c, uint32_t pc) { // elf08, 0abc8: (.., the queue of sorted objects {address, room, next, end}, ..)
    SpuThread& t = spu_of(c); if (!t.half || t.half == SHADOW_LATER || pc != 0xABC8) return;
    const u32 q = spu_word0(c.r[4]) & kSpuLsMask, next = ls32(t, q + 8), end = ls32(t, q + 12); if (end < next || end - next > 0x4000) spu_die(t, "KZ_LIST_HALVES: a queue from %u to %u", next, end);
    const u32 k = (u32)t.half >> 8, parts = (u32)t.half & 255, n = end - next; ls_w32(t, q + 8, next + n * (k - 1) / parts); ls_w32(t, q + 12, next + n * k / parts);
}
