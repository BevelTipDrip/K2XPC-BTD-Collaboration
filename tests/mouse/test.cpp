// The mouse's way over time and the even cut (runtime/src/mouse_path.h), without the game: a steady pan has to turn every picture by the same, whenever the game asks, and nothing may be lost.
#include "../../runtime/src/mouse_path.h"
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <vector>
static int wrong; static void check(bool ok, const char* what, double got = 0) { if (!ok) { wrong++; printf("WRONG: %s (%.4f)\n", what, got); } }
struct Result { double worst, off1, age, lost, first; };
// how: 0 the game asks evenly but for the logic's pieces (0 or 2 frames ahead), 1 frames start in pairs (1 ahead); batch: the reader takes what has come once a millisecond; hitch: some frames take four times as long
static Result pan(double hz, double rate, int how, bool batch, bool even, bool hitch, unsigned seed) {
    std::mt19937 r(seed); std::normal_distribution<double> nd; auto noise = [&](double s) { return nd(r) * s; }; auto path = std::make_unique<MousePath>(); EvenCut cut; const double T = 1e9 / hz, P = 1e9 / rate, SPEED = 20e-6; // counts a ns: 20 a ms
    double t = 5e6, at_report = 0, lump = 0, sum = 0, carried = 0, total = 0, age = 0; std::vector<double> step; double before = 0, start = 1e9; long long shown = 0; std::vector<char> after; int since = 1000;
    for (int k = 0; k < 6000; k++) {
        start += T; const bool h = hitch && k % 1500 == 1400; if (h) start += 3 * T; since = h ? 0 : since + 1; double ask = start + std::fabs(noise(.05e6)) + .2e6; if (how == 1) ask += k & 1 ? -.43 * T : .43 * T; if (k % 16 == 0) ask += 1.4e6 + noise(.1e6); else if (k % 4 == 0) ask += .8e6; if (ask < t) ask = t; t = ask;
        for (; at_report + P <= ask; ) { at_report += P; carried += SPEED * P; const double whole = std::floor(carried); carried -= whole; sum += whole; if (!batch) path->add((int64_t)(at_report + std::fabs(noise(.03e6))), (long long)sum, 0); else if (at_report - lump >= 1e6) { lump = at_report; path->add((int64_t)(at_report + std::fabs(noise(.1e6))), (long long)sum, 0); } }
        const double c = even ? cut.next(ask, T, (double)path->newest()) : ask; double x = 0, y = 0; path->at(c, x, y); if (k > 0) { step.push_back(x - before); after.push_back(since < 3 || k < 400); } before = x; age += ask - c; total = x; shown++; }
    double x = 0, y = 0; path->at(1e18, x, y); Result res{}; const double want = SPEED * T; int m = 0; std::vector<double> e; for (size_t i = 0; i < step.size(); i++) if (!after[i]) { e.push_back(std::fabs(step[i] - want) / SPEED / 1e6); m++; } std::sort(e.begin(), e.end()); res.worst = e[(size_t)(e.size() * .99)]; for (double v : e) res.off1 += v > 1; res.off1 *= 100. / m; res.age = age / shown / 1e6; res.lost = (x - total) / SPEED / 1e6; return res;
}
int main() {
    { MousePath p; double x, y; check(!p.at(5, x, y), "nothing known yet"); p.add(1000000, 10, -4); p.add(2000000, 30, -8); check(p.at(1500000, x, y) && x == 20 && y == -6, "half way", x); check(p.at(9e9, x, y) && x == 30, "the newest", x); check(!p.at(1, x, y), "before all"); p.add(50000000, 40, -8); check(p.at(30000000, x, y) && x == 30, "the hand at rest", x); check(p.at(49500000, x, y) && x == 35, "the last millisecond of a rest", x);
        for (int i = 0; i < 40000; i++) p.add(60000000 + i * 125000ll, i, 0); check(p.at(60000000 + 39990 * 125000. + 62500, x, y) && std::fabs(x - 39990.5) < 1e-6, "round and round", x); check(p.newest() == 60000000 + 39999 * 125000ll, "the newest time"); }
    { EvenCut c; check(c.next(1e9, 0, 1e9 - 1e6) == 1e9, "no pace: now"); check(c.next(1.004e9, 4.2e6, 1.003e9) == 1.004e9, "the first at a pace: now"); double t = 1.004e9, was = t; bool back = false; for (int i = 0; i < 500; i++) { t += 4.2e6; const double v = c.next(t, 4.2e6, t - 1e6); back |= v <= was; was = v; } check(!back, "never backwards"); check(std::fabs(t - was - 1.05e6) < 5e4, "comes to rest at what it needs", (t - was) / 1e6); { EvenCut r; double u = 1e9; for (int i = 0; i < 400; i++) { u += 4.2e6; r.next(u, 4.2e6, 5e8); } check(std::fabs(u - r.next(u + 4.2e6, 4.2e6, 5e8) + 4.2e6 - 1.25e6) < 5e4, "a hand at rest"); } t += 60e6; check(c.next(t, 4.2e6, t - 1e6) == t, "after a long hitch: now"); }
    printf("a steady pan, how far a picture's share of the way is off, ms of movement      as it was: worst 1 %%, over 1 ms    cut evenly: worst 1 %%, over 1 ms, older by\n");
    for (double hz : { 60., 120., 237. }) for (double rate : { 1000., 8000. }) for (int how = 0; how < 2; how++) {
        const Result a = pan(hz, rate, how, false, false, false, 1), b = pan(hz, rate, how, true, true, false, 1), c = pan(hz, rate, how, false, true, true, 2), d = pan(hz, rate, how, true, true, true, 3);
        printf("  %3.0f fps, %4.0f reports a second, %-28s %5.2f ms %5.1f %%                 %5.2f ms %5.2f %%  %4.2f ms\n", hz, rate, how ? "frames start in pairs" : "even but for the logic", a.worst, a.off1, b.worst, b.off1, b.age);
        const double most = rate > 4000 ? .25 : .45; check(b.worst < most, "even, taken once a millisecond", b.worst); const double after = most + .015 * 1000 / hz; /* what it may catch up in one picture after a hitch */ check(c.worst < after, "even, each report, with hitches", c.worst); check(d.worst < after, "even, with hitches", d.worst); check(b.off1 == 0, "none off by over 1 ms", b.off1); check(b.lost >= 0 && b.lost < b.age + 2.5 + (how ? 1000 / hz : 0), "nothing lost: what is not shown yet is no older than the cut", b.lost); check(b.age < 3 + (how ? .5 * 1000 / hz : 0), "not old", b.age); }
    printf(wrong ? "mouse tests: %d WRONG\n" : "mouse tests: passed\n", wrong); return wrong != 0;
}
