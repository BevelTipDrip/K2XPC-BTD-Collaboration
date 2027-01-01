// The job manager of the SPUs (WWS, program policy0), natively, for jobs that are done natively themselves (native.h, "whole jobs"). KZ_MANAGER_NATIVE=1, spurs.cpp.
//
// For each job the translated manager takes an entry from a list in the game's memory, reads its commands, finds room for what they name, loads program and inputs into the local store, runs the program, stores, and reports. A native job
// wants next to nothing of that: its arguments, and where its inputs lie in memory. What counts is what others see: the list, and the number that wakes workers. That is here, and as the original does it (docs/SPURS.md, "WWS job manager"):
//
//   the list       128 bytes: +8 which of four arrays is in use; +30 + 4k where it lies; +40 + 16k a row of 16-bit numbers: announced (by whoever puts jobs there), taken, and for each worker the first job that it has not finished, FFFF: none.
//                  Who waits for jobs takes the smallest of taken and the workers' numbers (sub_003C9760): all before it are done. So a job is taken, and the worker's number set, in one store of 16 bytes: seen one without the other, a job that
//                  has only just been taken passes for finished. An array is emptied when all before its end are done and, if it is the one in use, the workload has no worker and its ready count is 0 (sub_003CA678).
//   an entry       {length of the commands, 1}, their address. 0: nothing is there yet. 2: wait for a counter, 3: nothing, 4: go on in another array. Those three are left to the translated manager.
//   ready count    how many workers the list could use, a byte in the first line of SPURS. Whoever finds the list empty sets it to 0 and looks once more, as a job may have come in between; if so, it is put back. Who adds a job stores the entry
//                  first and the count afterwards. So one of the two always sees the other: that needs a store that is done before the second look.
//
// The translated manager holds up to three jobs: while one runs it loads the next (taken already), and what a finished one leaves in the local store it keeps for the one after. It has neither when it starts, and it may be made to stop after any
// job, as the scheduler does when somebody else needs the worker. So this works before it starts and after it has stopped, and never inside it: it finds a list as anybody could have left it.
#pragma once
#include "spu.h"
#include <atomic>
#include <bit>
#include <intrin.h>
#include <iterator>

namespace manager {
inline u32 word(const u8* p) { return ld32((u8*)p); }

// ---- a job's commands: 8 bytes each. Known is the form that all jobs have that are done natively: rooms of one buffer, what goes into them, which are free once the job is done, and that it may begin; its arguments follow.
enum : u32 { ROOMS = 16, MOST = 0x100, LOADED = 0x8000, LISTED = 0x4000, KEPT = 0x2000 }; // what a buffer is for: it is loaded; from a list of {size, address}; it need not be if it is still there. (1000, it is stored after the job, no native job asks for)
struct Room { u32 page, kb, size, ea, how; };
struct Plan { Room room[ROOMS]; u32 made, filled, program, arguments; }; // a bit for each room; the room with the program; where the arguments begin
inline bool read(const u8* c, u32 size, Plan& p) { // false: there is something in it that is not known here
    p.made = p.filled = 0; if (size & 15 || size > MOST) return false;
    for (u32 at = 0; at < size; at += 8) {
        const u32 a = word(c + at), b = word(c + at + 4), k = a >> 5 & 15, bit = 1u << k; Room& r = p.room[k]; if (!a) continue;
        switch (a & 0xFFFFFE1F) {
        case 0x200: if (p.made & bit || (b & 0xFFFF) != 0x100) return false; r = { b >> 24, b >> 16 & 255, 0, 0, 0 }; if (r.page < 16 || r.page + r.kb > 256) return false; p.made |= bit; continue;
        case 0x600: if (k) return false; continue; // what is free afterwards: everything, here
        case 0xA00: if (!(p.filled & bit) || (r.how & (LOADED | LISTED)) != LOADED) return false; p.program = k; p.arguments = at + 23 & ~15u; return p.arguments < size; }
        if ((a & 0x31E1F) != 0x400 || b & 15 || !(p.made & bit) || p.filled & bit) return false; r.size = (a >> 18) * 16; r.ea = b; r.how = a & (LOADED | LISTED | KEPT); p.filled |= bit;
        if (r.how & LOADED ? !r.size || !r.ea || (!(r.how & LISTED) && r.size > r.kb * 1024) : r.how & LISTED) return false;
    }
    return false; // (it never says that the job may begin)
}

// The local store as a native job expects it (native.h, Job): what the manager keeps there about its rooms, for the first of its three jobs, and instead of each input a note where it lies in memory (SpuThread::later).
enum : u32 { AT_COMMANDS = 0xC00, AT_ROOMS = 0xDF0, AT_BUFFERS = 0xEB0, AT_PLACES = 0x11B0, AT_JOB = 0x12E0, AT_CONTEXT = 0x1330, AT_LIST = 0x13F0, STACK = 0x3F990 };
inline bool note(SpuThread& t, const kz::SpuProgram* p, u32 ls, u32 ea, u32 size) {
    if (t.later_n) if (auto& l = t.later[t.later_n - 1]; l.ls + l.size == ls && l.ea + l.size == ea) { l.size += size; return true; }
    if (t.later_n == std::size(t.later)) return false; t.later[t.later_n++] = { ls, ea, size, p, t.later_no++, false }; return true;
}
inline bool lay_out(SpuThread& t, const Plan& p, const kz::SpuProgram* program) { // false: a list that is not known
    u8* const ls = t.ls; memset(ls + AT_ROOMS, 0, ROOMS * 4); t.later_n = 0;
    for (u32 left = p.made; left; left &= left - 1) {
        const u32 k = (u32)std::countr_zero(left); const Room& r = p.room[k]; const bool filled = p.filled >> k & 1; st32(ls + AT_ROOMS + k * 4, r.page << 24 | r.kb << 16 | 0x100 | k); ls[AT_PLACES + k] = 0;
        st32(ls + AT_BUFFERS + k * 8, filled ? r.size << 4 : 0); st32(ls + AT_BUFFERS + k * 8 + 4, filled ? r.ea | k : k); if (!filled || !(r.how & LOADED)) continue;
        if (!(r.how & LISTED)) { if (!note(t, program, r.page << 10, r.ea, r.size)) return false; continue; }
        u32 at = 0; for (u32 i = 0; i < r.size; i += 8) { const u32 n = word(g_mem + r.ea + i), ea = word(g_mem + r.ea + i + 4); if (!n) continue; if (n & 15 || n > 0x4000 || ea & 15 || at + n > r.kb * 1024 || !note(t, program, (r.page << 10) + at, ea, n)) return false; at += n; }
    }
    return true;
}

// ---- the list
struct Entry { u32 kind, taken, at, commands, size; u64 value; };
enum Found { NOTHING, JOB, OTHER };
inline Found look(u32 list, Entry& e) { // nothing is changed
    alignas(64) u8 l[128]; line_read(list, l); e.kind = word(l + 8); if (e.kind > 3) return OTHER; const u32 array = word(l + 0x30 + e.kind * 4); if (!array || array & 7) return OTHER;
    e.taken = ld16(l + 0x42 + e.kind * 16); e.at = array + e.taken * 8; e.value = _byteswap_uint64(std::atomic_ref<u64>(*(u64*)(g_mem + e.at)).load(std::memory_order_acquire)); if (!(e.value >> 32 & 0xFFFF)) return NOTHING;
    e.commands = (u32)e.value; e.size = (u32)(e.value >> 48); return (e.value >> 32 & 0xFFFF) == 1 && e.commands && !(e.commands & 15) && e.size && e.size <= MOST ? JOB : OTHER; // (the upper four bits of the length: a kind of job)
}
inline bool take(u32 list, const Entry& e, u32 worker) { // from here on it is this worker's, and there is no way back but to do it. false: somebody else was quicker
    auto& w = kz::res_word(list); const u32 v = kz::res_lock(w); u8* const g = g_mem + list; auto* const row = (volatile long long*)(g + 0x40 + e.kind * 16); bool mine = false;
    if (word(g + 8) == e.kind && std::atomic_ref<u64>(*(u64*)(g_mem + e.at)).load(std::memory_order_relaxed) == _byteswap_uint64(e.value)) {
        alignas(16) long long was[2] = { row[0], row[1] }; // (two reads: if they do not belong together the exchange fails and says what is there)
        for (;;) {
            alignas(16) u8 r[16]; memcpy(r, was, 16); if (ld16(r + 2) != e.taken) break; st16(r + 2, (u16)(e.taken + 1)); if (ld16(r) <= e.taken) st16(r, (u16)(e.taken + 1));
            if (u8* const own = r + 4 + worker * 2; ld16(own) > e.taken) st16(own, (u16)e.taken); long long to[2]; memcpy(to, r, 16); if (_InterlockedCompareExchange128(row, to[1], to[0], was)) { mine = true; break; }
        }
    }
    kz::res_unlock(w, v, mine); return mine;
}
inline void done(u32 list, u32 kind, u32 worker) { line_update(list, [&](u8* g) { std::atomic_ref<u16>(*(u16*)(g + 0x44 + kind * 16 + worker * 2)).store(0xFFFF, std::memory_order_release); return true; }); } // (it has no other one)

// ---- the ready count of a workload
inline u8 lower(u32 spurs, u32 wid) { u8 was = 0; line_update(spurs, [&](u8* g) { was = std::atomic_ref<u8>(g[wid]).exchange(0); return was != 0; }); return was; } // an exchange also where it is 0 already: whoever looks at the list next must see what was put there before
inline bool raise(u32 spurs, u32 wid, u8 to) { bool did = false; if (to) line_update(spurs, [&](u8* g) { u8 none = 0; return did = std::atomic_ref<u8>(g[wid]).compare_exchange_strong(none, to); }); return did; } // not where somebody has set it meanwhile

// ---- one job after another
enum End { EMPTY, LEAVE, LEFT, BACK }; // the list is empty, and the ready count 0; the worker is wanted elsewhere; the next is not for this (or the list is not): the translated manager goes on; the same with the job e, which is taken already
// Host: bool known(e): can this one be done here? Everything that could be unknown is to be looked at there; the local store may be used. bool run(e): do it; false: nothing has been written and nothing asked. bool stay(): may the worker go on
// with this list? void wake(n): the ready count is n again
template <class Host> End jobs(Host& h, u32 list, u32 spurs, u32 wid, u32 worker, Entry& e) {
    for (;;) switch (look(list, e)) {
    case NOTHING: { const u8 was = lower(spurs, wid); if (look(list, e) == NOTHING) return EMPTY; if (raise(spurs, wid, was)) h.wake(was); continue; } // (another worker may take what has come: then this finds nothing, and lowers it again)
    case OTHER: return LEFT;
    case JOB: if (!h.known(e)) return LEFT; if (!take(list, e, worker)) continue; if (!h.run(e)) return BACK; done(list, e.kind, worker); if (!h.stay()) return LEAVE;
    }
}
}
