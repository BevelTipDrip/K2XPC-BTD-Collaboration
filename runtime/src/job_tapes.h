// Jobs of the SPUs on tape: real ones, written down while the game is played, and run again without it. For whoever writes an SPU program anew: the same input for the translated program and for the new one, their output compared,
// and the time of each. Several can work at once, and nobody has to start the game to try something.
//
//   KZ_JOB_TAPES=FILE[,EVERY[,MOST[,PROGRAM]]]     in the game: of each program (or of those named: wws02, or elf00+elf01) every EVERY-th job (97), and of those at most MOST (120), spread over the whole session. Written at the end.
//                                        The physics' tasks (elf00, elf01, elf04) only when they are named: one run takes jobs from Havok's queue until it is empty and waits in between until the others are done, and runs are of very different length. So a
//                                        long one is kept rather than a short one, by its size. The wait itself is as without a tape; what woke the program is written down, and the player does not wait. A run of more than 32 MB is dropped.
//   kz2 --play-tapes FILE [PROGRAM]      each job twice: exactly as it went (does the program do the same again?), then on memory that looks as it did for the job (is what it leaves there the same, and how long does it take?). Lines that
//                                        somebody else changed meanwhile (moved) are not compared; a job after which the job manager goes on to something that is not on the tape does not count as right.
//
//   KZ_TAPE_NEAR=0.00001                 for a program that is (in part) done natively: not run exactly as it went, as it reads and writes in an order of its own; and a number may be off by so much of itself. KZ_ROUNDS=12: how often for the time. KZ_TAPE_COLD=1: each time with nothing of the job in the cache. KZ_TAPE_EACH=1: a line for each job. KZ_TAPE_DIFFERS=1: each word that is not right. KZ_TAPE_PROFILE=1: where the time goes, by function (tape_profile.cpp). KZ_TAPE_WHY=1: each job that is not right, and each that is not done natively.
//
//   KZ_TAPE_RARE=1                       in the game: of the particles' updates (wws02) only those that the native version would give back (particle_update.cpp): some 5 in 100, so a tape of all of them shows few of each kind.
//
// A tape holds data of the game: it stays with whoever has the game, and never goes into a repository. To record, everything that is done natively has to be off (kb/tools/k2xtapes.py): what a native function reads straight from
// memory would not be on the tape.
#pragma once
#include "spu.h"
#include <string>
#include <vector>

// All that a program gets from outside and gives there, in order: {kind, a, b, bytes}, data. Kinds: 1 atomic read (a: local store, b: address), 2 conditional store, 3 whether it was done (0: it was), 4 atomic write, 5 put, 6 get,
// 7 a channel read (a: which), 8 an event sent, 9 what the scheduler wants to run next, 10 the count of a channel (a: which), 11 at the end of a run that waits: how long it took in the game and how long of that it waited, 0.1 us (a, b), and how many looks at a line found nothing new.
struct Tape { std::vector<u8> d; size_t at = 0; bool replay = false, lost = false; u32 other = 0; std::string say; bool strict = false, waits = false; size_t last = 0; u64 slept = 0; u32 looks = 0; static constexpr size_t MOST = 32 << 20; }; // strict: a program that leaves the tape is stopped (Left). waits: a program that waits for others: looks that find the same are written down once, and what gets longer than MOST is given up (lost)
struct Left {};

namespace job_tapes {
extern const bool on;
bool named(const kz::SpuProgram& p);
bool due(const SpuThread& t, const kz::SpuProgram& p);
extern const bool rare; bool update_rare(SpuThread& t, u32 base); // (particle_update.cpp)
u32 record(SpuThread& t, const kz::SpuProgram& p, u32 base, u32 target, u32 ret, bool waits = false); // runs the job
int play(int argc, char** argv);
struct State { u32 res_ea, ev_status, ev_mask, stalled, stall_notify, out_mbox, out_full; };
struct Job { const kz::SpuProgram* program; u32 base, target, ret, back; State state; kz::SpuContext c, end; std::vector<u8> ls, tape; u32 took = 0, slept = 0, looks = 0; }; // back: where it returned to; end: its registers then. took..: kind 11
}
// spurs.cpp: a worker without a game, whose program can call the job manager as a job does. answers: what the scheduler said, one after another; happened: the events that ended its waits
struct Stage; Stage* stage_new(); SpuThread& stage_set(Stage& s, const job_tapes::Job& j, const std::vector<u32>* answers, const std::vector<u32>* happened = nullptr);
bool stage_skin(SpuThread& t, const job_tapes::Job& j, u32& back); // spurs.cpp: wws23 with KZ_SKIN; false: not such a job
