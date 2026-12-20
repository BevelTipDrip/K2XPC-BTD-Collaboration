// Guest PPU register state. See docs/ARCHITECTURE.md for conventions.
#pragma once
#include "base.h"

using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t;
using s8 = int8_t; using s16 = int16_t; using s32 = int32_t; using s64 = int64_t;

union FReg { double d; u64 u; s64 s; };

// Held fully byte-reversed: guest byte i = host byte 15-i, guest word i = host lane 3-i.
union alignas(16) VReg {
    __m128i i; __m128 f;
    u8 b[16]; s8 sb[16]; u16 h[8]; s16 sh[8]; u32 w[4]; s32 sw[4]; float fl[4]; u64 q[2];
};

struct alignas(64) PPUContext {
    u64 r[32];
    u64 lr, ctr;
    u8 cr[32];            // one byte per CR bit, guest bit order (cr[4*f + {lt,gt,eq,so}])
    u8 xer_ca, xer_ov, xer_so;
    u32 fpscr, vscr, vrsave;
    u32 res_addr;         // lwarx/ldarx reservation; 0 = none
    u32 res_ver;          // version of the line at that time (reservation.h)
    u64 res_val;          // raw big-endian memory image at reservation time
    void* thread;         // owning runtime thread object
    FReg f[32];
    VReg v[32];
};

using PPUFunc = void(PPUContext& __restrict ctx, u8* base);
#define PPU_FUNC(name) void name(PPUContext& __restrict ctx, u8* base)

struct PPUFuncEntry { u32 addr; PPUFunc* fn; };
struct PPUImportEntry { const char* lib; u32 nid; u32 slot; u32 stub; };

// Emitted by the recompiler, in the game module. The runtime sees them through the module's description (game_link.h).
#ifndef KZ_RUNTIME
extern const PPUFuncEntry kz_func_entries[];
extern const u32 kz_func_count;
extern const PPUImportEntry kz_imports[];
extern const u32 kz_import_count;
extern const u32 kz_text_begin, kz_text_end;
extern PPUFunc** kz_game_table;                       // the module's copy of the runtime's kz_func_table, for its indirect calls
#define kz_func_table kz_game_table
#else
#include "game_link.h"
extern PPUFunc** kz_func_table;                       // indexed by (addr - kz_text_begin) / 4
#endif

// Provided by the runtime.
KZ_RT void kz_import(PPUContext& ctx, u8* base, u32 index);
KZ_RT void kz_syscall(PPUContext& ctx, u8* base);
KZ_RT u64 kz_timebase();
KZ_RT u64 kz_guest_us();                                       // the game's system time in microseconds (runtime.cpp)
KZ_RT void kz_clock_stop(bool stop);
KZ_RT void kz_freeze(bool on);                                  // game threads wait at their next call into the runtime until this is undone                           // stops or restarts the game's clock
[[noreturn]] KZ_RT void kz_bad_call(PPUContext& ctx, u32 from, u32 target);
[[noreturn]] KZ_RT void kz_bad_jump(PPUContext& ctx, u32 from, u32 target);
KZ_RT void kz_context_saved(PPUContext& ctx, u32 guest_buf);                    // the engine saved a thread context (fiber.cpp)
KZ_RT u32 kz_context_switch(PPUContext& ctx, u8* base, u32 guest_buf, PPUFunc* restore); // and switches to one
KZ_RT void* kz_jump_slot(PPUContext& ctx, u32 guest_buf);    // host jmp_buf paired with a guest one
[[noreturn]] KZ_RT void kz_long_jump(PPUContext& ctx, u32 guest_buf);
[[noreturn]] KZ_RT void kz_exception_resume(PPUContext& ctx, u32 at);
[[noreturn]] KZ_RT void kz_trap(PPUContext& ctx, u32 addr);
[[noreturn]] KZ_RT void kz_unimplemented(PPUContext& ctx, u32 addr, u32 word);
