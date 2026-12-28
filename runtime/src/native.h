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
// It is used unless KZ_LIGHT_PROBES=0 or KZ_NATIVE=0 is set. KZ_NATIVE=check: every 16th call of each function (KZ_NATIVE_EVERY=n: every n-th) is done twice, first here, then, from the same state, by the original, whose result is kept. What is
// different, how often, and how long each takes is in the log. What it wrote elsewhere in the local store is mentioned too: scratch room that nobody reads, or a result that was forgotten.
#pragma once
#include "spu.h"
#include <immintrin.h>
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
void install();                               // puts them in their places, before those of spu_native.cpp: where both have the same function, this one runs, and the other with its switch at 0
bool originals();                             // the original runs, for a comparison: nothing is done natively inside it
}
