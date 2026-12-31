// cellGcm: graphics memory map, command queue reader, flips and vertical sync.
// The engine writes RSX methods into a ring in its own memory; fifo_main reads them on a host thread. Synchronisation
// methods act here. Everything else goes to rsx_method(), which is where the Vulkan renderer attaches.
#include "hle.h"
#include "gcm.h"
#include "audit.h"
#include "cpus.h"
#include "gpu/post.h"
#include "rsx_backend.h"
#include "port_settings.h"
#include "display_sync.h"
#include "kbm.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <timeapi.h>
#include <algorithm>
#include <cmath>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>
#pragma comment(lib, "winmm.lib")

static constexpr u32 LOCAL = 0xC0000000, LOCAL_SIZE = 0x0F900000;       // 249 MB, what the retail driver exposes
static constexpr u32 DRV = 0xE0000000;                                  // driver-owned guest memory
static constexpr u32 CONTROL = DRV + 0x40, LABELS = DRV + 0x10000, REPORTS = LABELS + 0x1400;
static constexpr u32 IO_TABLE = DRV + 0x20000, EA_TABLE = DRV + 0x24000, DESC = DRV + 0x28000;
static constexpr u32 DRV_SIZE = 0x40000;
static constexpr u32 M_FLIP = 0xE944, M_USER = 0xE948;                  // private methods emitted below, outside the hardware range used by games

static u32 io_size, cmd_begin, cmd_size;
static std::mutex map_lock;
static std::atomic<bool> up{ false };
struct Buf { u32 offset, pitch, w, h; };
static Buf bufs[8];
static std::atomic<u32> h_vblank{ 0 }, h_flip{ 0 }, h_user{ 0 }, h_graphics{ 0 }, h_queue{ 0 };
static std::atomic<u32> flip_mode{ 2 };                                 // 1 = follow the display, 2 = immediately
static std::atomic<u64> vblanks{ 0 }, flips{ 0 };
static HANDLE vblank_event;

static std::atomic_ref<u32> ctl(u32 o) { return std::atomic_ref<u32>(*(u32*)P(CONTROL + o)); } // 0 put, 4 get, 8 reference

u32 gcm_io_to_ea(u32 io) { u16 e = ld16(P(EA_TABLE + (io >> 20) * 2)); return io >> 20 >= 512 || e == 0xFFFF ? 0 : (u32)e << 20 | (io & 0xFFFFF); }
u32 gcm_local(u32 off) { return LOCAL + off; }
// A mapping is undone as a whole, as libgcm does: by its first IO megabyte (cellGcmUnmapIoAddress) or its first main memory megabyte (cellGcmUnmapEaIoAddress).
// Undoing only the first megabyte leaked the rest: the game maps the same 54 MB again at every load, and after about nine loads the 512 MB of IO space were
// full, the next mapping failed, and from then on draws whose vertices lay there were left out (white ground under a window, 15 December).
static u32 map_runs[512];                                              // by first IO megabyte: megabytes in that mapping, 0 = no mapping starts there
static u32 map_io(u32 ea, u32 io, u32 size) {
    if ((ea | io | size) & 0xFFFFF || !size || (u64)io + size > 0x20000000) return 0x802100FF;
    std::lock_guard g(map_lock); map_runs[io >> 20] = size >> 20;
    for (u32 i = 0; i < size >> 20; i++) { st16(P(IO_TABLE + ((ea >> 20) + i) * 2), (u16)((io >> 20) + i)); st16(P(EA_TABLE + ((io >> 20) + i) * 2), (u16)((ea >> 20) + i)); }
    return OK;
}
bool gcm_map_extra(u32 ea, u32 io, u32 size) {
    for (u32 i = 0; i < size >> 20; i++) if ((io >> 20) + i >= 512 || ld16(P(EA_TABLE + ((io >> 20) + i) * 2)) != 0xFFFF) return false;
    return mem_alloc_at(ea, size) && map_io(ea, io, size) == OK;
}
static u32 unmap_io(u32 io) {
    const u32 first = io >> 20; if (io & 0xFFFFF || first >= 512 || ld16(P(EA_TABLE + first * 2)) == 0xFFFF) return 0x802100FF;
    std::lock_guard g(map_lock); const u32 n = std::max(map_runs[first], 1u); map_runs[first] = 0;
    for (u32 i = first; i < first + n && i < 512; i++) { const u16 e = ld16(P(EA_TABLE + i * 2)); if (e == 0xFFFF) continue; st16(P(EA_TABLE + i * 2), 0xFFFF); if (ld16(P(IO_TABLE + e * 2)) == i) st16(P(IO_TABLE + e * 2), 0xFFFF); }
    return OK;
}

// Native functions callable from guest code: descriptors point at unused words inside import stubs.
u32 native_descriptor(PPUFunc* f) {
    static std::mutex m; static u32 n; std::lock_guard g(m);
    if (n >= kz_import_count) kz_fatal(nullptr, "out of native descriptors");
    u32 code = kz_imports[n].stub + 4, d = DESC + n++ * 8;
    if (kz_func_table[(code - kz_text_begin) / 4]) kz_fatal(nullptr, "native descriptor slot %08X is taken", code);
    kz_func_table[(code - kz_text_begin) / 4] = f; st32(P(d), code); st32(P(d + 4), 0); return d;
}

// ---- interrupt handlers run on one guest thread, like the console's
static void call1(PPUContext& c, u32 fn, u64 a) { if (fn) { c.r[3] = a; guest_call(c, fn); } }
static std::mutex intr_lock; static u32 pending_flips; static std::vector<u32> pending_user;
static std::atomic<u64> vblank_skip{ 0 }; void gcm_skip_vblanks() { vblank_skip = vblanks.load(); } // the game stood still (movie_pause.cpp): the blanks meanwhile are not its
static std::atomic<bool> one_blank{ false }; static bool counts_two(int fps) { return (fps == 30 || fps == 45) && !one_blank; } // the engine's own count of two blanks a frame
// CUTSCENE FRAME RATE ORIGINAL (cut_fps 30): cut scenes, and 2 s after one ends, run at the console's 30 frames a second whatever FRAME RATE says. The game was
// only ever run so; faster, the Landing Bay scenes of The Cruiser freed something a character still held (docs/STATUS.md, 19 December 2026). The 2 s cover the
// moment between two cut scenes in which the game plays for a few frames. UNLOCKED (1): cut scenes at FRAME RATE.
// MENUS: with nothing to do the engine makes a thousand frames a second of a menu or a loading screen. While no mission is played (the game is not on top of the engine's own list of modes: main menu, pause menu, loading, films) and has not been for half a
// second, FRAME RATE is at most KZ_MENU_FPS (60 in defaults.cpp; 0: no limit). A single long frame in play is shorter than that; the first frame of play has the chosen rate again.
static int menu_fps(int fps, u64 now) {
    static const int most = [] { const char* e = getenv("KZ_MENU_FPS"); const int v = e ? atoi(e) : 0; if (v && v != 30 && v != 45 && (v < 60 || v > 1000)) kz_fatal(nullptr, "KZ_MENU_FPS=%s: 0, 30, 45 or 60 to 1000", e); return v; }(); if (!most) return fps;
    static std::atomic<u64> played{ 0 }, asked{ 0 }; static std::atomic<double> hz{ 0 }; if (kbm_in_play()) played = now; if (played && now - played < 500) return fps;
    if ((fps == 0 || fps == -2) && (!asked || now - asked > 1000)) { asked = now; hz = display_hz(); } return menu_rate(fps, hz, custom_fps(), most); // the screen's rate once a second: Windows can be slow to tell it
}
static int game_fps() {
    const PortSettings p = port_settings(); static std::atomic<u64> last_cut{ 0 }; const u64 now = GetTickCount64(); if (p.cut_fps == 30 && p.fps != 30 && kbm_cut_scene()) last_cut = now;
    const bool cut = p.cut_fps == 30 && p.fps != 30 && now - last_cut < 2000; const int fps = cut ? 30 : menu_fps(p.fps, now), why = cut ? 1 : fps != p.fps ? 2 : 0; if (static std::atomic<int> was{ 0 }; was.exchange(why) != why) { if (why == 2) kz_log("frame rate: %d in menus and while loading", fps); else kz_log("frame rate: %s", why ? "30 for a cut scene" : "as chosen again"); } return fps == FPS_VRR ? -1 : fps; // VRR: for the engine as UNCAPPED; the thread that presents holds the pictures (gpu/vk.cpp)
}
// ---- INPUT DELAY: REDUCED, input read just in time (as NVIDIA's Reflex does)
// The engine starts a frame when the GPU is done with the last one, reads the mouse or stick for its camera, and its commands are complete 1 to 2 ms later. The queue thread starts on them at
// the blank on which the engine's vertical blank handler (48F40) lets the frame go; until then they wait: at 60 fps some 12 ms, at 120 fps 1.5 to 3.5 (docs/INPUT.md). So the main thread waits right
// before the camera reads the input (input_soon, from the camera hooks in kbm.cpp) until that blank, less the time from the camera to the game's flip that nearly all of the last frames kept to
// (95%), less a margin that grows when frames come after their blank. The frame leaves at the same blank as before, with newer input in it. ORIGINAL, UNCAPPED and KZ_JIT=0: no wait. KZ_JIT_LOG: each frame.
static std::atomic<u64> game_flip_n{ 0 }; static std::mutex jit_lock; // under it:
// KZ_QUEUE_DRAIN=1: each frame that the game has asked for and that no blank has let go yet has a blank of its own first, and only then comes the new frame's; FRAMES AHEAD 2 keeps one of them in hand. Without, the next blank is taken for the new
// frame's own whatever waits: after a hitch (mostly while a level loads) a frame then stands in the line for the rest of the session, and every picture is a whole frame older than it need be. Letting it out by one longer wait did not last: with
// nothing in the line a fast computer is at its next camera before the blank that lets the frame before go, did not wait at all, and made two frames for one blank (kb, queue-drain).
// leaves: twice the number of frames that have got past the label which lets a frame go, and 1 if a blank has written it since: a leave in hand. Counted where the commands are read, one label and one flip a frame. Counting blanks and flips instead went
// wrong for good after a hitch: two blanks while the queue is behind are one leave, not two.
static std::atomic<u64> leaves{ 0 }; static u64 read_flips; // read_flips: only the thread that reads the commands
static void read_a_flip() { read_flips++; u64 s = leaves.load(std::memory_order_relaxed); while (s >> 1 != read_flips && !leaves.compare_exchange_weak(s, read_flips << 1 | (s & 1))) {} } // unchanged where the frame had its label before
static const bool drain = [] { const char* e = getenv("KZ_QUEUE_DRAIN"); return e && *e == '1'; }();
static double last_game_flip = 0, last_release = 0, period = 0, camera_at = 0, margin = .6, work[30]; static u32 works, lates, frames;
static std::atomic<u32> leave_ea{ 0 }; static std::atomic<s64> leave_taken{ 0 }; // FRAME RATE: CUSTOM (below): the engine's label that lets a frame go; when the queue thread last got past it (performance counter)
static std::atomic<double> beat_was{ 0 }, beat_next{ 0 }, beat_step{ 0 };        // the last blank, the next and a whole step, all of the performance counter; step 0: another FRAME RATE
static double beat_ahead(double was, double next, double step) { const double taken = (double)leave_taken.load(std::memory_order_relaxed); static const double f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return (double)q.QuadPart; }(); return taken > was + .0003 * f ? std::max(next, taken + LEAVE_CATCH_UP * step) : next; } // when the next leave is due: later where the last one was taken late
static double qpc_ms() { static const double f = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return 1000.0 / q.QuadPart; }(); LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart * f; }
static bool jit_on() { static const bool off = [] { const char* e = getenv("KZ_JIT"); return e && *e == '0'; }(); return !off && input_spare() >= 0 && port_settings().direct_input && game_fps() != -1; }
static bool jit_log() { static const bool log = getenv("KZ_JIT_LOG") != nullptr; return log; }
static void jit_blank() { // a blank on which the engine lets the newest frame go: called just before it does. The time and the leave change together, under the lock: the camera is often reached within a millisecond of a blank, and with one of them old
    // and the other new it did not wait at all, or a blank too long
    const int fps = game_fps(); std::lock_guard g(jit_lock); leaves.fetch_or(1); const double now = qpc_ms(); if (static int was = fps; was != fps) { was = fps; period = last_release = 0; } /* another rate, as after a menu or a cut scene: measured afresh. The mean of the old times made the first 30 frames wait for blanks that had gone by */ if (last_release > 0) { const double gap = now - last_release; if (gap > 3 && gap < 60) period = period > 0 ? period * .9 + gap * .1 : gap; } last_release = now;
    if (camera_at == 0) return; const bool late = last_game_flip < camera_at; // this frame's flip had not come yet
    lates += late; if (++frames == 60) { margin = lates > 3 ? std::min(margin + .3, 3.0) : lates == 0 ? std::max(margin - .05, .4) : margin; lates = frames = 0; } // more margin when more than 5% come late
    if (jit_log()) kz_log("jit: %s %.2f ms before the blank, margin %.2f ms", late ? "late, camera" : "flip", now - (late ? camera_at : last_game_flip), margin); camera_at = 0;
}
static void jit_game_flip() { std::lock_guard g(jit_lock); const double now = qpc_ms(); last_game_flip = now; game_flip_n++; if (camera_at > 0 && now - camera_at < 30) work[works++ % 30] = now - camera_at; }
void input_soon() { // the main thread, before a camera reads the input: once per frame
    static u64 done = ~0ull; const u64 k = game_flip_n; if (k == done) return; done = k; double until = 0;
    if (jit_on()) { std::lock_guard g(jit_lock); const double now = qpc_ms();
        if (period > 0 && works >= 10 && now - last_release < 4 * period) {
            double w[30]; const u32 m = std::min<u32>(works, 30); std::copy(work, work + m, w); std::sort(w, w + m); const double need = w[m * 95 / 100] + std::max(margin, input_spare()); /* INPUT WAIT */
            double blank = last_release + period, step = period; if (const double s = beat_step.load(std::memory_order_acquire); s > 0) { static const double ms = [] { LARGE_INTEGER q; QueryPerformanceFrequency(&q); return 1000. / q.QuadPart; }(); const double was = beat_was.load(std::memory_order_relaxed); step = s * ms; blank = beat_ahead(was, beat_next.load(std::memory_order_relaxed), s) * ms; if (drain && last_release < was * ms) blank = was * ms; /* that one is due and has not let a frame go yet */ } // CUSTOM: the leave that is really next. By the mean time between them a late one made the wait longer, the next later still, and so on: 45 frames a second at 60 on the Steam Deck
            while (blank < now - (drain ? step / 2 : 0)) blank += step; // the next blank that lets a frame go. Due and not come yet is still the next: it takes the frame that waits
            if (drain) { // how many blanks belong to frames made before this one
                const u64 s = leaves.load(std::memory_order_acquire), gone = (s >> 1) + (s & 1), waits = k > gone ? std::min<u64>(k - gone, 3) : 0; const int hold = (int)std::max(frames_ahead(), 1u) - 1; blank += ((int)waits - hold) * step;
                if (static u32 told = 0; (int)waits > hold && last_game_flip < last_release && told < 20) { told++; kz_log("jit: %u frame(s) stood in the line: the next waits for them", (u32)waits - hold); } }
            if (blank - need > now + .2) until = blank - need; // however long: with a limit on the wait (it was .8 of a frame) single frames of a fast computer did not wait at all, and showed the view a frame too old (issue 123)
        } }
    if (until > 0) { const double d = until - qpc_ms(); timeline("input wait", (u32)(d * 1000)); thread_local const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        if (timer && d > .8) { LARGE_INTEGER due; due.QuadPart = -(LONGLONG)((d - .5) * 10000); if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, 50); }
        while (qpc_ms() < until) YieldProcessor(); if (jit_log()) kz_log("jit: input %.2f ms later", d); }
    std::lock_guard g(jit_lock); camera_at = qpc_ms();
}

// ---- FRAME RATE: CUSTOM: a beat that gives way to a late frame, the same on every system
// The engine's blank writes 1 into a label, the queue thread waits for it before the next frame and takes it back: one leave at a time. At the other rates the blanks stand on a grid whatever happens: a frame that takes the leave late goes at
// once, the next has its leave a whole step after the last blank, so sooner after this one, and where the game does not reach the rate the leaves drift past its frames. Here the next blank comes nearly a step after the leave was taken (LEAVE_CATCH_UP), and so on until
// the grid is caught up with (more than a step behind: a new grid), and the presenting thread keeps the pictures apart (CATCH_UP): hardly closer than the rate allows (what a screen with G-Sync or FreeSync needs), the rate is kept all the same, and a game that is slower than it goes as it can.
// Moved for good, each frame a little late cost its time: 58.8 frames a second on the Steam Deck at 60 (kb, custom-cap). The input is still read just in time (input_soon), which it is not at UNCAPPED and VRR.
static PPU_FUNC(interrupt_main) {
    for (u64 seen = vblanks;;) {
        if (u64 s = vblank_skip.exchange(0); s > seen) seen = s;
        WaitForSingleObject(vblank_event, INFINITE);
        u32 f; std::vector<u32> us; { std::lock_guard g(intr_lock); f = pending_flips; pending_flips = 0; us.swap(pending_user); }
        while (f--) call1(ctx, h_flip, 1);
        for (u32 u : us) { timeline("user handler", u); call1(ctx, h_user, u); timeline("handler done", u); }
        // The engine shows a new frame at every second vertical blank: its handler (v1.00: 0x48F40) counts 0xED18CC down from 2 and lets the next frame go at 0.
        // 30 and 45 fps keep that (blanks at 60 and 90 Hz); otherwise every blank is the last one, and the blanks come as often as the frames should (vblank_main).
        for (u64 now = vblanks; seen < now; seen++) { if (h_vblank == 0xE78C70 && !counts_two(game_fps())) st32(P(0xED18CC), 1);
            const bool lets_go = h_vblank == 0xE78C70 && ld32(P(0xED18CC)) == 1; if (lets_go) { const u32 which = ld32(P(0xED18D0)); timeline("lets a frame go", which); leave_ea.store(which == 0x7FFFFFFF ? 0 : ld32(P(0xFE1180 + 20)) + which * ld32(P(0xFE1180 + 24)), std::memory_order_relaxed); jit_blank(); } call1(ctx, h_vblank, 1); }
    }
}
// The engine's vertical blank: 59.94 Hz (the console's) for 30 and 60 frames a second, 89.91 Hz for 45 and 90, 74.93 for 75, 119.88 Hz for 120, the monitor's refresh for DISPLAY (0), half of it for HALF DISPLAY (-2).
// UNCAPPED (-1): 1000 Hz from a timer alone, never followed nor spun for; the engine starts a frame as soon as it can, and the display takes the newest (MAILBOX).
// When the monitor has a fixed refresh at that rate or at a whole multiple of it, the blank follows the monitor's own (display_sync.cpp): every frame is
// then shown for the same number of refreshes. Otherwise (a variable refresh shows frames as they come), and for KZ_FPS=240 and runs without a window, an even timer.
static void beat(double at, double blank, int count) { // at, blank: of the performance counter
    static const double ns = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1e9 / f.QuadPart; }(); kz_beat_count.store((u32)count, std::memory_order_relaxed); kz_beat_blank.store((u32)(blank * ns), std::memory_order_relaxed); kz_beat_at.store((u64)(at * ns), std::memory_order_release); }
static void vblank_main() {
    SetThreadDescription(GetCurrentThread(), L"vertical blank"); timeBeginPeriod(1); static const bool follow = [] { const char* e = getenv("KZ_DISPLAY_SYNC"); return e ? *e != '0' : !getenv("KZ_NO_WINDOW"); }(); // KZ_DISPLAY_SYNC=1: the main monitor's, also without a window (measurements)
    const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); const double ntsc = f.QuadPart * 1001.0 / 60000.0; double next = (double)t.QuadPart; bool following = false;
    for (;;) {
        const int fps = game_fps(); const bool uncapped = fps == -1, moves = fps == FPS_CUSTOM; bool sync = false; double hz = follow && !uncapped && !moves ? display_follow(&sync) : 0;
#ifndef _WIN32
        if (follow && (uncapped || moves)) { bool no; display_follow(&no); } // nothing is followed, but the menu's name for AUTO keeps to the screen (display_hz)
#endif
        const double want = uncapped ? 1000 : fps == FPS_CUSTOM ? custom_fps() : fps == 0 ? (hz ? hz : 60) : fps < 0 ? (hz ? hz / 2 : 30) : fps == 45 ? 90 : fps <= 60 ? 60 : fps; // blanks a second (the engine counts two of them at 30 and 45)
        if (static u64 asked = 0; port_settings().fps != FPS_VRR) { kz_vrr_ns.store(0, std::memory_order_relaxed); asked = 0; } else if (const u64 ms = GetTickCount64(); ms - asked > 1000) { asked = ms; const double rate = follow ? display_hz() : 60; if (rate > 40) kz_vrr_ns.store((u32)(1e9 / vrr_rate(rate)), std::memory_order_relaxed); } // once a second, here: Windows is slow to answer while a fast mouse moves
        int every = 0; if (sync) { const double q = hz / want; const int r = (int)std::lround(q); if (r >= 1 && std::fabs(q - r) < 0.006 * r) every = r; }
        if (every) { bool ok = true; for (int i = 0; i < every && ok; i++) ok = display_wait(); if (ok) { if (!following) kz_log("display: frames follow the monitor, one engine blank every %d refreshes", every); following = true; QueryPerformanceCounter(&t); next = (double)t.QuadPart; beat(next, every * f.QuadPart / hz, counts_two(fps) ? 2 : 1); vblanks++; vblanks.notify_all(); SetEvent(vblank_event); continue; } }
        kz_beat_moves.store(moves, std::memory_order_relaxed); if (moves) kz_refresh_ns.store(0, std::memory_order_relaxed); /* Linux: nor does the thread that presents keep to the refreshes of the screen (display_follow tells them again at another rate) */ if (static double told = 0; moves && told != want) { told = want; kz_log("display: frames keep to a beat of %.3f Hz, and it gives way to a late one", want); }
        if (following) kz_log("display: frames keep to a timer at %.2f Hz", fps <= 0 ? want : want * 1000.0 / 1001.0); following = false;
        const double was = next; next += fps <= 0 ? f.QuadPart / want : ntsc * 60.0 / want; const double step = next - was; static double grid = 0; if (moves) { if (std::fabs(was - grid) > step) grid = was; grid += step; next = std::max(grid, was + LEAVE_CATCH_UP * step); beat_was.store(was, std::memory_order_relaxed); beat_next.store(next, std::memory_order_relaxed); } beat_step.store(moves ? step : 0, std::memory_order_release);
#ifndef _WIN32
        { bool one = false; double due = 0; const bool on = follow && !uncapped && !moves && display_next(was / f.QuadPart, want, fps == 30 || fps == 45 ? fps : want, due, one); if (on) next = due * f.QuadPart; one_blank = one; // Linux: the timer keeps to the screen's refreshes
          static int told = -1; const int state = on ? (one ? 2 : 1) : 0; if (state != told && (state || told > 0)) kz_log("display: %s", on ? (one ? "frames follow the screen, one engine blank a frame" : "frames follow the screen") : "frames keep to a timer"); told = state; }
#endif
#ifdef _WIN32
        constexpr double SPUN = 0.6; // a high resolution timer ends at most 0.5 ms late: it takes all but the last 0.6 ms, which are spun
#else
        constexpr double SPUN = 0.15; // Linux: a few hundredths of a millisecond late (sharp_timers in linux/src/winlite.cpp)
#endif
        for (bool slept = false;;) {
            QueryPerformanceCounter(&t); if (moves) if (const double due = beat_ahead(was, next, step); due > next) { next = due; slept = false; } // the leave of the last blank was taken late
            const double ms = (next - t.QuadPart) * 1000.0 / f.QuadPart; if (ms <= 0) break;
            if (uncapped) { if (timer) { LARGE_INTEGER due; due.QuadPart = -(LONGLONG)(ms * 10000); if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, INFINITE); } else Sleep(1); break; } // a few hundred us late do not matter here
            if (ms > SPUN + 0.1 && !slept && timer) { LARGE_INTEGER due; due.QuadPart = -(LONGLONG)((ms - SPUN) * 10000); if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, INFINITE); slept = true; } else YieldProcessor();
        }
        if (t.QuadPart - next > f.QuadPart) next = (double)t.QuadPart;  // resumed after a long stall
        beat(next, uncapped ? 0 : moves ? step : next - was > 0 && next - was < f.QuadPart ? next - was : f.QuadPart / want, counts_two(fps) ? 2 : 1);
        vblanks++; vblanks.notify_all(); SetEvent(vblank_event);
    }
}

// ---- command queue
static u64 method_count[0x4000]; static std::atomic<u64> fifo_words{ 0 };
static u32 sem_dma = 0x66616661, sem_off, sem_off4097;
static std::atomic<u64> last_flip_us{ 0 };
u64 gcm_flips() { return flips; }

static u32 label_ea(u32 dma, u32 off) {
    if (dma == 0xFEED0001) { u32 e = gcm_io_to_ea(off); if (!e) kz_fatal(nullptr, "semaphore at unmapped IO offset %08X", off); return e; } // main memory
    if (dma == 0xFEED0000) return LOCAL + off;
    if (off >= 0x1000) kz_fatal(nullptr, "semaphore offset %X outside the label area (dma %08X)", off, dma);
    return LABELS + off;
}
u32 gcm_report_ea(u32 dma, u32 off) {
    if (dma == 0x66626660) { if (off >= 2048 * 16) kz_fatal(nullptr, "report offset %X outside the report area", off); return REPORTS + off; }
    if (dma == 0xBAD68000 || dma == 0xFEED0001) { u32 e = gcm_io_to_ea(off); if (!e) kz_fatal(nullptr, "report at unmapped IO offset %08X", off); return e; }
    kz_fatal(nullptr, "unknown report dma %08X", dma);
}
u64 gcm_time_ns() { LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return (u64)(t.QuadPart / f.QuadPart) * 1000000000ull + (u64)(t.QuadPart % f.QuadPart) * 1000000000ull / f.QuadPart; }
void timeline(const char* what, u32 a, u32 b) { // kept in memory and written once the last frame is over, so that it disturbs little
    static std::atomic<u64> start{ ~0ull }; static const bool by_file = [] { const char* e = getenv("KZ_TIMELINE"); if (!e) return false; if (!strchr(e, '/')) { start = strtoull(e, nullptr, 10); return false; }
        std::thread([e] { while (GetFileAttributesA(e) == INVALID_FILE_ATTRIBUTES) Sleep(50); start = flips.load() + 2; }).detach(); return true; }(); // a path: starts when that file appears (sands.py)
    (void)by_file; const u64 from = start.load(std::memory_order_relaxed); static const u64 count = [] { const char* e = getenv("KZ_TIMELINE_FRAMES"); return e ? strtoull(e, nullptr, 10) : 6ull; }();
    if (from == ~0ull) return; u64 f = flips.load(std::memory_order_relaxed); struct E { u64 t; const char* what; u32 a, b; }; static constexpr u32 MAX = 1u << 20; static E* ev = new E[MAX]; static std::atomic<u32> n{ 0 }; static std::atomic<bool> done{ false };
    if (f >= from && f < from + count) { u32 k = n++; if (k < MAX) ev[k] = { gcm_time_ns(), what, a, b }; return; }
    if (f >= from + count + 2 && !done.exchange(true)) { static auto print = [] { u32 m = std::min(n.load(), MAX); std::sort(ev, ev + m, [](const E& x, const E& y) { return x.t < y.t; }); std::string o; for (u32 k = 0; k < m; k++) { char b[128]; snprintf(b, sizeof b, "timeline %7.3f ms  (+%6.3f) %-14s %08X %08X\n", (ev[k].t - ev[0].t) / 1e6, k ? (ev[k].t - ev[k - 1].t) / 1e6 : 0.0, ev[k].what, ev[k].a, ev[k].b); o += b; } fputs(o.c_str(), stderr); kz_log("timeline: %u events", m); };
        if (!kz_log_kept) std::thread(print).detach(); else { static void (*before)(); before = kz_at_exit; kz_at_exit = [] { print(); if (before) before(); }; } } // putting it together and writing it takes seconds: with the log in memory, at the end
}
static void store_label(u32 ea, u32 v) { std::atomic_ref<u32>(*(u32*)P(ea)).store(bs(v), std::memory_order_seq_cst); }
static void release(u32 ea, u32 v) { if (!rsx_release(ea, v)) store_label(ea, v); }
static std::atomic<u32> flip_now{ 0 };                                  // cellGcmSetFlipImmediate: buffer + 1, shown by the queue thread without waiting for queued commands
static void do_flip(u32 id) {
    if (static const bool lat = getenv("KZ_LATENCY") || getenv("KZ_PRESENT_LOG"); lat) { LARGE_INTEGER q; QueryPerformanceCounter(&q); kz_log("lat flip %lld", q.QuadPart); }
    timeline("flip", id); if (flip_mode == 1) { u64 v = vblanks; vblanks.wait(v); }
    rsx_flip(bufs[id & 7].offset, bufs[id & 7].pitch, bufs[id & 7].w, bufs[id & 7].h);
    release(LABELS + 0x10, 0);                                           // label 1: the driver clears it when a flip completes; the engine waits on it
    flips++; { std::lock_guard g(intr_lock); pending_flips++; } SetEvent(vblank_event);
    if (static const bool watch = getenv("KZ_IOWATCH") != nullptr; watch && flips % 300 == 0) { // temporary: does the table of mapped main memory change?
        static std::vector<u16> was; std::vector<u16> now(4096 + 512); for (u32 i = 0; i < 4096 + 512; i++) now[i] = ld16(P(IO_TABLE + (i < 4096 ? i * 2 : 0x4000 + (i - 4096) * 2)));
        if (!was.empty() && now != was) { std::string t; for (u32 i = 0; i < now.size(); i++) if (now[i] != was[i]) { char b[48]; snprintf(b, sizeof b, " %s%03X:%04X->%04X", i < 4096 ? "ea" : "io", i < 4096 ? i : i - 4096, was[i], now[i]); t += b; } kz_log("IOWATCH flip %llu:%s", (unsigned long long)flips.load(), t.c_str()); }
        was = now; }
}
static bool aside_held; // see "the end of a frame, set aside": a flip of its own comes first
static void immediate() { if (aside_held) return; if (u32 b = flip_now.load(std::memory_order_relaxed)) { flip_now = 0; do_flip(b - 1); } }
static void idle_tick() { rsx_tick(RSX_IDLE); immediate(); }
static void user_signal(u32 v) { timeline("user signal", v); { std::lock_guard g(intr_lock); pending_user.push_back(v); } SetEvent(vblank_event); }
// The queue waits for SPU jobs several times per frame, and the frame waits for the queue: with processors to spare it stays awake for a few milliseconds.
#ifndef _WIN32
// On Linux a short sleep ends within some 5 us of its time (nap, runtime.cpp), so after 5 us this thread sleeps 60 us at a time (20 us were 9,400 calls a second and 0.7 ms more a frame; 120 us gain nothing further). Asking for its turn again and again instead (sched_yield) kept one of a Steam Deck's
// eight logical processors busy for 4 ms of every frame, while the jobs it waits for needed one, and the system takes a third of that time for itself.
void nap(u64 us); static constexpr u32 AWAKE = 256; static constexpr bool naps() { return true; }
#else
static constexpr u32 AWAKE = ~0u; static constexpr bool naps() { return false; }
#endif
static bool pause_work(u32 n) { return n % 64 == 0 || n >= 8000 || (n >= AWAKE && naps()); } // what the queue does beside waiting: at each look when it sleeps in between
static bool pause_long(u32 n) { return n == 1000 || (n == AWAKE && naps()); }
static void queue_pause(u32 n, u64& since) {
#ifndef _WIN32
    if (n >= AWAKE && naps()) return nap(60);
#endif
    static const bool spare = cpu_count() >= 12; if (n < 4000) { _mm_pause(); if (n == 1) since = gcm_time_ns(); return; }
    if (spare && gcm_time_ns() - since < 6000000) { for (int i = 0; i < 32; i++) _mm_pause(); return; }
    if (n < 8000) SwitchToThread(); else sleep_us(400);
}
static void poll_aside(); static void aside_stats();
// ---- KZ_QUEUE_STAGES=1 (an experiment, off unless set): two threads. The reader (this one, "gpu reader") goes through the commands, waits for jobs and labels, and keeps a copy of the registers, so that commands that
// change nothing go no further. What is left goes through a queue (queue_pipe.h), in order, to the renderer's thread ("gpu queue"), which does everything it did before: draws, labels, flips. The renderer
// was busy for 4.6 of a frame's 4.7 ms, a quarter of it with reading commands.
// A label may be used again and again: before the reader waits for one, the renderer has to be past the last command that writes it, or the reader would see the value of the time before.
// The place up to which commands are read (control +4) is told as before, as nothing here points into them; that all is done only when the renderer has done it too.
#include "queue_pipe.h"
enum : u32 { Q_SET = 1, Q_CONSTANTS, Q_METHOD, Q_METHODS, Q_METHODS_SAME, Q_TICK, Q_RELEASE = 0x80, Q_FLIP, Q_USER };
static bool stages; static QueuePipe* items; static u32 shadow[0x800]; static bool known[0x800]; static u8 plain[0x800]; static struct { u32 ea; u64 at; } written_label[64];
static void stage_release(u32 ea, u32 v) { items->item(Q_RELEASE, ea, v); auto& w = written_label[ea >> 4 & 63]; w = { ea, items->at }; items->publish(); }
static void stage_method(u32 m, u32 v) {
    if (m < 0x2000) { const u32 k = m >> 2; if (const u8 p = plain[k]; p == 1 || p == 2) { if (known[k] && shadow[k] == v) return; const bool first = !known[k]; known[k] = true; shadow[k] = v; if (p == 1 || !first) { items->pair(Q_SET, m, v); return; } } }
    items->item(Q_METHOD, m, v);
}
static void stage_methods(u32 m, const u32* w, u32 n, bool same) {
    const u8 p = plain[m >> 2];
    if (p == 3 && !same && plain[(m >> 2) + n - 1] == 3) { items->group = ~0ull; u32* d = items->room(n + 1); d[0] = Q_CONSTANTS << 24 | n; for (u32 i = 0; i < n; i++) d[1 + i] = bs(w[i]); items->done(n + 1); return; }
    bool registers = p == 1 || p == 2; if (!same) for (u32 i = 1; i < n && !registers; i++) registers = (u8)(plain[(m >> 2) + i] - 1) < 2; // any of those the copy has goes through the copy
    if (registers) { for (u32 i = 0; i < n; i++) stage_method(same ? m : m + i * 4, bs(w[i])); return; }
    items->group = ~0ull; u32* d = items->room(n + 2); d[0] = (same ? Q_METHODS_SAME : Q_METHODS) << 24 | (n + 1); d[1] = m; memcpy(d + 2, w, n * 4); items->done(n + 2);
}
// KZ_STAGES_CORE=n: the two on the two halves of core n. Windows takes a thread that looks again and again for a busy one and gives it a core of its own, at the cost of those that work.
#ifdef _WIN32
static void stage_place(u32 half) { static const int core = [] { const char* e = getenv("KZ_STAGES_CORE"); return e ? atoi(e) : -1; }(); if (core >= 0 && core * 2 + 1 < (int)cpu_count()) SetThreadAffinityMask(GetCurrentThread(), 1ull << (core * 2 + half)); }
#else
static void stage_place(u32) {}
#endif
namespace rsx { extern std::atomic<u32> watch_waiting; } // gpu/watch.h
static void stage_main() { // the renderer's thread
    stage_place(0);
    thread_critical(); { const char* e = getenv("KZ_QPRIO"); SetThreadPriority(GetCurrentThread(), e ? atoi(e) : THREAD_PRIORITY_HIGHEST); } rsx_tick(RSX_ACQUIRED); u64 since = 0;
    for (u32 n = 0;;) {
        immediate();
        if (!items->any()) {
            const u64 from = audit::on ? audit::now() : 0; bool asked = false; n = 0;
            // With nothing to do it still answers those who touched memory that the card owns. The one who reads the commands can be such a one: it then sleeps in the middle of a command, without having said that it waits.
            while (!items->any()) { n++; if (items->waiting.load(std::memory_order_acquire) || rsx::watch_waiting.load(std::memory_order_acquire)) { asked = true; if (pause_work(n)) idle_tick(); } queue_pause(n, since); }
            if (audit::on) if (const u64 to = audit::now(); to - from > 1000) audit::put(audit::QUEUE_STAGE, from, to, asked);
        }
        items->read([](u32 t, const u32* w, u32 k) {
            switch (t) {
            case Q_SET: rsx_set(w, k); return;
            case Q_CONSTANTS: rsx_constants(w, k); return;
            case Q_METHOD: rsx_method(w[0], w[1]); return;
            case Q_METHODS: rsx_methods(w[0], w + 1, k - 1, false); return;
            case Q_METHODS_SAME: rsx_methods(w[0], w + 1, k - 1, true); return;
            case Q_TICK: rsx_tick((int)w[0]); return;
            case Q_RELEASE: release(w[0], w[1]); return;
            case Q_FLIP: do_flip(w[0]); return;
            case Q_USER: if (static const bool now = getenv("KZ_SIGNAL_NOW"); now || !rsx_release(RSX_USER_SIGNAL, w[0])) user_signal(w[0]); return;
            }
            kz_fatal(nullptr, "gpu: item %u between the stages", t);
        });
    }
}
static void stages_start() {
    const char* e = getenv("KZ_QUEUE_STAGES"); if (!e || *e != '1') return; if (!rsx_stages_possible()) { kz_log("KZ_QUEUE_STAGES: not with this renderer, or while commands are recorded"); return; }
    for (u32 k = 0; k < 0x800; k++) plain[k] = (u8)rsx_plain(k * 4);
    items = new QueuePipe; items->nap = [] { SwitchToThread(); }; stages = true; SetThreadDescription(GetCurrentThread(), L"gpu reader"); std::thread(stage_main).detach(); stage_place(1); kz_log("KZ_QUEUE_STAGES=1: one thread reads the commands, one draws");
}
static void method(u32 m, u32 v) {
    method_count[m >> 2 & 0x3FFF]++;
    if (stages) switch (m) { // what the renderer's thread has to do in its turn
    case 0x0050: stage_release(CONTROL + 8, v); return;
    case 0x0068: { const u32 ea = label_ea(sem_dma, sem_off); items->publish(); if (auto& w = written_label[ea >> 4 & 63]; w.ea) items->wait_for(w.at); break; } // (another label with the same place in the table: waits for nothing, but does no harm)
    case 0x006C: stage_release(label_ea(sem_dma, sem_off), v); return;
    case 0x1D70: stage_release(label_ea(0x66616661, sem_off4097), (v & 0xFF00FF00) | (v >> 16 & 0xFF) | (v & 0xFF) << 16); return;
    case 0x1D74: stage_release(label_ea(0x66616661, sem_off4097), v); return;
    case M_FLIP: { read_a_flip(); items->item(Q_FLIP, v); const u32 ea = LABELS + 0x10; written_label[ea >> 4 & 63] = { ea, items->at }; items->publish(); return; }
    case 0xEB00: case M_USER: items->item(Q_USER, v); items->publish(); return;
    }
    switch (m) {
    case 0x0050: release(CONTROL + 8, v); return;                            // reference
    case 0x0060: sem_dma = v; return;
    case 0x0064: sem_off = v; return;
    case 0x0068: { // acquire: wait until the label holds v
        u32 ea = label_ea(sem_dma, sem_off); auto w = std::atomic_ref<u32>(*(u32*)P(ea));
        const bool leave = ea == leave_ea.load(std::memory_order_relaxed) && v == 1, must_wait = w.load() != bs(v); const u64 asked = must_wait && audit::on ? audit::now() : 0; if (must_wait) timeline("wait label", ea, v);
        if (stages) items->waiting.store(true, std::memory_order_release);
        u64 since = 0; for (u32 i = 0; w.load(std::memory_order_acquire) != bs(v); i++) { poll_aside(); if (!stages && (i >= 4000 || (i >= 256 && pause_work(i)))) idle_tick(); queue_pause(i, since); if (static u64 told; i > 8000 && since != told && gcm_time_ns() - since > 10000000000ull) { told = since; kz_log("gpu: still waiting for label %08X to become %X (now %X)", ea, v, bs(w.load())); } }
        if (leave) { LARGE_INTEGER t; QueryPerformanceCounter(&t); leave_taken.store(t.QuadPart, std::memory_order_relaxed); leaves.store((read_flips + 1) << 1, std::memory_order_release); } if (asked) audit::put(audit::QUEUE_LABEL, asked, audit::now(), ea, v); timeline("label held", ea, v); if (stages) { items->waiting.store(false, std::memory_order_release); items->item(Q_TICK, RSX_ACQUIRED); } else rsx_tick(RSX_ACQUIRED); return; }
    case 0x006C: timeline("release 6C", sem_off, v); release(label_ea(sem_dma, sem_off), v); return;
    case 0x1D6C: sem_off4097 = v; return;
    case 0x1D70: release(label_ea(0x66616661, sem_off4097), (v & 0xFF00FF00) | (v >> 16 & 0xFF) | (v & 0xFF) << 16); return; // colour pipe swaps red and blue
    case 0x1D74: timeline("release", sem_off4097, v); release(label_ea(0x66616661, sem_off4097), v); return;
    case M_FLIP: if (!aside_held) read_a_flip(); do_flip(v); aside_stats(); return; // held: counted when it was set aside
    case 0xEB00: // cellGcmSetUserCommand, which the engine has inlined: calls the user handler with the value
    case M_USER: timeline("user command", v); { static const bool now = getenv("KZ_SIGNAL_NOW"); if (now || !rsx_release(RSX_USER_SIGNAL, v)) user_signal(v); } return; // the handler starts jobs that read what was drawn: never before it has arrived
    }
    if (stages) stage_method(m, v); else rsx_method(m, v);
}
// ---- the end of a frame, set aside
// The last thing the queue waits for in a frame is the end of the post effects, SPU jobs. Behind it stand a draw that blends their result over the picture, and the flip; behind
// those, the whole next frame. These few commands are copied and set aside, and the next frame begins; they run as soon as the job is done. See state.cpp for what keeps the order.
// The game sees the read position where the wait is until then, so that it does not reuse the memory behind it.
static struct { bool on = false, playing = false; u32 at = 0; u64 packets = 0; std::vector<u32> mv; u32 dma = 0, off = 0, off4097 = 0; } aside;
static bool waits_here(u32 get) { u32 c = ld32(P(gcm_io_to_ea(get))); return c == (0x20000000 | get) || c == (get | 1); }
static u64 refused[8], aside_n; static bool no(int why) { refused[why]++; return false; }
static bool set_aside(u32& get, u32& ret, u32 put) { // at a wait for a job: true when get and ret now stand behind the flip
    static const bool allowed = [] { const char* e = getenv("KZ_OVERLAP"); return !e || *e != '0'; }(); if (!allowed || aside.on) return false;
    // The word that the last post-effect job replaces is followed by a return, to commands that are complete. Other jobs write what follows such a word themselves (geometry),
    // so until they are done it holds leftovers of an earlier frame.
    if (u32 e = gcm_io_to_ea(get + 4); ret == ~0u || !e || ld32(P(e)) != 0x00020000) return no(0);
    aside.mv.clear(); u32 p = get + 4, r = ret, off = sem_off, dma = sem_dma;
    static u32 tried_get = ~0u, tried_put = ~0u; if (get == tried_get && put == tried_put) return false; tried_get = get; tried_put = put; // the same answer as last time
    for (u32 k = 0; k < 6000; k++) {
        if (p == put) return no(1); u32 e = gcm_io_to_ea(p); if (!e) return no(2); u32 c = ld32(P(e)), n = c >> 18 & 0x7FF; if (c == (0x20000000 | p) || c == (p | 1)) return no(3);
        if ((c & 0xE0000003) == 0x20000000) p = c & 0x1FFFFFFC; else if ((c & 3) == 1) p = c & 0xFFFFFFFC; else if ((c & 3) == 2) { if (r != ~0u) return false; r = p + 4; p = c & 0xFFFFFFFC; }
        else if ((c & 0xFFFF0003) == 0x00020000) { if (r == ~0u) return false; p = r; r = ~0u; }
        else if ((c & 0xA0030003) == 0) {
            u32 m = c & 0xFFFC; bool inc = !(c & 0x40000000); if (n && m == M_FLIP) {
                std::vector<u32> here; for (size_t i = 0; i < aside.mv.size(); i += 2) if (u32 x = aside.mv[i]; x != 0x60 && x != 0x64 && x != 0x68) { here.push_back(x); here.push_back(aside.mv[i + 1]); }
                if (!rsx_aside_begin(here.data(), (u32)here.size() / 2)) return no(4);
                aside.mv.push_back(M_FLIP); aside.mv.push_back(ld32(P(gcm_io_to_ea(p + 4)))); aside.on = aside_held = true; read_a_flip(); aside.at = get; aside.packets += k; aside_n++; aside.dma = sem_dma; aside.off = sem_off; aside.off4097 = sem_off4097; sem_dma = dma; sem_off = off; get = p + 4 + n * 4; ret = r; timeline("set aside", aside.at, get); return true; }
            for (u32 i = 0; i < n; i++) {
                u32 x = inc ? m + i * 4 : m, v = ld32(P(gcm_io_to_ea(p + 4 + i * 4))); if (x == 0x60) dma = v; else if (x == 0x64) off = v; // what only draws, or waits
                else if (x != 0x68 && (x < 0x100 || x >= 0x2000 || x == 0x1800 || x == 0x1E98 || (x >= 0x1D6C && x <= 0x1D74))) return no(5); aside.mv.push_back(x); aside.mv.push_back(v);
            }
            p += 4 + n * 4;
        } else return no(6);
    }
    return no(7);
}
static void aside_stats() {
    if (flips % 600 == 0) { kz_log("gpu: %llu packets per end of frame set aside; not set aside: %llu not the post effects, %llu commands not there yet, %llu unmapped, %llu another wait, %llu renderer, %llu method, %llu command, %llu too long", aside.packets / std::max<u64>(1, aside_n), refused[0], refused[1], refused[2], refused[3], refused[4], refused[5], refused[6], refused[7]); }
}
static void play_aside() { // the job is done
    timeline("job done", aside.at); aside.playing = true; rsx_tick(RSX_ACQUIRED); rsx_aside_play(true); std::swap(aside.dma, sem_dma); std::swap(aside.off, sem_off); std::swap(aside.off4097, sem_off4097);
    for (size_t i = 0; i < aside.mv.size(); i += 2) method(aside.mv[i], aside.mv[i + 1]);
    std::swap(aside.dma, sem_dma); std::swap(aside.off, sem_off); std::swap(aside.off4097, sem_off4097); rsx_aside_play(false); aside.on = aside.playing = aside_held = false; aside_stats();
}
static void poll_aside() { if (aside.on && !aside.playing && !waits_here(aside.at)) play_aside(); }
static void need_aside() { // the next frame has come to something that must not happen before
    if (!aside.on || aside.playing) return; timeline("wait for job", aside.at); audit::Span held(audit::QUEUE_ASIDE, aside.at); u64 since = 0;
    for (u32 n = 1; waits_here(aside.at); n++) { if (pause_long(n)) gcm_job_wait = true; if (pause_work(n)) rsx_tick(RSX_IDLE); queue_pause(n, since); if (static u64 told; n > 8000 && since != told && gcm_time_ns() - since > 10000000000ull) { told = since; kz_log("gpu: waiting 10 s for the post effects at IO %08X", aside.at); } }
    gcm_job_wait = false; play_aside();
}
static void fifo_main() {
    // The engine and the GPU both wait for this thread, so it comes before the others.
    u32 ret = ~0u, get = 0, last_put = ~0u, wait = 0; u64 since = 0; thread_critical(); { const char* e = getenv("KZ_QPRIO"); SetThreadPriority(GetCurrentThread(), e ? atoi(e) : THREAD_PRIORITY_HIGHEST); } rsx_user_signal = user_signal; rsx_need_aside = need_aside; stages_start();
    auto rd = [](u32 io) { u32 e = gcm_io_to_ea(io); if (!e) kz_fatal(nullptr, "gpu: command fetch from unmapped IO offset %08X", io); return ld32(P(e)); };
    u64 idle_from = 0, job_from = 0; u32 job_at = 0;                     // KZ_WAITS
    for (u32 idle = 0;;) {
        if (!stages) { immediate(); poll_aside(); } u32 put = bs(ctl(0).load(std::memory_order_acquire));
        if (stages && get == put) { // all is read; that it is done is told when the renderer is through
            if (!idle) { timeline("idle", get); if (audit::on) idle_from = audit::now(); items->publish(); items->waiting.store(true, std::memory_order_release); }
            if (items->drained()) ctl(4).store(bs(get), std::memory_order_release); queue_pause(++idle, since); continue; }
        if (get == put) { if (!idle) { timeline("idle", get); if (audit::on) idle_from = audit::now(); } if (!aside.on) ctl(4).store(bs(get), std::memory_order_release); if (pause_work(++idle)) idle_tick(); queue_pause(idle, since); continue; }
        if (idle) { timeline("commands", get); if (audit::on) audit::put(audit::QUEUE_IDLE, idle_from, audit::now(), get); } if (idle && stages) items->waiting.store(false, std::memory_order_release); idle = 0; if (put != last_put) { last_put = put; if (stages) items->item(Q_TICK, RSX_NEW_COMMANDS); else rsx_tick(RSX_NEW_COMMANDS); }
        u32 c = rd(get), n = c >> 18 & 0x7FF;
        if (c == (0x20000000 | get) || c == (get | 1)) { // a jump to itself: a job has not finished the commands that follow and will replace this word
            if (!wait) { timeline("wait for job", get); if (audit::on) { job_from = audit::now(); job_at = get; } } if (stages && !wait) { items->publish(); items->waiting.store(true, std::memory_order_release); } if (!stages && !aside.on && (!wait || pause_work(wait)) && !rsx::post_on_gpu && set_aside(get, ret, put)) { wait = 0; gcm_job_wait = false; continue; } if (pause_long(wait)) gcm_job_wait = true; if (pause_work(++wait) && !stages) idle_tick(); queue_pause(wait, since);
            if (static u64 told; wait > 8000 && since != told && gcm_time_ns() - since > 10000000000ull && (told = since)) kz_log("gpu: waiting 10 s at IO %08X (%08X) for commands that a job should have written", get, gcm_io_to_ea(get)); continue; }
        if (wait) { timeline("job done", get); if (audit::on) audit::put(audit::QUEUE_JOB, job_from, audit::now(), job_at); gcm_job_wait = false; wait = 0; if (stages) { items->waiting.store(false, std::memory_order_release); items->item(Q_TICK, RSX_ACQUIRED); } else rsx_tick(RSX_ACQUIRED); }
        if ((c & 0xE0000003) == 0x20000000) get = c & 0x1FFFFFFC;        // jump
        else if ((c & 3) == 1) get = c & 0xFFFFFFFC;                     // jump, long form
        else if ((c & 3) == 2) { if (ret != ~0u) kz_fatal(nullptr, "gpu: nested call at %08X", get); ret = get + 4; get = c & 0xFFFFFFFC; }
        else if ((c & 0xFFFF0003) == 0x00020000) { if (ret == ~0u) kz_fatal(nullptr, "gpu: return without call at %08X", get); get = ret; ret = ~0u; }
        else if ((c & 0xA0030003) == 0) {
            u32 m = c & 0xFFFC; bool inc = !(c & 0x40000000);
            const u32 last = inc ? m + n * 4 - 4 : m; // packets without anything that is handled above, and within one page of the address table
            if (n > 1 && m >= 0x100 && last < 0x2000 && (last < 0x1D6C || m > 0x1D74) && ((get + 4) >> 20) == ((get + n * 4) >> 20)) { u32 e = gcm_io_to_ea(get + 4); if (!e) kz_fatal(nullptr, "gpu: command fetch from unmapped IO offset %08X", get + 4); method_count[m >> 2]++; if (stages) stage_methods(m, (const u32*)P(e), n, !inc); else rsx_methods(m, (const u32*)P(e), n, !inc); }
            else for (u32 i = 0; i < n; i++) method(inc ? m + i * 4 : m, rd(get + 4 + i * 4));
            get += 4 + n * 4; fifo_words.store(fifo_words.load(std::memory_order_relaxed) + n + 1, std::memory_order_relaxed); // (only this thread writes it)
        } else kz_fatal(nullptr, "gpu: command %08X at %08X is not valid", c, get);
        if (!aside.on && !(stages && get == put)) ctl(4).store(bs(get), std::memory_order_release); // (the last place: above, when the renderer is through)
    }
}
void gcm_report() {
    kz_log("gpu: %llu command words, %llu flips, %llu vblanks", fifo_words.load(), flips.load(), vblanks.load());
    std::vector<std::pair<u64, u32>> v; for (u32 i = 0; i < 0x4000; i++) if (method_count[i]) v.push_back({ method_count[i], i * 4 });
    std::sort(v.rbegin(), v.rend()); for (size_t i = 0; i < v.size(); i++) fprintf(stderr, "%04X:%llu%s", v[i].second, v[i].first, i % 12 == 11 ? "\n" : "  "); fprintf(stderr, "\n");
    rsx_report();
}

// ---- initialisation and memory map
// Called by the engine when the current command segment is full: (context*, words needed)
static PPU_FUNC(segment_full) {
    u32 cx = A32(0), cur = ld32(P(cx + 8)), half = cmd_size / 2, seg = cur - cmd_begin >= half ? 1 : 0, next = cmd_begin + (seg ^ 1) * half;
    u32 io = ld16(P(IO_TABLE + (next >> 20) * 2)) << 20 | (next & 0xFFFFF);
    st32(P(cur), 0x20000000 | io); std::atomic_thread_fence(std::memory_order_seq_cst); ctl(0).store(bs(io));
    for (u32 i = 0;; i++) { u32 g = bs(ctl(4).load()), lo = io, hi = io + half; if (!(g > lo && g < hi)) break; if (i < 2000) _mm_pause(); else Sleep(0); }
    st32(P(cx), next); st32(P(cx + 4), next + half - 4); st32(P(cx + 8), next); ctx.r[3] = 0;
}
HLE(_cellGcmInitBody) { // (context**, command size, io size, io address)
    if (up.exchange(true)) kz_fatal(&ctx, "cellGcmInit called twice");
    mem_commit(LOCAL, LOCAL_SIZE); mem_commit(DRV, DRV_SIZE);
    memset(P(IO_TABLE), 0xFF, 0x4000 + 512 * 2);
    cmd_size = A32(1); io_size = A32(2); cmd_begin = A32(3);
    if (u32 e = map_io(cmd_begin, 0, io_size)) RET(e);
    for (u32 i = 0; i < 256; i++) for (u32 k = 0; k < 4; k++) st32(P(LABELS + i * 16 + k * 4), k & 1 ? 0x1337BABE : k ? 0x1337F001 : 0x1337C0D3); // pattern real hardware starts with
    ctl(0) = 0; ctl(4) = 0; ctl(8) = 0xFFFFFFFF;
    u32 cx = DRV + 0x100; st32(P(cx), cmd_begin + 0x1000); st32(P(cx + 4), cmd_begin + cmd_size / 2 - 4); st32(P(cx + 8), cmd_begin + 0x1000); st32(P(cx + 12), native_descriptor(segment_full));
    st32(P(cmd_begin), 0x20000000 | 0x1000); ctl(0).store(bs(0x1000u)); // the driver keeps the first 4 KB for its own setup
    st32(P(A(0)), cx);
    vblank_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    rsx_init(); std::thread(fifo_main).detach(); std::thread(vblank_main).detach();
    thread_start(thread_new(native_descriptor(interrupt_main), 0, 1, 0x10000, "gcm interrupts", false));
    kz_log("gcm: command buffer %08X (%u KB), io %u MB, local %08X (%u MB)", cmd_begin, cmd_size >> 10, io_size >> 20, LOCAL, LOCAL_SIZE >> 20); RET(OK);
}
HLE(cellGcmGetConfiguration) { u32 o = A32(0); const u32 v[] = { LOCAL, cmd_begin, LOCAL_SIZE, io_size, 650000000, 500000000 }; for (u32 i = 0; i < 6; i++) st32(P(o + i * 4), v[i]); }
HLE(cellGcmGetControlRegister) { ctx.r[3] = CONTROL; }
HLE(cellGcmGetLabelAddress) { if (A32(0) > 255) kz_fatal(&ctx, "label %u", A32(0)); ctx.r[3] = LABELS + A32(0) * 16; }
HLE(cellGcmGetOffsetTable) { st32(P(A(0)), IO_TABLE); st32(P(A(0) + 4), EA_TABLE); RET(OK); }
HLE(cellGcmAddressToOffset) { // (address, offset*)
    u32 a = A32(0), o; if (a >= LOCAL && a < LOCAL + LOCAL_SIZE) o = a - LOCAL; else { u16 i = ld16(P(IO_TABLE + (a >> 20) * 2)); if (i == 0xFFFF) RET(0x802100FF); o = (u32)i << 20 | (a & 0xFFFFF); }
    st32(P(A(1)), o); RET(OK);
}
HLE(cellGcmMapMainMemory) { // (address, size, offset*): first free run of IO space
    u32 need = A32(1) >> 20, run = 0; if (!need || A32(1) & 0xFFFFF) RET(0x802100FF);
    for (u32 i = 0; i < 256; i++) { run = ld16(P(EA_TABLE + i * 2)) == 0xFFFF ? run + 1 : 0; if (run == need) { u32 io = (i + 1 - need) << 20, e = map_io(A32(0), io, A32(1)); if (!e) st32(P(A(2)), io); RET(e); } }
    RET(0x802100FB);
}
HLE(cellGcmUnmapIoAddress) { RET(unmap_io(A32(0))); }
HLE(cellGcmUnmapEaIoAddress) { u16 i = ld16(P(IO_TABLE + (A32(0) >> 20) * 2)); RET(i == 0xFFFF ? 0x802100FF : unmap_io((u32)i << 20)); }
HLE(cellGcmSetDebugOutputLevel) {}

// ---- display
HLE(cellGcmSetDisplayBuffer) { // (id, offset, pitch, width, height)
    if (A32(0) > 7) RET(0x802100FF); bufs[A32(0)] = { A32(1), A32(2), A32(3), A32(4) };
    kz_log("display buffer %u: offset %08X pitch %u %ux%u", A32(0), A32(1), A32(2), A32(3), A32(4)); RET(OK);
}
HLE(cellGcmSetFlipImmediate) { if (A32(0) > 7) RET(0x802100FF); flip_now = A32(0) + 1; RET(OK); }
HLE(cellGcmSetFlipMode) { if (A32(0) != 1 && A32(0) != 2) kz_fatal(&ctx, "flip mode %u", A32(0)); flip_mode = A32(0); }
HLE(cellGcmSetFlipHandler) { h_flip = A32(0); }
HLE(cellGcmSetVBlankHandler) { h_vblank = A32(0); }
HLE(cellGcmSetUserHandler) { h_user = A32(0); }
HLE(cellGcmSetGraphicsHandler) { h_graphics = A32(0); }                 // GPU exceptions: none are generated
HLE(cellGcmSetQueueHandler) { h_queue = A32(0); }
HLE(_cellGcmSetFlipCommand) { // (context*, id)
    u32 cx = A32(0), id = A32(1), cur = ld32(P(cx + 8)); if (id > 7) RET(0x802100FF);
    if (cur + 8 > ld32(P(cx + 4))) { u32 cb = ld32(P(cx + 12)); ctx.r[3] = cx; ctx.r[4] = 2; guest_call(ctx, cb); if ((s32)A32(0)) RET(A32(0)); cur = ld32(P(cx + 8)); }
    if (static const bool lat = getenv("KZ_LATENCY") != nullptr; lat) { LARGE_INTEGER q; QueryPerformanceCounter(&q); kz_log("lat setflip %lld", q.QuadPart); } timeline("game flip", id); jit_game_flip(); // KZ_LATENCY: when the game asked for each flip, which the queue thread shows later ("lat flip")
    st32(P(cur), 1 << 18 | M_FLIP); st32(P(cur + 4), id); st32(P(cx + 8), cur + 8); RET(OK);
}
// Tiling and depth-culling hints describe how the RSX stores surfaces. The renderer keeps surfaces as images, so they are only recorded.
HLE(cellGcmSetTileInfo) { kz_log("tile %u: location %u offset %08X size %08X pitch %u comp %u", A32(0), A32(1), A32(2), A32(3), A32(4), A32(5)); RET(OK); }
HLE(cellGcmBindTile) { RET(OK); }
HLE(cellGcmUnbindTile) { RET(OK); }
HLE(cellGcmBindZcull) {}
HLE(cellGcmUnbindZcull) {}
// The main thread waits until a label has a value (1.29: sub_48AE8: object, number of the label, value). When it has started a frame's draw lists (at 53F334) it waits until the commands of the frame before are done
// with, which are 4 ms of work for the queue in a heavy view. Nothing after the wait needs that; it only keeps the game from getting ahead. With KZ_FRAMES_AHEAD=2 or more it waits for the frame before that one, so
// that it has time in hand when it has more to do than usual, as in the game's logic 15 times a second. What frames take of memory comes back by labels of its own (the 256 KB blocks).
PPU_FUNC(orig_00048AE8);
PPU_FUNC(sub_00048AE8) {
    if (frames_ahead() > 1 && (u32)ctx.lr == 0x53F334) { if (A32(2) > 1) ctx.r[5] = A32(2) - 1; }
    orig_00048AE8(ctx, base);
}
// Reads how many pixels of an object were visible (1.29: sub_4FAA0, object and number of the query). The engine relies on the GPU's work on a frame being complete when its label is
// there; as the label now comes earlier (gpu/state.cpp, "Labels that only say ..."), this waits for the one result it wants.
PPU_FUNC(orig_0004FAA0);
PPU_FUNC(sub_0004FAA0) {
    // It may be on its way still: 2.9 ms from the question to the answer, and a frame with a logic tick in it wants it 0.6 ms after it was asked for. That was a wait of 2.3 ms on top of the tick, 15 times a second (kb,
    // occlusion-query-latency). So the newest that is there is taken instead. An object keeps its number as long as it lives (4F930, 4F9B8), and has two places, for even and odd frames: the other one has the result of
    // the frame before; if that is not there either, this one still has the one before that. KZ_NEWEST_COUNT=0: waits; 2: by turns of two seconds, for measurements.
    if (A32(1) != 2055) {
        const u32 o = ld32(P(A32(0) + 960)), p = ld32(P(o + 80)) & 1, at = ld32(P(o + 108)); const auto place = [&](u32 half) { return at + (A32(1) + 1027 * half) * 16; };
        static const int newest = [] { const char* e = getenv("KZ_NEWEST_COUNT"); return e ? atoi(e) : 1; }();
        if (newest == 1 || (newest == 2 && gcm_time_ns() / 2000000000 % 2)) { if (rsx_report_due(place(p)) && !rsx_report_due(place(p ^ 1))) { ctx.r[3] = ld32(P(place(p ^ 1) + 8)); return; } }
        else rsx_report_wait(place(p));
    }
    orig_0004FAA0(ctx, base);
}
