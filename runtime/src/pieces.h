// Work that one thread cuts into pieces and idle threads help with (spurs.cpp: the rays of a long job). Pieces are taken under the lock, so each goes to one thread. The owner takes
// pieces of its own job as long as there are any, then waits for those that others have taken: without a helper it does everything itself.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <vector>

struct Shared { const void* what; uint32_t next, end, piece; std::atomic<uint32_t> out{ 0 }; // out: pieces taken and not done. Lives on the owner's stack
    Shared(const void* what, uint32_t first, uint32_t end, uint32_t piece) : what(what), next(first), end(end), piece(piece) {}
    uint32_t pieces() const { return (end - next + piece - 1) / piece; } };
class Shares {
    std::mutex m; std::vector<Shared*> open; std::atomic<uint32_t> free_{ 0 };
    bool cut(Shared& j, uint32_t& first, uint32_t& n) { // lock held
        if (j.next >= j.end) return false;
        first = j.next; n = std::min(j.piece, j.end - j.next); j.next += n; j.out++; free_--; if (j.next >= j.end) std::erase(open, &j); return true;
    }
public:
    bool any() const { return free_.load() != 0; }       // is there a piece that nobody has taken? Without the lock
    void offer(Shared& j) { std::lock_guard l(m); if (const uint32_t k = j.pieces()) { open.push_back(&j); free_ += k; } }
    bool take_own(Shared& j, uint32_t& first, uint32_t& n) { std::lock_guard l(m); return cut(j, first, n); }
    Shared* take(uint32_t& first, uint32_t& n) { std::lock_guard l(m); if (open.empty()) return nullptr; Shared* j = open.front(); return cut(*j, first, n) ? j : nullptr; } // of the oldest job
    static void done(Shared& j) { if (j.out.fetch_sub(1) == 1) WakeByAddressAll(&j.out); } // the owner may be gone after the subtraction: only its address is used
    static void wait(Shared& j) { // for the owner, after take_own has said no
        for (int i = 0; i < 2000 && j.out.load(std::memory_order_relaxed); i++) _mm_pause();
        for (uint32_t o; (o = j.out.load()) != 0;) WaitOnAddress(&j.out, &o, 4, INFINITE);
    }
};
