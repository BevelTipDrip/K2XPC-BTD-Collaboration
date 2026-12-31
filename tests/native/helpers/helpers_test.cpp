// The threads of the physics that help with the short jobs of the game's tick (spurs.cpp, ring_helper), with the runtime's own spurs.cpp and a made-up job manager: frames of rays and skinning that keep all workers busy, a tick of
// twelve animation jobs one after the other, one job that has to go behind the skinning (the decals), then six tasks of the physics. Checked: every job runs once, nobody waits for ever, no two workers have the same SPU number in one
// list, none above 5. And since build 158 a second half: the frame's jobs in jm_gfx beside long ray casts, with geometry adding small ones, until the list is empty (KZ_FRAME_FIRST=0: the old way, KZ_MORE_HELP=0: that of build 158). run.sh; the times mean little on a machine with fewer processors than workers.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <map>
#include <string>
#include <thread>
#include <vector>
#include "../../../runtime/src/spurs.h"
#include "../../../runtime/src/hle.h"
#include "../../../runtime/src/gcm.h"
#include <windows.h>
#include <timeapi.h>
using namespace kz;
std::map<std::string, ImportFn>& imports() { static std::map<std::string, ImportFn> m; return m; }
constexpr u32 HEAP = 0x20000000, SPURS = HEAP, SET = HEAP + 0x4000, ATTR = HEAP + 0x8000, MODULE = HEAP + 0x9000, ELF = HEAP + 0xA000, NAMES = HEAP + 0xB000, ELF2 = HEAP + 0xA800, SET2 = HEAP + 0x6000, STACK = HEAP + 0xE000, SPOT = HEAP + 0xF000;
enum { ANIM, GFX, RAYS, LISTS }; static const char* const names[LISTS] = { "jm_anim", "jm_gfx", "jm_havok" }; static u32 wids[LISTS];
struct List { std::atomic<u32> said{ 0 }, next{ 0 }, done{ 0 }; std::atomic<u32> us[262144]; std::atomic<u8> ran[262144]; } lists[LISTS]; static std::atomic<u32> taken_by[16][16], wrong{ 0 }, above{ 0 }, tasks_done{ 0 }, beat{ 0 }; static std::atomic<u64> visits{ 0 }; static std::atomic<int> here{ 0 }, most{ 0 }; static std::atomic<u64> at_once[8];
static u64 call(const char* n, std::initializer_list<u64> a) { static thread_local PPUContext* c = new PPUContext{}; int i = 3; for (u64 x : a) c->r[i++] = x; c->r[1] = STACK; auto it = imports().find(n); if (it == imports().end()) { printf("no %s\n", n); exit(2); } it->second(*c, g_mem); return c->r[3]; }
static const bool sleeps = getenv("SLEEPS") != nullptr; // a job sleeps instead of working: as if there were a processor for everybody
static void work(u32 us) { if (sleeps) { static thread_local HANDLE t = CreateWaitableTimerExW(nullptr, nullptr, 2, TIMER_ALL_ACCESS); LARGE_INTEGER d; d.QuadPart = -(LONGLONG)us * 10; SetWaitableTimer(t, &d, 0, nullptr, nullptr, FALSE); WaitForSingleObject(t, INFINITE); return; } for (const u64 t = gcm_time_ns(); gcm_time_ns() - t < us * 1000ull;) SwitchToThread(); }
static uint32_t policy(SpuContext& c, uint8_t* ls, uint32_t) {
    SpuThread& t = *(SpuThread*)c.user; const u32 wid = ls32(t, LS_WKL + 12), num = ls32(t, LS_SPURS + 8); int k = 0; while (k < LISTS && wids[k] != wid) k++; if (k == LISTS) { wrong++; return KERNEL_EXIT; } List& l = lists[k];
    if (taken_by[wid][num & 15].fetch_add(1)) wrong++; if (num > 5) above++; const bool helper = ((Worker*)t.owner)->group == G_PHYSICS; if (helper) { visits++; const int n = ++here; at_once[n & 7]++; for (int m = most; n > m && !most.compare_exchange_weak(m, n);) {} }
    for (;;) {
        u32 at = l.next.load(); bool mine = false; while (at < l.said.load() && !(mine = l.next.compare_exchange_weak(at, at + 1))) {}
        if (mine) { work(l.us[at]); if (l.ran[at].fetch_add(1)) wrong++; l.done++; beat++; }
        else { // empty: the count goes to 0, unless something changes meanwhile
            const auto op = [&](u32 o) { c.mfc = { 0x3F000, 0, SPURS, 128, 0 }; spu_mfc_command(c, o); return spu_rdch(c, 27); };
            op(0xD0); if (l.next.load() < l.said.load()) continue; if (!ls[0x3F000 + wid]) break; ls[0x3F000 + wid] = 0; if (op(0xB4)) continue; break; }
        c.r[3] = spu_pref(1); t.ext(t, KERNEL_SELECT); if (spu_word0(c.r[3]) != wid) break;
    }
    if (helper) here--; taken_by[wid][num & 15]--; return KERNEL_EXIT;
}
static uint32_t task(SpuContext&, uint8_t*, uint32_t) { work(300); tasks_done++; beat++; return TASK_RETURN; }
static const uint16_t index1[4] = { 1, 0, 0, 0 }; static const SpuFn fp[1] = { &policy }, ft[1] = { &task };
static const SpuProgram prog_p = { "policy0", "", 0, LS_POLICY, 0x40, 0x40, LS_POLICY, 0, { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 }, LS_POLICY, 4, index1, fp }, prog_t = { "elf00", "", 0, 0x3000, 0x40, 0x40, 0x3000, 0, { 9, 9, 9, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 17 }, 0x3000, 4, index1, ft };
static uint32_t geometry(SpuContext&, uint8_t*, uint32_t); static const SpuFn fg[1] = { &geometry }; static const SpuProgram prog_g = { "elf08", "", 0, 0x3000, 0x40, 0x40, 0x3000, 0, { 9, 9, 9, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 18 }, 0x3000, 4, index1, fg };
static const SpuProgram* const programs[3] = { &prog_p, &prog_t, &prog_g }; static std::atomic<u32> drawn{ 0 };
void frame_begins();
static u32 add(int k, u32 us, u32 count) { List& l = lists[k]; const u32 n = l.said.load(); l.us[n] = us; l.said = n + 1; call("cellSpursReadyCountStore", { SPURS, wids[k], count }); return n; }
static uint32_t geometry(SpuContext&, uint8_t*, uint32_t) { for (int i = 0; i < 12; i++) { for (int k = 0; k < 5; k++) add(GFX, 20, 8); work(80); } add(GFX, 110, 8); add(GFX, 110, 8); drawn++; beat++; return TASK_RETURN; }
int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0); timeBeginPeriod(1); const u32 frames = argc > 1 ? atoi(argv[1]) : 300; VirtualAlloc(g_mem + HEAP, 0x20000, MEM_COMMIT, PAGE_READWRITE); kz_game.spu_programs = programs; kz_game.spu_program_count = 3;
    memcpy(g_mem + MODULE, prog_p.guid, 16); u8* e = g_mem + ELF; st32(e, 0x7F454C46); e[4] = 1; st16(e + 18, 23); st32(e + 24, 0x3000); st32(e + 28, 0x40); st16(e + 44, 1); st32(e + 0x40, 1); st32(e + 0x44, 0x80); st32(e + 0x48, 0x3000); st32(e + 0x50, 0x40); st32(e + 0x54, 0x40); memcpy(e + 0x80, prog_t.guid, 16); memcpy(g_mem + ELF2, e, 0x80); memcpy(g_mem + ELF2 + 0x80, prog_g.guid, 16);
    st32(g_mem + ATTR + 12, 5); call("cellSpursInitializeWithAttribute", { SPURS, ATTR }); memset(g_mem + SPOT + 64, 8, 8); st32(g_mem + STACK + 0x74, 5);
    for (int k = 0; k < LISTS; k++) { strcpy((char*)g_mem + NAMES + 32 * k, names[k]); call("_cellSpursWorkloadAttributeInitialize", { ATTR, 1, 1, MODULE, 0x40, 0, SPOT + 64, 1 }); call("cellSpursWorkloadAttributeSetName", { ATTR, 0, NAMES + 32 * k }); if (call("cellSpursAddWorkloadWithAttribute", { SPURS, SPOT, ATTR })) { printf("list %d not added\n", k); return 2; } wids[k] = ld32(g_mem + SPOT); }
    strcpy((char*)g_mem + NAMES + 256, "HavokSpursTaskSet"); call("_cellSpursTasksetAttributeInitialize", { ATTR, 1, 1, 0, SPOT + 64, 6 }); call("cellSpursTasksetAttributeSetName", { ATTR, NAMES + 256 }); if (call("cellSpursCreateTasksetWithAttribute", { SPURS, SET, ATTR })) { printf("no taskset\n"); return 2; }
    strcpy((char*)g_mem + NAMES + 288, "tm_general"); call("_cellSpursTasksetAttributeInitialize", { ATTR, 1, 1, 0, SPOT + 64, 5 }); call("cellSpursTasksetAttributeSetName", { ATTR, NAMES + 288 }); if (call("cellSpursCreateTasksetWithAttribute", { SPURS, SET2, ATTR })) { printf("no second taskset\n"); return 2; }
    std::thread([] { for (u32 last = ~0u;;) { Sleep(10000); if (beat == last) { printf("STUCK: anim %u of %u, gfx %u of %u, rays %u of %u, tasks %u; helpers %llu\n", lists[0].done.load(), lists[0].said.load(), lists[1].done.load(), lists[1].said.load(), lists[2].done.load(), lists[2].said.load(), tasks_done.load(), (unsigned long long)visits.load()); TerminateProcess(GetCurrentProcess(), 9); } last = beat; } }).detach();
    double late = 0, decal = 0, step = 0, late0 = 0; srand(5); u32 want = 0;
    for (u32 f = 0; f < frames; f++) {
        for (int i = 0; i < 14; i++) add(GFX, 60 + rand() % 400, 8); for (int i = 0; i < 9; i++) add(RAYS, 100 + rand() % 700, 8); work(rand() % 150);
        for (int i = 0; i < 12; i++) { const u32 us = 40 + rand() % 60; const u64 t = gcm_time_ns(); const u32 n = add(ANIM, us, 1); while (!lists[ANIM].ran[n]) _mm_pause(); const double w = (gcm_time_ns() - t) / 1e3 - us; late += w; late0 = std::max(late0, w); work(rand() % 30); }
        { const u64 t = gcm_time_ns(); const u32 n = add(GFX, 100, 8); while (!lists[GFX].ran[n]) SwitchToThread(); decal += (gcm_time_ns() - t) / 1e3 - 100; }
        const u64 t = gcm_time_ns(); want += 6; for (int i = 0; i < 6; i++) while (call("cellSpursCreateTask", { SET, SPOT + 128, ELF, 0, 0, 0, 0 })) SwitchToThread(); while (tasks_done.load() < want) SwitchToThread(); step += (gcm_time_ns() - t) / 1e3;
        if (f % 3 == 0) Sleep(1 + rand() % 3); // now and then everybody sleeps
    }
    for (int k = 0; k < LISTS; k++) while (lists[k].done.load() < lists[k].said.load()) Sleep(1);
    double rest = 0, casts = 0, worst = 0; const u32 half = std::min(frames, 400u); // frames as in a fight: 30 meshes to skin, 16 long casts, geometry with 60 small jobs in a millisecond, two particle jobs at the end of the list
    for (u32 f = 0; f < half; f++) {
        frame_begins(); for (int i = 0; i < 30; i++) add(GFX, 60 + rand() % 100, 8); work(300); for (int i = 0; i < 16; i++) add(RAYS, 300 + rand() % 900, 8); work(700);
        while (call("cellSpursCreateTask", { SET2, SPOT + 128, ELF2, 0, 0, 0, 0 })) SwitchToThread(); while (drawn.load() <= f) SwitchToThread();
        const u64 t = gcm_time_ns(); while (lists[GFX].done.load() < lists[GFX].said.load()) SwitchToThread(); const double r = (gcm_time_ns() - t) / 1e3; rest += r; worst = std::max(worst, r); while (lists[RAYS].done.load() < lists[RAYS].said.load()) SwitchToThread(); casts += (gcm_time_ns() - t) / 1e3; if (f % 5 == 0) Sleep(1 + rand() % 3);
    }
    printf("the frame's jobs: done %.0f us after its tasks (%.0f at most), the ray casts %.0f; ", rest / half, worst, casts / half);
    u32 not_once = 0; for (auto& l : lists) for (u32 i = 0; i < l.said; i++) not_once += l.ran[i] != 1;
    printf("helpers at once: %llu alone, %llu as the second, %llu third, %llu fourth, at most %d; ", (unsigned long long)at_once[1].load(), (unsigned long long)at_once[2].load(), (unsigned long long)at_once[3].load(), (unsigned long long)at_once[4].load(), most.load());
    printf("%u frames: animation jobs %.0f us late on average, %.0f at most; the decals %.0f; a step of the physics %.0f us; helpers came %llu times; jobs not run once: %u, numbers used twice or lists mixed up: %u, numbers above 5: %u\n", frames, late / frames / 12, late0, decal / frames, step / frames, (unsigned long long)visits.load(), not_once, wrong.load(), above.load());
    fflush(stdout); TerminateProcess(GetCurrentProcess(), not_once || wrong || above ? 1 : 0);
}
