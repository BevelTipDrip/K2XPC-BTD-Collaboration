// KZ_TAPE_PROFILE=1, with --play-tapes (job_tapes.h): where the time of the taped jobs goes, by function of the program. The player's thread is stopped some 5,000 times a second while a timed run goes on, and its stack is read.
//   self: in this function itself; below: also in what of ours it called (transfers, copies, waits); all: with all functions that it called. More runs (KZ_ROUNDS=200) for a finer picture.
#include "runtime.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dbghelp.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include <kz/spu_context.h>
using namespace kz;
namespace tape_profile {
static const bool on = getenv("KZ_TAPE_PROFILE") != nullptr; static constexpr int DEPTH = 48; struct Sample { const SpuProgram* of; u64 at[DEPTH]; }; // at: where each function of the stack begins
static std::atomic<const SpuProgram*> now{ nullptr }; static std::atomic<bool> quit{ false }, busy{ false }; static std::vector<Sample> all; static std::thread* sampler; static HANDLE player;
// Nothing here may allocate or take a lock that the stopped thread could hold, apart from the unwinder's own
static void walk(CONTEXT& c, u64* at) {
    for (int n = 0; n < DEPTH && c.Rip;) {
        DWORD64 base; auto* f = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
        __try {
            if (f) { auto* g = f; for (int k = 0; k < 8; k++) { auto* u = (const u8*)(base + g->UnwindData); if (!(u[0] >> 3 & UNW_FLAG_CHAININFO)) break; g = (RUNTIME_FUNCTION*)(u + 4 + ((u[2] + 1) & ~1) * 2); } at[n++] = base + g->BeginAddress; void* h; DWORD64 est; RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &h, &est, nullptr); }
            else { at[n++] = c.Rip; c.Rip = *(u64*)c.Rsp; c.Rsp += 8; }
        } __except (EXCEPTION_EXECUTE_HANDLER) { break; }
    }
}
void begin(const SpuProgram* p) {
    if (!on) return; if (!sampler) { DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &player, 0, FALSE, DUPLICATE_SAME_ACCESS); all.reserve(400000); sampler = new std::thread([] {
        LARGE_INTEGER f, q; QueryPerformanceFrequency(&f); s64 next = 0; const s64 step = f.QuadPart / 5000;
        while (!quit) {
            QueryPerformanceCounter(&q); if (!now.load()) { next = q.QuadPart + (s64)((__rdtsc() * 0x9E3779B97F4A7C15ull >> 33) % (u64)step); _mm_pause(); continue; } // (anywhere in the run: at once would hit its beginning each time)
            if (q.QuadPart < next) { _mm_pause(); continue; } next = q.QuadPart + step + (__rdtsc() >> 4 & 63) * f.QuadPart / 1000000; if (all.size() == all.capacity()) break;
            Sample s{}; alignas(16) CONTEXT c; c.ContextFlags = CONTEXT_FULL; busy = true; if ((s.of = now.load()) && SuspendThread(player) != (DWORD)-1) { if (now.load() && GetThreadContext(player, &c)) walk(c, s.at); else s.of = nullptr; ResumeThread(player); if (s.of) all.push_back(s); } busy = false;
        } }); }
    now = p;
}
void end() { if (on) { now = nullptr; while (busy) _mm_pause(); } }
void report() {
    if (!on || !sampler) return; quit = true; sampler->join(); SymSetOptions(SYMOPT_UNDNAME); SymInitialize(GetCurrentProcess(), nullptr, TRUE);
    std::map<const SpuProgram*, std::unordered_map<u64, u32>> known; const auto pc_of = [&](const SpuProgram* p, u64 a) { auto& m = known[p]; if (m.empty()) { m[1] = 0; for (u32 w = 0; w < p->text_words; w++) if (const u32 i = p->index[w]) m.try_emplace((u64)p->fns[i - 1], p->text_base + w * 4); } const auto i = m.find(a); return i == m.end() ? 0u : i->second; };
    const auto name = [&](u64 a) { for (u32 i = 0; i < kSpuProgramCount; i++) if (!strncmp(kSpuPrograms[i]->name, "policy", 6)) if (const u32 pc = pc_of(kSpuPrograms[i], a)) { char b[40]; snprintf(b, sizeof b, "%s %05X", kSpuPrograms[i]->name, pc); return std::string(b); } if (getenv("KZ_TAPE_RVA")) { HMODULE m = nullptr; char b[40]; GetModuleHandleExW(6, (const wchar_t*)a, &m); snprintf(b, sizeof b, "%s+%llX", m == GetModuleHandleW(nullptr) ? "exe" : "dll", a - (u64)m); return std::string(b); } /* for a link map: static functions have no name here */ alignas(SYMBOL_INFO) char b[sizeof(SYMBOL_INFO) + 256]; auto* s = (SYMBOL_INFO*)b; s->SizeOfStruct = sizeof(SYMBOL_INFO); s->MaxNameLen = 255; DWORD64 d; return SymFromAddr(GetCurrentProcess(), a, &d, s) ? std::string(s->Name, std::min(s->NameLen, 70ul)) : std::string("?"); };
    struct N { u32 self = 0, below = 0, all = 0; }; std::map<const SpuProgram*, std::pair<u32, std::map<std::string, N>>> t;
    for (auto& s : all) { // the function on top, the nearest one of the program, all of the program once
        auto& [n, m] = t[s.of]; n++; std::vector<u32> seen; bool first = true; if (!pc_of(s.of, s.at[0])) m["- " + name(s.at[0])].self++;
        for (int k = 0; k < DEPTH && s.at[k]; k++) if (const u32 pc = pc_of(s.of, s.at[k])) { char b[16]; snprintf(b, sizeof b, "%05X", pc); N& x = m[b]; if (!k) x.self++; if (first) x.below++; first = false; if (std::find(seen.begin(), seen.end(), pc) == seen.end()) { x.all++; seen.push_back(pc); } } }
    for (auto& [p, e] : t) { auto& [n, m] = e; std::vector<std::pair<N, std::string>> v; for (auto& [k, x] : m) v.push_back({ x, k }); std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return std::max(a.first.below, a.first.self) > std::max(b.first.below, b.first.self); });
        printf("%s, %u samples, %% of the time\n  self  below    all\n", p->name, n); for (size_t k = 0; k < v.size() && k < 60 && std::max(v[k].first.below, v[k].first.self) * 400 > n; k++) printf("%6.1f %6.1f %6.1f  %s\n", 100. * v[k].first.self / n, 100. * v[k].first.below / n, 100. * v[k].first.all / n, v[k].second.c_str()); }
}
}
#else // it reads another thread's stack as Windows does
namespace kz { struct SpuProgram; }
namespace tape_profile { void begin(const kz::SpuProgram*) {} void end() {} void report() {} }
#endif
