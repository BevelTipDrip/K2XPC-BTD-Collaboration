// Functions of the game that ours take the place of when the game module has just been loaded (replace.h, ppu_native.cpp): players need no new game code for that.
//   static PPUFunc* orig_00123456;                 the game's own, to be called from ours
//   AT_LOAD(00123456) { ... orig_00123456(ctx, base); ... }
// CALLED(00123456): only found, to be called. Not for a function that the compiler builds into its callers: one that is small, and called from the same file of the generated code.
#pragma once
#include "runtime.h"
struct AtLoad { u32 addr; PPUFunc* with; PPUFunc** was; AtLoad* next; static inline AtLoad* first = nullptr; AtLoad(u32 addr, PPUFunc* with, PPUFunc** was) : addr(addr), with(with), was(was), next(first) { first = this; } };
#define AT_LOAD(X) static void sub_##X(PPUContext& __restrict ctx, u8* base); static AtLoad at_load_##X{ 0x##X, sub_##X, &orig_##X }; static void sub_##X(PPUContext& __restrict ctx, u8* base)
#define CALLED(X) static PPUFunc* sub_##X; static AtLoad at_load_##X{ 0x##X, nullptr, &sub_##X }
