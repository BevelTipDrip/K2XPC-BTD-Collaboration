// Scene data as it was before this frame's particle update (KZ_PARTICLES_BEFORE, particles.cpp). The programs of the update (wws01, wws02, wws03) change the particle systems while the draw lists are made
// from them. So before one of them writes to a byte for the first time in an update, what was there is kept, and the programs that make the draw lists read that instead: the state that the last update
// left, whole, however far this one is. What those programs write themselves goes to memory and to what is kept.
// Only scene data (LOW and up): below are the job lists, counters and the ring with each frame's vertices and commands, which everybody must see as they are. Writes over 256 bytes are particles, which only
// the update reads (kb, particles-before).
// The scene's object of a particle system has at +18 the number of the update that last did it (wws03 stores it there), and elf13 leaves out a system that is not of this frame. What is kept is of the update before, so a
// system done then passes for this frame's (stamp). One that is new comes a frame later, one that has ended goes a frame later.
#pragma once
#include "spu.h"
#include <atomic>

namespace before {
constexpr u32 LOW = 0x21A00000, END = 0x40000000, LINES = (END - LOW) / 128, MOST = 0x10000;
constexpr u32 OWN = 0x2E000000, OWN_SIZE = 0x1000000; // the particles' own vertices (KZ_PARTICLES_HALF, particles.cpp): not scene data
enum : u32 { NONE, WRITES, READS, READS_ALL }; // READS_ALL: its atomic reads too (elf13 marks the systems it sees; the other programs' atomic lines are counters)
extern bool on;                        // KZ_PARTICLES_BEFORE
extern std::atomic<bool> active;       // from the start of an update until it is finished
extern std::atomic<u64> bits[(LINES + 63) / 64]; // the lines kept
extern std::atomic<u8> dirty[(LINES + 4095) / 4096]; // for each 512 KB of memory: is any of its lines kept? Set before the line's own bit. 1 KB to look at, where the bits are 500
u32 role(const char* program);
void begin(u32 update, u32 last); void end(); // main thread; neither an update nor draw lists run at begin. update: its number, +30170 of the manager; last: that of the update shown meanwhile
void shown_in(u32 frame);              // main thread, no draw lists run: the lists that follow are of this frame, though the update began in an earlier one
void keep(u32 ea, u32 size, const u8* was = nullptr, const u8* val = nullptr); // before the write; was, val: a conditional store of a line: only what differs
bool show_kept(u8* to, u32 ea, u32 size); // over what was just read; true: something was kept
void add_kept(u32 ea, const u8* from, const u8* unchanged, u32 size); // after a write of the draw lists; unchanged: bytes equal to these are left alone (or null)
void stamp(u8* object, u32 ea);         // the first 64 bytes of an object, just read by elf13
u32 kept();                            // lines, in this update
inline bool any(u32 ea, u32 size) {
    if (!active.load(std::memory_order_relaxed) || ea - LOW >= END - LOW) return false;
    std::atomic_signal_fence(std::memory_order_seq_cst); // the bits are read after the data
    const u32 from = (ea - LOW) >> 7, to = (ea + size - 1 - LOW) >> 7; if (!dirty[from >> 12].load(std::memory_order_acquire) && !dirty[to >> 12].load(std::memory_order_acquire)) return false; // (no transfer is larger than 16 KB)
    for (u32 l = from, e = to; l <= e; l++) if (bits[l >> 6].load(std::memory_order_acquire) >> (l & 63) & 1) return true;
    return false;
}
}
