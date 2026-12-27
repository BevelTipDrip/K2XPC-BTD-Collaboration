// A sampling profiler for measurements (docs/STATUS.md, "Speed"). KZ_SAMPLE=FROM,SECONDS[,FILE]: from FROM seconds after the start,
// for SECONDS, every 0.5 ms each thread of the process is paused for a moment and where it runs is noted. Written at the end to FILE
// (default build/runs/samples.txt): "module base path" lines, then "thread-id name rip" per sample. tools/bench/prof.py names them.
// Nothing is allocated and nothing is logged while a thread stands still, as it may hold the heap's or the loader's lock.
#include "runtime.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <string>
#include <thread>
#include <vector>
#include <mutex>

namespace {
struct Sample { DWORD tid; DWORD64 rip; };
struct Watched { DWORD tid; HANDLE h; };

void refresh(std::vector<Watched>& ts, DWORD self) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); if (snap == INVALID_HANDLE_VALUE) return;
    THREADENTRY32 e{ sizeof e }; const DWORD pid = GetCurrentProcessId();
    for (BOOL ok = Thread32First(snap, &e); ok; ok = Thread32Next(snap, &e)) {
        if (e.th32OwnerProcessID != pid || e.th32ThreadID == self) continue;
        bool known = false; for (auto& t : ts) if (t.tid == e.th32ThreadID) { known = true; break; }
        if (known) continue;
        if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_LIMITED_INFORMATION, FALSE, e.th32ThreadID)) ts.push_back({ e.th32ThreadID, h });
    }
    CloseHandle(snap);
}

void sampler_main(double from, double seconds, std::string file) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    Sleep((DWORD)(from * 1000));
    const DWORD self = GetCurrentThreadId(); std::vector<Watched> ts; ts.reserve(512); refresh(ts, self);
    std::vector<Sample> out; out.reserve((size_t)(seconds * 2000 * 64) + 1024);
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    const ULONGLONG end = GetTickCount64() + (ULONGLONG)(seconds * 1000); ULONGLONG next_refresh = GetTickCount64() + 100;
    while (GetTickCount64() < end) {
        for (auto& t : ts) {
            if (out.size() == out.capacity()) break;
            if (SuspendThread(t.h) == (DWORD)-1) continue;
            CONTEXT c{}; c.ContextFlags = CONTEXT_CONTROL; const BOOL got = GetThreadContext(t.h, &c);
            ResumeThread(t.h);
            if (got) out.push_back({ t.tid, c.Rip });
        }
        if (GetTickCount64() >= next_refresh) { refresh(ts, self); next_refresh = GetTickCount64() + 100; }
        LARGE_INTEGER d; d.QuadPart = -5000; // 0.5 ms
        if (timer) { SetWaitableTimer(timer, &d, 0, nullptr, nullptr, FALSE); WaitForSingleObject(timer, 10); } else Sleep(1);
    }
    FILE* f = fopen(file.c_str(), "w"); if (!f) { kz_log("sampler: cannot write %s", file.c_str()); return; }
    HMODULE mods[512]; DWORD need = 0;
    if (EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need))
        for (DWORD i = 0; i < need / sizeof(HMODULE) && i < 512; i++) { char path[MAX_PATH]; MODULEINFO mi{}; if (GetModuleFileNameA(mods[i], path, MAX_PATH) && GetModuleInformation(GetCurrentProcess(), mods[i], &mi, sizeof mi)) fprintf(f, "module %llX %lX %s\n", (unsigned long long)(uintptr_t)mi.lpBaseOfDll, (unsigned long)mi.SizeOfImage, path); }
    for (auto& t : ts) { PWSTR d = nullptr; char name[128] = "?"; if (SUCCEEDED(GetThreadDescription(t.h, &d)) && d) { if (*d) WideCharToMultiByte(CP_UTF8, 0, d, -1, name, sizeof name, nullptr, nullptr); LocalFree(d); } for (char* p = name; *p; p++) if (*p == ' ') *p = '_'; fprintf(f, "thread %lu %s\n", (unsigned long)t.tid, name); }
    for (auto& s : out) fprintf(f, "%lu %llX\n", (unsigned long)s.tid, (unsigned long long)s.rip);
    fclose(f); kz_log("sampler: %zu samples of %zu threads written to %s", out.size(), ts.size(), file.c_str());
    for (auto& t : ts) CloseHandle(t.h);
}

const int started = [] {
    const char* e = getenv("KZ_SAMPLE"); if (!e) return 0;
    double from = 0, seconds = 0; char file[260] = "build/runs/samples.txt"; if (sscanf(e, "%lf,%lf,%259s", &from, &seconds, file) < 2) return 0;
    std::thread(sampler_main, from, seconds, std::string(file)).detach(); return 1;
}();
}
// Counts for profile-guided optimisation (tools/bench/pgo.sh; only with a game module built with KZ_PGO=gen). KZ_PGO_OUT=FILE: counting starts anew when FILE.start
// appears, and the counts are written to FILE when FILE.stop appears.
#ifdef KZ_PGO_RT_GEN
extern "C" { void __llvm_profile_set_filename(const char*); int __llvm_profile_write_file(); void __llvm_profile_reset_counters(); }
#endif
namespace {
const int pgo_started = [] {
    const char* e = getenv("KZ_PGO_OUT"); if (!e) return 0;
    std::thread([file = std::string(e)] {
        auto there = [&](const char* x) { return GetFileAttributesA((file + x).c_str()) != INVALID_FILE_ATTRIBUTES; };
#ifdef KZ_PGO_RT_GEN
        auto name = __llvm_profile_set_filename; auto write = __llvm_profile_write_file; auto reset = __llvm_profile_reset_counters;
#else
        HMODULE m = nullptr; while (!(m = GetModuleHandleW(L"k2xpc_game.dll"))) Sleep(200);
        auto name = (void (*)(const char*))GetProcAddress(m, "__llvm_profile_set_filename"); auto write = (int (*)())GetProcAddress(m, "__llvm_profile_write_file"); auto reset = (void (*)())GetProcAddress(m, "__llvm_profile_reset_counters");
#endif
        if (!name || !write || !reset) { kz_log("pgo: this game module does not count"); return; }
        while (!there(".start")) Sleep(100); reset(); kz_log("pgo: counting");
        while (!there(".stop")) Sleep(100); name(file.c_str()); const int r = write(); kz_log("pgo: written, result %d", r);
    }).detach(); return 1;
}();
}
// The engine's main thread alone, about every 0.1 ms, with the game's own call stack and the time since it last saw all tasks of a frame done (game_sleep).
// KZ_MAIN_STACKS=FROM,SECONDS,FILE; tools/bench/mainstacks.py reads it.
std::atomic<u64> main_loop_start{ 0 }; u64 gcm_time_ns(); GuestThread* thread_main();
namespace {
const int main_started = [] {
    const char* e = getenv("KZ_MAIN_STACKS"); if (!e) return 0;
    double from = 0, seconds = 0; char file[260]; if (sscanf(e, "%lf,%lf,%259s", &from, &seconds, file) < 3) return 0;
    std::thread([=, file = std::string(file)] {
        Sleep((DWORD)(from * 1000)); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); GuestThread* g = thread_main(); if (!g || !g->handle) { kz_log("main stacks: no main thread"); return; }
        struct S { u32 phase; u64 rip; u32 lr[15]; }; std::vector<S> out; out.reserve((size_t)(seconds * 11000)); HANDLE h = (HANDLE)g->handle;
        const u64 end = gcm_time_ns() + (u64)(seconds * 1e9);
        for (u64 t = gcm_time_ns(); t < end && out.size() < out.capacity(); ) {
            while (gcm_time_ns() - t < 90000) YieldProcessor(); t = gcm_time_ns();
            if (SuspendThread(h) == (DWORD)-1) continue;
            CONTEXT c{}; c.ContextFlags = CONTEXT_CONTROL; S s{}; if (GetThreadContext(h, &c)) {
                s.rip = c.Rip; s.phase = (u32)(gcm_time_ns() - main_loop_start.load()); s.lr[0] = (u32)g->ctx.lr; u32 sp = (u32)g->ctx.r[1];
                for (int i = 1; i < 15; i++) { if (sp < 0x10000 || sp & 15) break; MEMORY_BASIC_INFORMATION m; if (i == 1 && (!VirtualQuery(g_mem + sp, &m, sizeof m) || m.State != MEM_COMMIT)) break; u32 up = (u32)ld64(g_mem + sp); if (up <= sp || up - sp > 0x100000) break; s.lr[i] = (u32)ld64(g_mem + up + 16); sp = up; }
            }
            ResumeThread(h); out.push_back(s);
        }
        FILE* f = fopen(file.c_str(), "w"); if (!f) return; HMODULE m = GetModuleHandleW(L"k2xpc_game.dll"); fprintf(f, "module %llX\n", (unsigned long long)(uintptr_t)m);
        for (auto& s : out) { fprintf(f, "%u %llX", s.phase, (unsigned long long)s.rip); for (u32 l : s.lr) if (l) fprintf(f, " %X", l); fputc('\n', f); }
        fclose(f); kz_log("main stacks: %zu samples written to %s", out.size(), file.c_str());
    }).detach(); return 1;
}();
}
// TEST: the main thread inside the logic ticks only, about every 0.1 ms. KZ_TICK_STACKS=FILE keeps the samples of every tick over 5 ms and of one in 50 others, and writes them at exit:
// FILE and FILE.when as KZ_MAIN_STACKS does (the first number is the time since the tick began), FILE.ticks with a line for every tick: when it began, how long it took (ns), samples kept.
extern void (*kz_at_exit)(); static void tick_write();
static std::atomic<u64> tick_from{ 0 }; static HANDLE tick_event;
void tick_watch(bool begins) { if (!tick_event) return; static void (*before)(); static const bool once = [] { before = kz_at_exit; kz_at_exit = [] { tick_write(); if (before) before(); }; return true; }(); (void)once; tick_from = begins ? gcm_time_ns() : 0; if (begins) SetEvent(tick_event); }
namespace {
struct TickSample { u32 phase; u64 rip; u32 lr[15]; u64 at; }; struct TickSeen { u64 at, took; u32 kept; };
std::vector<TickSample> tick_kept; std::vector<TickSeen> ticks_seen; std::mutex tick_lock; const char* tick_file;
} // namespace
static void tick_write() {
    std::lock_guard g(tick_lock); FILE* f = fopen(tick_file, "w"); if (!f) { kz_log("tick stacks: cannot write %s", tick_file); return; } fprintf(f, "module %llX\n", (unsigned long long)(uintptr_t)GetModuleHandleW(L"k2xpc_game.dll"));
    for (auto& s : tick_kept) { fprintf(f, "%u %llX", s.phase, (unsigned long long)s.rip); for (u32 l : s.lr) if (l) fprintf(f, " %X", l); fputc('\n', f); } fclose(f);
    if (FILE* w = fopen((std::string(tick_file) + ".when").c_str(), "wb")) { for (auto& s : tick_kept) fwrite(&s.at, 8, 1, w); fclose(w); }
    if (FILE* w = fopen((std::string(tick_file) + ".ticks").c_str(), "w")) { for (auto& t : ticks_seen) fprintf(w, "%llu %llu %u\n", (unsigned long long)t.at, (unsigned long long)t.took, t.kept); fclose(w); }
    kz_log("tick stacks: %zu ticks, %zu samples written to %s", ticks_seen.size(), tick_kept.size(), tick_file);
}
namespace {
const int tick_started = [] {
    tick_file = getenv("KZ_TICK_STACKS"); if (!tick_file) return 0; tick_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::thread([] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); std::vector<TickSample> now; now.reserve(20000); tick_kept.reserve(600000); ticks_seen.reserve(40000); u32 good = 0; GuestThread* g = nullptr;
        for (;;) {
            WaitForSingleObject(tick_event, INFINITE); const u64 from = tick_from.load(); if (!from) continue; if (!g) g = thread_main(); if (!g || !g->handle) { g = nullptr; continue; }
            HANDLE h = (HANDLE)g->handle; now.clear(); u64 t = from;
            while (tick_from.load() == from && now.size() < now.capacity()) {
                while (gcm_time_ns() - t < 90000 && tick_from.load() == from) YieldProcessor(); t = gcm_time_ns(); if (tick_from.load() != from) break; if (SuspendThread(h) == (DWORD)-1) continue;
                CONTEXT c{}; c.ContextFlags = CONTEXT_CONTROL; TickSample s{}; bool got = false; if (GetThreadContext(h, &c)) {
                    got = true; s.rip = c.Rip; s.at = gcm_time_ns(); s.phase = (u32)(s.at - from); s.lr[0] = (u32)g->ctx.lr; u32 sp = (u32)g->ctx.r[1];
                    for (int i = 1; i < 15; i++) { if (sp < 0x10000 || sp & 15) break; if (sp >> 16 != good) { MEMORY_BASIC_INFORMATION m; if (!VirtualQuery(g_mem + sp, &m, sizeof m) || m.State != MEM_COMMIT) break; good = sp >> 16; } u32 up = (u32)ld64(g_mem + sp); if (up <= sp || up - sp > 0x100000) break; s.lr[i] = (u32)ld64(g_mem + up + 16); sp = up; }
                }
                ResumeThread(h); if (got) now.push_back(s);
            }
            while (tick_from.load() == from) Sleep(0); const u64 took = gcm_time_ns() - from; std::lock_guard k(tick_lock);
            const bool keep = (took > 5000000 || ticks_seen.size() % 50 == 0) && tick_kept.size() + now.size() < tick_kept.capacity(); if (keep) tick_kept.insert(tick_kept.end(), now.begin(), now.end());
            ticks_seen.push_back({ from, took, keep ? (u32)now.size() : 0 });
        }
    }).detach(); return 1;
}();
}
// One SPU program wherever it runs: KZ_SPU_STACKS=FROM,SECONDS,PROGRAM,FILE (program: elf08): about every 0.05 ms the threads that run it, with up to 8 return addresses inside
// the game module and the exe. tools/bench/spustacks.py reads it.
#include "spu.h"
SpuThread* spu_running_on(u32 tid);
namespace {
const int spu_started = [] {
    const char* e = getenv("KZ_SPU_STACKS"); if (!e) return 0;
    double from = 0, seconds = 0; char file[260], prog[32]; if (sscanf(e, "%lf,%lf,%31[^,],%259s", &from, &seconds, prog, file) < 4) return 0;
    std::thread([=, file = std::string(file), prog = std::string(prog)] {
        Sleep((DWORD)(from * 1000)); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); std::vector<Watched> ts; ts.reserve(512); refresh(ts, GetCurrentThreadId());
        struct W { SpuThread* (*f)(u32); }; std::vector<Watched> ws; for (auto& t : ts) if (spu_running_on(t.tid)) ws.push_back(t);
        struct S { u64 pc[9]; }; std::vector<S> out; out.reserve((size_t)(seconds * 21000)); const u64 end = gcm_time_ns() + (u64)(seconds * 1e9); u64 rounds = 0;
        for (u64 t = gcm_time_ns(); t < end && out.size() + 16 < out.capacity(); ) {
            while (gcm_time_ns() - t < 50000) YieldProcessor(); t = gcm_time_ns(); rounds++;
            for (auto& w : ws) {
                SpuThread* s = spu_running_on(w.tid); if (!s || !s->name || prog != s->name) continue;
                if (SuspendThread(w.h) == (DWORD)-1) continue;
                alignas(16) CONTEXT c{}; c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER; S o{}; if (GetThreadContext(w.h, &c)) {
                    o.pc[0] = c.Rip; for (int i = 1; i < 9; i++) { DWORD64 base; auto* f = RtlLookupFunctionEntry(c.Rip, &base, nullptr); __try { if (f) { void* h; DWORD64 est; RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &h, &est, nullptr); } else { c.Rip = *(u64*)c.Rsp; c.Rsp += 8; } } __except (1) { break; } if (!c.Rip) break; o.pc[i] = c.Rip; }
                }
                ResumeThread(w.h); out.push_back(o);
            }
        }
        FILE* f = fopen(file.c_str(), "w"); if (!f) return; fprintf(f, "rounds %llu every 50 us\n", (unsigned long long)rounds);
        for (const wchar_t* n : { L"k2xpc_game.dll", (const wchar_t*)nullptr, L"ntdll.dll" }) { HMODULE m = GetModuleHandleW(n); char path[MAX_PATH]; MODULEINFO mi{}; GetModuleFileNameA(m, path, MAX_PATH); GetModuleInformation(GetCurrentProcess(), m, &mi, sizeof mi); fprintf(f, "module %llX %lX %s\n", (unsigned long long)(uintptr_t)m, (unsigned long)mi.SizeOfImage, path); }
        for (auto& s : out) { for (u64 p : s.pc) if (p) fprintf(f, "%llX ", (unsigned long long)p); fputc('\n', f); }
        fclose(f); kz_log("spu stacks: %zu samples written to %s", out.size(), file.c_str());
    }).detach(); return 1;
}();
}
