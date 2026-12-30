// The engine's entities hang on each other: +204 the parent, +208 the first child, +212 the next child of the same parent. SetParent (0x6793A0) keeps these lists, and has two loops that never end when one does not fit:
//  - An entity that goes away (0x679DB8) sends its children off with "while (first child) SetParent(first child, 0)". If that child says it has no parent, SetParent returns at once, and it stays the first child for ever:
//    the game stood still at the end of a Skirmish match, in the turrets of the map that was taken down (issue 171). What left such a list behind is not known; it never happened here.
//  - A child is taken out by looking for it in its parent's list, however long that takes.
// Both are looked for right where they would begin. A list that fits is never touched.
#include "replace.h"
#include "runtime.h"
#include <kz/game_link.h>
#include <kz/ppu_context.h>
constexpr u32 SET_PARENT = 0x6793A0, GOES = 0x679DB8, CHILDREN_LEAVE = 0x679EE4 /* back in the loop of 0x679DB8 */, PARENT = 204, FIRST = 208, NEXT = 212;
static PPUFunc *original, *goes_original; static thread_local u32 going; // the entity that goes away right now
static bool entity(u32 a) { return a >= 0x10000 && a < 0xE0000000 && !(a & 3); }
static PPU_FUNC(set_parent) {
    static const char* const test = getenv("KZ_TEST_LINKS"); static const bool guard = !(test && strchr(test, '-')); // tests: 1: every eighth child that leaves has forgotten its parent; 2: every eighth is in no list; with a '-': without the guard
    const u32 child = (u32)ctx.r[3], to = (u32)ctx.r[4]; const bool leaving = !to && (u32)ctx.lr == CHILDREN_LEAVE; static u32 told;
    if (test && leaving && ld32(base + child + PARENT)) { static u32 n; if (n++ % 8 == 0) { if (*test == '1') st32(base + child + PARENT, 0); else if (const u32 x = going; ld32(base + x + FIRST) == child) st32(base + x + FIRST, ld32(base + child + NEXT)); } }
    if (guard) if (const u32 from = ld32(base + child + PARENT); from && from != to) {
        u32 c = entity(from) ? ld32(base + from + FIRST) : 0; for (u32 n = 0; c != child && n < 100000 && entity(c); n++) c = ld32(base + c + NEXT);
        if (c != child) { if (told++ < 10) kz_log("entities: %08X (%08X) is not among the children of %08X (%08X): it has no parent now", child, ld32(base + child), from, entity(from) ? ld32(base + from) : 0); st32(base + child + PARENT, 0); st32(base + child + NEXT, 0); }
    }
    if (const u32 x = going; guard && leaving && !ld32(base + child + PARENT) && entity(x) && ld32(base + x + FIRST) == child) { // it would be asked again and again: the list goes on with the next that belongs here
        const u32 next = ld32(base + child + NEXT); const bool fits = entity(next) && next != child && ld32(base + next + PARENT) == x; st32(base + x + FIRST, fits ? next : 0); st32(base + child + NEXT, 0);
        if (told++ < 10) kz_log("entities: %08X (%08X) goes away, and its child %08X (%08X) knows of no parent: taken out of the list, next %08X%s", x, ld32(base + x), child, ld32(base + child), next, fits || !next ? "" : ", which does not belong here either");
    }
    original(ctx, base);
}
static PPU_FUNC(goes) { const u32 before = going; going = (u32)ctx.r[3]; goes_original(ctx, base); going = before; }
void entity_links_start() {
    for (u32 i = 0; i < kz_func_count; i++) if (kz_func_entries[i].addr == SET_PARENT) original = (PPUFunc*)kz::replace_function((void*)kz_func_entries[i].fn, (void*)&set_parent);
    for (u32 i = 0; i < kz_func_count && original; i++) if (kz_func_entries[i].addr == GOES) goes_original = (PPUFunc*)kz::replace_function((void*)kz_func_entries[i].fn, (void*)&goes);
    if (!original || !goes_original) kz_log("entities: SetParent could not be replaced");
}
