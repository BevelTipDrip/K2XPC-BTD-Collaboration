// Jobs of the SPUs on tape: real ones, written down while the game is played, and run again without it. For whoever writes an SPU program anew: the same input for the translated program and for the new one, their output compared,
// and the time of each. Several can work at once, and nobody has to start the game to try something.
//
//   KZ_JOB_TAPES=FILE[,EVERY[,MOST[,PROGRAM]]]     in the game: of each program (or this one) every EVERY-th job (97), and of those at most MOST (120), spread over the whole session. Written at the end.
//   kz2 --play-tapes FILE [PROGRAM]      each job twice: exactly as it went (does the program do the same again?), then on memory that looks as it did for the job (is what it leaves there the same, and how long does it take?). Lines that
//                                        somebody else changed meanwhile (moved) are not compared; a job after which the job manager goes on to something that is not on the tape does not count as right.
//
//   KZ_TAPE_NEAR=0.00001                 for a program that is (in part) done natively: not run exactly as it went, as it reads and writes in an order of its own; and a number may be off by so much of itself. KZ_ROUNDS=12: how often for the time.
//                                        KZ_TAPE_EACH=1: a line for each job. KZ_TAPE_COLD=1: before the first timed run all of its memory is thrown out of the cache; without, it is in the processor's last one. What a program puts out without ever having set it (leftovers in its local store) a native job names (Job::unset), and it is left out.
//
// A tape holds data of the game: it stays with whoever has the game, and never goes into a repository. To record, everything that is done natively has to be off (kb/tools/k2xtapes.py): what a native function reads straight from
// memory would not be on the tape.
#pragma once
#include "spu.h"
#include <string>
#include <vector>

// All that a program gets from outside and gives there, in order: {kind, a, b, bytes}, data. Kinds: 1 atomic read (a: local store, b: address), 2 conditional store, 3 whether it was done (0: it was), 4 atomic write, 5 put, 6 get,
// 7 a channel read (a: which), 8 an event sent, 9 what the scheduler wants to run next.
struct Tape { std::vector<u8> d; size_t at = 0; bool replay = false, lost = false; u32 other = 0; std::string say; bool strict = false; }; // strict: a program that leaves the tape is stopped (Left)
struct Left {};

namespace job_tapes {
extern const bool on;
bool due(const SpuThread& t, const kz::SpuProgram& p);
u32 record(SpuThread& t, const kz::SpuProgram& p, u32 base, u32 target, u32 ret); // runs the job
int play(int argc, char** argv);
struct State { u32 res_ea, ev_status, ev_mask, stalled, stall_notify, out_mbox, out_full; };
struct Job { const kz::SpuProgram* program; u32 base, target, ret, back; State state; kz::SpuContext c, end; std::vector<u8> ls, tape; }; // back: where it returned to; end: its registers then
}
// spurs.cpp: a worker without a game, whose program can call the job manager as a job does. answers: what the scheduler said, one after another
struct Stage; Stage* stage_new(); SpuThread& stage_set(Stage& s, const job_tapes::Job& j, const std::vector<u32>* answers);
