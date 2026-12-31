// The crash of build 151 (shares.cpp, share_dry): a job lets others work results out ahead of it, comes to its end and gives back the memory that its old list stood in, while one of them has only just begun and takes the list's addresses
// from there. That one must notice and leave. With 151's shares.cpp this ends with "DMA read of unmapped guest address 07060001", as it did in the game.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <thread>
#include <vector>
#include "../../../runtime/src/spu.h"
#include "../../../runtime/src/shares.h"
#include "../../../runtime/src/gcm.h"
#include <windows.h>
using namespace kz;
constexpr u32 TABLE = 0x241ADED0, PIECES = 0x24300000; static std::atomic<u32> read_well{ 0 }, wrong{ 0 }, began{ 0 };
static void get(SpuContext& c, u32 lsa, u32 ea, u32 n) { c.mfc.lsa = lsa; c.mfc.eah = 0; c.mfc.eal = ea; c.mfc.size = n; c.mfc.tag = 12; spu_mfc_command(c, 0x40); }
static uint32_t work(SpuContext& c, uint8_t* ls, uint32_t) { began++; for (u32 i = 0; i < 16; i++) { get(c, 0x34000 + (TABLE + 4 * i & 15), TABLE + 4 * i, 4); const u32 ea = ld32(ls + 0x34000 + (TABLE + 4 * i & 15)); get(c, 0x34500, ea, 0x200); if (ld32(ls + 0x34500) != ea) wrong++; } read_well++; return 0; }
int main() {
    setvbuf(stdout, nullptr, _IONBF, 0); VirtualAlloc(g_mem + (TABLE & ~0xFFFFu), 0x20000, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(g_mem + PIECES, 0x10000, MEM_COMMIT, PAGE_READWRITE); for (u32 i = 0; i < 128; i++) st32(g_mem + PIECES + 512 * i, PIECES + 512 * i);
    static const char team[] = "elf01"; std::atomic<bool> over{ false }; std::vector<std::thread> others;
    for (int i = 0; i < 3; i++) others.emplace_back([&] { SpuThread& t = *spu_new(team); spu_bind(&t); while (!over) if (!share_help(team, t, [](SpuContext&) { return false; }, nullptr, 0)) _mm_pause(); });
    SpuThread& t = *spu_new(team); spu_bind(&t); spu_reset(t); t.name = team; srand(3); Shared shared(t, 3, team); SpuShare& s = *t.c.share; int lists = 0; const u64 from = gcm_time_ns();
    for (; gcm_time_ns() - from < 6000000000ull; lists++) {
        while (__atomic_load_n(s.inside, __ATOMIC_ACQUIRE)) _mm_pause(); for (u32 i = 0; i < 16; i++) st32(g_mem + TABLE + 4 * i, PIECES + 512 * i), s.memo->ea[i] = PIECES + 512 * i;
        s.memo->sectors = 16; s.memo->at = s.memo->over = 0; s.items[0] = 300; s.items[1] = 0; s.next[0] = s.next[1] = 0; s.low = 0x3000; s.work = work; s.open(s, t.c, t.ls);
        for (const u64 b = gcm_time_ns(), d = rand() % 60000; gcm_time_ns() - b < d;) _mm_pause();
        __atomic_store_n(&s.memo->over, 1, __ATOMIC_RELEASE); s.close(s); for (u32 i = 0; i < 16; i++) st32(g_mem + TABLE + 4 * i, 0x07060001); // given back, and somebody else's now
    }
    over = true; for (auto& o : others) o.join(); share_log(); printf("%d lists; others began %u times, went through all of it %u times, read something wrong %u times\n", lists, began.load(), read_well.load(), wrong.load()); return wrong != 0;
}
