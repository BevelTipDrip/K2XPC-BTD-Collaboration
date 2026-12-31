// The looking stick beside a mouse, and its trembling (runtime/src/stick_use.h)
#include "../../runtime/src/stick_use.h"
#include <cstdio>
#include <cstdlib>
static int bad, done; 
#define CHECK(c) do { done++; if (!(c)) { bad++; printf("line %d: %s\n", __LINE__, #c); } } while (0)
struct Bench { StickUse u; double t = 5000; int64_t mouse_at = 0, pad_at = 0; MouseMeant m; StickUse::Out o{}; bool mouse() const { return mouse_at >= pad_at; }
    void run(double ms, float x, float y, float dead = .29f, float noise = 0) { for (double e = t + ms; t < e; t += 2) { auto n = [&] { return noise * (rand() / (float)RAND_MAX * 2 - 1); }; auto q = [](float v) { return std::round(v * 127) / 127; }; const float px = q(x + n()), py = q(y + n()); if (std::max(std::fabs(px), std::fabs(py)) > .378f) pad_at = (int64_t)t; o = u.step(px, py, dead, mouse(), (int64_t)t - mouse_at, t); if (o.used) pad_at = (int64_t)t; } }
    void move(int dx, int dy) { if (mouse() || m.add(dx, dy, (int64_t)t, pad_at)) mouse_at = (int64_t)t; } };
int main() {
    { Bench b; b.run(100, 0, 0); b.run(500, .33f, 0); CHECK(!b.mouse() && b.o.steers); for (int i = 0; i < 30; i++) { b.move(i & 1 ? 1 : -1, 0); b.run(20, .33f, 0, .29f, .016f); CHECK(b.o.steers && !b.mouse()); } } // a gentle push on a desk that shakes
    { Bench b; b.run(500, .8f, 0); for (int i = 0; i < 40; i++) { b.move(1, 0); b.run(100, .8f, 0); CHECK(b.o.steers && !b.mouse()); } for (int i = 0; i < 10; i++) { b.move(6, 2); b.t += 2; } CHECK(b.mouse()); b.run(20, .8f, 0); CHECK(b.o.steers); } // single counts do nothing; a real way takes over, and a pushed stick goes on beside it
    { Bench b; b.run(4000, .32f, 0, .29f, .01f); for (int i = 0; i < 25; i++) { b.move(1, 0); b.t += 2; } b.run(4, .32f, 0); CHECK(b.mouse() && !b.o.steers); for (int i = 0; i < 200; i++) { b.move(3, 0); b.run(10, .32f, 0, .29f, .012f); CHECK(b.mouse() && !b.o.steers); } b.run(5000, .32f, 0, .29f, .012f); CHECK(b.mouse() && !b.o.steers); // a controller put away with its stick off the middle: never again by itself
        b.run(40, .5f, 0); CHECK(!b.mouse() && b.o.steers); } // pushed: at once
    { Bench b; b.run(1500, 0, 0); b.mouse_at = (int64_t)b.t; b.run(400, 0, 0); CHECK(b.mouse()); b.run(100, .34f, 0); CHECK(!b.mouse() && b.o.steers); } // a gentle push after the mouse was used takes over soon: it stayed dead
    { Bench b; b.run(1500, 0, 0); b.mouse_at = (int64_t)b.t; b.run(20, 0, 0); for (int i = 0; i < 100; i++) { b.move(4, 0); b.run(10, .34f, 0); } CHECK(b.mouse() && !b.o.steers); } // not while the mouse moves
    { Bench b; b.run(200, 0, 0); b.run(9000, .34f, 0); for (int i = 0; i < 50; i++) { b.move(1, 0); b.run(200, .34f, 0); CHECK(!b.mouse() && b.o.steers); } } // a thumb that holds perfectly still
    { Bench b; b.run(500, .8f, 0); for (int i = 0; i < 20; i++) { b.move(3, 0); b.t += 2; } b.run(100, 0, 0); CHECK(b.mouse()); b.run(6000, .34f, 0); CHECK(!b.mouse() && b.o.steers); } // from both to the stick alone, gently
    { Bench b; b.run(200, 0, 0); b.run(2, 1, 0); CHECK(b.o.x >= .969f); b.run(400, 1, 0); CHECK(b.o.x == 1); b.run(2, 0, 0); CHECK(std::fabs(b.o.x) <= .0301f); b.run(300, 0, 0); CHECK(b.o.x == 0 && b.o.y == 0); } // there at once, and gone at once
    { Bench b; b.run(500, .4f, .3f); float lo = 9, hi = -9, in_lo = 9, in_hi = -9; for (int i = 0; i < 1000; i++) { b.run(2, .4f, .3f, .29f, .016f); lo = std::min(lo, b.o.x); hi = std::max(hi, b.o.x); in_lo = std::min(in_lo, .4f - .016f); in_hi = std::max(in_hi, .4f + .016f); } printf("trembling of %.3f to and fro leaves %.4f\n", in_hi - in_lo, hi - lo); CHECK(hi - lo < .35f * (in_hi - in_lo)); }
    { Bench b; b.run(300, .3f, 0); float worst = 0; for (float x = .3f; x < 1; x += .002f) { b.run(2, x, 0); worst = std::max(worst, x - b.o.x); } CHECK(worst <= .036f); } // never further behind
    for (int i = 0; i < 360; i++) { Bench b; const float x = std::cos(i / 57.3f) * .7f, y = std::sin(i / 57.3f) * .7f; b.run(600, x, y); const float qx = std::round(x * 127) / 127, qy = std::round(y * 127) / 127; CHECK(b.o.x == qx && b.o.y == qy); } // every held place is met exactly
    { MouseMeant m; CHECK(m.add(1, 0, 5000, 100)); CHECK(!m.add(1, 0, 5000, 4500)); CHECK(m.add(20, 0, 5001, 4999)); CHECK(!MouseMeant().add(1, 0, 100, 105)); }
    { LastGood<int> g; int s = 7; CHECK(!g.take(false, s, 50)); s = 7; CHECK(g.take(true, s, 1000)); s = 0; CHECK(g.take(false, s, 1002) && s == 7); s = 0; CHECK(g.take(false, s, 1099) && s == 7); s = 0; CHECK(!g.take(false, s, 1100)); s = 9; CHECK(g.take(true, s, 1200) && g.was == 9); }
    printf("stick use: %d checks, %d wrong\n", done, bad); return bad != 0;
}
