// See run.sh. The plain way is written out here once more as it was before register_copy.h (gcm.cpp, stage_method and stage_methods up to January 2027).
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <immintrin.h>
#include <random>
#include <thread>
#include <vector>
#include "queue_pipe.h"
#include "register_copy.h"
typedef uint32_t u32; typedef uint64_t u64; typedef uint8_t u8; static u32 bs(u32 v) { return __builtin_bswap32(v); }
struct Before { // as it was
    u32 shadow[0x800] = {}; bool known[0x800] = {}; u8 plain[0x800] = {};
    void one(QueuePipe* items, u32 m, u32 v) {
        if (m < 0x2000) { const u32 k = m >> 2; if (const u8 p = plain[k]; p == 1 || p == 2) { if (known[k] && shadow[k] == v) return; const bool first = !known[k]; known[k] = true; shadow[k] = v; if (p == 1 || !first) { items->pair(1, m, v); return; } } }
        items->item(3, m, v);
    }
    void many(QueuePipe* items, u32 m, const u32* w, u32 n, bool same) {
        const u8 p = plain[m >> 2];
        if (p == 3 && !same && plain[(m >> 2) + n - 1] == 3) { items->group = ~0ull; u32* d = items->room(n + 1); d[0] = 2u << 24 | n; for (u32 i = 0; i < n; i++) d[1 + i] = bs(w[i]); items->done(n + 1); return; }
        bool registers = p == 1 || p == 2; if (!same) for (u32 i = 1; i < n && !registers; i++) registers = (u8)(plain[(m >> 2) + i] - 1) < 2;
        if (registers) { for (u32 i = 0; i < n; i++) one(items, same ? m : m + i * 4, bs(w[i])); return; }
        items->group = ~0ull; u32* d = items->room(n + 2); d[0] = (same ? 5u : 4u) << 24 | (n + 1); d[1] = m; memcpy(d + 2, w, n * 4); items->done(n + 2);
    }
};
static std::vector<u32> taken(QueuePipe& p) { std::vector<u32> o; p.publish(); while (p.any()) p.read([&](u32 t, const u32* w, u32 n) { o.push_back(t << 24 | n); o.insert(o.end(), w, w + n); }); return o; }
int main(int argc, char** argv) {
    const double secs = argc > 1 ? atof(argv[1]) : 20; u64 commands = 0, words = 0, wrong = 0, handed = 0; const auto t0 = std::chrono::steady_clock::now(); auto past = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    for (u32 seed = 1; past() < secs / 2 && !wrong; seed++) {
        std::mt19937 r(seed); auto* a = new QueuePipe; auto* b = new QueuePipe; auto* old = new Before; auto* now = new RegisterCopy; now->eight = seed % 4 != 0;
        for (u32 k = 0; k < 0x800;) { const u32 kind = r() % 8, n = 1 + r() % (r() % 3 ? 60 : 4); for (u32 i = 0; i < n && k < 0x800; i++, k++) old->plain[k] = now->plain[k] = (u8)(kind < 4 ? 1 : kind == 4 ? 2 : kind == 5 ? 3 : 0); } now->ready();
        const u32 range = r() % 2 ? 3 : 200; std::vector<u32> w(600);
        for (u32 c = 0; c < 20000 && !wrong; c++) {
            const u32 n = 1 + r() % (r() % 4 ? 20 : 500), k = r() % (0x800 - n), which = r() % 16; for (u32 i = 0; i < n; i++) w[i] = which < 10 && (r() % 24 || which < 6) ? bs(old->shadow[k + i]) : bs(r() % range); // mostly what is there already
            const bool same = which == 15; if (n == 1 && r() % 2) { old->one(a, k * 4, bs(w[0])); now->one(*b, k * 4, bs(w[0])); } else { old->many(a, k * 4, w.data(), n, same); now->many(*b, k * 4, w.data(), n, same); } commands++; words += n;
            if (c % 64 == 63) { const auto x = taken(*a), y = taken(*b); handed += x.size(); if (x != y) { wrong++; printf("seed %u, command %u: %zu and %zu words handed on, not the same\n", seed, c, x.size(), y.size()); } }
        }
        for (u32 k = 0; k < 0x800; k++) if (old->known[k] != !!now->known[k] || (old->known[k] && old->shadow[k] != now->value[k])) { wrong++; printf("seed %u: register %X is not the same\n", seed, k * 4); break; }
        delete a; delete b; delete old; delete now;
    }
    printf("handed on: %llu commands, %llu words, %llu of them went further, %llu wrong\n", (unsigned long long)commands, (unsigned long long)words, (unsigned long long)handed, (unsigned long long)wrong);
    // the waiting: every item is read before wait_for returns, in order, with few looks before the first nap
    auto* p = new QueuePipe; p->looks = 200; p->nap = [] { std::this_thread::sleep_for(std::chrono::microseconds(20)); }; std::atomic<u64> last{ 0 }; std::atomic<bool> over{ false }; u64 waits = 0, early = 0, order = 0, sent = 0;
    std::thread reader([&] { std::mt19937 r(7); while (!over || p->any()) { if (!p->any()) { _mm_pause(); continue; } p->read([&](u32 t, const u32* w, u32 n) { const u64 v = (u64)w[0] << 32 | w[1]; if (v != last.load(std::memory_order_relaxed) + 1) order++; if (r() % 64 == 0) for (u32 i = r() % 4000; i; i--) _mm_pause(); last.store(v, std::memory_order_release); }); } });
    std::mt19937 r(9); const double end = past() + secs / 2; while (past() < end) { const u32 n = 1 + r() % 200; for (u32 i = 0; i < n; i++) { sent++; p->item(r() % 2 ? 0x80 : 3, (u32)(sent >> 32), (u32)sent); } const u64 want = sent, at = p->at; p->publish(); p->wait_for(at); waits++; if (last.load(std::memory_order_acquire) < want) early++; }
    p->publish(); over = true; reader.join(); printf("waiting: %llu items, %llu waits, %llu came back too early, %llu out of order, %s\n", (unsigned long long)sent, (unsigned long long)waits, (unsigned long long)early, (unsigned long long)order, last == sent ? "all arrived" : "SOME ARE LOST");
    const bool ok = !wrong && !early && !order && last == sent && commands > 100000; printf("reader tests: %s\n", ok ? "passed" : "FAILED"); return ok ? 0 : 1;
}
