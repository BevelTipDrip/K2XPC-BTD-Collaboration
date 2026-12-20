// Host side of guest setjmp/longjmp: each guest jump buffer is paired with a host one on the same thread.
#include <kz/ppu_context.h>
#include <cstdio>
#include <unordered_map>

struct alignas(16) Slot { jmp_buf b; };
static thread_local std::unordered_map<u32, Slot> slots; // nodes do not move, so pointers stay valid
static u32 key(u32 a) { return (a + 15) & ~15u; }        // the guest routines align the buffer the same way

void* kz_jump_slot(PPUContext&, u32 a) { return &slots[key(a)].b; }
void kz_long_jump(PPUContext& ctx, u32 a) {
    auto i = slots.find(key(a));
    if (i == slots.end()) { fprintf(stderr, "longjmp through buffer %08X, which this thread never set\n", a); kz_trap(ctx, (u32)ctx.lr); }
    longjmp(i->second.b, 1);
}
