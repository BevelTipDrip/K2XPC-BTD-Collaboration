// Where the hand had got to at any moment of the last seconds, and up to which moment a picture shows it. No other header of ours, so that tests/mouse can try it without the game.
// A picture used to show every count that had arrived when the game happened to work out the camera. That moment wanders: the pieces of the game's logic come before it in some frames (1.5 ms), and with one frame ahead frames start in pairs. The pictures come evenly, so a steady turn
// did not: by 5 of 13 pixels in one of a hundred at 237 fps. So each report is kept with its time, and while the pictures come at a pace, each one gets the way of exactly one frame's time, whenever the game asks. (As in MGS2 and planned for MediEvil, by the same hands.)
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
struct MousePath { // written by one thread at a time, read by any without a lock
    static constexpr uint32_t ROOM = 1 << 14; // two seconds of a mouse with 8,000 reports a second
    struct Point { std::atomic<int64_t> t{ 0 }, x{ 0 }, y{ 0 }; }; Point points[ROOM]; std::atomic<uint64_t> count{ 0 };
    void add(int64_t t, int64_t x, int64_t y) { const uint64_t k = count.load(std::memory_order_relaxed); Point& p = points[k % ROOM]; p.t.store(t, std::memory_order_relaxed); p.x.store(x, std::memory_order_relaxed); p.y.store(y, std::memory_order_relaxed); count.store(k + 1, std::memory_order_release); } // t in ns; the totals since the start
    int64_t newest() const { const uint64_t k = count.load(std::memory_order_acquire); return k ? points[(k - 1) % ROOM].t.load(std::memory_order_relaxed) : 0; }
    // The totals at a moment, between two points by proportion. Points more than 2 ms apart have a rest of the hand between them: what came with the second was moved in its last millisecond. False: nothing known of that moment
    bool at(double t, double& x, double& y) const {
        const uint64_t k = count.load(std::memory_order_acquire), oldest = k > ROOM / 2 ? k - ROOM / 2 : 0; if (!k) return false; auto when = [&](uint64_t i) { return (double)points[i % ROOM].t.load(std::memory_order_relaxed); }; auto px = [&](uint64_t i) { return (double)points[i % ROOM].x.load(std::memory_order_relaxed); }; auto py = [&](uint64_t i) { return (double)points[i % ROOM].y.load(std::memory_order_relaxed); };
        uint64_t i = k - 1; if (when(i) <= t) { x = px(i); y = py(i); return true; } while (i > oldest && when(i) > t) i--; if (when(i) > t) return false;
        const double b = when(i + 1), a = b - when(i) > 2e6 ? b - 1e6 : when(i), f = b > a ? std::clamp((t - a) / (b - a), 0., 1.) : 1; x = px(i) + (px(i + 1) - px(i)) * f; y = py(i) + (py(i + 1) - py(i)) * f; return true; }
};
struct EvenCut { // the moment up to which a picture shows the hand: one frame's time after the one before
    static constexpr uint32_t LOOK = 256; double grid = 0, off = 0, last = 0, beat = 0, early[LOOK]{}; uint32_t n = 0;
    // t: now, pace: from one picture to the next (0: none), newest: when the last report came, all ns. It lies as late as it can: no later than what had come at the second worst of the last 256 askings. Where reports are missing it goes back quickly, by up to a twelfth of a frame at a time (still less than what is missing), and forward again by a two hundredth: tuned with the recorded times of a scene in which the card is full
    // now and then and the frames begin up to 2 ms sooner or later. A hand
    // at rest sends nothing: then as if the last report were 1.2 ms old. No pace, or a hitch: all that has arrived
    double next(double t, double pace, double newest) {
        const double have = t - newest < 3e6 ? std::min(newest, t) : t - 1.2e6;
        const bool goes = pace > 1e6 && pace < 6e7 && last > 0 && t - last < 4 * pace; last = t; if (!goes) { grid = 0; return t; } if (!grid) { grid = t; off = 0; n = 0; beat = pace; return t; } beat = std::fabs(beat - pace) < .1 * pace ? beat + (pace - beat) / 5 : pace; pace = beat; // a little steadier than the limiter's own mean
        grid += pace; early[n++ % LOOK] = have - grid; const uint32_t k = std::min(n, LOOK); double a = 1e18, b = 1e18; for (uint32_t i = 0; i < k; i++) if (early[i] < a) { b = a; a = early[i]; } else b = std::min(b, early[i]); const double want = 5e4 - (k < 16 ? a : b);
        off += want > off ? std::min((want - off) * .5, .08 * pace) : std::max((want - off) * .02, -.005 * pace); if (have - (grid - off) > 2.5 * pace || grid - off > t + 2.5 * pace) { grid = have; off = 0; n = 0; } return std::min(grid - off, t); }
};
