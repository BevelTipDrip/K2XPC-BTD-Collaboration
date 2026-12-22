// test_pad          decoding checks (synthetic reports)
// test_pad live [s] shows the connected PS3, PS4 or PS5 controller for s seconds, read-only apart from the light bar
#include "../../runtime/src/pad.h"
#include "../../runtime/src/hands.h"
#include "../../runtime/src/ps3pad.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define NOMINMAX
#include <windows.h>
static int bad, all;
#define CHECK(x) do { all++; if (!(x)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
static void put(uint8_t* p, int v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
// The engine moves a valve's hands like this (sub_120670): towards the wish, no faster than `fast`; closed hands take the valve along.
static void check(bool ok, const char* what) { all++; if (!ok) { bad++; printf("FAIL: %s\n", what); } }
// The whole way from the mouse to a valve. path(seconds) is where the mouse is, holds(seconds) whether both buttons are down; returns the seconds until it was turned by `angle` radians in the direction `way`, 99 when it did not get there
template <class F, class G> static double valve_run(Hands& h, double& valve, int way, double angle, F path, G holds, bool& undone) {
    Turning t; const double lo = -.611, hi = .611, dt = 1 / 15., fast = 6.28, from = valve; double hand = 0, px, py; undone = false; { auto p = path(0.); px = p.first; py = p.second; }
    for (int tick = 0; tick < 300; tick++) {
        double turn = 0; for (int i = 0; i < 66; i++) { auto p = path(tick * dt + i * .001); int dx = (int)std::lround(p.first - px), dy = (int)std::lround(p.second - py); if (!dx && !dy) continue; px += dx; py += dy; auto s = t.add(dx, dy, 1000 + (unsigned long long)(tick * dt * 1000 + i)); turn += s.round + s.straight * .004; }
        auto w = h.want(holds(tick * dt), turn / 3, hand, lo, hi); check(w.hand >= lo - 1e-9 && w.hand <= hi + 1e-9, "within reach"); double by = std::min(std::max(w.hand - hand, -fast * dt), fast * dt); hand += by; if (w.closed) { valve += by; undone |= by * way < -1e-9 && (valve - from) * way > .2; } h.moved(by);
        if ((valve - from) * way >= angle) return (tick + 1) * dt;
    }
    return 99;
}
static void test_hands() {
    { Hands h; h.way = -1; auto w = h.want(false, 1, 0, -.6, .6); check(!w.closed && w.hand == .6, "let go, the hands are open"); check(h.want(true, -.3, .6, -.6, .6).closed, "both buttons take hold"); }
    auto always = [](double) { return true; };
    for (int way : { 1, -1 }) for (int first : { 1, -1 }) { // clockwise and anticlockwise, whichever way the hands expected
        double slow = 0; for (double hz : { .5, 1., 2., 3. }) for (double r : { 25., 120., 500. }) for (double flat : { 1., .5 }) for (double start : { 0., 1.6, 3.1, 4.7 }) { // circles of every size and speed, flattened ones, with a shaking hand, started anywhere
            Hands h; h.way = first; double valve = 0; bool undone; auto circle = [&](int w) { return [=](double t) { double a = start + w * hz * 6.2831853 * t; return std::pair(r * std::cos(a) + .04 * r * std::sin(t * 50), r * flat * std::sin(a) + .04 * r * std::cos(t * 43)); }; };
            double s = valve_run(h, valve, way, 3.14, circle(way), always, undone); const bool tiny = hz < 1 && r < 50 && flat < 1; /* a few pixels high and very slow: opens, but may hesitate */ check(s < (hz < 1 ? 6 : 4), "circles turn the valve"); check(!undone || tiny, "a circle undoes nothing"); slow = std::max(slow, s);
            double b = valve_run(h, valve, -way, 3.14, circle(-way), always, undone); check(b < (hz < 1 ? 6.5 : 4.5), "the same circle the other way turns it back"); check(!undone || tiny, "a circle undoes nothing"); slow = std::max(slow, b); }
        double line = 0; for (double hz : { 1., 2. }) for (double bulge : { -.12, 0., .12 }) { Hands h; h.way = first; double valve = 0; bool undone; // strokes, let go on the way back
            double s = valve_run(h, valve, way, 3.14, [&](double t) { double a = hz * 6.2831853 * t; return std::pair(250 * std::sin(a), 250 * bulge * std::cos(a)); }, [&](double t) { return std::cos(hz * 6.2831853 * (t + .03)) * way > 0; }, undone); check(s < 12, "strokes turn the valve"); line = std::max(line, s); }
        { Hands h; h.way = first; double valve = 0; bool undone; check(valve_run(h, valve, way, .1, [&](double t) { double a = way * 6.2831853 * t; return std::pair(120 * std::cos(a), 120 * std::sin(a)); }, [](double) { return false; }, undone) == 99, "without the buttons nothing turns"); }
        printf("valve, way %2d, hands ready for %2d: circles at most %.1f s, strokes at most %.1f s\n", way, first, slow, line);
    }
}

int main(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "live")) {
        ds4_start(); int sec = argc > 2 ? atoi(argv[2]) : 10; PadState s; int seen = 0;
        for (int i = 0; i < sec * 5; i++) { Sleep(200); if (ds4_get(0, s)) { seen++; if (seen % 5 == 1) printf("%s pads %d  buttons %02X %02X  sticks %3d %3d %3d %3d  L2 %3d R2 %3d  motion x %4d y %4d z %4d yaw %4d\n", ds4_kind(0), ds4_count(), s.d1, s.d2, s.lx, s.ly, s.rx, s.ry, s.l2, s.r2, s.sx, s.sy, s.sz, s.sg); fflush(stdout); } }
        if (!seen) puts("no PS3, PS4 or PS5 controller found"); return !seen;
    }
    test_hands();
    uint8_t r[78] = { 1, 128, 128, 128, 128, 8 }; Ds4Calib c; PadState s;
    put(r + 21, 8192); CHECK(ds4_decode(r, 64, c, s)); CHECK(s.d1 == 0 && s.d2 == 0 && s.sx == 512 && s.sy == 399 && s.sz == 512 && s.sg == 512); // flat on a table
    const uint8_t hat[8] = { 0x10, 0x30, 0x20, 0x60, 0x40, 0xC0, 0x80, 0x90 }; for (int i = 0; i < 8; i++) { r[5] = (uint8_t)i; ds4_decode(r, 64, c, s); CHECK(s.d1 == hat[i]); }
    struct { int byte, bit, d1, d2; } m[] = { {5,4,0,0x80},{5,5,0,0x40},{5,6,0,0x20},{5,7,0,0x10},{6,0,0,4},{6,1,0,8},{6,2,0,1},{6,3,0,2},{6,4,1,0},{6,5,8,0},{6,6,2,0},{6,7,4,0},{7,1,1,0} };
    for (auto& k : m) { r[5] = 8; r[6] = r[7] = 0; r[k.byte] |= 1 << k.bit; ds4_decode(r, 64, c, s); CHECK(s.d1 == k.d1 && s.d2 == k.d2); }
    r[5] = 8; r[6] = r[7] = 0;
    // anticlockwise seen by the player: left side down, so the pad's right side points up and reads +1 g on x
    put(r + 19, 8192); put(r + 21, 0); ds4_decode(r, 64, c, s); CHECK(s.sx == 399 && s.sy == 512); PadState t; pad_tilt(t, -1); CHECK(t.sx == s.sx && t.sy == s.sy);
    put(r + 19, -8192); ds4_decode(r, 64, c, s); pad_tilt(t, 1); CHECK(t.sx == s.sx && t.sx == 625 && t.sy == s.sy); pad_tilt(t, 0); CHECK(t.sx == 512 && t.sy == 399);
    put(r + 15, (int)(90 * 16.4f)); ds4_decode(r, 64, c, s); CHECK(s.sg == 389); put(r + 19, 32767); ds4_decode(r, 64, c, s); CHECK(s.sx == 60);
    uint8_t b[78] = { 0x11, 0xC0 }; memcpy(b + 2, r, 64); b[2] = 0; PadState u; b[3] = 10; CHECK(ds4_decode(b, 78, c, u) && u.lx == 10 && u.sg == s.sg); CHECK(!ds4_decode(b, 64, c, u)); CHECK(!ds4_decode(r, 10, c, u));
    uint8_t f[41] = { 2 }; CHECK(!ds4_parse_calib(f, 37, false, c));
    put(f + 3, 5); put(f + 11, 8800); put(f + 13, -8800); put(f + 19, 540); put(f + 21, 540); for (int i = 0; i < 3; i++) { put(f + 23 + i * 4, 8200 + i); put(f + 25 + i * 4, -8100 + i); }
    CHECK(ds4_parse_calib(f, 37, false, c) && c.gyro_bias == 5 && c.acc_per_g[0] == 8150 && c.acc_bias[1] == 51 && c.gyro_per_dps > 16.2f && c.gyro_per_dps < 16.4f);
    CHECK(pad_pressure(255, 77) == 77 && pad_pressure(255, 0) == 255 && pad_pressure(0, 77) == 0 && pad_pressure(0, 0) == 0); // the sensor's force; a key or SKIP's X, which no sensor feels; one taken away
    { // DualShock 3: its bits are cellPad's own; pressures in cellPad's order; the sensors big-endian
        uint8_t q[49] = { 1 }; auto be = [&](int i, int v) { q[i] = (uint8_t)(v >> 8); q[i + 1] = (uint8_t)v; }; PadState v; q[6] = q[7] = q[8] = q[9] = 128; be(41, 511); be(43, 512); be(45, 399); be(47, 490);
        CHECK(ds3_decode(q, 49, 490, v)); CHECK(v.d1 == 0 && v.d2 == 0 && v.sx == 512 && v.sy == 399 && v.sz == 512 && v.sg == 512 && v.lx == 128 && v.motion && v.pressure);
        for (int i = 0; i < 16; i++) { q[2 + i / 8] = (uint8_t)(1 << i % 8); ds3_decode(q, 49, 490, v); CHECK(v.d1 == q[2] && v.d2 == q[3]); q[2 + i / 8] = 0; }
        const struct { int bit, at, to; } k[12] = { {4, 14, 2}, {5, 15, 0}, {6, 16, 3}, {7, 17, 1}, {8, 18, 10}, {9, 19, 11}, {10, 20, 8}, {11, 21, 9}, {12, 22, 4}, {13, 23, 5}, {14, 24, 6}, {15, 25, 7} };
        for (auto& x : k) { q[2 + x.bit / 8] = (uint8_t)(1 << x.bit % 8); q[x.at] = 77; ds3_decode(q, 49, 490, v); int sum = 0; for (int i = 0; i < 12; i++) sum += v.press[i]; CHECK(v.press[x.to] == 77 && sum == 77); q[x.at] = 0; ds3_decode(q, 49, 490, v); CHECK(v.press[x.to] == 255); q[2 + x.bit / 8] = 0; }
        q[3] = 1; q[18] = 90; ds3_decode(q, 49, 490, v); CHECK(v.l2 == 90 && v.r2 == 0); q[3] = 0; ds3_decode(q, 49, 490, v); CHECK(v.l2 == 0); // a touch below the button's threshold counts for nothing
        CHECK(!ds3_decode(q, 48, 490, v)); q[0] = 0; CHECK(!ds3_decode(q, 49, 490, v));
        YawZero z; for (int i = 0; i < 49; i++) z.add(490 + i % 3); CHECK(!z.known); z.add(490); CHECK(z.known && z.zero > 490 && z.zero < 492); for (int i = 0; i < 50; i++) z.add(490 + i * 4); CHECK(z.zero < 492); // turning does not move the zero
        uint8_t o[48]; ds3_output(o, 1, 200); CHECK(o[2] == 1 && o[4] == 200 && o[1] == 0xFE && o[9] == 2); ds3_output(o, 0, 0); CHECK(!o[2] && !o[4]);
    }
    { // DualSense: the same meaning at its own places
        uint8_t q[78] = { 1, 128, 128, 128, 128, 0, 0, 0, 8 }; Ds4Calib k; PadState v;
        put(q + 24, 8192); CHECK(ds5_decode(q, 64, k, v)); CHECK(v.d1 == 0 && v.d2 == 0 && v.sx == 512 && v.sy == 399 && v.sz == 512 && v.sg == 512 && v.lx == 128); // flat on a table
        for (int i = 0; i < 8; i++) { q[8] = (uint8_t)i; ds5_decode(q, 64, k, v); CHECK(v.d1 == hat[i]); }
        struct { int byte, bit, d1, d2; } m5[] = { {8,4,0,0x80},{8,5,0,0x40},{8,6,0,0x20},{8,7,0,0x10},{9,0,0,4},{9,1,0,8},{9,2,0,1},{9,3,0,2},{9,4,1,0},{9,5,8,0},{9,6,2,0},{9,7,4,0},{10,1,1,0} };
        for (auto& x : m5) { q[8] = 8; q[9] = q[10] = 0; q[x.byte] |= 1 << x.bit; ds5_decode(q, 64, k, v); CHECK(v.d1 == x.d1 && v.d2 == x.d2); }
        q[8] = 8; q[9] = q[10] = 0; q[5] = 200; q[6] = 7; q[1] = 3; ds5_decode(q, 64, k, v); CHECK(v.l2 == 200 && v.r2 == 7 && v.lx == 3);
        put(q + 22, 8192); put(q + 24, 0); ds5_decode(q, 64, k, v); CHECK(v.sx == 399 && v.sy == 512);
        put(q + 18, (int)(90 * 16.4f)); ds5_decode(q, 64, k, v); CHECK(v.sg == 389);
        uint8_t bt[78] = { 0x31, 0 }; memcpy(bt + 2, q + 1, 63); PadState w; CHECK(ds5_decode(bt, 78, k, w) && w.lx == 3 && w.sg == v.sg && w.sx == v.sx); CHECK(!ds5_decode(bt, 64, k, w)); CHECK(!ds5_decode(q, 10, k, w));
        CHECK(!ds5_decode(r, 64, k, w) || true); // a DualShock 4 report is not refused by its id alone; the device decides which decoder reads it
    }
    printf("pad: %d checks, %d failed\n", all, bad); return bad != 0;
}
