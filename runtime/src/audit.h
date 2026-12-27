// KZ_WAITS=file: everything the game, this program and the graphics card waited for or sent each other, as events with a beginning and an end, kept in memory and written when the
// process ends. KZ_TRANSFERS says how much per frame; this says what, why, for whom and when. Off: one test of a bool at each place.
#pragma once
#include <atomic>
#include <cstdint>

namespace audit {
enum Kind : uint32_t {
    FLIP = 1,       // a: number
    CLOSE,          // the queue hands a batch to the recorder. a: batch, name: who
    RECORD,         // the recorder writes its commands. a: batch, b: draws
    SUBMIT,         // vkQueueSubmit. a: batch
    ACQUIRE, PRESENT, // the swapchain. a: batch
    GPU_COPIES,     // the card's own clock: from the start of a batch to the end of the copies before its draws. a: batch, b: 1 uploads wait for earlier pixels, 2 pre_waits. bytes: vertices copied
    GPU_DRAWS,      // from there to its end. a: batch
    RETIRE,         // from vkQueueSubmit returning to the queue noticing that the batch is done. a: batch
    LABEL_HELD,     // a label the queue has reached, until it is stored. a: address, b: value
    LABEL_NOW,      // stored at once
    LABEL_EARLY,    // stored at once although results before it are out (KZ_EARLY_LABEL, KZ_EARLY_BLOCKS)
    REPORT,         // a pixel count, from the queue reaching the report to its number being in the game's memory: a download. a: address
    REPORT_WAIT,    // the engine's main thread stands still for one. a: address
    QUEUE_IDLE, QUEUE_JOB, QUEUE_LABEL, QUEUE_ASIDE, // the queue has no commands / needs a job's commands / a label's value / the post effects' end. a: place or address
    GPU_WAIT,       // this program waits for the card. a: batch, name: who
    PAGE_WAIT,      // a game thread touched memory whose newest content is on the card. a: address, b: 1 write
    DOWNLOAD,       // a surface on its way to the game's memory. a: address, name: why, bytes
    MAIN_WAIT,      // the engine's main thread in a call of more than 15 us. a: return address, b: number of the system call, 0 an import
    SPU_SLEEP,      // an SPU program sleeps on a line of memory. a: address
    LABEL_POLL,     // an SPU program looks at the labels again and again. a: address, b: times
    // SPU jobs, KZ_WAITS_JOBS=1, in 256 of every 1024 frames (jobs_now): the others show what recording them costs
    JOB,            // one run of a job or task. name: program, a: workload << 16 | worker, b: processor at the beginning << 8 | at the end, bytes: cycles the thread had a processor
    MODULE,         // a worker inside a workload, its jobs included. a: as above
    READY,          // a workload's ready count goes up. a: workload, b: new count << 8 | old, name: by whom
    KICK,           // sleeping workers are woken. a: group, b: how many << 8 | sleepers
    WORKER_SLEEP,   // a worker has nothing to do. a: worker, b: group
    WORKER_LOCK,    // it waits for the instance's lock, 1 us or more. a: worker
    SPU_SPIN,       // an SPU program reads the same line again and again, before it sleeps on it. a: address
    VERTICES,       // KZ_WAITS_HASH=1: a range of vertices sent for a draw. a: address, b: 1 the same as last time, bytes
    RAYS,           // the ray casts of one job (wws04), beginning and end as in its JOB. a: rays, b: packets of four rays
    RAY_PIECE,      // KZ_RAY_SPLIT: a piece of such a job. a: rays, b: the job's worker << 8 | the worker that cast it
    // What the engine's draw-list tasks read and write, KZ_WAITS_TOUCH=1 (or names of programs, with commas), in 4 of every 128 frames: which of them could run side by side?
    TOUCH,          // one transfer. a: address, b: run << 3 | 0 read, 1 written, 2 line read with reservation, 3 written on its condition, 4 written without; bytes, name: program
    TOUCH_RUN,      // the run itself, beginning and end. a: its number, b: workload << 8 | worker, name: program
    QUEUE_STAGE,    // KZ_QUEUE_STAGES: the renderer's thread has nothing to do. a: 1 the reader waits for something itself
    TICK,           // a logic tick on the main thread (sub_00253FB8)
    SLOW_DRAW,      // a draw that kept the renderer's thread for 1 ms or more. a: the part that took longest (lap() in gpu/state.cpp), b: its microseconds
    CARD_MEMORY,    // the driver is asked for a block of memory. a: MB, b: memory type
    MAIN_AT,        // the engine's main thread calls out, while jobs are recorded: where it runs. a: processor, b: return address, bytes: cycles it has had a processor for
    MARK,           // KZ_WAITS_LAST: F8 was pressed. a: how many times so far
    COUNT = 64      // + counter: a frame's total, at each flip. a: times, bytes
};
enum Counter : uint32_t {
    UP_TEXTURE, UP_SURFACE, UP_MIRROR, UP_VERTEX_MAIN, UP_VERTEX_HOT, UP_VERTEX_BUSY, UP_VERTEX_OTHER, UP_INDEX, UP_VS_CONST, UP_FS_CONST, UP_POST, UP_PARAMS,
    SAME_VERTEX, SAME_INDEX, // KZ_WAITS_HASH=1, while hash_now: of those, sent before from the same place and unchanged
    DOWN_COUNTS, DOWN_TIMES, DOWN_OTHER, GPU_COPY, GPU_BLIT,
    BAR_COLOR_READ, BAR_DEPTH_READ, BAR_TRANSFER, BAR_COMPUTE, BAR_OTHER, UPLOAD_WAITS, PRE_WAITS, SETTLE_NS, SPU_RUN_NS,
    COND_DRAIN, COND_WAIT, // conditional drawing: the card stops until a pixel count is there / the queue does
    OLD_READ, OLD_WRONG, // KZ_OCCLUSION=2: the engine has read a count of an earlier frame / a count that arrived says visible where the one before it said hidden, or the other way round
    RAY_CASTS, RAYS_HELPED, // rays in the jobs of wws04 / of those, cast by another worker than the job's (KZ_RAY_SPLIT)
    CHORE_NS, // copies that were put off (vertices, textures), on whatever thread: time and number
    VERTEX_KEPT, VERTEX_AGAIN, // KZ_VERTEX_KEEP: vertices drawn from what the card has already / those sent earlier in the same batch
    TEXTURE_CHECK, // textures read to see whether they have changed
    LIGHTS_EARLY, // KZ_LIGHTS_EARLY: lights tasks started beside the geometry task
    RAYS_KNOWN,   // KZ_RAY_MEMORY: rays answered from what others have hit lately
    RAYS_FREE, RAYS_AGAIN, // the same: rays answered by a long one / cast again because the long one had hit something near
    PARTICLES_LATE, PARTICLES_FORCED, PARTICLES_KEPT, // KZ_PARTICLES_BEFORE: draw lists started beside the update / updates that somebody needed finished before the lists were done / lines kept
    LIST_HALVES, // KZ_LIST_HALVES: geometry passes written by two tasks
    COUNTERS
};
#ifdef KZ_PLAYER // the players' build has no recorder: every place that would record is empty, and the compiler sees it
struct Never { constexpr bool load(std::memory_order = std::memory_order_relaxed) const { return false; } constexpr operator bool() const { return false; } };
constexpr bool on = false; constexpr Never jobs_now, hash_now;
inline uint32_t touch_begin(const char*) { return 0; }
inline uint64_t now() { return 0; }
inline uint64_t cycles() { return 0; }
inline void put(uint32_t, uint64_t, uint64_t, uint32_t = 0, uint32_t = 0, uint64_t = 0, const char* = nullptr) {}
inline void flip(uint64_t) {}
inline void count(Counter, uint64_t = 0, uint64_t = 1) {}
inline bool same(uint64_t, const void*, size_t) { return false; }
#else
uint32_t touch_begin(const char* program); // the number of this run when its transfers are to be recorded, else 0
extern const bool on; extern std::atomic<bool> jobs_now, hash_now; // of every 1024 frames jobs in the first 256, hashes in 128 from the 512th on: neither disturbs the other, and the rest shows the game without them
struct Total { std::atomic<uint64_t> n{ 0 }, bytes{ 0 }; }; extern Total totals[COUNTERS];
uint64_t now(); uint64_t cycles(); // cycles: of this thread, on a processor
void put(uint32_t kind, uint64_t t0, uint64_t t1, uint32_t a = 0, uint32_t b = 0, uint64_t bytes = 0, const char* name = nullptr); // name: text that lives as long as the program
void flip(uint64_t number);
void count_now(Counter c, uint64_t bytes, uint64_t n);
inline void count(Counter c, uint64_t bytes = 0, uint64_t n = 1) { if (on) count_now(c, bytes, n); }
bool same(uint64_t key, const void* p, size_t n); // was this sent before from there, unchanged (by its hash)? Queue thread only
#endif
struct Span { uint32_t kind, a, b; const char* name; uint64_t t0, least; // for a scope; shorter ones than least ns are left out
    Span(uint32_t k, uint32_t a = 0, uint32_t b = 0, const char* name = nullptr, uint64_t least = 0) : kind(k), a(a), b(b), name(name), t0(on ? now() : 0), least(least) {}
    ~Span() { if (on) if (const uint64_t t = now(); t - t0 >= least) put(kind, t0, t, a, b, 0, name); } };
}
