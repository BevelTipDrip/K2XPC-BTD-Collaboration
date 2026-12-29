// One SPU as the recompiled code sees it: local store, channels, MFC. Which programs run on it is decided elsewhere (spurs.cpp).
#pragma once
#include "runtime.h"
#include <array>
#include <kz/reservation.h>
#include <kz/spu_context.h>
#include <vector>

constexpr u32 SPU_EV_TAG = 1, SPU_EV_STALL = 2, SPU_EV_DEC = 0x20, SPU_EV_LOCKLINE = 0x400;

struct SpuThread {
    kz::SpuContext c;
    u8* ls = nullptr;
    const char* name = "";                                 // program or task, for messages
    u32 id = 0;                                            // lv2 SPU thread id
    u64 iterations = 0;

    // reservation
    u32 res_ea = 0, res_ver = 0;                           // res_ea 0 = none
    alignas(64) u8 res_data[128];
    u32 atomic_status = 0; bool atomic_ready = false;
    u32 spin_ea = 0, spin_ver = 0, spin_count = 0;         // repeated GETLLAR of an unchanged line

    // MFC tag groups and list stalls
    struct Cmd { u32 op, lsa, eal, size, tag; };
    u32 stalled = 0, stall_notify = 0;                     // tags with a stalled list; those not yet read from channel 25
    std::vector<Cmd> held;                                 // rest of stalled lists and commands ordered behind them

    u32 ev_status = 0, ev_mask = 0;
    u64 dec_base = 0;                                      // timebase at which the decrementer reads zero
    std::vector<u32> in_mbox; u32 out_mbox = 0; bool out_full = false; // in_mbox is guarded by mbox_lock in spu.cpp

    // Supplied by the scheduler.
    u32 (*ext)(SpuThread&, u32 target) = nullptr;          // spu_extern_branch
    u32 (*stop)(SpuThread&, u32 signal, u32 pc) = nullptr; // returns the next pc or kSpuExit; nullptr: every stop is fatal
    u32 (*event)(SpuThread&, u32 port, u32 d0, u32 d1) = nullptr; // sends an event through an SPU port, returns the lv2 result
    void (*line_stored)(SpuThread&, u32 line) = nullptr;   // after a conditional store to watch_line
    u32 watch_line = 0; const u8* wrote = nullptr;          // what that store put there (null: not a conditional store); res_data is what was there before
    bool (*dma)(SpuThread&, bool put, u32 lsa, u32 ea, u32 size) = nullptr; // sees every transfer first (not the atomic ones); true: done, nothing more to do
    void (*guard)(u32 ea, u32 size) = nullptr;             // job_tapes.cpp: asked before anything is read
    void (*others)(u32 ea, u32 size) = nullptr;            // the same: before a read, what others had written there by then
    const std::vector<u32>* happened = nullptr; u32 happened_at = 0; // the same: the events that the program waited for then, one after another. Nobody else is there, so it must not wait
    int half = 0;                                           // halves.h
    u32 before = 0; bool viewed = false; alignas(16) u8 view[128]; // before.h: what this program is there; its last atomic read gave it something kept, and what it was given
    u32 touch = 0;                                          // audit::TOUCH: the run whose transfers are recorded; 0: none
    std::vector<std::pair<u32, std::array<u8, 256>>>* undo = nullptr; // what each conditional store found in its line, and what it put there (tests: a trial run that must leave no trace)
    void* owner = nullptr;

    // What the job manager loads (spu.cpp, "loads"): 0 everything as it says, 1 programs without what nobody reads, 2 also: large inputs only when a job may read them
    int loads = 0; const kz::SpuProgram* image = nullptr; u32 image_ea = 0, image_ls = 0; // the program being loaded
    struct Later { u32 ls, ea, size; const kz::SpuProgram* of; u32 no; bool used; } later[48]; u32 later_no = 0; const kz::SpuProgram* loading = nullptr; u32 later_n = 0; // inputs that are still only in main memory, and the program they were to be loaded for: the last one that was. used: its job is over. The next job of the same program may still find it there (the job manager does not load again what the job before had), for everybody else it is gone once their job has something else at its place
    bool in_place = false;                                 // what is loaded now is for a program that is done natively: it reads its inputs where they lie
    struct Tape* tape = nullptr;                           // KZ_JOBCHECK
    void (*got)(SpuThread&, u32 lsa, u32 ea, u32 size) = nullptr; // after data of more than 16 bytes was loaded (needs c.mem = nullptr: every transfer through the runtime)
    struct { float scale, console, plane[6][4], eye[3], times, plus; u32 chunk; bool loose; u8* mem; } detail; // LEVEL OF DETAIL above 100 % (spurs.cpp, detail_got)
};
inline bool spu_dma_fits(u32 lsa, u32 ea, u32 size) { return size <= 0x4000 && !(size < 16 ? (size & (size - 1)) || ((lsa ^ ea) & 15) || (ea & (size - 1)) : ((size | lsa | ea) & 15)); }
void spu_settle(SpuThread& t);                             // brings those inputs into the local store
void spu_settle_for(SpuThread& t, const kz::SpuProgram& p); // before p runs: all but what is there for a program that reads it where it lies
extern const bool spu_loads_checked; void spu_loads_check(SpuThread& t, const kz::SpuProgram& p); // KZ_LOADS_CHECK
void spu_forget_used(SpuThread& t, const kz::SpuProgram& p); // before p runs: what jobs of other programs have had where p has something else
const u8* spu_input(SpuThread& t, u32 ls, u32 size);       // where what belongs there lies: in main memory, if it has not been brought
extern bool spu_probes_in_place;                           // spu_native.cpp: the light probe program finds its large input in main memory
u32 spu_job_check(SpuThread& t, const kz::SpuProgram& p, u32 base, u32 target, u32 ret); // KZ_JOBCHECK: spu_run, twice
extern const bool spu_jobs_checked;
extern u8* spu_direct;                                      // SpuContext::mem while a program runs: main memory, or null when every transfer is to be counted

SpuThread* spu_new(const char* name);                      // allocates local store; zeroed
void spu_delete(SpuThread* t);
void spu_reset(SpuThread& t);                              // registers, channels, reservation; not local store
void spu_mbox_push(SpuThread& t, u32 v);                   // sys_spu_thread_write_spu_mb
void spu_bind(SpuThread* t);                               // the SPU this host thread runs, for crash reports
[[noreturn]] void spu_die(SpuThread& t, const char* fmt, ...);

inline SpuThread& spu_of(kz::SpuContext& c) { return *(SpuThread*)c.user; }
inline u32 ls32(const SpuThread& t, u32 a) { return ld32(t.ls + a); }
inline void ls_w32(SpuThread& t, u32 a, u32 v) { st32(t.ls + a, v); }

// ---- guest lines, for native code that shares structures with SPU programs
// Runs f(line pointer) with conditional stores to the line excluded; f returns false if it changed nothing.
extern void (*line_others)(u32 ea, u32 size);               // job_tapes.cpp: SpuThread::others for native code. Null in the game
template <class F> inline bool line_update(u32 ea, F f) {
    if (line_others) [[unlikely]] line_others(ea & ~127u, 128);
    auto& w = kz::res_word(ea); u32 v = kz::res_lock(w);
    bool changed = f(g_mem + (ea & ~127u)); kz::res_unlock(w, v, changed); return changed;
}
// Consistent copy of a line with respect to conditional stores. Returns its version.
u32 line_read(u32 ea, void* out);
// Atomic operation on one guest word that conditional stores must not miss. expect and value are in guest byte order.
inline bool guest_cas32(u32 ea, u32& expect, u32 value) {
    auto& w = kz::res_word(ea); u32 v = kz::res_lock(w);
    bool ok = std::atomic_ref<u32>(*(u32*)(g_mem + ea)).compare_exchange_strong(expect, value); kz::res_unlock(w, v, ok); return ok;
}
// Provided by imports.cpp: sends an event to an lv2 event queue as if from one of its ports.
u32 event_queue_push(u32 id, u64 source, u64 d1, u64 d2, u64 d3);
// System calls on SPU threads (spurs.cpp). False when n is none of them.
bool spu_syscall(PPUContext& ctx, u32 n);
