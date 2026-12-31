// Jobs whose list several workers go through together (Ash01Live; shares.cpp, spu_native.h: Rays).
#pragma once
#include "spu.h"
struct Share;
// While it lives, others may take part in what runs on `t`. kind: 0 no; 1 a job: idle workers of the same instance (team), and ring wakes up to n of them; 2 a task of the physics: the others of its name (team), which wait for it, awake; 3 the same for one that keeps its list to itself and only takes results from them (SpuMemo)
struct Shared { Share* s = nullptr; SpuThread& on; Shared(SpuThread& t, int kind, const void* team, void (*ring)(void* who, u32 n) = nullptr, void* who = nullptr); ~Shared(); };
extern std::atomic<u32> shares_open;                                   // how many there are to take part in
// By one that has nothing to do. leave, bell and rung: how it learns, between two items, that there is something again. false: there was nothing to help with
bool share_help(const void* team, SpuThread& mine, bool (*leave)(kz::SpuContext& c), const void* bell, u32 rung, bool lift = false); // lift: it has a lower priority than those it helps, and they wait for it
void share_log();                                                      // how it went in the last 600 frames
void share_dry(SpuThread& t, u32 op);                                  // a transfer by one of those others: main memory stays as it is
[[noreturn]] void share_halt(SpuThread& t);                              // it wants to wait, or to send a message: what it is at ends here
[[noreturn]] void share_lost();                                        // it cannot go on: back to where it came from, and what it was at is left to the job
struct _EXCEPTION_POINTERS; bool share_fault(_EXCEPTION_POINTERS* e);  // the same when it has read where there is nothing
