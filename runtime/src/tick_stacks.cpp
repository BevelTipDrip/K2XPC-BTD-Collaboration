// TEST, Linux only: the main thread inside the logic ticks. KZ_TICK_STACKS=FILE: a timer interrupts the thread every 0.15 ms while a tick runs, and it notes where it is and the game's own chain of calls.
// At exit: FILE ("module BASE", then a line for each sample: ns since the tick began, host address, the game's return addresses from the innermost on; once more for every beat that was missed while it did not run),
// FILE.when (the time of each line, u64), FILE.ticks (a line for each tick: begin, length in ns, samples). Read with kb/tools/k2xticks.py and k2xticktree.py.
#ifndef _WIN32
#include "runtime.h"
#include "gcm.h"
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <link.h>
#include <string>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>
#include <vector>
namespace {
constexpr int DEEP = 26; struct TickSample { u64 at, rip, cpu; u32 phase, weight, lr[DEEP]; }; struct TickSeen { u64 from, took; u32 kept; };
std::vector<TickSample> room; volatile size_t used; std::vector<TickSeen> seen; const char* file; timer_t timer; bool ready, whole; GuestThread* self; // whole (KZ_TICK_WHOLE=1): every 0.2 ms from the first tick on, not only inside the ticks
 volatile u64 tick_from; void (*before)();
void beat(int, siginfo_t* i, void* u) {
    const u64 from = tick_from; if ((!from && !whole) || used >= room.size()) return; TickSample& s = room[used]; s.at = gcm_time_ns(); s.phase = from ? (u32)(s.at - from) : ~0u; timespec c; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &c); s.cpu = (u64)c.tv_sec * 1000000000ull + (u64)c.tv_nsec; s.rip = (u64)((ucontext_t*)u)->uc_mcontext.gregs[REG_RIP]; s.weight = 1 + (u32)i->si_overrun;
    for (u32& l : s.lr) l = 0; s.lr[0] = (u32)self->ctx.lr; u32 sp = (u32)self->ctx.r[1]; const u32 low = sp;
    for (int k = 1; k < DEEP; k++) { if (sp < 0x10000 || sp & 15) break; const u32 up = (u32)ld64(g_mem + sp); if (up <= sp || up - low > 0xF0000) break; s.lr[k] = (u32)ld64(g_mem + up + 16); sp = up; }
    used = used + 1;
}
int module_of(dl_phdr_info* d, size_t, void* out) { if (d->dlpi_name && strstr(d->dlpi_name, "k2xpc_game")) { *(u64*)out = d->dlpi_addr; return 1; } return 0; }
void write_all() {
    FILE* f = fopen(file, "w"); if (!f) { kz_log("tick stacks: cannot write %s", file); return; } u64 base = 0; dl_iterate_phdr(module_of, &base); fprintf(f, "module %llX\n", (unsigned long long)base); FILE* w = fopen((std::string(file) + ".when").c_str(), "wb"); size_t lines = 0;
    if (whole) { for (size_t i = 0; i < used; i++) { const TickSample& s = room[i]; fprintf(f, "%llu %llu %d %llX", (unsigned long long)s.at, (unsigned long long)s.cpu, s.phase != ~0u, (unsigned long long)s.rip); for (u32 l : s.lr) if (l) fprintf(f, " %X", l); fputc('\n', f); lines++; } } // time, the thread's processor time, inside a tick, place, chain
    else for (size_t i = 0; i < used; i++) for (u32 n = 0; n < room[i].weight && n < 200; n++) { const TickSample& s = room[i]; fprintf(f, "%u %llX", s.phase, (unsigned long long)s.rip); for (u32 l : s.lr) if (l) fprintf(f, " %X", l); fputc('\n', f); if (w) fwrite(&s.at, 8, 1, w); lines++; }
    fclose(f); if (w) fclose(w); if (FILE* t = fopen((std::string(file) + ".ticks").c_str(), "w")) { for (auto& x : seen) fprintf(t, "%llu %llu %u\n", (unsigned long long)x.from, (unsigned long long)x.took, x.kept); fclose(t); }
    kz_log("tick stacks: %zu ticks, %zu samples (%zu lines) written to %s", seen.size(), (size_t)used, lines, file);
}
}
void tick_watch(bool begins) { // the main thread
    static const bool on = [] { file = getenv("KZ_TICK_STACKS"); return file && *file; }(); if (!on) return;
    if (!ready) {
        ready = true; self = thread_self(); room.resize(900000); seen.reserve(40000); struct sigaction a{}; a.sa_sigaction = beat; a.sa_flags = SA_SIGINFO | SA_RESTART | SA_ONSTACK; sigemptyset(&a.sa_mask); sigaction(SIGRTMIN + 5, &a, nullptr);
        sigevent e{}; e.sigev_notify = SIGEV_THREAD_ID; e.sigev_signo = SIGRTMIN + 5; e._sigev_un._tid = (pid_t)syscall(SYS_gettid); if (timer_create(CLOCK_MONOTONIC, &e, &timer)) kz_fatal(nullptr, "tick stacks: no timer"); before = kz_at_exit; kz_at_exit = [] { write_all(); if (before) before(); };
        whole = getenv("KZ_TICK_WHOLE") != nullptr; if (whole) { itimerspec w{}; w.it_value.tv_nsec = w.it_interval.tv_nsec = 200000; timer_settime(timer, 0, &w, nullptr); }
        kz_log("tick stacks: on%s", whole ? ", the whole frame" : "");
    }
    static size_t first; itimerspec t{}; if (begins) { first = used; tick_from = gcm_time_ns(); t.it_value.tv_nsec = t.it_interval.tv_nsec = 150000; if (!whole) timer_settime(timer, 0, &t, nullptr); return; }
    if (!whole) timer_settime(timer, 0, &t, nullptr); const u64 from = tick_from; tick_from = 0; seen.push_back({ from, gcm_time_ns() - from, (u32)(used - first) });
}
#else
void tick_watch(bool) {}
#endif
