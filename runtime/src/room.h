// Room for the two tasks that every frame waits for (Ash01Live; room.cpp).
#pragma once
#include "runtime.h"
struct Seat; // one of the threads that work: the job workers, the queue thread, the recorder
Seat* room_join(bool always, int queue = 0 /* 1: the queue thread, 2: the recorder */);                                          // by the thread itself. always: it works all the time, so its processor is not noted
void room_job(Seat* s);                                                // before a job: is this processor needed? 
void room_rest(Seat* s);                                               // after it
// While it lives, nobody else works on the core of this thread. wanted: 0 no, 1 unless somebody has room already, 2 in any case (geometry is started by the surfaces' task just before that one ends), 3 and 4 the second and the third thread of geometry, beside whoever else has room
struct RoomHold { bool held = false; u32 at = 0; const u32 lane; Seat* seat; RoomHold(Seat* s, int wanted); ~RoomHold(); };
extern std::atomic<bool> queue_core;                                   // the queue thread has a core to itself
extern std::atomic<bool> room_on;                                      // threads.cpp, F8
