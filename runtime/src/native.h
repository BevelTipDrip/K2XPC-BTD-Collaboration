// Functions of SPU programs, done natively.
//
// A translated SPU program does what the console did, one instruction after another, in a memory of its own that it fills and empties by copying. Where that takes long, a function of it can be written anew in C++. This is what such a
// function needs around it: it is found when the program calls the original, it can be switched off, and it can be checked against the original while the game runs. Nothing in here is of one game.
//
// To write one:
//   1. Find it: the program and the address of the function. The game code stays as it is: the translated function is replaced when it is loaded (replace.h, docs/NATIVE.md).
//      Not a very small one: the compiler builds those into their callers, which then never come here. clang-cl .. -clang:-Rpass=inline (without -w) on the file in generated/spu names what it has built in.
//   2. Write it: bool f(native::Call& a). a.word(3), a.vec(4) are the arguments as the program has them in r3, r4 ..; a.at(address) is the local store there, which is big-endian (ld32, st32, a.quad). Results go where the original puts
//      them. false: this call is left to the original (a case that is not handled). r0, r1 and r80 to r127 must be as they were; what the original leaves in other registers or below the caller's stack nobody may use.
//   3. static const native::Add mine({ "wws05", 0x4C98, "KZ_LIGHT_PROBES", "light probe", f, results });
//      results says for a call which parts of the local store are its result, and how near is near enough.
// KZ_LIGHT_PROBES=1 then uses it. KZ_NATIVE_CHECK=n: every n-th call of each function is done twice, first here, then, from the same state, by the original, whose result is kept. What is different, how often, and how long each takes is in
// the log. What it wrote elsewhere in the local store is mentioned too: scratch room that nobody reads, or a result that was forgotten.
#pragma once
#include "before.h"
#include "spu.h"
#include <immintrin.h>
#include <initializer_list>
#include <vector>

namespace native {
struct Call {
    kz::SpuContext& c; SpuThread& t; u8* const ls;
    u32 word(u32 r) const { return kz::spu_word0(c.r[r]); }                                               // the first word of a register
    __m128 vec(u32 r) const { return _mm_castsi128_ps(_mm_shuffle_epi32(c.r[r], 0x1B)); }                 // its first word comes first
    u8* at(u32 address) const { return ls + (address & kz::kSpuLsMask); }
    static __m128 quad(const u8* p) { return _mm_castsi128_ps(_mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)p), _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12))); } // four floats from big-endian memory
    static void store(u8* p, __m128 v) { _mm_storeu_si128((__m128i*)p, _mm_shuffle_epi8(_mm_castps_si128(v), _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12))); }
    void put(u32 from, u32 ea, u32 size, u32 tag) { c.mfc = { from, 0, ea, size, tag }; spu_mfc_command(c, 0x20); } // to the game's memory; done when it returns
};
struct Part { enum How { EXACT, BYTES, FLOATS } how; u32 at, size; float near = 0; }; // BYTES: each may be `near` more or less; FLOATS: off by `near` of the largest of them
using Parts = std::vector<Part>;
struct Function {
    const char *program; u32 pc; const char *setting, *name; bool (*run)(Call&);
    void (*results)(Call&, Parts&) = nullptr; // called before the function runs. null: it is checked in a way of its own
    u32 stack = 0x1000;                       // so far below the caller's stack pointer the original writes
};
struct Add { Add(const Function& f); };

// A whole job, done natively: nothing of it is copied into the local store and back. That is what a program is written anew for: the way in and out of a function costs, and the copies push the data of everybody else out of the cache.
//   1. What the job gets and leaves: kb docs/spu-rewrite.md; kz2 --play-tapes plays real ones without the game.
//   2. bool f(native::Job& j). j.context is the local store address of the job's context ($3), as the job manager has laid it out, with what it loaded for the job: j.ls32(address) in the context and the few words below 4000; the large inputs with j.input(address, size). Everything else is read where it lies: j.in(ea).
//   3. Results: u8* p = j.out(ea, size); write there; j.wrote(ea, size). Before the first byte: particles that this update overwrites are kept for the draw lists (before.h). After the last: whoever sleeps on that memory is woken.
//      Counters that others change as well: line_update (spu.h).
//   4. What the program asks of the job manager (room, one more job, "done"): j.manager(slot, {arguments}): the function whose address stands at context + slot. As often and in the order the program does.
//   5. static const native::AddJob mine({ "wws24", 0x30, "KZ_ANIM_NATIVE", "animation", f }); the entry counts from where the program lies.
//   A task (elf06, 07, 08, 09, 11, 13: draw lists and what goes before them) is done the same way, with the entry of its ELF: {"elf08", 0xA8, ..}. It has no job manager and no context: its arguments are the 16 bytes at LS 2780 and in $3, and the image is there.
//   6. KZ_MANAGER_NATIVE runs such jobs without the translated job manager. A program has to be named for that (spurs.cpp, COVERS): only if all that it asks is known there (native_ext), and it leaves nothing in the local store for the next job or to be put back.
// false: this job is left to the translated program: then nothing may have been written yet and nothing asked of the job manager.
struct Job : Call {
    const u32 base, context; static constexpr u32 HERE = 0x3FFF0;
    Job(SpuThread& t, u32 base) : Call{ t.c, t, t.ls }, base(base), context(kz::spu_word0(t.c.r[3]) & kz::kSpuLsMask) {}
    u32 ls32(u32 address) const { return ::ld32(at(address)); }
    static const u8* in(u32 ea) { return g_mem + ea; }
    static const u8* get(u32 ea, u32 size) { if (line_others) [[unlikely]] line_others(ea, size); return g_mem + ea; } // in(), for memory in whose lines others write while the job runs (a counter next to what is read): once for each GET of the program and in its order, or the tapes lose count. In the game it is in()
    static u32 look(u32 ea, void* line) { if (line_others) line_others(ea & ~127u, 128); return line_read(ea, line); } // a line that others change while the job runs, all of it at one moment (GETLLAR)
    const u8* input(u32 address, u32 size) { return spu_input(t, address, size); } // what the job manager was to load to this local store address: always ask here, never at(): it mostly still lies in main memory, and is read there
    u8* inout(u32 address, u32 size) { return const_cast<u8*>(input(address, size)); } // the same for what the job changes and the job manager puts back afterwards: changed where it lies, in main memory or here. Never with at(): what lies in main memory is not put back from here (spu.cpp, load)
    u32 buffer(u32 k) const { const u32 e = ls32(0xDF0 + (ls32(0x12E0) & 3) * 64 + k * 4); return *at(0x11B0 + (e & 0xFF)) * (e >> 16 & 0xFF) + (e >> 24) << 10; } // where buffer k of the job is, as the job manager answers when it is asked (slot 34), but without asking: so a job can look at its input and still be given back
    u8* out(u32 ea, u32 size) { if (t.before == before::WRITES) before::keep(ea, size); return g_mem + ea; }
    void wrote(u32 ea, u32 size) { kz::spu_lines_written(ea, size); }
    static inline std::vector<std::pair<u32, u32>>* leftovers = nullptr; void unread(u32 ea, u32 size) { if (leftovers) leftovers->push_back({ ea, size }); } // here the program leaves what happened to lie in its local store, and nobody reads it: not compared (job_tapes.cpp)
    u32 manager(u32 slot, std::initializer_list<u32> args); // returns $3; what else it gives back is in the registers
    // One more job for the same worker, without the way through the job manager: the next one on the list that this job came from, if wanted(its commands, their length, what) says so. It is this job's from then on: what it is to do, and to
    // report, is all to be done here, so wanted has to look at everything that could be unknown. Only before manager(0x44), with which the job manager takes the next one itself. Returns where its commands are; 0: none, or not one of these.
    // The list says how far each worker has come, and the main thread waits by that: this one's number stays at its first job until all are done, so nothing passes for finished too early.
    u32 next(bool (*wanted)(const u8* commands, u32 size, void* what), void* what = nullptr);
};
struct Whole { const char* program; u32 entry; const char *setting, *name; bool (*run)(Job&);
    u32 from = 0, to = ~0u; // a task only: the part of its image that run reads in the local store (from == to: nothing). The rest is brought there, and the room behind it cleared, only for a run that is given back: some 220 KB for each run of a draw list. Default: all of it, as always
};
struct AddJob { AddJob(const Whole& w); };
const Whole* whole(const kz::SpuProgram& p, u32 entry); // the one that is switched on for this program, or null
bool run(const Whole& w, SpuThread& t, u32 base); // false: given back
bool job(SpuThread& t, const kz::SpuProgram& p, u32 base, u32 target); // true: it was done natively
bool takes(const kz::SpuProgram& p);          // is one of those switched on for this program? Then the job manager does not bring its inputs into the local store
// Why a program of ours gave jobs back, counted for each reason; in the log whenever their number is a power of two, so the log of a long game says what was missing, and how often. why: a text, known by its address; null: the job was done. Returns whether it was
// no(why): false, for a look that goes down through several functions: each hands the false on, and done(false) finds what was said last
inline constinit thread_local const char* said_no = nullptr; inline bool no(const char* why) { said_no = why; return false; }
struct Reasons { const char* const setting; struct One { std::atomic<const char*> why; std::atomic<u32> n; } of[64]; std::atomic<u32> all; bool done(const char* why); bool done(bool was) { const char* const why = said_no; said_no = nullptr; return was || done(why ? why : "no reason given"); } };
bool image(const kz::SpuProgram& p, u32& from, u32& to); // true: a task that needs only this part of its image, as long as it is not given back

void install();                               // puts those that are switched on in their places; before upstream's own (spu_native.cpp), so that ours is the one where both have the same function
bool originals();                             // the original runs, for a comparison: nothing is done natively inside it
extern thread_local int aside;                // job_tapes.cpp. 1: all originals run. 2, 3: and before and after each that has a native one, what lies in free room of its local store is overwritten, with two kinds of rubbish: below its stack, and where its own store of room says that it is free
}
