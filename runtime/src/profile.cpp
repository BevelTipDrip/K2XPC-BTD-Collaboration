// KZ_PROFILE="60,20[,file]": from 60 s after start, samples every thread of the process for 20 s and writes a report (default profile.txt).
// For each thread: share of time running, the functions it ran in, and the calls it waited in. Samples taken during slow frames are counted separately,
// because the average frame says little about a dropped one. Function names come from the program's PDB; without it only addresses are shown.
#include "runtime.h"
#include "gcm.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#include <timeapi.h>
#include <tlhelp32.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "winmm.lib")

extern std::atomic<u64> spu_wait_stat[4];                    // spu.cpp
static constexpr int DEPTH = 10;
struct Sample { u32 thread, frame; u64 cycles; u64 pc[DEPTH]; };      // pc[0] where it was, then the callers inside this program
struct Thread { DWORD id; HANDLE h; std::string name; u64 last = 0; };
static constexpr u32 WAITS = 1u << 31; static const bool by_wait = getenv("KZ_PROFILE_JOBS") != nullptr; // KZ_PROFILE_JOBS=1: "slow" means while the graphics queue waits for a job, in long form
static u64 exe_lo, exe_hi;
static bool in_exe(u64 a) { return a >= exe_lo && a < exe_hi; }

static std::string symbol(u64 a) {
    static std::unordered_map<u64, std::string> cache; auto [i, fresh] = cache.try_emplace(a); if (!fresh) return i->second;
    alignas(SYMBOL_INFO) char b[sizeof(SYMBOL_INFO) + 256]; auto* s = (SYMBOL_INFO*)b; s->SizeOfStruct = sizeof(SYMBOL_INFO); s->MaxNameLen = 255; DWORD64 d = 0;
    if (SymFromAddr(GetCurrentProcess(), a, &d, s)) { std::string n(s->Name, s->NameLen); if (n.size() > 90) n.resize(90); return i->second = n; }
    char t[32]; snprintf(t, sizeof t, "%llX", a); return i->second = t;
}
static void threads_update(std::vector<Thread>& v) {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 e{ sizeof e }; DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    for (BOOL ok = Thread32First(s, &e); ok; ok = Thread32Next(s, &e)) {
        if (e.th32OwnerProcessID != pid || e.th32ThreadID == me || std::any_of(v.begin(), v.end(), [&](Thread& t) { return t.id == e.th32ThreadID; })) continue;
        HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, e.th32ThreadID); if (!h) continue;
        Thread t{ e.th32ThreadID, h }; wchar_t* w = nullptr; char b[96] = ""; if (SUCCEEDED(GetThreadDescription(h, &w)) && w) { snprintf(b, sizeof b, "%ls", w); LocalFree(w); }
        t.name = *b ? b : "host thread " + std::to_string(t.id); QueryThreadCycleTime(h, &t.last); v.push_back(t);
    }
    CloseHandle(s);
}
// Walks the stopped thread's stack. Nothing here may allocate or take a lock the thread could hold, apart from the unwinder's own.
static void walk(CONTEXT& c, u64* pc) {
    int n = 0; pc[n++] = c.Rip;
    for (int i = 0; i < 64 && n < DEPTH && c.Rip; i++) {
        DWORD64 base; auto* f = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
        __try {
            if (f) { void* h; DWORD64 est; RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &h, &est, nullptr); }
            else { c.Rip = *(u64*)c.Rsp; c.Rsp += 8; }
        } __except (EXCEPTION_EXECUTE_HANDLER) { break; }
        if (in_exe(c.Rip)) pc[n++] = c.Rip;
    }
}
static void run(double start, double length, std::string file) {
    Sleep((DWORD)(start * 1000)); timeBeginPeriod(1); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    auto* nt = (IMAGE_NT_HEADERS*)((u8*)GetModuleHandleW(nullptr) + ((IMAGE_DOS_HEADER*)GetModuleHandleW(nullptr))->e_lfanew);
    exe_lo = (u64)GetModuleHandleW(nullptr); exe_hi = exe_lo + nt->OptionalHeader.SizeOfImage;
    std::vector<Thread> th; threads_update(th); std::vector<Sample> s; s.reserve(8000000); std::vector<u64> flip_at; u64 first = gcm_flips(), seen = first;
    u64 t0 = GetTickCount64(); LARGE_INTEGER q, f; QueryPerformanceFrequency(&f); auto now = [&] { QueryPerformanceCounter(&q); return (u64)q.QuadPart; }; flip_at.push_back(now()); u32 rounds = 0;
    u64 ws[4]; for (int i = 0; i < 4; i++) ws[i] = spu_wait_stat[i]; kz_log("profile: started, %zu threads", th.size());
    while (GetTickCount64() - t0 < length * 1000 && s.size() + 1000 < s.capacity()) {
        if (++rounds % 500 == 0) threads_update(th);
        for (u64 n = gcm_flips(); seen < n; seen++) flip_at.push_back(now());
        for (u32 i = 0; i < th.size(); i++) {
            u64 cy = 0; if (!QueryThreadCycleTime(th[i].h, &cy)) continue; u64 used = cy - th[i].last; th[i].last = cy; Sample x{ i, (u32)(seen - first) | (gcm_job_wait.load(std::memory_order_relaxed) ? WAITS : 0), used };
            alignas(16) CONTEXT c; c.ContextFlags = CONTEXT_FULL; if (SuspendThread(th[i].h) == (DWORD)-1) continue;
            bool ok = GetThreadContext(th[i].h, &c); if (ok) walk(c, x.pc); ResumeThread(th[i].h); if (ok) s.push_back(x);
        }
        Sleep(1);
    }
    for (int i = 0; i < 4; i++) ws[i] = spu_wait_stat[i] - ws[i];
    flip_at.push_back(now()); double hz = (double)f.QuadPart, total = (flip_at.back() - flip_at.front()) / hz;
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS); if (!SymInitialize(GetCurrentProcess(), nullptr, TRUE)) kz_log("profile: no symbols (error %lu)", GetLastError());
    std::vector<double> ms; for (size_t i = 1; i < flip_at.size(); i++) ms.push_back((flip_at[i] - flip_at[i - 1]) * 1000.0 / hz);
    FILE* o = fopen(file.c_str(), "w"); if (!o) { kz_log("profile: cannot write %s", file.c_str()); return; }
    std::vector<double> m2 = ms; std::sort(m2.begin(), m2.end()); auto slow = [&](u32 fr) { if (by_wait) return (fr & WAITS) != 0; fr &= ~WAITS; return fr < ms.size() && ms[fr] > 40; }; size_t ns = std::count_if(ms.begin(), ms.end(), [](double d) { return d > 40; });
    u32 slow_rounds = 0; { u32 t = s.empty() ? 0 : s[0].thread; for (auto& x : s) if (x.thread == t) slow_rounds += slow(x.frame); }
    fprintf(o, "%.1f s, %zu frames, %.1f fps, median %.1f ms, 95%% %.1f ms, %zu frames over 40 ms; %u sampling rounds, %u of them in slow frames\n", total, ms.size(), ms.size() / total, m2[m2.size() / 2], m2[m2.size() * 95 / 100], ns, rounds, slow_rounds);
    fprintf(o, "SPU sleeps: %llu, woken %llu, found the line changed without being woken %llu, %.2f s in all\n", ws[0], ws[1], ws[2], ws[3] / 1e6);
    struct T { u64 n = 0, run = 0, slow = 0, slow_run = 0, cycles = 0; std::map<std::string, std::pair<u64, u64>> self, wait; }; std::vector<T> per(th.size());
    for (auto& x : s) {
        T& t = per[x.thread]; bool r = x.cycles > 100000, sl = slow(x.frame); t.n++; t.cycles += x.cycles; t.slow += sl; t.run += r; t.slow_run += r && sl;
        if (r) { std::string k = symbol(x.pc[0]); if (!in_exe(x.pc[0])) k += "  <- " + (x.pc[1] ? symbol(x.pc[1]) : "?"); auto& e = t.self[k]; e.first++; e.second += sl; }
        else { std::string k; for (int i = 1, n = 0; i < DEPTH && x.pc[i] && n < 8; i++) { std::string y = symbol(x.pc[i]); if (y.find("std::") == 0 || y.find("_Cnd") == 0 || y.find("_Primitive") != y.npos) continue; k += (n++ ? " < " : "") + y; } auto& e = t.wait[k]; e.first++; e.second += sl; }
    }
    if (const char* want = getenv("KZ_PROFILE_PC")) { // =name: how often each address of the functions with this in their name was hit
        std::map<u64, u32> hits; for (auto& x : s) if (x.cycles > 100000 && in_exe(x.pc[0]) && symbol(x.pc[0]).find(want) != std::string::npos) hits[x.pc[0]]++;
        if (FILE* p = fopen((file + ".pc").c_str(), "w")) { for (auto& [a, n] : hits) fprintf(p, "%llX %u %s\n", a - exe_lo + 0x140000000ull, n, symbol(a).c_str()); fclose(p); }
    }
    std::vector<u32> ord; for (u32 i = 0; i < th.size(); i++) ord.push_back(i); std::sort(ord.begin(), ord.end(), [&](u32 a, u32 b) { return per[a].run > per[b].run; });
    for (u32 i : ord) {
        T& t = per[i]; if (!t.n || (t.run * 200 < t.n && th[i].name.find("main") == th[i].name.npos)) continue; double n = (double)t.n, sn = std::max<double>(1, (double)t.slow);
        fprintf(o, "\n== %s: running %.1f%%, in slow frames %.1f%%; %.2f Gcycles/s\n", th[i].name.c_str(), 100 * t.run / n, 100 * t.slow_run / sn, t.cycles / total / 1e9);
        for (auto* m : { &t.self, &t.wait }) {
            std::vector<std::pair<std::pair<u64, u64>, std::string>> v; for (auto& [k, c] : *m) v.push_back({ by_wait ? std::pair{ c.second, c.first } : c, k }); std::sort(v.rbegin(), v.rend());
            fprintf(o, m == &t.self ? "   run  slow\n" : "  wait  slow\n"); for (size_t k = 0; k < v.size() && k < (by_wait ? 200u : m == &t.self ? 22u : 12u) && (by_wait || v[k].first.first * 300 > t.n); k++) { auto c = v[k].first; if (by_wait) std::swap(c.first, c.second); fprintf(o, " %5.2f %5.2f  %s\n", 100 * c.first / n, 100 * c.second / sn, v[k].second.c_str()); }
        }
    }
    fclose(o); kz_log("profile: written to %s", file.c_str());
}
void profile_start() {
    const char* e = getenv("KZ_PROFILE"); if (!e) return; double a = 0, b = 10; char f[260] = "profile.txt"; sscanf(e, "%lf,%lf,%259s", &a, &b, f);
    struct A { double a, b; std::string f; }; auto* p = new A{ a, b, f };
    CloseHandle(CreateThread(nullptr, 0, [](void* v) -> DWORD { auto* x = (A*)v; run(x->a, x->b, x->f); return 0; }, p, 0, nullptr));
}
