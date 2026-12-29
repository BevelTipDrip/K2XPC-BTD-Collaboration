// Boundary between the command-queue reader (gcm.cpp) and the renderer.
#pragma once
#include <cstdlib>
#include <atomic>
#include "runtime.h"
#include "port_settings.h"
u32 gcm_io_to_ea(u32 io_offset);       // 0 when unmapped
bool gcm_map_extra(u32 ea, u32 io, u32 size); // memory of ours, at a place in the game's heap that is not in use, that the card is to see; false: something is there
u32 gcm_local(u32 offset);             // video memory offset -> guest address
u32 gcm_report_ea(u32 dma, u32 offset); // where a GPU report goes
u64 gcm_time_ns();                     // GPU timestamp clock
u64 gcm_flips();
void gcm_report();                     // method histogram, for diagnosis
u32 native_descriptor(PPUFunc* f);     // guest-callable descriptor for a native function

// Renderer side. All are called on the command-queue thread.
void rsx_init();
void rsx_method(u32 method, u32 value);
void rsx_sync();                       // everything submitted so far must be visible to the CPU before this returns
void rsx_flip(u32 offset, u32 pitch, u32 width, u32 height);
void rsx_tick(int why);                // see rsx_backend.h: the queue idles, has new commands, or passed a semaphore
// KZ_TIMELINE=flip: logs what the graphics queue waited for during the 6 frames after that flip. Values are shown as they are.
void timeline(const char* what, u32 a = 0, u32 b = 0);
// How many frames the game may be ahead of the card: KZ_FRAMES_AHEAD, 1 unless set, up to 4 (gpu/state.cpp, "Frames do not pile up"; gcm.cpp, sub_48AE8)
inline u32 frames_ahead() { // KZ_FRAMES_AHEAD; "auto": 2 at UNCAPPED, where nothing but the card or a limiter outside gives a beat and with 1 the game's own steps come 3 and 9 ms apart; 1 at a rate of its own, with a frame less of delay
    static const u32 n = [] { const char* e = getenv("KZ_FRAMES_AHEAD"); if (e && *e == 'a') return 0u; const int v = e ? atoi(e) : 1; return (u32)(v < 1 ? 1 : v > 4 ? 4 : v); }(); return n ? n : port_settings().fps == -1 ? 2u : 1u; }
bool rsx_report_due(u32 ea);                       // gpu/state.cpp: is the pixel count of the report at this address still to come?
void rsx_report_wait(u32 ea);                       // gpu/state.cpp: until the pixel count of the report at this address has arrived
inline std::atomic<bool> gcm_job_wait;   // the queue waits for commands that a job has to write
void rsx_methods(u32 m, const u32* be, u32 n, bool same); // the same for a whole packet
bool rsx_release(u32 ea, u32 value);   // false: nothing is outstanding, the caller stores the label; true: the renderer will, in order
bool rsx_stages_possible(); int rsx_plain(u32 m); void rsx_set(const u32* pairs, u32 words); void rsx_constants(const u32* values, u32 n); // see gcm.cpp, KZ_QUEUE_STAGES, and rsx_backend.h
bool rsx_aside_begin(const u32* pairs, u32 count); void rsx_aside_play(bool begin); // see gcm.cpp, "the end of a frame, set aside"
void rsx_report();                     // diagnosis at exit
void rsx_discard(u32 ea, u32 size);    // guest memory was released; any thread

void input_soon(); // INPUT DELAY REDUCED: the main thread waits here, once per frame, until the input can be read as late as the frame allows (gcm.cpp)
