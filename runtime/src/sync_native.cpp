// sync_native.cpp: the lock in front of Havok's job queue, for the three programs of the physics (elf00 solves, elf01 collides, elf04). The same function of the PS3's library is in each of them. sync_lock.h says what is different and why.
// Giving the lock back stays with the programs: they change the same words, by way of the line's version, and that wakes who sleeps here.
#include "audit.h"
#include "native.h"
#include "sync_lock.h"
static bool lock(native::Call& a) {
    const u32 high = a.word(3), ea = (u32)_mm_extract_epi32(a.c.r[3], 2); // a 64-bit address
    if (a.t.tape || a.t.undo || a.t.guard || a.t.touch || high || !ea || ea & 3) return false; // a recording, a check, or an address the original complains about
    { audit::Span waited(audit::SPU_SPIN, ea & ~127u, 0, nullptr, 1000); sync_lock::lock(ea); }
    a.t.res_ea = 0; a.t.spin_count = 0; a.c.r[3] = kz::spu_pref(0); return true; // as after the original's last conditional store: no reservation is held
}
static const char *const S = "KZ_PHYSICS_LOCK", *const N = "physics, the lock of the job queue";
static const native::Add all[] = { native::Function{ "elf00", 0x172D8, S, N, lock }, native::Function{ "elf01", 0x126E8, S, N, lock }, native::Function{ "elf04", 0x15540, S, N, lock } };
