// Host side of the engine's own cooperative threads (0x71E10 save, 0x71F24 restore, used by 0x7203C, 0x72438, 0x72600, 0x72760): up to five
// work functions share the main thread and switch when they have to wait for a job. On the console that is a matter of loading other registers
// and another stack pointer. Here the translated functions also have frames on the host stack, so every guest context that is in use
// gets a host stack of its own (a Windows fiber), and the two change together.
//
// A context was either saved by code that is still inside its save call, then its fiber is resumed, or its stack pointer and entry were
// filled in by hand afterwards, then it is a new piece of work and starts on an empty fiber.
#include "runtime.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <csetjmp>
#include <unordered_map>
#include <vector>

namespace {
struct Host { void* fiber = nullptr; u32 parked_as = 0; u32 start = 0; jmp_buf base; };  // parked_as: context that resumes it, 0 = none; start: context to begin with when woken
struct Saved { Host* host; u32 lr; u64 sp; };
struct Set { PPUContext* ctx = nullptr; Host main; Host* cur = &main; std::unordered_map<u32, Saved> saved; std::vector<Host*> idle; PPUFunc* load = nullptr; bool loading = false; u32 resumed = 0; };
}
static thread_local Set* tl;
static Set& set_of(PPUContext& ctx) { if (!tl) { tl = new Set; tl->ctx = &ctx; } return *tl; }

// Runs new pieces of work, one after the other. A piece of work never returns; it ends by restoring another context.
static __declspec(noinline) void begin(Set& s) {
    PPUContext& ctx = *s.ctx; u8* base = g_mem; ctx.r[3] = s.cur->start; s.cur->start = 0; s.loading = true; s.load(ctx, base); s.loading = false; // the guest's own routine loads the registers
    u32 entry = (u32)ctx.lr; ctx.lr = 0; KZ_CALL_INDIRECT(0, entry); kz_fatal(&ctx, "a cooperative thread returned from its entry function %08X", entry);
}
// KZ_PLAIN_JUMP=1 (an experiment, off unless set): Windows' longjmp unwinds the stack frame by frame, some 0.75 us, when the buffer names a frame. A finished piece of work has nothing to clean up: without
// the frame only the registers are set, 0.02 us. The logic tick ends one piece for each object of the game.
static const bool plain_jump = [] { const char* e = getenv("KZ_PLAIN_JUMP"); return e && *e == '1'; }();
static void __stdcall fiber_main(void*) { Set& s = *tl; (void)_setjmp(s.cur->base); 
#ifdef _WIN32
    if (plain_jump) ((_JUMP_BUFFER*)&s.cur->base)->Frame = 0;
#endif
    begin(s); } // (elsewhere a jump only sets the registers anyway)

void kz_context_saved(PPUContext& ctx, u32 c) { Set& s = set_of(ctx); s.saved[c] = { s.cur, (u32)ctx.r[0], ctx.r[1] }; } // the return address is in r0 at this point
static Saved* still_saved(Set& s, u32 c) { auto i = s.saved.find(c); return i != s.saved.end() && ld32(g_mem + c + 0xA0) == i->second.lr && ld64(g_mem + c + 0x90) == i->second.sp ? &i->second : nullptr; }

// Returns the address of the context to load the registers from, on the host stack that belongs to it.
u32 kz_context_switch(PPUContext& ctx, u8*, u32 target, PPUFunc* load) {
    Set& s = set_of(ctx); if (s.loading) return target; s.load = load; Host* me = s.cur; me->parked_as = 0;
    for (auto& [c, v] : s.saved) if (v.host == me && still_saved(s, c)) { if (me->parked_as) kz_fatal(&ctx, "two contexts (%08X, %08X) claim the same stack", c, me->parked_as); me->parked_as = c; }
    Saved* t = still_saved(s, target);
    if (t && t->host == me) { me->parked_as = 0; s.saved.erase(target); return target; }          // nobody else could run
    bool finished = !me->parked_as; Host* to;
    if (t) { to = t->host; if (to->parked_as != target) kz_fatal(&ctx, "context %08X is not waiting on its stack", target); s.saved.erase(target); s.resumed = target; }
    else {
        s.saved.erase(target);
        if (finished && me != &s.main) { me->start = target; longjmp(me->base, 1); }              // the next piece of work reuses this stack
        if (s.idle.empty()) {
            if (!s.main.fiber) { s.main.fiber = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH); if (!s.main.fiber) kz_fatal(&ctx, "cannot create fibers (error %lu)", GetLastError()); }
            to = new Host; to->fiber = CreateFiberEx(0x10000, 16 << 20, FIBER_FLAG_FLOAT_SWITCH, fiber_main, nullptr); if (!to->fiber) kz_fatal(&ctx, "cannot create a fiber (error %lu)", GetLastError());
        } else { to = s.idle.back(); s.idle.pop_back(); }
        to->start = target;
    }
    if (finished) { if (me == &s.main) kz_fatal(&ctx, "the main context was left without being saved"); s.idle.push_back(me); }
    s.cur = to; SwitchToFiber(to->fiber);
    if (me->start) longjmp(me->base, 1);                                                          // woken from the idle list
    me->parked_as = 0; return s.resumed;
}
