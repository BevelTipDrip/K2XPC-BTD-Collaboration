// HEAD BOB (ACCESSIBILITY): OFF holds the view still while the player walks, runs and lands.
//  - The game's logic knows nothing of head bob: its camera (the entity at +C of the soldier's +11C) stands 153 cm above the feet, 115 when crouched, and shots go by it. The drawn camera is another one: it sits on a bone of
//    the soldier that is drawn, so the walking animation carries it along: up to 11 cm up and down three times a second, 3 to the side, half a degree of nodding and up to 1.6 of roll.
//  - sub_000E5978 answers where that camera is (r3: to here, r4: the drawn soldier). At that moment the soldier's matrix (+B0) and pose are done and nothing hangs on them yet; weapons are placed after it. So the whole
//    soldier is moved until the camera is where the logic has it: view, arms and weapon keep their places to each other, and nothing of the logic changes.
//  - What is left alone: everything while the game does not let the player look around (scripts, ladders, falling), and what goes beyond LIMIT and TILT, which is no bob.
#include "port_settings.h"
#include "replace.h"
#include "runtime.h"
#include "services.h"
#include <kz/game_link.h>
#include <kz/ppu_context.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
void looking_up(float* to);                                 // kbm.cpp: how far up the player looks, in the last two steps of the logic (radians)
u32 steady_soldier();                                        // kbm.cpp: the player's soldier while the player looks around on foot, or 0
constexpr u32 CAMERA_OF = 0xE5978;
constexpr float LIMIT = .15f, TILT = 8 / 57.29578f, EASE = 4, CROUCH = 14; // metres, radians; how fast it comes and goes (per second); how fast the eye follows the logic up and down
struct M { float r[3][3], p[3]; };                           // rows: right, forward, up; the place
static float ldf(u32 a) { const u32 v = ld32(P(a)); float f; memcpy(&f, &v, 4); return f; }
static void stf(u32 a, float f) { u32 v; memcpy(&v, &f, 4); st32(P(a), v); }
static M get(u32 a) { M m; for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) (i < 3 ? m.r[i] : m.p)[k] = ldf(a + i * 16 + k * 4); return m; }
static void put(u32 a, const M& m) { for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) stf(a + i * 16 + k * 4, (i < 3 ? m.r[i] : m.p)[k]); }
static M mul(const M& a, const M& b) { M o; for (int k = 0; k < 3; k++) { for (int i = 0; i < 3; i++) o.r[i][k] = a.r[i][0] * b.r[0][k] + a.r[i][1] * b.r[1][k] + a.r[i][2] * b.r[2][k]; o.p[k] = a.p[0] * b.r[0][k] + a.p[1] * b.r[1][k] + a.p[2] * b.r[2][k] + b.p[k]; } return o; }
static M inv(const M& a) { M o; for (int i = 0; i < 3; i++) { for (int k = 0; k < 3; k++) o.r[i][k] = a.r[k][i]; o.p[i] = -(a.p[0] * a.r[i][0] + a.p[1] * a.r[i][1] + a.p[2] * a.r[i][2]); } return o; }
static bool sound(const M& m) { for (auto& r : m.r) if (!(std::fabs(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] - 1) < .02f)) return false; return std::isfinite(m.p[0] + m.p[1] + m.p[2]); }
static void turn(float (&m)[3][3], const float* v) {        // each row about the axis v, by its length
    const float a = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (a < 1e-7f) return; const float x[3] = { v[0] / a, v[1] / a, v[2] / a }, c = std::cos(a), s = std::sin(a);
    for (auto& r : m) { const float d = (r[0] * x[0] + r[1] * x[1] + r[2] * x[2]) * (1 - c), q[3] = { x[1] * r[2] - x[2] * r[1], x[2] * r[0] - x[0] * r[2], x[0] * r[1] - x[1] * r[0] }; for (int k = 0; k < 3; k++) r[k] = r[k] * c + q[k] * s + x[k] * d; }
}
static float angle(float sine) { return std::asin(std::clamp(sine, -1.f, 1.f)); }
static float heading(const M& m) { return std::atan2(m.r[1][0], m.r[1][1]); }
static M looking(float yaw, float tip, float roll) {        // to the right, up, and tilted
    const float y = std::sin(yaw), Y = std::cos(yaw), t = std::sin(tip), T = std::cos(tip), o = std::sin(roll) / std::max(T, .1f), O = std::sqrt(std::max(0.f, 1 - o * o)); const float right[3] = { Y, -y, 0 }, up[3] = { -y * t, -Y * t, T }; M m{};
    m.r[1][0] = y * T; m.r[1][1] = Y * T; m.r[1][2] = t; for (int k = 0; k < 3; k++) { m.r[0][k] = right[k] * O + up[k] * o; m.r[2][k] = up[k] * O - right[k] * o; } return m;
}
static u32 moved; static M before, after;                    // the soldier that was moved last, its matrix without and with it
void bob_restore(u32 rep) { if (moved == rep) { const M m = get(rep + 0xB0); if (!memcmp(&m, &after, sizeof m)) put(rep + 0xB0, before); moved = 0; } } // the engine does not write a matrix that has not changed
static PPUFunc* camera_orig;
static void camera(PPUContext& __restrict ctx, u8* base) {
    const u32 to = (u32)ctx.r[3], rep = (u32)ctx.r[4]; camera_orig(ctx, base);
    static float share, height, speed; static u32 last; static std::chrono::steady_clock::time_point t0; const u32 me = steady_soldier(); const bool on = !head_bob() && me;
    if (!on && share == 0) return; const u32 who = ld32(P(rep + 0x84)); if (who < 0x10000 || (me ? who != me : who != last)) return;
    const u32 hold = ld32(P(who + 0x11C)), eye = hold < 0x10000 ? 0 : ld32(P(hold + 0xC)); if (eye < 0x10000 || ld32(P(eye)) != 0xF72834) return;
    const auto t = std::chrono::steady_clock::now(); const float dt = std::min(std::chrono::duration<float>(t - t0).count(), .1f); t0 = t;
    const M B = get(rep + 0xB0), C = get(to), b0 = get(who + 0x40), b1 = get(who + 0x80), c0 = get(eye + 0x40), c1 = get(eye + 0x80); if (!sound(B) || !sound(C) || !sound(b0) || !sound(b1) || !sound(c0) || !sound(c1)) return;
    const M is = mul(C, inv(B)), w0 = mul(c0, inv(b0)), w1 = mul(c1, inv(b1)); const float a = std::clamp(ldf(rep + 0x68), 0.f, 1.f); // the camera seen from the soldier: as it is drawn, and in the last two steps of the logic
    // Sideways the view stays as it is drawn: a step's camera is placed before the soldier has turned in that step, so while turning it looks 1/15 s behind him.
    // Up and down it follows by 10 degrees a step at most, so the angle is the one the player asked for, which the drawn soldier follows at once.
    const float yaw = heading(is); float up[2]; looking_up(up); float want[3] = { 0, 0, 0 }, tip = 0, roll = 0, v[3] = { 0, 0, 0 };
    for (int i = 0; i < 2; i++) { const M& w = i ? w1 : w0; const float part = i ? a : 1 - a, by = yaw - heading(w), c = std::cos(by), n = std::sin(by); want[0] += part * (w.p[0] * c + w.p[1] * n); want[1] += part * (w.p[1] * c - w.p[0] * n); want[2] += part * w.p[2]; tip += part * up[i]; roll += part * angle(w.r[0][2]); }
    const M level = looking(yaw, tip, roll);
    if (who != last || share == 0) { height = is.p[2]; speed = 0; last = who; } // crouching is one step in the logic
    for (float left = dt; left > 0; left -= .005f) { const float s = std::min(left, .005f); speed += (CROUCH * CROUCH * (want[2] - height) - 2 * CROUCH * speed) * s; height += speed * s; } want[2] = height;
    share = std::clamp(share + (on ? dt : -dt) * EASE, 0.f, 1.f); const float give = share * share * (3 - 2 * share);
    for (int i = 0; i < 3; i++) { const float *n = level.r[i], *r = is.r[i]; v[0] += (r[1] * n[2] - r[2] * n[1]) / 2; v[1] += (r[2] * n[0] - r[0] * n[2]) / 2; v[2] += (r[0] * n[1] - r[1] * n[0]) / 2; }
    float d[3]; for (int k = 0; k < 3; k++) d[k] = want[k] - is.p[k]; const float far_ = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), tilt = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    M now = is; for (int k = 0; k < 3; k++) { now.p[k] += d[k] * give * std::min(1.f, LIMIT / std::max(far_, 1e-6f)); v[k] *= give * std::min(1.f, TILT / std::max(tilt, 1e-6f)); } turn(now.r, v);
    before = B; put(rep + 0xB0, mul(mul(inv(is), now), B)); after = get(rep + 0xB0); moved = rep; put(to, mul(now, B));
    if (static const bool log = getenv("KZ_BOB_LOG") != nullptr; log) kz_log("bobw: a %.4f logic %.4f %.4f %.4f before %.4f %.4f %.4f drawn %.4f %.4f %.4f body %.4f %.4f %.4f", a, heading(w1) * 57.29578f, angle(w1.r[1][2]) * 57.29578f, angle(w1.r[0][2]) * 57.29578f, heading(w0) * 57.29578f, angle(w0.r[1][2]) * 57.29578f, angle(w0.r[0][2]) * 57.29578f, yaw * 57.29578f, angle(is.r[1][2]) * 57.29578f, angle(is.r[0][2]) * 57.29578f, heading(b0) * 57.29578f, heading(b1) * 57.29578f, angle(b1.r[1][2]) * 57.29578f), kz_log("bob: share %.2f off by %.1f %.1f %.1f cm, %.2f degrees; eye %.4f of %.4f", share, d[0] * 100, d[1] * 100, d[2] * 100, tilt * 57.29578f, now.p[2], w1.p[2]);
}
void head_bob_init() {
    PPUFunc* f = nullptr; for (u32 i = 0; i < kz_func_count; i++) if (kz_func_entries[i].addr == CAMERA_OF) f = kz_func_entries[i].fn;
    if (f && ld32(P(CAMERA_OF)) == 0xF821FE71) camera_orig = (PPUFunc*)kz::replace_function((void*)f, (void*)&camera); if (!camera_orig) kz_log("head bob: %06X could not be replaced (%08X): HEAD BOB does nothing", CAMERA_OF, ld32(P(CAMERA_OF)));
}
