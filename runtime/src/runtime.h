// Internal interface between the runtime's translation units.
#pragma once
#include <kz/ppu_ops.h>
#include <atomic>   // the runtime keeps what ppu_ops.h used to bring along (it now uses compiler built-ins only)
#include <bit>
#include <cmath>
#include <cstring>
#include <string>

extern u8* g_mem; // 4 GB guest address space

enum : u32 {
    OK = 0, EAGAIN_ = 0x80010001, EINVAL_ = 0x80010002, ENOSYS_ = 0x80010003, ENOMEM_ = 0x80010004, ESRCH_ = 0x80010005,
    ENOENT_ = 0x80010006, EDEADLK_ = 0x80010008, EPERM_ = 0x80010009, EBUSY_ = 0x8001000A, ETIMEDOUT_ = 0x8001000B,
    EFAULT_ = 0x8001000D, EALIGN_ = 0x80010010
};

struct GuestThread {
    PPUContext ctx{};
    u32 id = 0, stack = 0, stack_size = 0, opd = 0;
    u64 arg = 0;
    s32 prio = 1000;
    std::string name;
    void* handle = nullptr;
    u64 exit_code = 0;
    bool joinable = false;
};

[[noreturn]] void kz_fatal(PPUContext* ctx, const char* fmt, ...);
void kz_log(const char* fmt, ...);
void btd_log();                                          // defaults.cpp: which build this is and which of its changes were switched from outside
inline bool kz_log_kept = false;                         // log_keep() was called: the log, and other files written while playing, stay in memory until the process ends
void log_keep();
inline void (*kz_at_exit)();                          // a diagnostic that writes its file when the process ends (KZ_TRANSFERS): called
                                                      // on every way out, the game's own exit, a closed window, a fatal error
const char* kz_game_attach(const wchar_t* module);   // game_link.cpp: links the game module (nullptr: linked in) and builds kz_func_table; an error, or nullptr

// memory.  Guest allocations come back zeroed, as lv2 guarantees.
void mem_init();
void mem_commit(u32 addr, u32 size);
u32 mem_alloc(u32 size, u32 align);             // 0 when out of memory
bool mem_alloc_at(u32 addr, u32 size);           // at this place of the heap, not counted as the game's; false: something is there
bool mem_free(u32 addr);
void mem_info(u32& total, u32& available);
bool mem_charge(s64 bytes);                      // memory obtained outside mem_alloc; false when over budget
// shared memory objects in 0x30000000..0xC0000000, 64 KB granularity; one object may be mapped at several addresses
void* section_create(u32 size);
void section_close(void* s);
bool section_map(void* s, u32 addr, u32 size, bool readonly); // false when the range is taken or outside the area
void section_unmap(u32 addr, u32 size);
bool section_alone(u32 addr);                    // is the shared memory at this address mapped here only, and writable?
extern void (*section_second)(u32 addr, u32 size); // called before memory that was mapped here only can be reached at another address too

// threads
GuestThread* thread_self();
GuestThread* thread_find(u64 id);
GuestThread* thread_new(u32 opd, u64 arg, s32 prio, u32 stack_size, const char* name, bool joinable);
void thread_start(GuestThread* t);
[[noreturn]] void thread_exit(u64 code);
void profile_start();                           // profile.cpp: KZ_PROFILE
void tls_configure(u32 image, u32 filesz, u32 memsz);
u32 tls_create();                               // guest r13 for a new thread

// Waits for a short time with far better precision than Sleep(), whose 1 us lasts 1 to 2 ms. The engine's physics code polls with sleeps of 1 us.
void thread_critical();                                                // the calling thread decides the frame rate: it should run on the fastest cores
// The engine's vertical blanks as an even grid (gcm.cpp, vblank_main), for the thread that presents (gpu/vk.cpp, KZ_BEAT): when the last one was due, how far apart they are, how many make a frame. kz_beat_blank 0: UNCAPPED, no grid.
inline std::atomic<u64> kz_refresh_at{ 0 }; inline std::atomic<u32> kz_refresh_ns{ 0 }; // Linux: the screen's own refreshes as the kernel tells them (display_sync.cpp): the last one, and how far apart they are; 0: not known
inline std::atomic<bool> kz_card_tight{ false }; // where frames keep to those refreshes: the card needs most of a frame's time (gpu/state.cpp, card_look). FRAMES AHEAD on AUTO is 2 then
inline std::atomic<u64> kz_beat_at{ 0 }; inline std::atomic<u32> kz_beat_blank{ 0 }, kz_beat_count{ 1 }; inline std::atomic<bool> kz_beat_moves{ false }; constexpr double CATCH_UP = .99, LEAVE_CATCH_UP = .9; // moves: the beat gives way to a late frame (FRAME RATE: CUSTOM); the steps then until it is caught up with, of a whole one: from picture to picture, and from leave to leave
inline std::atomic<u32> kz_vrr_ns{ 0 }; /* FRAME RATE: VRR: the least time from one picture to the next (gcm.cpp); 0: not chosen, or not known yet */ inline u32 kz_frame_no = 0; /* the main thread: the frame it works on (tick.cpp) */ inline void (*kz_hand_note)(u64 now, u64 cut, double x, u64 newest); void sleep_us(u64 us); inline void (*kz_step_note)(u64 game_us); inline std::atomic<u32> kz_pace_us{ 0 }; /* with an even pace (gpu/vk.cpp): the time from one frame to the next on the screen; 0: none */ void game_sleep(PPUContext& ctx); bool mem_mapped(u32 a);

// Calls a guest function through its descriptor on the current thread.
void guest_call(PPUContext& ctx, u32 opd);

using ImportFn = void (*)(PPUContext& ctx, u8* base);
ImportFn import_lookup(const char* name);       // nullptr when not implemented
const char* import_name(u32 nid);               // nullptr when unidentified
void movie_pause_start();                               // movie_pause.cpp
bool movie_paused();
bool syscall_dispatch(PPUContext& ctx, u8* base, u32 num); // false when not implemented
