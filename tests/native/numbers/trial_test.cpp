// Build 156 (shares.cpp, share_dry; SpuTrial): one of those who work results out ahead goes on past the first store to main memory. It must see what it has "written" itself, by a line or by an ordinary transfer, main memory must stay as it is,
// what belongs to one item must be gone with the next, and a message or a wait must end what it is at.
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
constexpr u32 AT = 0x24300000, L = 0x34000; static std::atomic<u32> rounds{ 0 }, wrong{ 0 }, passed{ 0 }, ended{ 0 };
static void mfc(SpuContext& c, u32 op, u32 lsa, u32 ea, u32 n) { c.mfc.lsa = lsa; c.mfc.eah = 0; c.mfc.eal = ea; c.mfc.size = n; c.mfc.tag = 12; spu_mfc_command(c, op); }
static void must(bool ok, int line) { if (!ok && wrong++ < 5) printf("wrong at line %d\n", line); }
#define MUST(x) must(x, __LINE__)
static uint32_t work(SpuContext& c, uint8_t* ls, uint32_t) {
    static thread_local SpuCalls calls{}; SpuTrial& trial = *(SpuTrial*)(c.kept + SpuTrial::AT); trial.lines = trial.looks = 0; c.calls = &calls; const u32 n = GetCurrentThreadId();
    for (int k = 0; k < 20; k++) {
        const u32 line = AT + 128 * (rand() % 32); rounds++;
        mfc(c, 0xD0, L, line, 128); MUST(spu_rdch(c, 27) == 4 && ld32(ls + L) == line); st32(ls + L + 4, n); mfc(c, 0xB4, L, line, 128); MUST(spu_rdch(c, 27) == 0); // a line, changed
        memset(ls + L, 0xEE, 128); mfc(c, 0xD0, L, line, 128); spu_rdch(c, 27); MUST(ld32(ls + L) == line && ld32(ls + L + 4) == n);
        for (u32 i = 0; i < 64; i++) st32(ls + L + 0x400 + 4 * i, n + i); mfc(c, 0x20, L + 0x400 + 16, line + 112, 240); // an ordinary store over three lines
        memset(ls + L, 0xEE, 0x400); mfc(c, 0x40, L, line, 512); MUST(ld32(ls + L + 4) == n && ld32(ls + L + 112) == n + 4 && ld32(ls + L + 128) == n + 8 && ld32(ls + L + 348) == n + 63 && ld32(ls + L + 384) == line + 384 && ld32(ls + L + 116 - 16) == line + 100);
        u32 held = 0; for (u32 i = 0; i < 512; i += 4) held += ld32(g_mem + line + i) != line + i; MUST(!held); // nothing of it in main memory
        MUST(trial.lines && trial.looks); trial.lines = trial.looks = 0; mfc(c, 0x40, L, line, 512); held = 0; for (u32 i = 0; i < 512; i += 4) held += ld32(ls + L + i) != line + i; MUST(!held); // the next item
    }
    passed++; const int how = rand() % 5; if (how == 0) spu_wrch(c, 28, 1); else if (how == 1) spu_wrch(c, 30, 1); else if (how == 2) spu_rdch(c, 29); else if (how == 3) for (;;) mfc(c, 0xD0, L, AT, 128); else for (u32 i = 0;; i++) mfc(c, 0x20, L, AT + 128 * (i % 200), 128);
    must(false, 0); return 0; // nobody gets here
}
int main() {
    setvbuf(stdout, nullptr, _IONBF, 0); VirtualAlloc(g_mem + AT, 0x10000, MEM_COMMIT, PAGE_READWRITE); for (u32 i = 0; i < 0x10000; i += 4) st32(g_mem + AT + i, AT + i);
    static const char team[] = "elf01"; std::atomic<bool> over{ false }; std::vector<std::thread> others;
    for (int i = 0; i < 3; i++) others.emplace_back([&] { srand(GetCurrentThreadId()); SpuThread& t = *spu_new(team); spu_bind(&t); while (!over) if (share_help(team, t, [](SpuContext&) { return false; }, nullptr, 0)) ended++; else _mm_pause(); });
    SpuThread& t = *spu_new(team); spu_bind(&t); spu_reset(t); t.name = team; Shared shared(t, 3, team); SpuShare& s = *t.c.share; int lists = 0; const u64 from = gcm_time_ns();
    for (; gcm_time_ns() - from < 4000000000ull; lists++) {
        while (__atomic_load_n(s.inside, __ATOMIC_ACQUIRE)) _mm_pause(); s.memo->ea[0] = AT + 0x8000; s.memo->sectors = 1; s.memo->at = s.memo->over = 0; s.items[0] = 300; s.items[1] = 0; s.next[0] = s.next[1] = 0; s.low = 0x3000; s.work = work; s.open(s, t.c, t.ls);
        const u32 e = ended; for (const u64 b = gcm_time_ns(); ended == e && gcm_time_ns() - b < 20000000;) _mm_pause(); s.close(s);
    }
    over = true; for (auto& o : others) o.join(); u32 held = 0; for (u32 i = 0; i < 0x10000; i += 4) held += ld32(g_mem + AT + i) != AT + i; printf("%d lists; %u items, %u times to the end and stopped there, wrong %u; words changed in main memory: %u\n", lists, rounds.load(), passed.load(), wrong.load(), held); return wrong || held;
}
