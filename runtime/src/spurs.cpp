// Native cellSpurs. The SPURS kernel and the taskset policy are native; the WWS job manager (policy0) and all jobs and tasks are
// the recompiled originals. Guest structures that SPU programs or recompiled PPU code touch keep their layout. See docs/SPURS.md.
#include "native.h"
#include "job_tapes.h"
#include "hle.h"
#include "spu.h"
#include "before.h"
#include "spurs.h"
#include "cpus.h"
#include "gcm.h"
#include "audit.h"
#include "particle_groups.h"
#include "ray_memory.h"
#include "raycast_job.h"
#include "halves.h"
#include "manager.h"
#include "skin.h"
#include "hzb.h"
#include "services.h"
#include "port_settings.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <process.h>
#include <timeapi.h>
#include <bit>
#include <iterator>
#include <utility>
#include <algorithm>
#include <vector>
#include <string>
#include <mutex>
#include <map>
#include <cstring>
#include <cwchar>
#include <thread>
#pragma comment(lib, "synchronization.lib")
#pragma comment(lib, "winmm.lib")
using namespace kz;

static const bool job_stats = getenv("KZ_JOBSTATS") != nullptr, jobs_on = job_stats || getenv("KZ_TIMELINE");
static std::mutex inst_lock; static std::atomic<Inst*> insts[8];
Inst* find_inst(u32 ea) { for (auto& i : insts) if (Inst* p = i.load(std::memory_order_acquire); p && p->ea == ea) return p; return nullptr; }
static SpuVec pref64(u64 v) { return _mm_set_epi32((s32)(v >> 32), (s32)v, 0, 0); }

// KZ_WAITS_JOBS: one run of a job or task, from beginning to end, with the cycles the thread had a processor for it
struct JobSpan { const char* name; u32 who, cpu = 0; u64 t0 = 0, c0 = 0;
    JobSpan(const Worker& me, const char* name) : name(name), who((u32)me.wid << 16 | me.index) { if (audit::jobs_now.load(std::memory_order_relaxed) && me.in->nspus > 1) { cpu = GetCurrentProcessorNumber(); c0 = audit::cycles(); t0 = audit::now(); } }
    void end() { if (t0) { const u64 t = audit::now(); audit::put(audit::JOB, t0, t, who, cpu << 8 | GetCurrentProcessorNumber(), audit::cycles() - c0, name); t0 = 0; } } };
struct BeforeRun { SpuThread& s; // before.h. Around a TouchRun; without c.mem every transfer comes to the runtime
    BeforeRun(SpuThread& s, const char* name) : s(s) { if (before::on && (s.before = before::role(name))) { s.c.mem = nullptr; s.viewed = false; } }
    ~BeforeRun() { if (s.before) { s.before = 0; s.c.mem = spu_direct; } } };
struct TouchRun { SpuThread& s; const char* name; u32 who; u64 t0; // audit::TOUCH_RUN. Without c.mem every transfer comes to the runtime; else spu_transfer (spu_context.h) makes the plain ones itself
    TouchRun(SpuThread& s, const Worker& me, const char* name) : s(s), name(name), who((u32)me.wid << 8 | me.index) { s.touch = audit::on ? audit::touch_begin(name) : 0; if (s.touch) s.c.mem = nullptr; t0 = s.touch ? audit::now() : 0; }
    ~TouchRun() { if (!s.touch) return; audit::put(audit::TOUCH_RUN, t0, audit::now(), s.touch, who, 0, name); s.touch = 0; s.c.mem = spu_direct; } };
static Set runnable_tasks(const u8* ts) { // ready, just created, or waiting with its signal delivered
    return (set_load(ts + T_READY) | set_load(ts + T_PENDING) | (set_load(ts + T_WAITING) & set_load(ts + T_SIGNALLED))) & set_load(ts + T_ENABLED) & ~set_load(ts + T_RUNNING);
}

// ---- wake-up
void kick(Inst& in, u32 n, u32 groups) {
    for (u32 g = 0; g < GROUPS; g++) if (groups >> g & 1) {
        auto& b = in.bells[g];
        b.epoch.fetch_add(1); u32 s = b.sleepers.load(), k = n; if (!s) continue;
        if (audit::jobs_now.load(std::memory_order_relaxed)) { const u64 t = audit::now(); audit::put(audit::KICK, t, t, g, std::min(k, s) << 8 | s); }
        if (k >= s) WakeByAddressAll(&b.epoch); else while (k--) WakeByAddressSingle(&b.epoch);
    }
}
// How many more SPUs a workload can use, now that its ready count is this. All that slept used to be woken for each job that was added, some 400 times a frame in a fight; one of them found it and the others went
// back to sleep, and both waking and falling asleep cost the processor more than many a job. cont is read without the lock: whoever is about to leave looks again afterwards, and the bell has rung in any case.
static bool few_wakes() { static const int way = [] { const char* e = getenv("KZ_KICK"); return e ? atoi(e) : 1; }(); return way == 1 || (way == 2 && !(gcm_time_ns() / 2000000000 & 1)); } // 0: all of them; 2: by turns, for measurements
static u32 hands_wanted(Inst& in, u32 i, u32 ready) {
    auto& w = in.w[i]; if (w.ts || !few_wakes()) return in.nspus; for (u32 s = 0; s < in.nspus; s++) if (!w.prio[s]) return in.nspus; // not every SPU may take it: the right one has to hear of it
    const u32 want = ready ? ready + w.idle_request : 0, have = std::atomic_ref<u32>(w.cont).load(std::memory_order_relaxed); return want > have ? std::min(want - have, in.nspus) : 0;
}
static void finish_shutdown(Inst& in, u32 wid) { // lock held
    auto& w = in.w[wid]; if (w.state != ST_SHUTTING_DOWN || w.cont) return;
    w.state = ST_REMOVABLE; st8(P(in.ea + S_STATE + wid), ST_REMOVABLE);
    if (w.ts) for (auto& t : w.ts->tasks) if (t) { DeleteFiber(t->fiber); spu_delete(t->spu); delete t; t = nullptr; }
    in.changed.notify_all();
}
static void shut_down(Inst& in, u32 wid) { // lock held
    if (in.w[wid].state != ST_RUNNABLE) return;
    in.w[wid].state = ST_SHUTTING_DOWN; st8(P(in.ea + S_STATE + wid), ST_SHUTTING_DOWN); finish_shutdown(in, wid);
}
// An SPU program changed the first line of CellSpurs: a ready count, a signal, or a message to the system service.
static void spurs_line_stored(SpuThread& t, u32 ea) {
    Inst& in = *((Worker*)t.owner)->in; u8* g = P(ea); u32 more = 0, who = 0;
    for (u32 i = 0; i < WKL_MAX; i++) if (const u32 now = g[S_READY + i]; now > t.res_data[S_READY + i]) more += hands_wanted(in, i, now), who |= 1u << in.w[i].group;
    if (int from = ((Worker*)t.owner)->wid; t.wrote && from >= 0) for (u32 i = 0; i < WKL_MAX; i++) // what this program itself changed: it has added a job to another list
        if (t.wrote[S_READY + i] > t.res_data[S_READY + i] && (int)i != from) {
            if (in.w[from].ts) { const u64 key = (u64)i << 32 | (u32)ld64(t.ls + LS_TASKSET + T_INFO + 16); for (auto& f : in.feeders) { u64 v = f.load(std::memory_order_relaxed); if (v == key || (!v && f.compare_exchange_strong(v, key)) || v == key) break; } }
            if (!(in.fed_by[i].load(std::memory_order_relaxed) >> from & 1)) in.fed_by[i] |= 1u << from;
        }
    if (audit::jobs_now.load(std::memory_order_relaxed) && in.nspus > 1) for (u32 i = 0; i < WKL_MAX; i++) if (g[S_READY + i] > t.res_data[S_READY + i]) { const u64 now = audit::now(); audit::put(audit::READY, now, now, i, (u32)g[S_READY + i] << 8 | t.res_data[S_READY + i], 0, t.name); }
    if (jobs_on && in.nspus > 1) for (u32 i = 0; i < WKL_MAX; i++) if (g[S_READY + i] != t.res_data[S_READY + i]) timeline("ready by spu", i << 16 | ((Worker*)t.owner)->index, t.res_data[S_READY + i] << 8 | g[S_READY + i]);
    if (u32 sig = ld16(g + S_SIGNAL) & ~ld16(t.res_data + S_SIGNAL)) { more = std::max(more, 1u); for (u32 i = 0; i < WKL_MAX; i++) if (sig & (0x8000 >> i)) who |= 1u << in.w[i].group; }
    if (g[S_MESSAGE]) {
        line_update(ea, [](u8* l) { l[S_MESSAGE] = 0; return true; });
        std::lock_guard l(in.m); for (u32 i = 0; i < WKL_MAX; i++) if (P(ea + S_STATE)[i] == ST_SHUTTING_DOWN) shut_down(in, i);
    }
    if (who) kick(in, more, who);
}

// ---- choosing work. All of it under the instance lock.
// Tasks run for a millisecond and more without giving way, and the engine's jobs for the frame on its way to the screen then wait for them. On the console
// that is the price of having six SPUs; here tasks get threads of their own when the processor has enough.
static bool needs_spu(Inst& in, u32 i, const Worker& me, bool& idle_only) {
    auto& w = in.w[i]; idle_only = false; const u32 spu = me.num; if (me.group != w.group) return false;
    if (w.state != ST_RUNNABLE || !w.prio[spu] || w.cont >= w.max_cont) return false;
    if (w.ts) return count(runnable_tasks(P(w.ts->ea))) > w.claiming;
    if (ld16(P(in.ea + S_SIGNAL)) & (0x8000 >> i)) return true;
    u32 ready = ld8(P(in.ea + S_READY + i));
    if (ready > w.cont) return true;
    idle_only = true; return ready && ready + w.idle_request > w.cont;
}
// KZ_DECALS_FIRST: while the main thread waits for jobs of a workload (spurs_first, decals.cpp), that one goes before all others, whatever its priority: jm_gfx has less than jm_particles, and the same workers
// take both, so 0.1 ms of work was left lying until some 500 particle jobs were done.
static std::atomic<bool> gfx_first{ false };
// KZ_PHYSICS_FIRST=1: what the main thread waits for goes before what it does not. Havok's tasks and the ray casts (jm_havok) had their places among the task workers, behind the tasks that make the draw lists, a millisecond and more each. But
// twice in a logic tick the main thread waits for a physics step, which is four short tasks, and before it for the ray casts, as the world may not change under them (sub_00508098). Here both are with the short jobs, and first.
const bool physics_first = [] { const char* e = getenv("KZ_PHYSICS_FIRST"); return e && *e == '1'; }();
static u32 prio_of(const Inst& in, u32 i, const Worker& me) { const u32 p = in.w[i].prio[me.num]; return p && in.w[i].is_gfx && gfx_first.load(std::memory_order_relaxed) ? 0 : p; }
void spurs_first(bool on) { gfx_first.store(on, std::memory_order_seq_cst); if (on) for (auto& i : insts) if (Inst* in = i.load(std::memory_order_acquire)) kick(*in, 2, 1u << G_SPU); } // who sleeps looks again
static int best_workload(Inst& in, Worker& me) {
    int best = -1; u32 best_key = ~0u;
    for (u32 k = 0; k < WKL_MAX; k++) {
        u32 i = (me.rotate + k) % WKL_MAX; bool idle;
        if (!needs_spu(in, i, me, idle)) continue;
        u32 key = (u32)idle << 16 | prio_of(in, i, me) << 8 | in.w[i].cont; // real demand, priority, then the least served
        if (key < best_key) best_key = key, best = (int)i;
    }
    return best;
}
static void take(Inst& in, u32 i) { in.w[i].cont++; if (in.w[i].ts) in.w[i].claiming++; }
static void untake(Inst& in, u32 i) { in.w[i].cont--; if (in.w[i].ts) in.w[i].claiming--; finish_shutdown(in, i); }
static void leave(Inst& in, Worker& me) { // the taskset path has already given its claim back
    if (me.wid >= 0) { in.w[me.wid].cont--; finish_shutdown(in, (u32)me.wid); me.wid = -1; }
}
// Should this SPU give up its workload? Returns the workload to switch to, or the current one.
static u32 poll_workload(Worker& me) {
    Inst& in = *me.in; std::lock_guard l(in.m); u32 cur = (u32)me.wid;
    if (me.next >= 0) return (u32)me.next;
    if (in.quit || in.w[cur].state != ST_RUNNABLE) return WKL_SYSTEM;
    int best = -1; u32 best_key = ~0u, mine = prio_of(in, cur, me) << 8 | (in.w[cur].cont - 1);
    for (u32 i = 0; i < WKL_MAX; i++) {
        bool idle; if (i == cur || !needs_spu(in, i, me, idle) || idle) continue;
        u32 key = prio_of(in, i, me) << 8 | in.w[i].cont;
        // a higher priority always wins; among equals only a workload that stays behind after the move
        if (key < mine && key < best_key) best_key = key, best = (int)i;
    }
    if (best < 0) return cur;
    me.next = best; take(in, (u32)best); return (u32)best;
}

// ---- programs
static const bool trace = [] { const char* e = getenv("KZ_SPU_LOG"); return e && *e == '1'; }(); // logs every job and task
static const bool plain_loads = [] { const char* e = getenv("KZ_LOADS"); return e && *e == '0'; }(); // see "loads" in spu.cpp
static void kernel_area(SpuThread& s, Worker& me, u32 wid) {
    Inst& in = *me.in; Workload& w = in.w[wid];
    st64(s.ls + LS_SPURS, in.ea); ls_w32(s, LS_SPURS + 8, me.num); ls_w32(s, LS_SPURS + 12, KERNEL_TAG);
    st64(s.ls + LS_WKL, w.module); ls_w32(s, LS_WKL + 8, w.unique); ls_w32(s, LS_WKL + 12, wid);
    ls_w32(s, LS_CALLS, KERNEL_EXIT); ls_w32(s, LS_CALLS + 4, KERNEL_SELECT);
    s.owner = &me; s.id = me.id; s.watch_line = in.ea; s.line_stored = spurs_line_stored;
}
static u32 port_event(SpuThread& t, u32 port, u32 d0, u32 d1) {
    Inst& in = *((Worker*)t.owner)->in; u32 q; std::shared_ptr<PortSem> sem;
    { std::lock_guard g(in.port_lock); q = in.ports[port].queue; sem = in.ports[port].sem; }
    if (sem) { { std::lock_guard g(sem->m); sem->n++; } sem->cv.notify_all(); return OK; }
    if (!q) return 0x8001001E; // ENOTCONN
    return event_queue_push(q, 0xFFFFFFFF53505501ull, t.id, (u64)port << 32 | d0, d1);
}

// Guerrilla's sound mixer loads its effects and decoders as further modules into the same local store and calls them through their header: {16-byte GUID,
// u32 offset of the entry, size, bss, -, 0xC0DEC0DE, -, link base, flags (bit 31: such a module)}. Finds the one that contains target.
// KZ_JOBSTATS=1: logs the time spent in each job module, per frame, every 600 flips.
static void job_count(const char* name, u64 ns) {
    static std::mutex m; static std::map<std::string, std::pair<u64, u64>> all; static u64 from = gcm_flips(); std::lock_guard g(m); auto& e = all[name]; e.first++; e.second += ns;
    if (u64 f = gcm_flips(); f >= from + 600) { std::string t; std::vector<std::pair<u64, std::string>> v; for (auto& [n, x] : all) { char b[80]; snprintf(b, sizeof b, " %s %.1fx %.0f us = %.2f ms;", n.c_str(), (double)x.first / (f - from), x.second / 1e3 / x.first, x.second / 1e6 / (f - from)); v.push_back({ x.second, b }); } std::sort(v.rbegin(), v.rend()); for (auto& x : v) t += x.second; kz_log("jobs per frame:%s", t.c_str()); all.clear(); from = f; }
}
static const Worker::Plugin* find_plugin(SpuThread& s, Worker& me, u32 target) {
    for (auto& g : me.plugins) if (g.p && target - g.base < g.p->mem_size && !memcmp(s.ls + g.base, g.p->guid, 16)) return &g;
    for (u32 a = target & ~15u; a >= LS_IMAGE; a -= 16) if (ls32(s, a + 0x20) == 0xC0DEC0DE) {
        auto* p = spu_find_program(s.ls + a); if (!p || target - a >= p->mem_size) return nullptr;
        auto& g = me.plugins[me.plugin_next++ & 3]; g = { p, a }; return &g;
    }
    return nullptr;
}

// The ray casts of the particles (wws04, the only program in jm_havok; the particle update wws02 fills that list). The job's context ($3) holds at 0x20 where its parameters are in
// local store: +0x0C a counter that goes up when the job is done, +0x14 the rays in main memory (64 bytes each: results' address at +52, the number of hits at +60), +0x18 how many;
// +0x1C, +0x20 the same for packets of four. Every ray costs about the same (10 us), but some jobs have hundreds, and the engine's main thread waits for the last one.
// KZ_RAY_SPLIT=n (an experiment, off unless set): of a job with more than n + 1 rays all but the first are cut into pieces of n. The job's worker casts them, and so do workers of both groups that
// have nothing else to do (worker_main), each in a local store of its own with a copy of the program; the results go to where each ray says. When all are done, the job itself runs with its
// first ray and reports. A piece never gets to the job manager: the program asks its context for room (+0x34) and gives it back (+0x44) before it touches the counter, and there it ends.
// KZ_RAY_CHECK=n: the first n of these jobs are cast again whole, the results compared, and the outcome logged.
static const u32 ray_split = [] { const char* e = getenv("KZ_RAY_SPLIT"); return e ? (u32)std::clamp(atoi(e), 0, 256) : 0u; }();
enum : u32 { RAY_ROOM_AT = 0x12000, RAY_ROOM_SIZE = 0x2A000, RAY_CX = 0x3E000, RAY_USER = 0x3E100, RAY_STACK = 0x3EFC0, RAY_ROOM = 0x3F800, RAY_DONE = 0x3F810 }; // a piece's local store, behind the program
static u32 ray_ext(SpuThread& s, u32 target) {
    if (target == RAY_ROOM) { s.c.r[3] = _mm_set_epi32(0, (int)(RAY_ROOM_AT / 4 << 16 | RAY_ROOM_SIZE / 4), 0, 0); return spu_word0(s.c.r[0]) & kSpuLsMask; }
    if (target == RAY_DONE) return kSpuExit;
    spu_die(s, "branch to %05X from a piece of a ray job", target);
}
static bool ray_dma(SpuThread& t, bool put, u32 lsa, u32 ea, u32 size);
// KZ_RAY_MEMORY=ms (an experiment, off unless set; 33 to begin with, the time between two frames of the game on its console): a ray that one like it has answered less than about that long ago is not
// cast, see ray_memory.h. A particle in the air is answered for by one long ray along its way.
// KZ_RAY_MEMORY_CHECK=1: every ray is cast all the same, and the log says how the answers compare.
static const u64 ray_age = [] { const char* e = getenv("KZ_RAY_MEMORY"); return e ? (u64)std::clamp(atoi(e), 0, 1000) * 1000000 : 0ull; }();
static const bool ray_doubt = [] { const char* e = getenv("KZ_RAY_MEMORY_CHECK"); return e && *e == '1'; }();
static RayMemory& ray_memory() { static RayMemory m; return m; }
struct RayJob; struct Piece { const RayJob& job; u32 first, count, at = 0; bool bad = false; }; // at: where the program has the rays in its local store
struct RayJob { Worker& me; SpuThread& s; const SpuProgram& p; u32 cx = 0, u = 0, n = 0, packets = 0, m = 0; /* m: rays in the copy, which has only those to be cast; me.ray_order: which of the job's they are */ u64 t0 = 0; u32 ea = 0; u8* copy = nullptr; mutable std::atomic<bool> bad{ false };
    RayJob(Worker& me, SpuThread& s, const SpuProgram& p, u32 offset) : me(me), s(s), p(p) {
        if (offset != 0x30 || strcmp(p.name, "wws04")) return; // 0x30: where the job manager enters a job
        cx = spu_word0(s.c.r[3]) & kSpuLsMask; u = ls32(s, (cx + 0x20) & kSpuLsMask); if (cx & 15 || !u || u & 15 || u > 0x40000 - 0x70) { odd(); return; }
        const u32 rays = ls32(s, u + 0x14), count = ls32(s, u + 0x18), fours = ls32(s, u + 0x1C), k = ls32(s, u + 0x20); if (!count) return;
        if (count > 0x10000 || k > 0x4000 || !rays || rays & 15 || (k && (!fours || fours & 15))) { odd(); return; }
        n = count; packets = k; if (audit::jobs_now.load(std::memory_order_relaxed)) t0 = audit::now(); audit::count(audit::RAY_CASTS, 0, n + 4ull * k);
    }
    ~RayJob() { if (me.rays_at) { me.rays_at = 0; static std::atomic<bool> said{ false }; if (!said.exchange(true)) kz_log("KZ_RAY_SPLIT: a ray job ended without asking for room"); } if (t0) audit::put(audit::RAYS, t0, audit::now(), n, packets); }
    // The parameters belong to the job manager: they lie in its list of commands, and while a job gives back its room (+0x44) it already loads the next list, with the next job's parameters, to the
    // same place. So the number of rays is put back at the job's first call (+0x34, for room), after the program has copied its parameters; put back after the job it became the next job's.
    static void put_back(Worker& me, SpuThread& s) { if (me.rays_at) { ls_w32(s, me.rays_at, me.rays_n); me.rays_at = 0; } }
    void odd() const { static std::atomic<u32> seen{ 0 }; if (seen++ < 5) kz_log("wws04: parameters not understood (context %05X, block %05X): the job runs as it is", cx, u); }

    // The job reads all its rays when it starts; a piece may start milliseconds later. So the pieces get them from a copy made at the start, and the numbers of hits go into that copy
    // until all are done. Only the results go straight to main memory. Any other store of a piece is refused, and the job then runs whole, as if nothing had been cut.
    u32 at(u32 ray, u32 offset) const { return ld32(copy + ray * 64 + offset); }
    static std::string hex(const u8* p) { std::string s; char b[12]; for (u32 k = 0; k < 64; k += 4) { snprintf(b, sizeof b, " %08X", ld32((u8*)p + k)); s += b; } return s; }
    u32 differ(const u8* rays, u32 first, u32 count, u32& which, u32& words) const { // how many of these rays are not as in the copy (the number of hits aside), the first of them, and in which words
        u32 k = 0; words = 0; for (u32 i = 0; i < count; i++) { const u8 *a = rays + i * 64, *b = copy + (first + i) * 64; if (!memcmp(a, b, 60)) continue; if (!k++) which = first + i; for (u32 w = 0; w < 15; w++) if (memcmp(a + w * 4, b + w * 4, 4)) words |= 1u << w; } return k; }
    u32 written_over(u32& which, u32& words) const { // the same for main memory
        u32 k = 0; words = 0; for (u32 i = 0; i < m; i++) { u32 a = 0, w = 0; if (!differ(P(ea + me.ray_order[i] * 64), i, 1, a, w)) continue; if (!k++) which = i; words |= w; } return k; }
    void refused(Piece& p, SpuThread& t, bool put, u32 lsa, u32 to, u32 size) const {
        p.bad = true; static std::atomic<u32> seen{ 0 }; if (seen++ >= 10) return;
        kz_log("KZ_RAY_SPLIT: rays %u to %u of %u: %s lsa %05X ea %08X size %X refused, %.2f ms after the job's start; the job runs whole", p.first, p.first + p.count - 1, n, put ? "PUT" : "GET", lsa, to, size, (audit::now() - began) / 1e6);
        u32 w = 0, m = 0; const u32 l = p.at && p.count <= 256 ? differ(t.ls + p.at, p.first, p.count, w, m) : 0; kz_log("  in its local store (%05X) %u rays differ from the copy, words %04X", p.at, l, m);
        if (l) { kz_log("  ray %u there:   %s", w, hex(t.ls + p.at + (w - p.first) * 64).c_str()); kz_log("  ray %u in the copy:%s", w, hex(copy + w * 64).c_str()); }
        const u32 g = written_over(w, m); kz_log("  in main memory (%08X) %u of %u rays differ from the copy, words %04X", ea, g, this->m, m); if (g) kz_log("  ray %u there:   %s", w, hex(P(ea + me.ray_order[w] * 64)).c_str());
    }
    bool dma(Piece& p, SpuThread& t, bool put, u32 lsa, u32 to, u32 size) const {
        const u32 off = to - ea; if (lsa + size > kSpuLsSize) { refused(p, t, put, lsa, to, size); return true; }
        if (off < n * 64) {
            if (!put) { if (size > 0x4000) { refused(p, t, put, lsa, to, size); return true; } memset(t.ls + lsa, 0, size); if (off < m * 64) memcpy(t.ls + lsa, copy + off, std::min(size, m * 64 - off)); p.at = lsa; return true; }
            if (size == 4 && off % 64 == 60 && off / 64 - p.first < p.count) { memcpy(copy + off, t.ls + lsa, 4); return true; }
        } else if (!put) { if (spu_dma_fits(lsa, to, size)) return false; }
        else if (size && size % 80 == 0 && spu_dma_fits(lsa, to, size)) for (u32 i = p.first; i < p.first + p.count; i++) if (at(i, 52) == to) return false;
        refused(p, t, put, lsa, to, size); return true;
    }
    u64 began = 0;

    void cast(Worker& by, u32 first, u32 count) const { // on the thread of by. The job's own local store does not change meanwhile: its worker is in share()
        if (raycast::on) { // KZ_RAYCAST_NATIVE: no local store needed. What it does not know ends the cutting up, and the job goes to the program whole
            const u64 from = audit::on ? audit::now() : 0; static thread_local std::vector<raycast::Answer> answers; if (!raycast::cast(s.ls + u, copy + first * 64, count, answers)) { bad = true; return; }
            for (u32 i = 0; i < count; i++) { if (answers[i].hit) answers[i].store(P(at(first + i, 52))); st32(copy + (first + i) * 64 + 60, answers[i].hit); } ended(by, from, count); return;
        }
        if (!by.rays) { by.rays = spu_new(p.name); by.rays->id = by.id; by.rays->owner = &by; by.rays->ext = ray_ext; by.rays->event = port_event; by.rays->dma = ray_dma; }
        SpuThread& h = *by.rays; const u64 from = audit::on ? audit::now() : 0; spu_reset(h); h.c.mem = nullptr; // so that plain transfers come to ray_dma as well: spu_transfer (spu_context.h) would make them itself
        memcpy(h.ls + p.link_base, s.ls + p.link_base, p.mem_size); memcpy(h.ls + RAY_CX, s.ls + cx, 0x80); memcpy(h.ls + RAY_USER, s.ls + u, 0x70);
        ls_w32(h, RAY_CX + 0x20, RAY_USER); ls_w32(h, RAY_CX + 0x34, RAY_ROOM); ls_w32(h, RAY_CX + 0x44, RAY_DONE);
        ls_w32(h, RAY_USER + 0x14, ea + first * 64); ls_w32(h, RAY_USER + 0x18, count);
        h.c.r[1] = spu_pref(RAY_STACK); h.c.r[3] = spu_pref(RAY_CX); Piece piece{ *this, first, count };
        SpuThread* const was = by.active.load(); by.active = &h; by.piece = &piece; spu_bind(&h); spu_run(h.c, p, p.link_base, p.link_base + 0x30, RAY_DONE); spu_bind(was); by.active = was; by.piece = nullptr;
        if (u32 w = 0, m = 0; !piece.bad && piece.at && count <= 256 && differ(h.ls + piece.at, first, count, w, m)) { // (more than 256 are read in parts)
            static std::atomic<u32> seen{ 0 }; if (seen++ < 5) kz_log("KZ_RAY_SPLIT: rays changed in a piece's local store, words %04X; ray %u:%s", m, w, hex(h.ls + piece.at + (w - first) * 64).c_str()); if (m >> 13 & 1) piece.bad = true; }
        if (piece.bad) bad = true;
        ended(by, from, count);
    }
    void ended(const Worker& by, u64 from, u32 count) const {
        if (!audit::on) return;
        const u64 to = audit::now(); if (audit::jobs_now.load(std::memory_order_relaxed)) audit::put(audit::RAY_PIECE, from, to, count, me.index << 8 | by.index);
        if (&by != &me) { audit::count(audit::RAYS_HELPED, 0, count); audit::count(audit::SPU_RUN_NS, to - from); }
    }
    void share() {
        // KZ_PARTICLE_RAYS=0, a test of what all these rays cost and not for playing (particles fall through the ground): only the first ray of a job is cast, the others have hit nothing
        if (static const bool none = [] { const char* e = getenv("KZ_PARTICLE_RAYS"); const bool z = e && *e == '0'; if (z) kz_log("KZ_PARTICLE_RAYS=0: the particles' rays hit nothing"); return z; }(); none && !packets && n > 1) {
            u8* const r = P(ls32(s, u + 0x14)); for (u32 i = 1; i < n; i++) *(volatile u32*)(r + i * 64 + 60) = 0;
            ls_w32(s, u + 0x18, 1); me.rays_at = u + 0x18; me.rays_n = n; audit::count(audit::RAYS_HELPED, 0, n - 1); return;
        }
        if (packets || n < 2 || (!ray_age && (!ray_split || n < ray_split + 2))) return;
        static const bool fits = [&] { const bool f = !p.pic && p.link_base == 0x4000 && p.link_base + p.mem_size <= RAY_ROOM_AT; kz_log(f ? "KZ_RAY_SPLIT=%u: jobs with more rays are shared between the workers" : "KZ_RAY_SPLIT=%u: not this wws04, jobs stay whole", ray_split); if (f && ray_age) kz_log("KZ_RAY_MEMORY=%llu%s", ray_age / 1000000, ray_doubt ? ", checked" : ""); return f; }(); if (!fits) return;
        static std::atomic<int> checks{ [] { const char* e = getenv("KZ_RAY_CHECK"); return e ? atoi(e) : 0; }() };
        began = audit::now(); ea = ls32(s, u + 0x14); me.ray_copy.resize(n * 64); copy = me.ray_copy.data(); memcpy(copy, P(ea), n * 64);
        for (u32 i = 0; i < n; i++) if (const u32 to = at(i, 52); !to || to & 15) { static std::atomic<u32> seen{ 0 }; if (seen++ < 10) kz_log("KZ_RAY_SPLIT: ray %u of %u at %08X has no place for its results when the job starts:%s", i, n, ea, hex(copy + i * 64).c_str()); return; }
        if (ray_age) remember();
        else { me.ray_order.resize(n); for (u32 i = 0; i < n; i++) me.ray_order[i] = i; m = n;
            const bool check = checks.load(std::memory_order_relaxed) > 0 && checks-- > 0; std::vector<u32> had; if (check) for (u32 i = 0; i < m; i++) had.push_back(at(i, 60));
            cast_all(); if (check && !bad) again(had); if (!bad) store(); }
        if (bad) return; // the job runs whole and writes every number of hits and every result itself
        ls_w32(s, u + 0x18, 1); me.rays_at = u + 0x18; me.rays_n = n;
    }
    void cast_all() { // the rays 1 to m - 1 of the copy
        if (m < 2) return; if (!ray_split || m < ray_split + 2) { cast(me, 1, m - 1); return; }
        Inst& in = *me.in; Shared j(this, 1, m, ray_split); u32 more = j.pieces() - 1; in.rays.offer(j); // offered first, then the bells: a worker reads its bell before it looks for pieces
        for (u32 g = 0; g < GROUPS; g++) { const u32 w = std::min(more, in.bells[g].sleepers.load()); kick(in, w, 1u << g); more -= w; }
        for (u32 a, c; in.rays.take_own(j, a, c); Shares::done(j)) cast(me, a, c);
        Shares::wait(j);
    }
    void store() const { // their numbers of hits, to main memory
        u32 w = 0, o = 0; if (const u32 k = written_over(w, o)) { static std::atomic<u32> seen{ 0 }; const u32 t = ++seen; // would explain a piece that reads its rays too late
            if (t <= 10 || !(t & (t - 1))) { kz_log("KZ_RAY_SPLIT: %u of %u rays at %08X were written over while their job ran (%.2f ms), words %04X; job number %u", k, m, ea, (audit::now() - began) / 1e6, o, t); kz_log("  ray %u was: %s", w, hex(copy + w * 64).c_str()); kz_log("  ray %u is:  %s", w, hex(P(ea + me.ray_order[w] * 64)).c_str()); } }
        for (u32 i = 1; i < m; i++) if (u8* r = P(ea + me.ray_order[i] * 64); !memcmp(r, copy + i * 64, 60)) *(volatile u32*)(r + 60) = *(const u32*)(copy + i * 64 + 60);
    }
    // KZ_RAY_MEMORY. First round: what a surface or a long ray does not answer is cast, as a long ray where the way of the particle is known. Second round: the rays themselves where the long one has
    // hit something within their own length or just behind it. Nothing goes to main memory before all is done, but results, which mean nothing without a number of hits.
    void remember() {
        RayMemory& mem = ray_memory(); auto& order = me.ray_order; auto& known = me.ray_known; auto& all = me.ray_all; auto& how = me.ray_how; auto& way = me.ray_way;
        all.assign(copy, copy + n * 64); order.resize(n); how.assign(n, CAST); way.resize(n); known.clear(); order[0] = 0; m = 1; u32 frees = 0, second = 0; // the first ray is the job's own
        auto add = [&](u32 i, const u8* ray) { memcpy(copy + m * 64, ray, 64); order[m++] = i; };
        for (u32 i = 1; i < n; i++) { const u8* ray = &all[i * 64]; u8 longer[64];
            if (Worker::Known k; mem.ask(ray, began, k.result)) { k.ray = i; k.to = ld32((u8*)ray + 52); known.push_back(k); how[i] = SURFACE; }
            else if (mem.free_way(ray, began)) { how[i] = FREE; frees++; }
            if (how[i] != CAST) { if (ray_doubt) add(i, ray); continue; }
            if (!ray_doubt && mem.foresee(ray, began, ray_age, longer, way[i])) { how[i] = LONG; add(i, longer); } else add(i, ray); }
        cast_all(); if (bad) return;
        for (u32 i = 1; i < m; i++) { const u32 r = order[i]; u8* ray = &all[r * 64]; const bool hit = at(i, 60) != 0; // the copy has what was cast, all[] what was asked
            if (how[r] == LONG) { RayMemory::Way& w = way[r]; const float own = RayMemory::step(ray, w);
                if (hit) { w.len *= std::clamp(std::bit_cast<float>(ld32(P(at(i, 52)) + 16)), 0.f, 1.f); w.len -= w.drop + .01f; } // free only up to there, and the particle has a size
                if (w.len > own) { mem.found_free(w, began, ray_age); st32(ray + 60, 0); mem.ended(ray, began); } else { how[r] = AGAIN; second++; }
            } else { memcpy(ray + 60, copy + i * 64 + 60, 4); if (how[r] == CAST) learn(ray); else if (how[r] == FREE) mem.ended(ray, began); } }
        if (ray_doubt) { doubt(frees); foresee_more(); if (bad) return; }
        if (second) { m = 1; for (u32 i = 1; i < n; i++) if (how[i] == AGAIN) add(i, &all[i * 64]); cast_all(); if (bad) return; for (u32 i = 1; i < m; i++) { const u32 r = order[i]; memcpy(&all[r * 64 + 60], copy + i * 64 + 60, 4); learn(&all[r * 64]); } }
        if (!ray_doubt) { for (auto& k : known) { memcpy(P(k.to), k.result, 80); st32(&all[k.ray * 64 + 60], 1); } for (u32 i = 1; i < n; i++) if (how[i] == FREE) { st32(&all[i * 64 + 60], 0); mem.ended(&all[i * 64], began); } }
        m = n; for (u32 i = 0; i < n; i++) order[i] = i; memcpy(copy, all.data(), n * 64); store();
        audit::count(audit::RAYS_KNOWN, 0, known.size()); audit::count(audit::RAYS_FREE, 0, frees); audit::count(audit::RAYS_AGAIN, 0, second);
    }
    enum : u8 { CAST, SURFACE, FREE, LONG, AGAIN };
    void learn(const u8* ray) const { if (const u32 h = ld32((u8*)ray + 60); h == 1) ray_memory().tell(ray, P(ld32((u8*)ray + 52)), began, ray_age); else if (!h) ray_memory().ended(ray, began); }
    void foresee_more() { // with KZ_RAY_MEMORY_CHECK every ray was cast by itself; the long ones that would have been cast instead come after them, so that there are ways to compare. Their results go nowhere that counts
        RayMemory& mem = ray_memory(); auto& order = me.ray_order; u8 longer[64]; m = 1; std::vector<std::pair<u32, std::vector<u8>>> kept;
        for (u32 i = 1; i < n; i++) if (const u8* ray = &me.ray_all[i * 64]; me.ray_how[i] == CAST && !ld32((u8*)ray + 60) && mem.foresee(ray, began, ray_age, longer, me.ray_way[i])) { memcpy(copy + m * 64, longer, 64); order[m++] = i; }
        cast_all(); if (bad) return;
        for (u32 i = 1; i < m; i++) { RayMemory::Way& w = me.ray_way[order[i]]; if (at(i, 60)) w.len = w.len * std::clamp(std::bit_cast<float>(ld32(P(at(i, 52)) + 16)), 0.f, 1.f) - w.drop - .01f; if (w.len > RayMemory::step(&me.ray_all[order[i] * 64], w)) mem.found_free(w, began, ray_age); }
    }
    void doubt(u32 frees) const { // every ray was cast: how do the answers compare
        static std::mutex l; static u64 jobs, rays, all, none, off_by[4], ways, struck; static double most; static constexpr double LIMIT[] = { .0001, .001, .005, .02 }; std::lock_guard g(l); jobs++; rays += n - 1; all += me.ray_known.size(); ways += frees;
        auto number = [](const u8* p) { return std::bit_cast<float>(ld32((u8*)p)); };
        for (u32 i = 1; i < n; i++) struck += me.ray_how[i] == FREE && at(i, 60);
        for (auto& k : me.ray_known) { if (!at(k.ray, 60)) { none++; continue; } double len = 0; for (u32 i = 0; i < 12; i += 4) { const double d = number(copy + k.ray * 64 + 16 + i) - number(copy + k.ray * 64 + i); len += d * d; }
            const double off = std::abs(number(k.result + 16) - number(P(k.to) + 16)) * std::sqrt(len); most = std::max(most, off); for (u32 i = 0; i < 4; i++) off_by[i] += off > LIMIT[i]; }
        if (!(jobs & (jobs - 1)) || jobs % 20000 == 0) { kz_log("KZ_RAY_MEMORY_CHECK: %llu jobs, %llu rays; %llu known from a surface: %llu hit nothing when cast; off by more than 0.1 mm: %llu, 1 mm: %llu, 5 mm: %llu, 20 mm: %llu; at most %.4f m", jobs, rays, all, none, off_by[0], off_by[1], off_by[2], off_by[3], most);
            kz_log("  %llu known to be free from a long ray: %llu hit something when cast", ways, struck); }
    }
    void again(const std::vector<u32>& had) const {
        auto results = [&] { std::vector<std::vector<u8>> v(m); for (u32 i = 1; i < m; i++) { v[i].assign(copy + i * 64, copy + i * 64 + 64); if (const u32 h = at(i, 60), a = at(i, 52); h && h <= 256) v[i].insert(v[i].end(), P(a), P(a) + h * 80); } return v; };
        const auto cut_up = results(); for (u32 i = 1; i < m; i++) st32(copy + i * 64 + 60, had[i]); cast(me, 1, m - 1); const auto whole = results();
        static std::mutex lock; static u32 jobs = 0, words = 0; static u64 all = 0, hits = 0, number = 0, other = 0; std::lock_guard l(lock); jobs++;
        for (u32 i = 1; i < m; i++) { const auto &a = cut_up[i], &b = whole[i]; all++; hits += (b.size() - 64) / 80; if (a.size() != b.size()) { number++; continue; }
            bool d = false; for (size_t k = 64; k < a.size(); k += 4) if (memcmp(&a[k], &b[k], 4)) { d = true; words |= 1u << (k - 64) % 80 / 4; } other += d; }
        if (!(jobs & (jobs - 1)) || jobs % 100 == 0) kz_log("KZ_RAY_CHECK: %u jobs cast again whole, %llu rays, %llu hits: %llu rays with another number of hits, %llu with other results (words %05X of 20)", jobs, all, hits, number, other, words);
    }
};
static bool ray_dma(SpuThread& t, bool put, u32 lsa, u32 ea, u32 size) { Piece& p = *(Piece*)((Worker*)t.owner)->piece; return p.job.dma(p, t, put, lsa, ea, size); }
// KZ_VIEW_SHARE: batches of elf13 (visible.cpp), on the thread of by, with its spare local store
static void sights_cast(Worker& by, const void* what, u32 first, u32 n, bool other) {
    if (!by.sight) { by.sight = spu_new("elf13"); by.sight->id = by.id; by.sight->owner = &by; } SpuThread& h = *by.sight; const u64 from = audit::jobs_now.load(std::memory_order_relaxed) ? audit::now() : 0;
    SpuThread* const was = by.active.load(); by.active = &h; spu_bind(&h); ((Sights*)what)->piece(h, by.sight_at, first, n, other); spu_bind(was); by.active = was;
    if (from) audit::put(audit::JOB, from, audit::now(), (u32)by.wid << 16 | by.index, 0, 0, other ? "elf13 helped" : "elf13 own share");
}
void sights_offer(SpuThread& owner, Shared& j, u32 wake) { Inst& in = *((Worker*)owner.owner)->in; in.sights.offer(j); for (u32 g = 0; g < GROUPS && wake; g++) { const u32 w = std::min(wake, in.bells[g].sleepers.load()); if (w) kick(in, w, 1u << g); wake -= w; } }
void sights_work(SpuThread& owner, Shared& j) { Worker& me = *(Worker*)owner.owner; for (u32 a, n; me.in->sights.take_own(j, a, n); Shares::done(j)) sights_cast(me, j.what, a, n, false); }
static bool help_sights(Worker& me, u32 epoch) { // stays with the run while it goes on, unless there is work of its own
    Inst& in = *me.in; auto& bell = in.bells[me.group]; const void* what = nullptr; bool any = false; u64 idle = 0;
    for (;;) {
        u32 a, n; if (Shared* j = in.sights.any() ? in.sights.take(a, n) : nullptr) { what = j->what; sights_cast(me, what, a, n, true); Shares::done(*j); any = true; idle = 0; if (bell.epoch.load(std::memory_order_relaxed) != epoch) return true; continue; }
        if (!what || !((const Sights*)what)->more() || bell.epoch.load(std::memory_order_relaxed) != epoch) return any; const u64 t = audit::now(); if (!idle) idle = t; else if (t - idle > 40000) return any; _mm_pause();
    }
}
static bool help_rays(Worker& me) { // a worker that has nothing to do: a piece of another's rays, if there is one
    u32 a, c; Shared* j = me.in->rays.take(a, c); if (!j) return false;
    ((const RayJob*)j->what)->cast(me, a, c); Shares::done(*j); return true;
}

// ---- KZ_MANAGER_NATIVE=1 (off unless set): the job manager natively, for jobs that are done natively themselves. The list, and how it is left for others: manager.h. Here is what goes round a job, and who is at it when.
// run_policy begins with the native loop, before the translated manager is even loaded. At an entry that is not for it the translated manager starts as always, and takes that entry itself. Where it would take one more (a job's call of +44) it
// asks the scheduler whether somebody else needs the worker, and if the next entry is one for here it is told so: it then finishes its job, puts everything back and leaves, as it does many times a frame anyway, and the loop goes on.
// A job that the native program gives back has been taken already. So the translated manager is started where it has just taken an entry, with this one (taken_already).
// =2, a test of that way out: every 16th job is given back, whether the native program could do it or not.
static int manager_way() { static const int way = [] { const char* e = getenv("KZ_MANAGER_NATIVE"); return e && !plain_loads && !job_tapes::on && !spu_jobs_checked && !spu_loads_checked ? atoi(e) : 0; }(); return way; }
namespace {
// The programs that it does, how many bytes of arguments they read, which rooms they ask for (a bit each), and from which they read an input. Looked at for each: of the job manager they ask for no more than native_ext knows, and nothing is
// left to it to be put back. (Not wws27 and the other sound programs: they hand buffers on in the local store, and have some put back; they are few.)
constexpr struct Cover { const char* program; u32 arguments, rooms, inputs; } COVERS[] = { { "wws00", 16, 7, 2 }, { "wws01", 12, 1, 0 }, { "wws02", 16, 1, 0 }, { "wws03", 4, 1, 0 }, { "wws04", 112, 3, 0 }, { "wws05", 80, 0x13, 0x12 }, { "wws23", 12, 0x1F, 0x1E }, { "wws24", 12, 15, 0 } };
struct Known { const SpuProgram* p = nullptr; const native::Whole* w = nullptr; u32 which = 0; };
enum Why : u32 { LATER, NO_NATIVE, FORM, GIVEN_BACK, WHYS, FINE }; constexpr const char* WHY[WHYS] = { "the translated manager had it already", "no native version", "of a form that is not known", "given back" };
struct { std::atomic<u64> all{ 0 }, visits{ 0 }, native_[std::size(COVERS)]{}, others[128][WHYS]{}; } man_count;
}
static Known covered(u32 image) { // which program lies there in main memory, and its native version, if that is switched on
    static thread_local struct { u32 ea = 0; Known k; } seen[32]; auto& s = seen[image >> 7 & 31]; const SpuProgram* const p = spu_image_at(image); if (s.ea == image && s.k.p == p) return s.k;
    s.ea = image; s.k = { p }; if (p) for (u32 i = 0; i < std::size(COVERS); i++) if (!strcmp(p->name, COVERS[i].program)) s.k = { p, native::whole(*p, ld32(g_mem + image + 0x10)), i }; return s.k;
}
static Why judge(const u8* commands, u32 size, manager::Plan& plan, Known& k) { // can this job be done here?
    if (!manager::read(commands, size, plan)) return FORM; const manager::Room& r = plan.room[plan.program]; k = covered(r.ea); if (!k.w) return NO_NATIVE; const Cover& c = COVERS[k.which];
    if (size - plan.arguments < c.arguments || ~plan.made & c.rooms || (!k.p->pic && r.page << 10 != k.p->link_base)) return FORM; for (u32 left = c.inputs; left; left &= left - 1) if (const u32 i = (u32)std::countr_zero(left); !(plan.filled >> i & 1) || !(plan.room[i].how & manager::LOADED)) return FORM; return FINE;
}
static bool next_is_ours(Worker& me, u32 list) { manager::Entry e; manager::Plan plan; Known k; const manager::Found f = manager::look(list, e); me.man.why = f == manager::JOB ? judge(g_mem + e.commands, e.size, plan, k) : f == manager::OTHER ? FORM : LATER; return me.man.why == FINE; }
static void man_tell(u64 more) { // how many jobs went which way, each time that their number has doubled
    const u64 was = man_count.all.fetch_add(more), now = was + more; if (now < 1024 || std::bit_width(was) == std::bit_width(now)) return; std::string a, b; u64 ours = 0; char s[120];
    for (u32 i = 0; i < std::size(COVERS); i++) if (const u64 n = man_count.native_[i].load()) { ours += n; snprintf(s, sizeof s, " %s %llu", COVERS[i].program, (unsigned long long)n); a += s; }
    for (u32 i = 0; i < kSpuProgramCount && i < 128; i++) for (u32 w = 0; w < WHYS; w++) if (const u64 n = man_count.others[i][w].load()) { snprintf(s, sizeof s, " %s %llu (%s)", kSpuPrograms[i]->name, (unsigned long long)n, WHY[w]); b += s; }
    kz_log("KZ_MANAGER_NATIVE: %llu jobs, %llu of them without the translated manager, in %llu visits:%s; with it:%s", (unsigned long long)now, (unsigned long long)ours, (unsigned long long)man_count.visits.load(), a.c_str(), b.empty() ? " none" : b.c_str());
}
static void man_other(Worker& me, const SpuProgram& p, bool given) { // the translated manager runs a job
    u32 why = NO_NATIVE; for (auto& c : COVERS) if (!strcmp(p.name, c.program) && native::takes(p)) why = given ? GIVEN_BACK : me.man.why == FORM ? FORM : LATER; me.man.why = LATER;
    for (u32 i = 0; i < kSpuProgramCount && i < 128; i++) if (kSpuPrograms[i] == &p) man_count.others[i][why].fetch_add(1, std::memory_order_relaxed); man_tell(1);
}
// What a native job asks of the job manager (Job::manager): the addresses in its context are the places of the questions themselves. No job is loaded meanwhile, so most of it needs no more than an answer.
static u32 native_ext(SpuThread& s, u32 target) {
    Worker& me = *(Worker*)s.owner; SpuContext& c = s.c; RayJob::put_back(me, s);
    switch (target) {
    case 0x34: { const u32 k = spu_word0(c.r[4]) & 15, e = ls32(s, manager::AT_ROOMS + k * 4), d = manager::AT_BUFFERS + k * 8; if (!e) spu_die(s, "asks for room %u, which the job does not have", k); c.r[3] = _mm_set_epi32((int)(k << 24), (int)((e >> 24) << 24 | (e >> 16 & 255) << 8), (int)(ls32(s, d + 4) & ~15u), (int)((ls32(s, d) & 0x3FFF00) >> 4)); break; } // {which, where / 4 and how large / 4, what it is filled from, how much of it}
    case 0x3C: { const u32 k = 31 - (u32)std::countl_zero(~me.man.tags); if (me.man.tags == ~0u) spu_die(s, "wants more numbers for transfers than there are"); me.man.tags |= 1u << k; c.r[3] = spu_pref(k); break; } // the highest that is free. No transfer of a native job needs one
    case 0x40: me.man.tags &= ~(1u << (spu_word0(c.r[3]) & 31)); break;
    case 0x44: break;                                        // it has what it needs: the next may be loaded. Nothing is, here: one that is taken and waits for this one to end is a job that nobody else can do
    default: spu_die(s, "a native job asks the job manager for +%X, which the native one does not know", target);
    }
    return spu_word0(c.r[0]) & kSpuLsMask;
}
namespace {
struct ByHand { Worker& me; SpuThread& s; const u32 wid, list; manager::Plan plan; Known k; u32 n = 0, did[std::size(COVERS)]{};
    ByHand(Worker& me, u32 wid, const SpuProgram& policy) : me(me), s(*me.spu), wid(wid), list((u32)me.in->w[wid].arg) {
        spu_reset(s); kernel_area(s, me, wid); s.name = policy.name; s.ext = native_ext; s.stop = nullptr; s.event = port_event; s.c.program = &policy; s.loads = 0; s.later_n = 0; s.in_place = false; s.image = nullptr; me.job = nullptr; me.man.look_at = 0;
        u8* const c = s.ls + manager::AT_CONTEXT; memset(c, 0, 0x80); st32(c, me.num); st32(c + 4, KERNEL_TAG); st32(c + 12, me.in->ea); for (u32 k = 0x30; k <= 0x50; k += 4) st32(c + k, k); ls_w32(s, manager::AT_LIST, list); ls_w32(s, manager::AT_JOB, 0);
    }
    ~ByHand() { s.later_n = 0; s.c.program = nullptr; man_count.visits.fetch_add(1, std::memory_order_relaxed); if (!n) return; me.in->jobs += n; for (u32 i = 0; i < std::size(COVERS); i++) if (did[i]) man_count.native_[i].fetch_add(did[i], std::memory_order_relaxed); man_tell(n); }
    bool known(const manager::Entry& e) { u8* const c = s.ls + manager::AT_COMMANDS; memcpy(c, g_mem + e.commands, e.size); me.man.why = judge(c, e.size, plan, k); if (me.man.why == FINE && !manager::lay_out(s, plan, k.p)) me.man.why = FORM; return me.man.why == FINE; }
    bool run(const manager::Entry& e) { // as in policy_ext, for a job whose inputs are only noted down
        me.man.refused = false; if (memcmp(s.ls + manager::AT_COMMANDS, g_mem + e.commands, e.size)) return false; // (what was looked at is what was taken: a list is not emptied while a worker is at it. If ever it is, the translated manager reads the commands for itself)
        // KZ_MANAGER_NATIVE=2: each 16th is given back for a test. Not where several particle systems share a job (particle_groups.h): the translated update knows only the first of them, and the main thread would wait for the others for ever; the translated manager of the particles (wws03) makes jobs that the native update takes for such ones
        if (static thread_local u32 test; manager_way() == 2 && ++test % 16 == 0 && !(particle_groups::how && (!strcmp(k.p->name, "wws02") || !strcmp(k.p->name, "wws03")))) { me.man.refused = true; return false; }
        ls_w32(s, manager::AT_CONTEXT + 0x10, wid << 16 | e.taken); ls_w32(s, manager::AT_CONTEXT + 0x20, manager::AT_COMMANDS + plan.arguments); s.c.r[1] = spu_pref(manager::STACK); s.c.r[3] = spu_pref(manager::AT_CONTEXT); s.c.r[4] = _mm_setzero_si128(); me.man.tags = 0xFF;
        const SpuProgram& p = *k.p; const u64 t0 = jobs_on ? gcm_time_ns() : 0, a0 = audit::on ? audit::now() : 0; s.name = p.name; if (trace) kz_log("SPU %08X.%u workload %d: job %s, natively", me.in->ea, me.index, me.wid, p.name); bool done;
        { RayJob rays(me, s, p, k.w->entry); BeforeRun kept(s, p.name); TouchRun touch(s, me, p.name); JobSpan span(me, p.name); if (raycast::on) rays.share(); done = native::run(*k.w, s, plan.room[plan.program].page << 10); if (!done) RayJob::put_back(me, s); span.end(); }
        if (audit::on) audit::count(audit::SPU_RUN_NS, audit::now() - a0); s.name = me.policy->name; s.later_n = 0; if (!done) { me.man.refused = true; return false; } n++; did[k.which]++; if (jobs_on) { const u64 ns = gcm_time_ns() - t0; if (job_stats) job_count(p.name, ns); timeline(p.name, me.index | GetCurrentProcessorNumber() << 16, (u32)ns); } return true;
    }
    bool stay() { const u64 now = kz_timebase(); if (now < me.man.look_at) return true; me.man.look_at = now + 0x3000; return poll_workload(me) == wid; } // the scheduler is asked as often as the original does it: after the first job, and then every 154 us
    void wake(u32 ready) { kick(*me.in, hands_wanted(*me.in, wid, ready), 1u << me.in->w[wid].group); }
};
}
static bool manager_fits(Worker& me, const Workload& w) { // a list that this can work on? (me.policy is set)
    if (!manager_way() || me.num > 5 || w.arg >> 32 /* where the jobs are to be recorded: nowhere, in the game */ || w.arg & 127 || !w.arg || !(me.policy = spu_image_at(w.module)) || strcmp(me.policy->name, "policy0") || !spu_lookup(*me.policy, 0, 0x30A8)) return false;
    static const bool any = [] { std::string t; for (auto& c : COVERS) for (u32 i = 0; i < kSpuProgramCount; i++) if (!strcmp(kSpuPrograms[i]->name, c.program)) if (const auto* n = native::whole(*kSpuPrograms[i], 0x30)) t += std::string(t.empty() ? " " : ", ") + n->name + " (" + c.program + ")";
        kz_log("KZ_MANAGER_NATIVE=%d: %s%s", manager_way(), t.empty() ? "no program that it could do is switched on" : "these jobs go without the translated job manager:", t.c_str()); return !t.empty(); }(); return any;
}
// The translated manager asks what to run next, before it takes one more. The scheduler itself every 154 us, as always; in between only: is the next one for the native loop?
static u32 man_select(Worker& me, SpuThread& s) { const u64 now = kz_timebase(); u32 to = (u32)me.wid; if (now >= me.man.look_at) { me.man.look_at = now + 0x3000; to = poll_workload(me); } if (to != (u32)me.wid || !next_is_ours(me, ls32(s, manager::AT_LIST))) return to; me.man.again = true; return WKL_SYSTEM; }
// The local store and the registers as the translated manager has them when it has just taken an entry (at 030A8): what it does at its start (00A10, 02C40), and what the function that takes one (02468) answers
static u32 taken_already(SpuThread& s, const Worker& me, u32 wid, const manager::Entry& e) {
    const auto quad = [&](u32 at, u32 a, u32 b, u32 c, u32 d) { st32(s.ls + at, a); st32(s.ls + at + 4, b); st32(s.ls + at + 8, c); st32(s.ls + at + 12, d); }; const Workload& w = me.in->w[wid]; const u32 list = (u32)w.arg, sp = ls32(s, 0x1540), room = ls32(s, 0x1544); const u8* const l = g_mem + list;
    quad(sp, sp + 32, room + 32, 32, 32); quad(sp + 16, 0, 0, 0, 0); quad(sp + 32, 0, 0, 0, 0); quad(0, 0x30014580, 0x30014580, 0x30014580, 0x30014580); quad(0x3E000, 0x71077345, 0x71077345, 0x71077345, 0x71077345); // its stack; where interrupts go: to 00A2C; a mark at the end of the jobs' stack
    quad(0x14E0, 0, list, 0, 0); quad(0x13F0, list, 0, 0, 0); quad(0x1330, me.num, KERNEL_TAG, 0, me.in->ea); quad(0x1400, wid, 0, w.module, w.unique); quad(0xD80, 0xB00, 0xB00, 0xB00, 0xB00); quad(0x1570, 0x2D48, 0x2D48, 0x2D48, 0x2D48); spu_wrch(s.c, 1, SPU_EV_STALL);
    s.c.r[1] = _mm_set_epi32((int)sp, (int)room, 0, 0); s.c.r[3] = pref64(e.value); s.c.r[4] = spu_pref(e.taken); s.c.r[5] = _mm_set_epi32((int)e.kind, (int)ld32((u8*)l + 12), (int)ld32((u8*)l), (int)ld32((u8*)l + 4)); return 0x30A8;
}

// Policy module. Everything outside the running program ends up in policy_ext: kernel calls, jobs, and jobs calling back.
static u32 policy_ext(SpuThread& s, u32 target) {
    Worker& me = *(Worker*)s.owner; SpuContext& c = s.c; const SpuProgram& pm = *me.policy; u32 ret = spu_word0(c.r[0]) & kSpuLsMask;
    if (target == 0) {                                     // interrupt: the module has put "bra handler" at address 0
        u32 w = ls32(s, 0), next = c.srr0; if (w >> 23 != 0x60) spu_die(s, "interrupt, but the vector holds %08X", w);
        return spu_run(c, pm, LS_POLICY, (w >> 7 & 0xFFFF) << 2 & kSpuLsMask, next);
    }
    if (target == KERNEL_EXIT) return kSpuExit;
    if (target == KERNEL_SELECT) {
        if (spu_word0(c.r[3]) != 1) spu_die(s, "SPURS kernel select with argument %X", spu_word0(c.r[3]));
        { u32 to = 0; extern bool spu_on_tape(SpuThread&, u32&, bool); if (me.answers) to = me.answered < me.answers->size() ? (*me.answers)[me.answered++] : 0; else if (!spu_on_tape(s, to, false)) { to = me.man.on ? man_select(me, s) : poll_workload(me); spu_on_tape(s, to, true); } c.r[3] = spu_pref(to); } return ret;
    }
    if (target - LS_POLICY < pm.mem_size) { // a job uses the job API
        if (me.man.on && target == ls32(s, manager::AT_CONTEXT + 0x44)) ls_w32(s, 0x1530, 0); // the scheduler is to be asked now, not only when 154 us are over (man_select)
        u8* const mem = c.mem; const int loads = s.loads; if (!plain_loads) { s.loads = 1; c.mem = nullptr; } RayJob::put_back(me, s); auto run = [&] { return spu_run(c, pm, LS_POLICY, target, ret); }; const u32 r = me.skin ? me.skin->call(target, run) : run(); s.loads = loads; c.mem = mem; return r;
    }
    // A job. The job manager keeps the module's address at 0x1320.
    u32 base = ls32(s, 0x1320) & kSpuLsMask;
    if (!(me.job && me.job_base == base && !memcmp(s.ls + base, me.job->guid, 16))) { me.job = base >= LS_IMAGE && !(base & 15) ? spu_find_program(s.ls + base) : nullptr; me.job_base = base; }
    const u64 t0 = jobs_on ? gcm_time_ns() : 0;
    if (!me.job || target - base >= me.job->mem_size) if (auto* g = find_plugin(s, me, target)) {
        spu_settle(s); auto* p = g->p; const char* caller = s.name; s.name = p->name; u32 r = spu_run(c, *p, g->base, target, ret); s.name = caller; return r;
    }
    if (!me.job || target - base >= me.job->mem_size) spu_die(s, "branch to %05X, which belongs to no known module (job module at %05X)", target, base);
    const bool given = std::exchange(me.man.given, false); if (me.man.on) man_other(me, *me.job, given); s.name = me.job->name; me.in->jobs++; if (trace) kz_log("SPU %08X.%u workload %d: job %s", me.in->ea, me.index, me.wid, s.name);
     static const u32 dbg_post = getenv("KZ_DBG_POST") ? atoi(getenv("KZ_DBG_POST")) : 0; extern thread_local std::string* dbg_dma; std::string dbg_text; const bool dbg = dbg_post && gcm_flips() >= dbg_post && gcm_flips() < dbg_post + 3 && me.job->name[0] == 'w' && atoi(me.job->name + 3) >= 6 && atoi(me.job->name + 3) <= 22;
     if (dbg) { char b[64]; snprintf(b, sizeof b, "POST flip %u spu %u %s r3 %X:", gcm_flips(), me.index, me.job->name, spu_word0(c.r[3])); dbg_text = b; const u32 cx = spu_word0(c.r[3]) & kSpuLsMask; for (u32 i = 0; i < 0x40; i += 4) { snprintf(b, sizeof b, " %08X", ls32(s, cx + i)); dbg_text += b; } const u32 u = ls32(s, cx + 0x20) & kSpuLsMask; dbg_text += " USER"; for (u32 i = 0; i < 0x100; i += 4) { snprintf(b, sizeof b, " %08X", ls32(s, u + i)); dbg_text += b; } dbg_text += " DMA"; c.mem = nullptr; dbg_dma = &dbg_text; }
     const SpuProgram* ran = me.job; const u64 a0 = audit::on ? audit::now() : 0; static const SpuProgram* probes = [] { for (u32 i = 0; i < kSpuProgramCount; i++) if (!strcmp(kSpuPrograms[i]->name, "wws05")) return kSpuPrograms[i]; return (const SpuProgram*)nullptr; }();
     spu_forget_used(s, *ran); const u32 had = s.later_no; const bool ours = s.later_n && native::takes(*ran); if (s.later_n && !spu_jobs_checked && !(spu_probes_in_place && ran == probes) && !ours) spu_settle_for(s, *ran); if (spu_loads_checked) spu_loads_check(s, *ran); const int loads = s.loads; if (loads) c.mem = spu_direct; s.loads = 0; // what the job itself loads it wants at once
     u32 r; if (job_tapes::on && (!job_tapes::rare || (!strcmp(me.job->name, "wws02") && job_tapes::update_rare(s, base))) && job_tapes::due(s, *me.job)) r = job_tapes::record(s, *me.job, base, target, ret); else if (spu_jobs_checked && loads) r = spu_job_check(s, *me.job, base, target, ret); else { RayJob rays(me, s, *ran, target - base); SkinJob skin(s, *ran, target - base); if (skin.on()) me.skin = &skin; struct Off { Worker& w; ~Off() { w.skin = nullptr; } } off{ me }; BeforeRun kept(s, ran->name); TouchRun touch(s, me, ran->name); JobSpan span(me, ran->name); if (raycast::on) rays.share(); if (!skin.on() && !given && native::job(s, *me.job, base, target)) r = ret; else { if (ours) spu_settle_for(s, *ran); if (!raycast::on) rays.share(); r = spu_run(c, *me.job, base, target, ret); } span.end(); } for (u32 k = 0; k < s.later_n; k++) if ((s32)(s.later[k].no - had) < 0) s.later[k].used = true; if (audit::on) audit::count(audit::SPU_RUN_NS, audit::now() - a0); s.loads = loads; if (loads) c.mem = nullptr; if (dbg) { dbg_dma = nullptr; c.mem = g_mem; static FILE* const f = fopen("build/runs/post.txt", "w"); dbg_text += "\n"; fwrite(dbg_text.data(), 1, dbg_text.size(), f); fflush(f); } s.name = pm.name; if (jobs_on) { u64 n = gcm_time_ns() - t0; if (job_stats) job_count(ran->name, n); timeline(ran->name, me.index | GetCurrentProcessorNumber() << 16, (u32)n); } return r;
}
// job_tapes.h: a worker that plays jobs from a tape, and tasks that run to their end without a wait (the engine's five)
static u32 task_ext(SpuThread& s, u32 target); static u32 task_stop(SpuThread& s, u32 signal, u32 pc);
struct Stage { Inst in; Worker w; };
Stage* stage_new() { auto* g = new Stage; g->w.in = &g->in; g->w.spu = spu_new("tape"); return g; }
SpuThread& stage_set(Stage& g, const job_tapes::Job& j, const std::vector<u32>* answers, const std::vector<u32>* happened) {
    Worker& w = g.w; SpuThread& s = *w.spu; spu_reset(s); u32* const sleep_on = s.c.sleep_on; u8* const mem = s.c.mem; memcpy(s.ls, j.ls.data(), kSpuLsSize); s.c = j.c; s.c.ls = s.ls; s.c.user = &s; s.c.mem = mem; s.c.sleep_on = sleep_on; s.c.depth = s.c.nesting = 0;
    s.res_ea = j.state.res_ea; s.ev_status = j.state.ev_status; s.ev_mask = j.state.ev_mask; s.stalled = j.state.stalled; s.stall_notify = j.state.stall_notify; s.out_mbox = j.state.out_mbox; s.out_full = j.state.out_full != 0;
    s.ext = policy_ext; s.stop = nullptr; s.event = [](SpuThread&, u32, u32, u32) { return 0u; }; s.owner = &w; s.name = j.program->name; s.watch_line = 0; s.line_stored = nullptr; s.loads = 0; s.later_n = 0; s.image = nullptr; s.tape = nullptr; s.guard = nullptr; s.happened = happened; s.happened_at = 0; s.dec_base = kz_timebase() + 0x40000000; /* the timer does not run out: what a job does must not depend on how fast it is */
    w.policy = spu_find_program(s.ls + LS_POLICY); w.job = j.program; w.job_base = j.base; w.skin = nullptr; for (auto& p : w.plugins) p = {}; w.answers = answers; w.answered = 0; s.c.program = w.policy; s.c.bias = 0; if (j.ret == TASK_RETURN) { s.ext = task_ext; s.stop = task_stop; w.policy = nullptr; w.job = nullptr; s.c.program = j.program; } spu_bind(&s); return s;
}
bool stage_skin(SpuThread& t, const job_tapes::Job& j, u32& back) { // KZ_SKIN on tape: as the game runs it (policy_ext), or the player would time the translated program
    Worker& w = *(Worker*)t.owner; SkinJob skin(t, *j.program, j.target - j.base); if (!skin.on()) return false; w.skin = &skin; struct Off { Worker& w; ~Off() { w.skin = nullptr; } } off{ w }; back = spu_run(t.c, *j.program, j.base, j.target, j.ret); return true;
}
static void translated_manager(Worker& me, u32 wid, const manager::Entry* given) { // given: it has this one already
    SpuThread& s = *me.spu; Workload& w = me.in->w[wid];
    if (w.size > LS_IMAGE + 0x1000 - LS_POLICY) kz_fatal(nullptr, "SPURS policy module %08X is too large (%X)", w.module, w.size);
    memcpy(s.ls + LS_POLICY, P(w.module), w.size);
    me.policy = spu_find_program(s.ls + LS_POLICY); if (!me.policy) kz_fatal(nullptr, "SPURS policy module at %08X was not recompiled", w.module);
    spu_reset(s); kernel_area(s, me, wid); s.name = me.policy->name; s.ext = policy_ext; s.stop = nullptr; s.event = port_event; me.job = nullptr;
    s.later_n = 0; s.in_place = false; s.image = nullptr; static const bool turns = [] { const char* e = getenv("KZ_LOADS"); return e && *e == '2'; }(); // KZ_LOADS=0: load everything; 2: every other two seconds, to compare the frame times (tools/bench/turns.py)
    s.loads = plain_loads || (turns && gcm_time_ns() / 2000000000 % 2) || strcmp(me.policy->name, "policy0") ? 0 : spu_probes_in_place ? 2 : 1; if (s.loads) s.c.mem = nullptr;
    s.c.r[0] = spu_pref(KERNEL_EXIT); s.c.r[3] = spu_pref(0x100); s.c.r[4] = pref64(w.arg);
    spu_run(s.c, *me.policy, LS_POLICY, given ? taken_already(s, me, wid, *given) : me.policy->entry, KERNEL_EXIT); s.later_n = 0; s.loads = 0;
    if (!s.held.empty()) spu_die(s, "the policy module left with stalled DMA lists");
}
static void run_policy(Worker& me, u32 wid) {
    const Workload& w = me.in->w[wid]; if (!(me.man.on = manager_fits(me, w))) return translated_manager(me, wid, nullptr);
    for (bool more = true; more;) {
        manager::Entry e; manager::End end; { ByHand h(me, wid, *me.policy); end = manager::jobs(h, h.list, me.in->ea, wid, me.num, e); } if (end == manager::EMPTY || end == manager::LEAVE) break;
        me.man.again = false; me.man.given = end == manager::BACK && me.man.refused; me.man.look_at = 0; translated_manager(me, wid, end == manager::BACK ? &e : nullptr); more = me.man.again;
    }
    me.man.on = false;
}

// Tasks
static u32 task_stop(SpuThread& s, u32 signal, u32 pc) {
    if (signal == 0x102) { s.out_full = false; ls_w32(s, LS_EXIT_CODE, s.out_mbox); return kSpuExit; } // sys_spu_thread_exit
    if (signal == 0x3FFF) { // assertion functions get the message in $3
        const char* m = (const char*)s.ls + (spu_word0(s.c.r[3]) & kSpuLsMask); u32 n = 0; while (n < 120 && m[n] >= 32 && m[n] < 127) n++;
        spu_die(s, "assertion failed (stopd) at %05X: %.*s", pc, n > 5 ? n : 0, m);
    }
    spu_die(s, "stop %X at %05X", signal, pc);
}
static u32 task_ext(SpuThread& s, u32 target) {
    Worker& me = *(Worker*)s.owner; SpuContext& c = s.c; u32 ret = spu_word0(c.r[0]) & kSpuLsMask;
    if (target != TASK_SYSCALL) spu_die(s, "branch to %05X, outside the task", target);
    u32 ea = (u32)ld64(s.ls + LS_TASKSET + 0xB8), id = ls32(s, LS_TASKSET + 0xD4), what = spu_word0(c.r[3]);
    switch (what) {
    case 0: return kSpuExit;
    case 1: case 2:                                          // yield, wait for a signal
        if (!me.in->w[ls32(s, LS_WKL + 12)].ts->tasks[id]) spu_die(s, "a task without context save area cannot wait");
        // The task may only become visible as waiting once its stack is no longer in use, so the worker does that part.
        me.after = what == 1 ? A_YIELD : A_WAIT; { u32 csr = _mm_getcsr(); SwitchToFiber(me.fiber); _mm_setcsr(csr); }
        c.r[3] = spu_pref(0); return ret;
    case 3: { // poll: bit 0 = another task of this set can run, bit 1 = another workload should run
        u32 r = 0; extern bool spu_on_tape(SpuThread&, u32&, bool); if (me.answers) r = me.answered < me.answers->size() ? (*me.answers)[me.answered++] : 0; else if (!spu_on_tape(s, r, false)) { r = any(runnable_tasks(P(ea))) ? 1 : 0; if (poll_workload(me) != (u32)me.wid) r |= 2; spu_on_tape(s, r, true); }
        c.r[3] = spu_pref(r); return ret; }
    }
    spu_die(s, "task system call %u is not implemented", what);
}
static void task_image(SpuThread& s, const u8* e) { for (u32 i = 0, ph = ld32((u8*)e + 28), n = ld16((u8*)e + 44); i < n; i++) { u8* p = (u8*)e + ph + i * 32; if (ld32(p) != 1) continue; const u32 va = ld32(p + 8), fs = ld32(p + 16); memcpy(s.ls + va, e + ld32(p + 4), fs); memset(s.ls + va + fs, 0, ld32(p + 20) - fs); } }
static void task_load(SpuThread& s, Worker& me, u32 wid, Taskset& ts, u32 id, u32& entry, const SpuProgram*& prog, bool* bare = nullptr) { // bare: given, and set, if the task may do with a part of its image (native.h, Whole::from); then task_image brings the rest should it be needed
    u8* info = P(ts.ea + T_INFO + id * T_INFO_SIZE); u32 elf = (u32)ld64(info + 16); u8* e = P(elf);
    u32 ph = ld32(e + 28), n = ld16(e + 44), from = 0, to = 0; prog = nullptr; entry = ld32(e + 24); bool part = false;
    for (u32 i = 0; i < n; i++) {
        u8* p = e + ph + i * 32; if (ld32(p) != 1) continue;
        u32 o = ld32(p + 4), va = ld32(p + 8), fs = ld32(p + 16), ms = ld32(p + 20);
        if (va < LS_IMAGE || va + (u64)ms > kSpuLsSize || fs > ms) kz_fatal(nullptr, "SPU ELF %08X: segment %X+%X does not fit", elf, va, ms);
        if (!prog && (prog = spu_find_program(e + o)) && bare) { part = native::image(*prog, from, to); *bare = part && from == to; }
        if (part) { if (from < to && from >= va && to <= va + fs) { memcpy(s.ls + from, e + o + (from - va), to - from); *bare = true; } } else { memcpy(s.ls + va, e + o, fs); memset(s.ls + va + fs, 0, ms - fs); }
    }
    if (!prog) kz_fatal(nullptr, "SPURS task: the SPU ELF at %08X was not recompiled", elf);
    if (part && !*bare) task_image(s, e); spu_reset(s); kernel_area(s, me, wid); s.name = prog->name; s.ext = task_ext; s.stop = task_stop; s.event = port_event;
    memset(s.ls + LS_TASKSET, 0, LS_IMAGE - LS_TASKSET);
    memcpy(s.ls + LS_TASKSET + 0x80, info, T_INFO_SIZE);                               // arguments, ELF, context save area, LS pattern
    st64(s.ls + LS_TASKSET + 0xB8, ts.ea); ls_w32(s, LS_TASKSET + 0xC4, TASK_SYSCALL);
    ls_w32(s, LS_TASKSET + 0xD0, KERNEL_TAG); ls_w32(s, LS_TASKSET + 0xD4, id); ls_w32(s, 0x2FB8, LS_TASKSET);
    s.c.r[0] = spu_pref(TASK_RETURN); s.c.r[1] = spu_pref(0x3FFB0);
    s.c.r[3] = _mm_set_epi64x((s64)ld64(info), (s64)ld64(info + 8));
    s.c.r[4] = _mm_set_epi64x((s64)ld64(P(ts.ea + T_ARGS)), (s64)me.in->ea);
}
static void CALLBACK task_fiber(void* p) {
    Task& t = *(Task*)p; spu_run(t.spu->c, *t.program, LS_IMAGE, t.entry, TASK_RETURN);
    t.on->after = A_EXIT; SwitchToFiber(t.on->fiber);
}
// ---- KZ_LIGHTS_EARLY=1 (an experiment, off unless set). A frame waits for one chain of tasks: visible surfaces (elf13), scheduler (elf11), geometry draw lists (elf08, up to 3 ms), lights
// (elf09), visible surfaces of the shadow maps (elf13), their draw lists (elf06). elf08 starts elf09 at its very end, and all that elf09 takes from it are two words, the address of a list and its
// length, which elf08 only copies: the first elf13 has written list, address and length (2 ms before, in every frame looked at; kb, touch-2026-12-23.txt and lights-2026-12-23.txt). So here elf09
// starts when elf11 has ended, beside elf08, and the shadow tasks with it. The start that elf08 makes later is taken off the taskset without a run. Each of the three groups has a counter of its own
// that the main thread waits for (in the lines 011F4380, 011F4400 and 011F4480), and elf09 adds the shadow tasks to theirs before it lowers its own: they are all zero only when all is done, in whatever order.
// Not taken on trust: the arguments and the two words have to be as expected in 30 frames in a row first, and are compared in every frame after; once they are not, it stays off for that scene.
static const bool lights_early = [] { const char* e = getenv("KZ_LIGHTS_EARLY"); return e && *e == '1'; }();
enum : u32 { LIGHTS_FROM = 0x0C, LIGHTS_TO = 0xA0C }; // {length, address} in elf13's output (elf11's second argument); {address, length} in elf09's structure (its first)
static bool lights_same(const Lights& l) { const u8 *a = P(ld32((u8*)l.key + 4) + LIGHTS_FROM), *b = P(ld32((u8*)l.arg) + LIGHTS_TO); return ld32((u8*)a) == ld32((u8*)b + 4) && ld32((u8*)a + 4) == ld32((u8*)b); }
static void lights_off(Lights& l, const char* why) { l.state = -1; kz_log("KZ_LIGHTS_EARLY: off for the scene at %08X: %s", ld32(l.key), why); }
static bool task_places(Taskset& ts, u32 n) { Set en = ~set_load(P(ts.ea) + T_ENABLED); u32 k = 0; for (int id; k < n + 4 && (id = first(en)) >= 0; k++) en = en & ~bit_of((u32)id); return k >= n + 4; } // room for n more, and some to spare (others may add too)
static bool task_add(Inst& in, u32 wid, Taskset& ts, const u8* args, u64 elf) { // as create_task and send_signal
    int id = -1; line_update(ts.ea, [&](u8* s) { Set en = set_load(s + T_ENABLED); id = first(~en); if (id < 0) return false;
        Set b = bit_of((u32)id); set_store(s + T_ENABLED, en | b); for (u32 o : { T_READY, T_PENDING, T_SIGNALLED, T_WAITING }) set_store(s + o, set_load(s + o) & ~b); return true; });
    if (id < 0) return false;
    u8* info = P(ts.ea + T_INFO + id * T_INFO_SIZE); memset(info, 0, T_INFO_SIZE); memcpy(info, args, 16); st64(info + 16, elf); ts.exit_box[id] = 0;
    line_update(ts.ea, [&](u8* s) { set_store(s + T_PENDING, set_load(s + T_PENDING) | bit_of((u32)id)); return true; }); kick(in, 1, 1u << in.w[wid].group); return true;
}
static u32 lights_frame(Taskset& ts, const u8* key) { // elf11 is about to run; returns the number of this run
    std::lock_guard g(ts.lights_m); ts.lights_run++; ts.scene = -1; for (size_t i = 0; i < ts.lights.size(); i++) if (!memcmp(ts.lights[i].key, key, 16)) ts.scene = (int)i;
    if (ts.scene < 0) { if (ts.lights.size() >= 16) return ts.lights_run; Lights n; memcpy(n.key, key, 16); ts.lights.push_back(n); ts.scene = (int)ts.lights.size() - 1; }
    ts.lights[ts.scene].seen = false; return ts.lights_run;
}
static void lights_start(Inst& in, u32 wid, Taskset& ts, u32 run) { // elf11 has ended
    int id = -1; { std::lock_guard g(ts.lights_m); if (ts.scene < 0 || run != ts.lights_run) return; Lights& l = ts.lights[ts.scene]; if (l.state < 0) return;
        // seen: this worker lost its processor after elf11 had started elf08, for so long that elf08 is through and has started the lights (run, above: or even the next frame has begun). A second time would add the shadow tasks to a frame that is over.
        if (l.seen) return; if (l.owed || l.id >= 0) return lights_off(l, "the geometry task has not started the lights"); if (l.state < 30) return;
        const u8* from = P(ld32(l.key + 4) + LIGHTS_FROM); u8* to = P(ld32(l.arg) + LIGHTS_TO); const u32 length = ld32((u8*)from), list = ld32((u8*)from + 4); st32(to, list); st32(to + 4, length);
        line_update(ts.ea, [&](u8* s) { // as create_task
            Set en = set_load(s + T_ENABLED); id = first(~en); if (id < 0) return false;
            Set b = bit_of((u32)id); set_store(s + T_ENABLED, en | b); for (u32 o : { T_READY, T_PENDING, T_SIGNALLED, T_WAITING }) set_store(s + o, set_load(s + o) & ~b); return true; });
        if (id < 0) return; // no place: elf08 starts it as always
        u8* info = P(ts.ea + T_INFO + id * T_INFO_SIZE); memset(info, 0, T_INFO_SIZE); memcpy(info, l.arg, 16); st64(info + 16, l.elf); ts.exit_box[id] = 0; l.id = id; l.owed = true; }
    line_update(ts.ea, [&](u8* s) { set_store(s + T_PENDING, set_load(s + T_PENDING) | bit_of((u32)id)); return true; }); audit::count(audit::LIGHTS_EARLY); kick(in, 1, 1u << in.w[wid].group);
}
static bool lights_done(Taskset& ts, u32 id, u8* info) { // an elf09 is about to run. True: it has run already, this is the start that elf08 made
    std::lock_guard g(ts.lights_m); if (ts.scene < 0) return false; Lights& l = ts.lights[ts.scene]; if (l.id == (int)id) { l.id = -2; return false; } // ours
    if (l.owed) { // elf08 has written the two words by now
        l.owed = false; if (l.id == -2) l.id = -1; const bool as_known = !memcmp(l.arg, info, 16) && (u32)ld64(info + 16) == l.elf; if (!as_known || !lights_same(l)) lights_off(l, "what the geometry task gave the lights was not what they had been started with"); return as_known; }
    l.seen = true; if (l.state < 0) return false; const int was = l.state; const bool known = l.state > 0 && !memcmp(l.arg, info, 16) && l.elf == (u32)ld64(info + 16); memcpy(l.arg, info, 16); l.elf = (u32)ld64(info + 16);
    if (!lights_same(l)) { lights_off(l, "the list of the lights is not the one of the visible surfaces"); return false; } l.state = known ? std::min(l.state + 1, 30) : 1;
    if (l.state == 30 && was < 30) { static std::atomic<u32> said{ 0 }; if (said++ < 4) kz_log("KZ_LIGHTS_EARLY: from here on the lights of the scene at %08X start beside its geometry", ld32(l.key)); } return false;
}
// LEVEL OF DETAIL: elf13 (PortalZonesSPU) decides what a view shows and in which version. Every version of an object has the distance up to which it is used, and the program compares it with
// the distance times a scale that the engine takes from the camera's angle each frame (F3B280 -> the view's block +110). The program loads its block once, from the address in its first argument,
// so it gets a copy with another scale and the game's own memory stays as it is. Soldiers do not go by it (all there at 1 %), only scenery does. The block has the same scale once more at +F0:
// up to which distance whole zones are shown. That one stays the game's: at a quarter it hid the soldiers and walls behind the first arch of Corinth Sands.
// Above 100 % buildings are their near versions, groups of up to 100 pieces, farther away, and pieces beside a window's opening were missing (issue 164). Upstream gives such pieces a box that reaches everywhere, in the program's own copy;
// here no box is touched: a piece is shown where the whole of it is (visibility.cpp, KZ_VISIBILITY_PIECES). The translated program and KZ_VISIBLE have neither.
static void detail_view(SpuThread& s, const SpuProgram* p) {
    if (hzb::on && !strcmp(p->name, "elf13")) hzb::view(P(spu_word0(s.c.r[3])));
    const int percent = lod_percent(); if (percent == 100 || strcmp(p->name, "elf13")) return; constexpr u32 BLOCK = 0x140; thread_local const u32 to = svc_alloc(BLOCK, 128); if (!to) return;
    memcpy(P(to), P(spu_word0(s.c.r[3])), BLOCK); u8* at = P(to + 0x110); u32 w = ld32(at); float v; memcpy(&v, &w, 4); v *= 100.f / percent; memcpy(&w, &v, 4); st32(at, w);
    s.c.r[3] = _mm_insert_epi32(s.c.r[3], (int)to, 3);
}
static void run_taskset(Worker& me, u32 wid) {
    Inst& in = *me.in; Taskset& ts = *in.w[wid].ts; int id = -1; u32 last; { std::lock_guard l(in.m); last = ts.last; }
    line_update(ts.ea, [&](u8* l) {
        Set go = runnable_tasks(l); if (!any(go)) return false;
        id = first(go & after(last)); if (id < 0) id = first(go);                      // round robin
        Set b = bit_of((u32)id);
        set_store(l + T_READY, (set_load(l + T_READY) | set_load(l + T_PENDING)) & ~b); set_store(l + T_PENDING, {});
        if (any(set_load(l + T_WAITING) & b)) { set_store(l + T_WAITING, set_load(l + T_WAITING) & ~b); set_store(l + T_SIGNALLED, set_load(l + T_SIGNALLED) & ~b); }
        set_store(l + T_RUNNING, set_load(l + T_RUNNING) | b); return true;
    });
    { std::lock_guard l(in.m); in.w[wid].claiming--; if (id >= 0) ts.last = (u32)id; }
    if (id < 0) return;
    in.tasks_run++; if (trace) kz_log("SPU %08X.%u workload %u: task %d", in.ea, me.index, wid, id);
    Set b = bit_of((u32)id); u8* info = P(ts.ea + T_INFO + id * T_INFO_SIZE); Task*& slot = ts.tasks[id]; SpuThread* ran;
    if (!slot && !ld64(info + 24)) {                         // runs to completion: no second stack or local store needed
        u32 entry; const SpuProgram* p; ran = me.spu; bool bare = false; task_load(*ran, me, wid, ts, (u32)id, entry, p, job_tapes::on ? nullptr : &bare); const u8* const elf_of = P((u32)ld64(info + 16)); detail_view(*ran, p);
        ran->half = 0; if (halves_on && !strcmp(p->name, "elf08")) { // the geometry pass: halves.h
            if (!(ran->half = halves_part(info))) { alignas(16) u8 all[64]; if (const u32 parts = halves_make(info, all); parts > 1) { const u64 elf = ld64(info + 16); memcpy(info, all, 16);
                if (!task_places(ts, parts - 1)) halves_undo(all, 1, parts); else for (u32 k = 1; k < parts; k++) if (!task_add(in, wid, ts, all + k * 16, elf)) kz_fatal(nullptr, "KZ_LIST_HALVES: no place for a task");
                ran->half = halves_part(info); if ((ran->half & 255) < 2) ran->half = 0; memcpy(ran->ls + LS_TASKSET + 0x80, info, 16); ran->c.r[3] = _mm_set_epi64x((s64)ld64(info), (s64)ld64(info + 8)); } } }
        if (shadow_parts && !strcmp(p->name, "elf06")) ran->half = shadows_later(info) ? SHADOW_LATER : 0; if (shadow_parts && !strcmp(p->name, "elf06") && task_places(ts, 2)) { alignas(16) u8 all[48]; if (const u32 parts = shadows_make(info, all); parts > 1) { const u64 elf = ld64(info + 16); memcpy(info, all, 16);
            for (u32 k = 1; k < parts; k++) if (!task_add(in, wid, ts, all + k * 16, elf)) kz_fatal(nullptr, "KZ_SHADOW_PARTS: no place for a task"); memcpy(ran->ls + LS_TASKSET + 0x80, info, 16); ran->c.r[3] = _mm_set_epi64x((s64)ld64(info), (s64)ld64(info + 8)); } }
        const bool is_lights = lights_early && !strcmp(p->name, "elf09"), schedules = lights_early && !strcmp(p->name, "elf11"); u8 given[16]; u32 lights_run = 0; if (schedules) { memcpy(given, info, 16); lights_run = lights_frame(ts, given); }
        if (is_lights && lights_done(ts, (u32)id, info)) { line_update(ts.ea, [&](u8* l) { for (u32 o : { T_RUNNING, T_READY, T_PENDING, T_ENABLED, T_SIGNALLED, T_WAITING }) set_store(l + o, set_load(l + o) & ~b); return true; }); return; }
        // The engine's tasks (visible surfaces, then the lists of drawing commands) run one after the other, and the next frame cannot start before the last is done. So they come before
        // the jobs, which run beside them: Windows gives a thread of higher priority a processor at once, and one of the fast ones where there are two kinds.
        static const int prio = [] { const char* e = getenv("KZ_TPRIO"); return e ? atoi(e) : THREAD_PRIORITY_HIGHEST; }(); const bool up = prio && in.nspus > 1; if (up) SetThreadPriority(GetCurrentThread(), prio);
        struct Down { bool up; ~Down() { if (up) SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL); } } down{ up };
        const u64 t0 = jobs_on ? gcm_time_ns() : 0; JobSpan span(me, p->name); { BeforeRun kept(*ran, p->name); TouchRun touch(*ran, me, p->name); if (const bool waits = strstr("elf00 elf01 elf04", p->name) /* the physics' tasks wait for each other, within a run */; job_tapes::on && (waits ? job_tapes::named(*p) : strstr("elf06 elf07 elf08 elf09 elf11 elf13", p->name) != nullptr) && job_tapes::due(*ran, *p)) job_tapes::record(*ran, *p, LS_IMAGE, entry, TASK_RETURN, waits); else if (!native::job(*ran, *p, LS_IMAGE, entry)) { if (bare) task_image(*ran, elf_of); spu_run(ran->c, *p, LS_IMAGE, entry, TASK_RETURN); } } span.end(); if (schedules) lights_start(in, wid, ts, lights_run); if (jobs_on) { const u64 n = gcm_time_ns() - t0; if (job_stats) job_count(p->name, n); timeline(p->name, me.index | GetCurrentProcessorNumber() << 16, (u32)n); }
    } else {
        if (!slot) {
            auto* t = new Task; t->spu = spu_new("task"); task_load(*t->spu, me, wid, ts, (u32)id, t->entry, t->program); detail_view(*t->spu, t->program);
            t->fiber = CreateFiberEx(0x10000, 0x800000, FIBER_FLAG_FLOAT_SWITCH, task_fiber, t);
            if (!t->fiber) kz_fatal(nullptr, "cannot create a task stack (error %lu)", GetLastError());
            slot = t;
        }
        Task& t = *slot; ran = t.spu;
        for (;;) {
            t.on = &me; kernel_area(*ran, me, wid); me.active = ran; spu_bind(ran); const u64 t0 = jobs_on ? gcm_time_ns() : 0; JobSpan span(me, t.program->name); { TouchRun touch(*ran, me, t.program->name); SwitchToFiber(t.fiber); } span.end(); if (jobs_on && in.nspus > 1) timeline(t.program->name, me.index | GetCurrentProcessorNumber() << 16, (u32)(gcm_time_ns() - t0)); spu_bind(me.spu); me.active = me.spu;
            if (me.after == A_EXIT) break;
            bool again = false;
            line_update(ts.ea, [&](u8* l) {
                Set sig = set_load(l + T_SIGNALLED); again = false;
                if (me.after == A_YIELD) set_store(l + T_READY, set_load(l + T_READY) | b);
                else if (any(sig & b)) { set_store(l + T_SIGNALLED, sig & ~b); again = true; return true; }
                else set_store(l + T_WAITING, set_load(l + T_WAITING) | b);
                set_store(l + T_RUNNING, set_load(l + T_RUNNING) & ~b); return true;
            });
            if (!again) return;                              // from here on another worker may already be running it
        }
    }
    u32 code = ls32(*ran, LS_EXIT_CODE), box = ts.exit_box[id]; ts.exit_box[id] = 0;
    if (slot) { DeleteFiber(slot->fiber); spu_delete(slot->spu); delete slot; slot = nullptr; }
    if (box) { st32(P(box), code); st32(P(box + 4), 1); }
    line_update(ts.ea, [&](u8* l) { for (u32 o : { T_RUNNING, T_READY, T_PENDING, T_ENABLED, T_SIGNALLED, T_WAITING }) set_store(l + o, set_load(l + o) & ~b); return true; });
}

// ---- workers: one host thread per virtual SPU
static unsigned __stdcall worker_main(void* p) {
    Worker& me = *(Worker*)p; Inst& in = *me.in;
    wchar_t n[32]; swprintf(n, 32, L"SPURS %08X.%u", in.ea, me.index); SetThreadDescription(GetCurrentThread(), n);
    if (in.nspus > 1 && me.group != G_TASKS) thread_critical();
    ULONG guard = 0x8000; SetThreadStackGuarantee(&guard); me.tid = GetCurrentThreadId();
    me.fiber = ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH); spu_bind(me.spu);
    static const int spins = [] { if (const char* e = getenv("KZ_SPINS")) return atoi(e); return cpu_count() > 8 ? 100 : 10; }(); // looks before it sleeps: with few processors the others need them more
    while (!in.quit) {
        auto& bell = in.bells[me.group]; u32 epoch = bell.epoch.load(); bool more = false;
        {
            const u64 asked = audit::jobs_now.load(std::memory_order_relaxed) && in.nspus > 1 ? audit::now() : 0; std::lock_guard l(in.m); if (asked) if (const u64 t = audit::now(); t - asked >= 1000) audit::put(audit::WORKER_LOCK, asked, t, me.index);
            leave(in, me);
            if (me.next >= 0) { u32 w = (u32)me.next; me.next = -1; if (in.w[w].state == ST_RUNNABLE) me.wid = (int)w; else untake(in, w); }
            if (me.wid < 0) { me.wid = best_workload(in, me); if (me.wid >= 0) take(in, (u32)me.wid); }
            if (me.wid >= 0) {
                me.rotate = (u32)me.wid + 1;
                if (u32 sig = 0x8000 >> me.wid; ld16(P(in.ea + S_SIGNAL)) & sig) line_update(in.ea, [&](u8* g) { st16(g + S_SIGNAL, (u16)(ld16(g + S_SIGNAL) & ~sig)); return true; });
                if (bell.sleepers.load()) more = best_workload(in, me) >= 0;
            }
        }
        if (me.wid < 0) {
            if (in.sights.any() && help_sights(me, epoch)) continue;
            if (ray_split && in.rays.any() && help_rays(me)) continue; // what came meanwhile is seen after the piece: the bell is read again
            for (int i = 0; i < spins && bell.epoch.load(std::memory_order_relaxed) == epoch; i++) _mm_pause();
            if (jobs_on && in.nspus > 1) timeline("sleep", 0, me.index);
            const u64 slept = audit::jobs_now.load(std::memory_order_relaxed) && in.nspus > 1 ? audit::now() : 0; bell.sleepers++; WaitOnAddress(&bell.epoch, &epoch, 4, INFINITE); bell.sleepers--; if (slept) audit::put(audit::WORKER_SLEEP, slept, audit::now(), me.index, me.group);
            continue;
        }
        if (jobs_on && in.nspus > 1) timeline("enter", (u32)me.wid, me.index);
        if (more) kick(in, 1, 1u << me.group);              // pass the wake-up on
        const u64 entered = audit::jobs_now.load(std::memory_order_relaxed) && in.nspus > 1 ? audit::now() : 0; const u32 wid = (u32)me.wid;
        if (in.w[wid].ts) run_taskset(me, wid); else run_policy(me, wid);
        if (entered) audit::put(audit::MODULE, entered, audit::now(), wid << 16 | me.index);
    }
    { std::lock_guard l(in.m); leave(in, me); if (me.next >= 0) { untake(in, (u32)me.next); me.next = -1; } }
    spu_bind(nullptr); ConvertFiberToThread(); return 0;
}
static void start_workers(Inst& in) { // lock held; instances that never get a workload cost nothing
    if (!in.workers.empty()) return;
    static std::once_flag once; std::call_once(once, [] { timeBeginPeriod(1); });
    static std::atomic<u32> groups{ 0 }; u32 g = groups++;
    for (u32 i = 0; i < in.nspus + in.task_workers; i++) {
        auto w = std::make_unique<Worker>(); w->group = i < in.nspus ? G_SPU : G_TASKS; w->num = i < in.nspus ? i : i - in.nspus; w->in = &in; w->index = i; w->id = 0x04000000 + (g << 8) + i; w->spu = spu_new("idle"); w->spu->id = w->id; w->active = w->spu;
        in.workers.push_back(std::move(w));
    }
    for (auto& w : in.workers) if (!(w->thread = (void*)_beginthreadex(nullptr, 16 << 20, worker_main, w.get(), STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr))) kz_fatal(nullptr, "cannot create an SPU thread");
}

// SPU thread system calls that PPU code uses on SPURS threads (the printf service). False when not handled.
SpuThread* spu_running_on(u32 tid) { for (auto& i : insts) if (Inst* p = i.load()) for (auto& w : p->workers) if (w->tid == tid) return w->active.load(); return nullptr; } // for sampler.cpp
static Worker* find_worker(u32 id) { for (auto& i : insts) if (Inst* p = i.load()) for (auto& w : p->workers) if (w->id == id) return w.get(); return nullptr; }
bool spu_syscall(PPUContext& ctx, u32 n) {
    if (n != 181 && n != 182 && n != 190) return false;
    Worker* w = find_worker(A32(0)); auto ret = [&](u32 v) { ctx.r[3] = (u64)(s64)(s32)v; return true; };
    if (!w) return ret(ESRCH_);
    SpuThread& s = *w->active.load();
    if (n == 190) { spu_mbox_push(s, A32(1)); return ret(OK); }                      // write_spu_mb(id, value)
    u32 a = A32(1), t = A32(3); if (a >= kSpuLsSize || (t != 1 && t != 2 && t != 4 && t != 8) || (a & (t - 1))) return ret(EINVAL_);
    if (n == 181) { u64 v = A(2); if (t == 1) st8(s.ls + a, (u8)v); else if (t == 2) st16(s.ls + a, (u16)v); else if (t == 4) st32(s.ls + a, (u32)v); else st64(s.ls + a, v); return ret(OK); } // write_ls(id, address, value, size)
    st64(P(A(2)), t == 1 ? ld8(s.ls + a) : t == 2 ? ld16(s.ls + a) : t == 4 ? ld32(s.ls + a) : ld64(s.ls + a)); return ret(OK); // read_ls(id, address, value*, size)
}

// ---- library functions: instance
static std::string guest_str(u32 a, u32 n = 64) { return a ? std::string((char*)P(a), strnlen((char*)P(a), n)) : std::string(); }

// Attribute objects are opaque to callers; the fields are ours.
HLE(_cellSpursAttributeInitialize) { // (attribute, revision, sdk version, SPUs, SPU priority, PPU priority, exit if no work)
    u32 a = A32(0); NEED(a, 8, CORE_E); if (A32(3) < 1 || A32(3) > 8) RET(CORE_E | E_INVAL);
    memset(P(a), 0, 512); for (u32 i = 1; i < 7; i++) st32(P(a + i * 4), A32(i)); RET(OK);
}
HLE(cellSpursAttributeSetNamePrefix) { // (attribute, prefix, length)
    NEED(A(0), 8, CORE_E); if (!A32(1)) RET(CORE_E | E_NULL); if (A32(2) > 15) RET(CORE_E | E_INVAL);
    memset(P(A32(0) + 32), 0, 16); memcpy(P(A32(0) + 32), P(A(1)), A32(2)); RET(OK);
}
HLE(cellSpursAttributeSetSpuThreadGroupType) { NEED(A(0), 8, CORE_E); RET(OK); } // how lv2 would share SPUs with other thread groups; there are none
// The animation library keeps poses that do not fit into an SPU's local store in main memory, 32 KB for each SPU, and an SPU finds its own by its number. The engine sets that up for its 5 SPUs (sub_35000). The sixth we may
// add then has none, and a blend of more poses than fit stops it: the exoskeleton's skeleton is so large that only three do. The library takes up to 6 (edgeAnim: size of the areas, set up).
PPU_FUNC(orig_0039E068); PPU_FUNC(orig_0039E1E8);
PPU_FUNC(sub_0039E068) { if ((u32)ctx.r[3] == 5) ctx.r[3] = 6; orig_0039E068(ctx, base); }   // (SPUs, which of them, size)
PPU_FUNC(sub_0039E1E8) { if ((u32)ctx.r[4] == 5) ctx.r[4] = 6; orig_0039E1E8(ctx, base); }   // (context, SPUs, which of them, size, areas)
HLE(cellSpursInitializeWithAttribute) { // (spurs, attribute)
    u32 s = A32(0), a = A32(1); NEED(s, 128, CORE_E); NEED(a, 8, CORE_E);
    std::lock_guard g(inst_lock); if (find_inst(s)) RET(CORE_E | E_STAT);
    auto* in = new Inst; in->ea = s; in->nspus = ld32(P(a + 12)); in->spu_prio = (s32)ld32(P(a + 16)); in->ppu_prio = (s32)ld32(P(a + 20)); in->exit_if_no_work = ld32(P(a + 24)) & 1;
    in->prefix = guest_str(a + 32, 15);
    // Experiment only: another number of virtual SPUs for the main instance. The job manager's queue has room for seven, the
    // engine's priority tables for six.
    // The engine asks for 5. Its priority tables have entries for 6, so with enough processors it gets that many. With fewer than its other threads leave room for, more SPUs only
    // take turns with the main and the drawing thread, which everything waits for (measured on 4 cores: docs/STATUS.md, "Processor").
    if (in->nspus == 5) { const u32 n = cpu_count(); in->nspus = n >= 8 ? 6 : n >= 6 ? 5 : 4; }
    if (const char* e = getenv("KZ_SPUS"); e && in->nspus > 1) in->nspus = (u32)std::clamp(atoi(e), 1, 6); // 8 crashed the game's job manager (policy0) on SPU 7: its data exists for 6 SPUs
    if (u32 n = cpu_count(); in->nspus == 6 && n >= 12) in->task_workers = std::min(n - 8, 6u);
    if (const char* e = getenv("KZ_TASK_WORKERS"); e && in->nspus > 1) in->task_workers = (u32)std::clamp(atoi(e), 0, 6); // 8 (SPURS has room for 8 SPUs) stalled the game in loading: its tasks expect SPU numbers below 6
    memset(P(s), 0, S_SIZE); st8(P(s + S_NSPUS), (u8)in->nspus);
    for (auto& i : insts) if (!i.load()) { i.store(in, std::memory_order_release); kz_log("SPURS %08X: %u SPUs %s", s, in->nspus, in->prefix.c_str()); RET(OK); }
    delete in; RET(CORE_E | E_NOMEM);
}
HLE(cellSpursFinalize) {
    INST(in, A(0));
    { std::lock_guard l(in->m); for (auto& w : in->w) if (w.state != ST_NONE) RET(CORE_E | E_BUSY); }
    in->quit = true; kick(*in, 64); for (auto& w : in->workers) { WaitForSingleObject(w->thread, INFINITE); CloseHandle(w->thread); spu_delete(w->spu); w->active = w->spu = nullptr; if (w->rays) { spu_delete(w->rays); w->rays = nullptr; } }
    std::lock_guard g(inst_lock); for (auto& i : insts) if (i.load() == in) i.store(nullptr); // the object itself stays: a late caller may still hold it
    RET(OK);
}
HLE(cellSpursGetInfo) { // (spurs, info[280]); offsets confirmed by the engine's own debug output
    INST(in, A(0)); u32 o = A32(1); if (!o) RET(CORE_E | E_NULL); memset(P(o), 0, 280);
    st32(P(o), in->nspus); st32(P(o + 4), (u32)in->spu_prio); st32(P(o + 8), (u32)in->ppu_prio); st8(P(o + 12), in->exit_if_no_work);
    std::lock_guard l(in->m); for (u32 i = 0; i < in->workers.size(); i++) st32(P(o + 0x28 + i * 4), in->workers[i]->id);
    memcpy(P(o + 0x58), in->prefix.c_str(), in->prefix.size()); st32(P(o + 0x68), (u32)in->prefix.size()); RET(OK);
}
// SPU exceptions stop this program with a report, so a handler would never be called.
HLE(cellSpursSetExceptionEventHandler) { INST(in, A(0)); if (A32(1) >= WKL_MAX) RET(POLICY_E | E_INVAL); RET(OK); }
HLE(cellSpursAttachLv2EventQueue) { // (spurs, queue, port*, dynamic)
    INST(in, A(0)); u32 p = A32(2); if (!p) RET(CORE_E | E_NULL); std::lock_guard g(in->port_lock); u32 n = ld8(P(p));
    if (A32(3)) { for (n = 16; n < 64 && in->ports[n].used; n++); if (n == 64) RET(CORE_E | E_BUSY); } else if (n > 63) RET(CORE_E | E_INVAL); else if (in->ports[n].used) RET(CORE_E | E_BUSY);
    in->ports[n] = { A32(1), nullptr, true }; st8(P(p), (u8)n); RET(OK);
}
HLE(cellSpursDetachLv2EventQueue) { // (spurs, port)
    INST(in, A(0)); u32 n = A32(1) & 0xFF; if (n > 63) RET(CORE_E | E_INVAL); std::lock_guard g(in->port_lock); if (!in->ports[n].used) RET(CORE_E | E_STAT);
    in->ports[n] = {}; RET(OK);
}

// ---- workloads
static int add_workload(Inst& in, Workload&& w) {
    std::lock_guard l(in.m);
    for (u32 i = 0; i < WKL_MAX; i++) if (in.w[i].state == ST_NONE) {
        w.state = ST_RUNNABLE; w.unique = ++in.unique & 0xFF; u8* e = P(in.ea + S_WKLINFO + i * 32);
        st64(e, w.module); st64(e + 8, w.arg); st32(e + 16, w.size); st8(e + 20, (u8)w.unique); memcpy(e + 24, w.prio, 8);
        line_update(in.ea, [&](u8* g) { g[S_READY + i] = 0; st16(g + S_SIGNAL, (u16)(ld16(g + S_SIGNAL) & ~(0x8000 >> i))); return true; });
        line_update(in.ea + 0x80, [&](u8* g) { g[i] = ST_RUNNABLE; st32(g + S_ENABLED - 0x80, ld32(g + S_ENABLED - 0x80) | 0x80000000u >> i); return true; });
        if (w.ts) st32(P(w.ts->ea + T_WID), i);
        in.w[i] = std::move(w); start_workers(in); return (int)i;
    }
    return -1;
}
HLE(_cellSpursWorkloadAttributeInitialize) { // (attribute, revision, sdk, module, size, u64 data, priorities[8], min contention, max contention)
    u32 a = A32(0); NEED(a, 8, POLICY_E); NEED(A(3), 16, POLICY_E); if (!A32(6)) RET(POLICY_E | E_NULL);
    u32 maxc = ld32(P(ctx.r[1] + 0x74)); if (!A32(7) || !maxc) RET(POLICY_E | E_INVAL);
    memset(P(a), 0, 512); st32(P(a), A32(3)); st32(P(a + 4), A32(4)); st64(P(a + 8), A(5)); memcpy(P(a + 16), P(A(6)), 8); st32(P(a + 24), std::min(maxc, 8u)); RET(OK);
}
HLE(cellSpursWorkloadAttributeSetName) { NEED(A(0), 8, POLICY_E); st32(P(A(0) + 28), A32(1)); st32(P(A(0) + 32), A32(2)); RET(OK); } // (attribute, class, instance)
HLE(cellSpursAddWorkloadWithAttribute) { // (spurs, id*, attribute)
    INST(in, A(0)); u32 a = A32(2); if (!A32(1)) RET(POLICY_E | E_NULL); NEED(a, 8, POLICY_E);
    Workload w; w.module = ld32(P(a)); w.size = ld32(P(a + 4)); w.arg = ld64(P(a + 8)); memcpy(w.prio, P(a + 16), 8); w.max_cont = ld32(P(a + 24));
    w.cls_ea = ld32(P(a + 28)); w.name_ea = ld32(P(a + 32));
    const SpuProgram* p = spu_find_program(P(w.module)); if (!p) kz_fatal(&ctx, "SPURS policy module at %08X was not recompiled", w.module);
    std::string what = guest_str(w.cls_ea) + " " + guest_str(w.name_ea) + " (" + p->name + ")"; u64 arg = w.arg;
    // The frame waits for the post effects: the graphics queue cannot go on until the last of them is done. On the console nothing is lost when they share
    // the SPUs with jobs of the next frame, since the frame rate is fixed; above 30 fps they go first. With one SPU more, jobs may use that one too.
    w.is_gfx = guest_str(w.name_ea) == "jm_gfx";
    static const bool first = [] { const char* e = getenv("KZ_POST_FIRST"); return !e || *e != '0'; }(); if (first && guest_str(w.name_ea) == "jm_post") for (u8& q : w.prio) if (q) q = 1;
    if (in->nspus > 5 && w.max_cont == 5) w.max_cont = in->nspus;
    // Physics ray casts (jm_havok, 8 ms of work per frame) and skinning, particle geometry and light probes (jm_gfx, 11 ms) go to the task workers as well. They
    // belong to the next frame, and would share six SPUs with the post effects of this one. The job manager wants SPU numbers that are unique within a
    // workload, which they are since no other worker takes these jobs. None of the modules in these workloads (wws04; wws00, 01, 05, 23) reads its number;
    // the animation jobs (wws24) do and stay.
    const std::string name = guest_str(w.name_ea); static const int aside = [] { const char* e = getenv("KZ_ASIDE"); return e ? atoi(e) : 2; }(); if (in->task_workers && ((aside > 0 && name == "jm_havok") || (aside > 1 && name == "jm_gfx") || (aside > 2 && name == "jm_particles"))) w.group = G_TASKS;
    if (physics_first && in->task_workers && name == "jm_havok") { w.group = G_SPU; for (u8& q : w.prio) if (q) q = 2; }
    int i = add_workload(*in, std::move(w)); if (i < 0) RET(POLICY_E | E_AGAIN);
    st32(P(A(1)), (u32)i); { auto& x = in->w[i]; kz_log("SPURS %08X: workload %d = %s, data %08X, priorities %u %u %u %u %u %u %u %u, up to %u", in->ea, i, what.c_str(), (u32)arg, x.prio[0], x.prio[1], x.prio[2], x.prio[3], x.prio[4], x.prio[5], x.prio[6], x.prio[7], x.max_cont); } RET(OK);
}
HLE(cellSpursShutdownWorkload) { INST(in, A(0)); WKL(in, A32(1)); shut_down(*in, A32(1)); RET(OK); }
HLE(cellSpursWaitForWorkloadShutdown) {
    INST(in, A(0)); WKL(in, A32(1)); if (w.state == ST_RUNNABLE) RET(POLICY_E | E_STAT);
    in->changed.wait(lock, [&] { return w.state == ST_REMOVABLE; }); RET(OK);
}
static u32 remove_workload(Inst& in, u32 i) { // lock held
    if (in.w[i].state != ST_REMOVABLE) return POLICY_E | E_STAT;
    line_update(in.ea, [&](u8* g) { g[S_READY + i] = 0; return true; });
    line_update(in.ea + 0x80, [&](u8* g) { g[i] = ST_NONE; st32(g + S_ENABLED - 0x80, ld32(g + S_ENABLED - 0x80) & ~(0x80000000u >> i)); return true; });
    in.w[i] = {}; in.fed_by[i] = 0; for (auto& f : in.fed_by) f &= ~(1u << i); for (auto& f : in.feeders) if (u64 v = f.load(); v && v >> 32 == i) f = 0; return OK;
}
HLE(cellSpursRemoveWorkload) { INST(in, A(0)); WKL(in, A32(1)); RET(remove_workload(*in, A32(1))); }
HLE(cellSpursReadyCountStore) { // (spurs, id, value)
    INST(in, A(0)); u32 i = A32(1), v = A32(2); if (i >= WKL_MAX || v > 255) RET(POLICY_E | E_INVAL);
    if (ld8(P(in->ea + S_STATE + i)) != ST_RUNNABLE) RET(POLICY_E | E_STAT);
    if (jobs_on) timeline("ready by ppu", i, v); if (audit::jobs_now.load(std::memory_order_relaxed) && in->nspus > 1) { const u64 t = audit::now(); audit::put(audit::READY, t, t, i, v << 8 | ld8(P(in->ea + S_READY + i)), 0, "PPU"); }
    { static const u32 dbg_post = getenv("KZ_DBG_POST") ? atoi(getenv("KZ_DBG_POST")) : 0; static u32 seen; Workload& w = in->w[i];
      if (dbg_post && gcm_flips() >= dbg_post && gcm_flips() < dbg_post + 3 && guest_str(w.name_ea) == "jm_post") {
        static FILE* const f = fopen("build/runs/postlists.txt", "w"); const u32 d = (u32)w.arg; for (int k = 0; k < 4; k++) { const u32 n = ld32(P(d + 0x20 + 4 * k)), arr = ld32(P(d + 0x30 + 4 * k)), said = ld16(P(d + 0x40 + 16 * k)); fprintf(f, "flip %u lr %X thread kind %d entries %u at %08X announced %u, value %u\n", gcm_flips(), (u32)ctx.lr, k, n, arr, said, v);
          if (k == (int)ld8(P(d + 0x10 + 4)) || said) for (u32 q = 0; q < n && q < 64; q++) { const u64 e = ld64(P(arr + q * 8)); if (e) fprintf(f, "   entry %u: %016llX\n", q, e); } }
        fprintf(f, "  stack:"); for (u32 sp = (u32)ctx.r[1], q = 0; q < 12 && sp; q++) { sp = (u32)ld64(P(sp)); if (!sp) break; fprintf(f, " %X", (u32)ld64(P(sp + 16))); } fprintf(f, "\n"); fprintf(f, "  data:"); for (u32 q = 0; q < 0x80; q += 4) fprintf(f, " %08X", ld32(P(d + q))); fprintf(f, "\n"); fflush(f); (void)seen; } }
    line_update(in->ea, [&](u8* g) { g[S_READY + i] = (u8)v; return true; }); if (v) kick(*in, hands_wanted(*in, i, v), 1u << in->w[i].group); RET(OK);
}
HLE(cellSpursRequestIdleSpu) { INST(in, A(0)); if (A32(2) > 7) RET(POLICY_E | E_INVAL); WKL(in, A32(1)); w.idle_request = A32(2); lock.unlock(); kick(*in, in->nspus); RET(OK); } // (spurs, id, count)
HLE(cellSpursSetPriorities) { // (spurs, id, priorities[8])
    INST(in, A(0)); if (!A32(2)) RET(POLICY_E | E_NULL); for (int i = 0; i < 8; i++) if (P(A(2))[i] > 15) RET(POLICY_E | E_INVAL);
    WKL(in, A32(1)); memcpy(w.prio, P(A(2)), 8); memcpy(P(in->ea + S_WKLINFO + A32(1) * 32 + 24), w.prio, 8); lock.unlock(); kick(*in, in->nspus); RET(OK);
}
// The engine empties a job list once it is told that all of its jobs are done. But jobs also come from jobs of other lists: the particle jobs add theirs to jm_gfx and jm_havok.
// While the pause menu is up, the main thread empties jm_gfx with particle jobs still running. A job added between its last look and the clearing was wiped out and never ran;
// the particle job waited for it for ever, and with it the whole game (issue 70, docs/STATUS.md). So a list is only done when those that feed it are done too.
static bool feeder_task(Inst& in, u32 i, const Taskset& ts) { // does this taskset run, or is it about to run, a task that adds jobs to list i?
    const Set go = (runnable_tasks(P(ts.ea)) | set_load(P(ts.ea) + T_RUNNING)) & set_load(P(ts.ea) + T_ENABLED); if (!any(go)) return false;
    for (u32 id = 0; id < 128; id++) if (any(go & bit_of(id))) { const u64 key = (u64)i << 32 | (u32)ld64(P(ts.ea + T_INFO + id * T_INFO_SIZE + 16)); for (auto& f : in.feeders) if (f.load(std::memory_order_relaxed) == key) return true; }
    return false;
}
static bool list_open(Inst& in, u32 i) { // lock held
    static const bool on = [] { const char* e = getenv("KZ_FEED_WAIT"); return !e || *e != '0'; }();
    Workload& w = in.w[i]; const u32 from = in.fed_by[i].load(); bool open = false; if (!on || !from || w.state != ST_RUNNABLE) return false;
    for (u32 k = 0; k < WKL_MAX && !open; k++) if (from >> k & 1) { auto& f = in.w[k]; open = f.ts ? feeder_task(in, i, *f.ts) : f.cont || (f.state == ST_RUNNABLE && ld8(P(in.ea + S_READY + k))); }
    if (!open) open = ld8(P(in.ea + S_READY + i)) != 0;  // read after the others: what they added last is seen here
    if (!open) { w.open_since = 0; return false; }
    const u64 now = GetTickCount64(); if (!w.open_since) w.open_since = now;
    if (now - w.open_since < 2000) return true;
    if (now - w.open_since < 100000) { kz_log("SPURS %08X: workload %u is fed by %X, which do not finish; not waiting for them", in.ea, i, from); w.open_since = now - 100000; }
    return false;
}
HLE(cellSpursGetWorkloadInfo) { // (spurs, id, info[48]). The engine takes "ready count 0 and contention 0" to mean that all jobs are done.
    INST(in, A(0)); u32 o = A32(2); if (!o) RET(POLICY_E | E_NULL); WKL(in, A32(1)); u32 i = A32(1);
    st64(P(o), w.arg); memcpy(P(o + 8), w.prio, 8); st32(P(o + 16), w.module); st32(P(o + 20), w.size); st32(P(o + 24), w.cls_ea); st32(P(o + 28), w.name_ea);
    const bool wait = !w.cont && list_open(*in, i); if (w.cont) w.open_since = 0;
    st8(P(o + 32), (u8)(wait ? 1 : w.cont)); st8(P(o + 33), 1); st8(P(o + 34), (u8)w.max_cont); st8(P(o + 35), ld8(P(in->ea + S_READY + i)));
    st8(P(o + 36), (u8)w.idle_request); st8(P(o + 37), (ld16(P(in->ea + S_SIGNAL)) & 0x8000 >> i) != 0); memset(P(o + 38), 0, 10);
    if (wait) { lock.unlock();
#ifndef _WIN32
        void nap(u64 us); nap(20); RET(OK);
#endif
        SwitchToThread(); } // the caller asks again at once, and the workers need the lock
    RET(OK);
}

// ---- tasksets
HLE(_cellSpursTasksetAttributeInitialize) { // (attribute, revision, sdk, u64 argument, priorities[8], max contention)
    u32 a = A32(0); NEED(a, 8, TASK_E); if (!A32(4)) RET(TASK_E | E_NULL); if (!A32(5)) RET(TASK_E | E_INVAL);
    for (int i = 0; i < 8; i++) if (P(A(4))[i] > 15) RET(TASK_E | E_INVAL);
    memset(P(a), 0, 512); st64(P(a + 8), A(3)); memcpy(P(a + 16), P(A(4)), 8); st32(P(a + 24), std::min(A32(5), 8u)); st32(P(a + 32), 0x1900); RET(OK);
}
HLE(cellSpursTasksetAttributeSetName) { NEED(A(0), 8, TASK_E); st32(P(A(0) + 28), A32(1)); RET(OK); }
HLE(cellSpursTasksetAttributeSetTasksetSize) { NEED(A(0), 8, TASK_E); if (A32(1) != 0x1900 && A32(1) != 0x2900) RET(TASK_E | E_INVAL); st32(P(A(0) + 32), A32(1)); RET(OK); }
HLE(cellSpursCreateTasksetWithAttribute) { // (spurs, taskset, attribute)
    INST(in, A(0)); u32 t = A32(1), a = A32(2); NEED(t, 128, TASK_E); NEED(a, 8, TASK_E);
    memset(P(t), 0, ld32(P(a + 32))); st64(P(t + T_SPURS), in->ea); st64(P(t + T_ARGS), ld64(P(a + 8))); st32(P(t + 0x70), 0x00008080); // no task waits for the workload flag, none ran yet
    Workload w; w.ts = std::make_unique<Taskset>(); if (in->task_workers) w.group = G_TASKS; w.ts->ea = t; w.arg = t; memcpy(w.prio, P(a + 16), 8); w.max_cont = ld32(P(a + 24)); std::string n = guest_str(ld32(P(a + 28)));
    // KZ_TASK_SLOTS=1: as for the job lists above: the engine's 5 are all SPUs that it asked for, and here there are 6 workers for tasks. With KZ_LIST_HALVES=4 five tasks run for a millisecond and more, and the lights and the
    // shadow maps' lists (KZ_LIGHTS_EARLY) had to wait for one of them, with a worker free.
    if (physics_first && n == "HavokSpursTaskSet") { w.group = G_SPU; for (u8& q : w.prio) if (q) q = 1; }
    static const bool all = [] { const char* e = getenv("KZ_TASK_SLOTS"); return e && *e == '1'; }(); const u32 asked = w.max_cont; if (all && in->task_workers > 5 && asked == 5) w.max_cont = in->task_workers;
    const u32 most = w.max_cont; int i = add_workload(*in, std::move(w)); if (i < 0) RET(TASK_E | E_AGAIN);
    kz_log("SPURS %08X: workload %d = taskset %08X %s, up to %u at once (asked for %u)", in->ea, i, t, n.c_str(), most, asked); RET(OK);
}
Inst* taskset_inst(u32 t, u32& wid) {
    Inst* in = find_inst((u32)ld64(P(t + T_SPURS))); if (!in) return nullptr;
    wid = ld32(P(t + T_WID)); return wid < WKL_MAX && ld64(P(in->ea + S_WKLINFO + wid * 32 + 8)) == t ? in : nullptr;
}
HLE(cellSpursTasksetUnsetExceptionEventHandler) { TASKSET(in, wid, A(0)); RET(OK); }
HLE(cellSpursShutdownTaskset) { TASKSET(in, wid, A(0)); std::lock_guard l(in->m); shut_down(*in, wid); RET(OK); }
HLE(cellSpursJoinTaskset) {
    TASKSET(in, wid, A(0)); std::unique_lock l(in->m); in->changed.wait(l, [&] { return in->w[wid].state == ST_REMOVABLE; }); RET(remove_workload(*in, wid));
}
static u32 create_task(u32 ts, u32 out, u32 elf, u32 save, u32 size, u32 pattern, u32 arg, u32 box) {
    if (!ts || !elf) return TASK_E | E_NULL;
    if ((ts & 127) || (elf & 15) || (save & 127)) return TASK_E | E_ALIGN;
    u32 wid; Inst* in = taskset_inst(ts, wid); if (!in || ld8(P(in->ea + S_STATE + wid)) != ST_RUNNABLE) return TASK_E | E_STAT;
    u8* e = P(elf); if (ld32(e) != 0x7F454C46 || ld8(e + 4) != 1 || ld16(e + 18) != 23 || ld32(e + 24) < LS_IMAGE) return TASK_E | E_NOEXEC;
    if (save && (size < 0x400 || size > 0x3D400 || !pattern || (ld32(P(pattern)) & 0xFC000000))) return TASK_E | E_INVAL; // the low 12 KB belong to SPURS
    int id = -1;
    line_update(ts, [&](u8* l) {
        Set en = set_load(l + T_ENABLED); id = first(~en); if (id < 0) return false;
        Set b = bit_of((u32)id); set_store(l + T_ENABLED, en | b); for (u32 o : { T_READY, T_PENDING, T_SIGNALLED, T_WAITING }) set_store(l + o, set_load(l + o) & ~b); return true;
    });
    if (id < 0) return TASK_E | E_AGAIN;                     // callers retry in a loop
    u8* info = P(ts + T_INFO + id * T_INFO_SIZE); if (arg) memcpy(info, P(arg), 16); else memset(info, 0, 16);
    st64(info + 16, elf); st64(info + 24, save ? save | (size - 0x400) >> 11 : 0); if (pattern) memcpy(info + 32, P(pattern), 16); else memset(info + 32, 0, 16);
    in->w[wid].ts->exit_box[id] = box; if (out) st32(P(out), (u32)id);
    line_update(ts, [&](u8* l) { set_store(l + T_PENDING, set_load(l + T_PENDING) | bit_of((u32)id)); return true; }); kick(*in, 1); return OK;
}
HLE(cellSpursCreateTask) { RET(create_task(A32(0), A32(1), A32(2), A32(3), A32(4), A32(5), A32(6), 0)); } // (taskset, id*, elf, save area, its size, LS pattern*, argument*)
HLE(_cellSpursTaskAttributeInitialize) { // (attribute, revision, sdk, elf, save config*, argument*)
    u32 a = A32(0); NEED(a, 16, TASK_E); if (!A32(3)) RET(TASK_E | E_NULL); if (A32(4)) kz_fatal(&ctx, "SPURS task attribute with a context save configuration is not implemented");
    memset(P(a), 0, 256); st32(P(a), A32(3)); if (A32(5)) memcpy(P(a + 16), P(A(5)), 16); RET(OK);
}
// The game imports no function that reads an exit code, so {code, done} is a private layout.
HLE(cellSpursTaskExitCodeInitialize) { NEED(A(0), 8, TASK_E); st64(P(A(0)), 0); RET(OK); }
HLE(cellSpursTaskAttributeSetExitCodeContainer) { NEED(A(0), 16, TASK_E); st32(P(A(0) + 32), A32(1)); RET(OK); }
HLE(cellSpursCreateTaskWithAttribute) { u32 a = A32(2); NEED(a, 16, TASK_E); RET(create_task(A32(0), A32(1), ld32(P(a)), 0, 0, 0, a + 16, ld32(P(a + 32)))); } // (taskset, id*, attribute)
void signal_task(u32 ts, u32 id) {
    u32 wid; Inst* in = taskset_inst(ts, wid); if (!in) kz_fatal(nullptr, "signal to task %u of %08X, which is not a taskset", id, ts);
    line_update(ts, [&](u8* l) { set_store(l + T_SIGNALLED, set_load(l + T_SIGNALLED) | bit_of(id & 127)); return true; }); kick(*in, 1);
}
