// The M82's reload with the double magazine turned round (Ash01Live). The rifle has two magazines clamped together, and the game's reload throws both away. Here every second reload, the first after a load included,
// takes them out, turns them over and puts the other one in.
// Gun, camera, left arm, the slap on the magazine and the bolt are the game's own reload, read from the player's own copy of the game when the rifle is reloaded for the first time (a few milliseconds), on a slightly
// different clock (CLOCK). The right arm, its fingers and the magazine follow tables. Their movement is that of the reload in the first Killzone, where the soldier turns the double magazine round: the tables were measured
// from it and thinned out to rounded rows, and keep within half a millimetre of it. No file of either game is in here and none is written.
//   - shoulder, hand and magazine have their places from the tables, the elbow follows from shoulder and hand (two bones);
//   - the two bones that spread a turn of the wrist over the forearm get a third and two thirds of it, as in the game;
//   - the six sounds of the reload move with it (SOUND_AT).
// Seated, the turned pair looks like the resting one. At T_UNSEEN, when it is below the picture, it is turned back, so that the animation ends as it began and ammunition and whatever comes next stay what they are.
// M82 MAGAZINE FLIP on the page MODIFIERS, OFF by default (GitHub issue 188): OFF costs one look at the setting, and whatever was put in place of the game's animation and its sounds is taken back with the next reload.
// Tests: KZ_RELOAD_FLIP=2: every time.
//
// The game's animations are EDGE's ("EA02", big endian). +4 seconds, +8 pictures a second, +C size of the header, +E bones, +10 pictures, +12 stretches, +16 +18 bones that keep their turn, their place, +1E +20 those
// that move; +34 where each stretch lies, +38 its first picture and how many lie within, +3C +40 the numbers of those that keep still, +4C the end, +50 how the numbers are packed (all counted from the field itself);
// +60 the bones' numbers. A stretch: eight sizes, then the first turns and places, a bit for every bone and picture that says whether it has a key, and the keys. A number is {sign, exponent, fraction}: with an
// exponent a small float, without one a plain fraction; a turn leaves one of its four out. What is made here has a key for every bone in every stretch and none within, 60 stretches a second.
#ifndef KZ_FLIP_TEST
#include "hle.h"
#include "net.h"
#include "port_settings.h"
#include "runtime.h"
#include "services.h"
#endif
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <mutex>
#include <utility>
#include <vector>
#ifndef KZ_FLIP_TEST
static PPUFunc* play; static bool each; static std::atomic<bool> used{ false }, turned_now{ false }; // used: something of the game's has been changed
#endif
namespace {
using R = double;
struct Vec { R x = 0, y = 0, z = 0; }; struct Turn { R x = 0, y = 0, z = 0, w = 1; }; struct Bone { Turn q; Vec p; }; // how a bone stands on the one it hangs on
Vec operator+(Vec a, Vec b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; } Vec operator-(Vec a, Vec b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; } Vec operator*(Vec a, R k) { return { a.x * k, a.y * k, a.z * k }; }
R dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; } Vec cross(Vec a, Vec b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; } Vec unit(Vec a) { return a * (1 / std::sqrt(std::max(dot(a, a), 1e-18))); }
Turn operator*(Turn a, Turn b) { return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z }; }
Turn operator~(Turn a) { return { -a.x, -a.y, -a.z, a.w }; } Vec operator*(Turn q, Vec v) { const Vec u{ q.x, q.y, q.z }, t = cross(u, v) * 2; return v + t * q.w + cross(u, t); }
Bone operator*(Bone a, Bone b) { return { a.q * b.q, a.p + a.q * b.p }; } Bone operator~(Bone a) { const Turn q = ~a.q; return { q, q * (a.p * -1) }; }
Turn about(Vec axis, R rad) { const R s = std::sin(rad / 2); return { axis.x * s, axis.y * s, axis.z * s, std::cos(rad / 2) }; }
Turn mix(Turn a, Turn b, R t) { R d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w, i = 1 - t, k = t; const R sign = d < 0 ? -1 : 1; d *= sign; if (d < .9999) { const R o = std::acos(d), s = std::sin(o); i = std::sin((1 - t) * o) / s; k = std::sin(t * o) / s; } k *= sign; Turn q{ a.x * i + b.x * k, a.y * i + b.y * k, a.z * i + b.z * k, a.w * i + b.w * k }; const R l = 1 / std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); return { q.x * l, q.y * l, q.z * l, q.w * l }; }
Vec mix(Vec a, Vec b, R t) { return a + (b - a) * t; } Bone mix(const Bone& a, const Bone& b, R t) { return { mix(a.q, b.q, t), mix(a.p, b.p, t) }; }
Turn from_axes(Vec x, Vec y, Vec z) { // of a frame whose axes these are
    const R m[3][3] = { { x.x, y.x, z.x }, { x.y, y.y, z.y }, { x.z, y.z, z.z } }, t = m[0][0] + m[1][1] + m[2][2]; if (t > 0) { const R s = 2 * std::sqrt(t + 1); return { (m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s, s / 4 }; }
    int i = 0; if (m[1][1] > m[0][0]) i = 1; if (m[2][2] > m[i][i]) i = 2; const int j = (i + 1) % 3, k = (i + 2) % 3; const R s = 2 * std::sqrt(std::max(1 + m[i][i] - m[j][j] - m[k][k], 1e-12)); R q[3]; q[i] = s / 4; q[j] = (m[j][i] + m[i][j]) / s; q[k] = (m[k][i] + m[i][k]) / s; return { q[0], q[1], q[2], (m[k][j] - m[j][k]) / s };
}
constexpr R PI = 3.14159265358979323846, DEG = PI / 180;

// ---- the file's side
struct Bits { const u8* b; size_t at; u32 get(u32 n) { u32 v = 0; while (n--) { v = v << 1 | (b[at >> 3] >> (7 - (at & 7)) & 1); at++; } return v; } };
struct Put { std::vector<u8>& b; size_t at; void put(u32 v, u32 n) { while (n--) { if (b.size() <= at >> 3) b.resize((at >> 3) + 1); if (v >> n & 1) b[at >> 3] |= 0x80 >> (at & 7); at++; } } };
u32 be32(const u8* p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; } u32 be16(const u8* p) { return (u32)p[0] << 8 | p[1]; } void to32(u8* p, u32 v) { for (int i = 0; i < 4; i++) p[i] = (u8)(v >> (24 - 8 * i)); } void to16(u8* p, u32 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
struct Pack { u32 f; u32 part(int c) const { return f >> (22 - 10 * c) & 1023; } u32 left_out() const { return f & 3; } }; // three times {sign 1, exponent 4, fraction 5: how many bits}
R number(Bits& b, u32 part) {
    const u32 s = part >> 9, e = part >> 5 & 15, m = part & 31, sign = b.get(s), x = b.get(e), f = b.get(m); if (!e) return m ? ((R)f - (sign ? (R)(1u << m) : 0)) / ((1u << m) - 1) : 0; // the tables were measured with fractions over 2^n - 1, a thousandth more than the engine's 2^n; so are the rest, that all fits
    const R v = std::ldexp(1 + f / (R)(1u << m), (int)x - ((1 << (e - 1)) - 1)); return sign ? -v : v;
}
Vec place(Bits& b, Pack k) { const R x = number(b, k.part(0)), y = number(b, k.part(1)); return { x, y, number(b, k.part(2)) }; }
Turn turn(Bits& b, Pack k) { const Vec v = place(b, k); const R w = std::sqrt(std::max(0., 1 - dot(v, v))); switch (k.left_out()) { case 0: return { w, v.x, v.y, v.z }; case 1: return { v.x, w, v.y, v.z }; case 2: return { v.x, v.y, w, v.z }; } return { v.x, v.y, v.z, w }; }
constexpr u32 TURN_PACK = 0x83E0F83F, PLACE_PACK = 0xC3F0FC3F, BONES = 76, PICTURES = 113, HEAD = 992, TURNS = 30, PLACES = 8, MOVE = TURNS + PLACES; constexpr u64 HASH = 0x7279A881D342DC41ull; // the one reload that this is for
u64 hash_of(const u8* p, size_t n) { u64 h = 1469598103934665603ull; while (n--) h = (h ^ *p++) * 1099511628211ull; return h; }
u32 field(const u8* a, u32 at) { return at + be32(a + at); }
using Pose = std::vector<Bone>;
struct Reload { std::vector<Pose> own; std::vector<u32> still_t, still_p; u32 bone[MOVE]; Pose at(R t) const { const R f = std::clamp(t * 30, 0., PICTURES - 1.); const u32 i = std::min((u32)f, PICTURES - 2); Pose p(BONES); for (u32 b = 0; b < BONES; b++) p[b] = mix(own[i][b], own[i + 1][b], f - i); return p; } };
Reload read(const u8* a) {
    Reload r; r.own.assign(PICTURES, Pose(BONES)); const u32 still_t = be16(a + 0x16), still_p = be16(a + 0x18), stretches = be16(a + 0x12); const u8* n = a + 0x60;
    auto list = [&](u32 count) { std::vector<u32> l; for (u32 i = 0; i < count; i++, n += 2) l.push_back(be16(n)); while (n < a + field(a, 0x3C) && be16(n) == BONES) n += 2; return l; }; auto pack = [&](u32 i) { return Pack{ be32(a + field(a, 0x50) + i * 4) }; };
    const auto t0 = list(still_t), p0 = list(still_p), t1 = list(TURNS), p1 = list(PLACES); r.still_t = t0; r.still_p = p0; for (u32 i = 0; i < MOVE; i++) r.bone[i] = i < TURNS ? t1[i] : p1[i - TURNS];
    Bits b{ a, field(a, 0x3C) * 8u }; for (u32 j : t0) { const Turn q = turn(b, pack(0)); for (auto& p : r.own) p[j].q = q; } b.at = field(a, 0x40) * 8u; for (u32 j : p0) { const Vec v = place(b, pack(1)); for (auto& p : r.own) p[j].p = v; }
    std::vector<std::vector<u32>> keys(MOVE); auto key = [&](u32 c, u32 f) { if (f >= PICTURES) return; Bone& o = r.own[f][r.bone[c]]; if (c < TURNS) o.q = turn(b, pack(4 + c)); else o.p = place(b, pack(4 + c)); keys[c].push_back(f); };
    for (u32 s = 0; s < stretches; s++) {
        const u8* const h = a + be32(a + field(a, 0x34) + s * 8 + 4), * const info = a + field(a, 0x38) + s * 4; const u32 first = be16(info), in = be16(info + 2), at = (u32)(h - a) + 16;
        b.at = at * 8u; for (u32 c = 0; c < TURNS; c++) key(c, first); b.at = (at + be16(h)) * 8u; for (u32 c = TURNS; c < MOVE; c++) key(c, first); if (!in) continue;
        const u32 marks = at + be16(h) + be16(h + 2) + be16(h + 4), data = marks + (in * MOVE + 7) / 8; Bits m{ a, marks * 8u }; b.at = data * 8u; for (u32 c = 0; c < MOVE; c++) { if (c == TURNS) b.at = (data + be16(h + 8)) * 8u; for (u32 f = 0; f < in; f++) if (m.get(1)) key(c, first + 1 + f); }
    }
    for (u32 c = 0; c < MOVE; c++) for (size_t i = 0; i + 1 < keys[c].size(); i++) { const u32 x = keys[c][i], y = keys[c][i + 1]; for (u32 f = x + 1; f < y; f++) { const R t = (f - x) / (R)(y - x); const u32 j = r.bone[c]; if (c < TURNS) r.own[f][j].q = mix(r.own[x][j].q, r.own[y][j].q, t); else r.own[f][j].p = mix(r.own[x][j].p, r.own[y][j].p, t); } }
    return r;
}
void put_turn(Put& o, Turn q) { // 16 bits each for x, y and z; w is worked out from them. Near half a turn it is small and the last bits of the others decide about it, so the nearest numbers are tried
    if (q.w < 0) q = { -q.x, -q.y, -q.z, -q.w }; const R v[3] = { q.x, q.y, q.z }; int n[3], best[3]; for (int i = 0; i < 3; i++) best[i] = n[i] = std::clamp((int)std::lround(v[i] * 32768), -32768, 32767); const int reach = q.w < .1 ? 2 : 0; R least = 1e9;
    for (int a = -reach; a <= reach; a++) for (int b = -reach; b <= reach; b++) for (int c = -reach; c <= reach; c++) { const int t[3] = { n[0] + a, n[1] + b, n[2] + c }; R sum = 0, off = 0; bool ok = true; for (int i = 0; i < 3; i++) { const R x = t[i] / 32768.; ok &= t[i] >= -32768 && t[i] <= 32767; sum += x * x; off += (x - v[i]) * (x - v[i]); } const R w = std::sqrt(std::max(0., 1 - sum)); off += (w - q.w) * (w - q.w); if (ok && off < least) { least = off; std::copy(t, t + 3, best); } }
    for (int x : best) o.put((u32)x & 0xFFFF, 16);
}
void put_place(Put& o, Vec v) { for (R x : { v.x, v.y, v.z }) { const float f = (float)x; u32 w; memcpy(&w, &f, 4); o.put(w >> 8, 24); } } // a float without its last eight bits

// ---- the movement
// Where the game's reload has no such movement, tables have it: every so often a sixtieth of a second after the start, then the numbers there. Between two rows a cubic piece. Millimetres and degrees; a turn is that
// about x, y and z at once (axis times angle), counted from the one that stands beside the table's name below; a joint that is a hinge has one number, about y (1) or z (2).
enum : u32 { CHEST = 1, SHOULDER = 32, UPPER = 33, LOWER = 34, WRIST = 35, TWIST_1 = 55, TWIST_2 = 56, GUN = 64, CLIP = 70, HAND_ON_GUN = 71 };
constexpr R ARM_FROM = 31.01 / 60, ARM_TO = 132.99 / 60, FINGERS_FROM = 30 / 60., FINGERS_TO = 140 / 60., CLIP_FROM = 36 / 60., T_UNSEEN = 2.6728;
// the game's own reload, thousandths of a second: what it does then
const float CLOCK[] = {
    0, 0, 18, 245.9, 20, 273.9, 33, 456.1, 35, 486.9, 39, 549.1, 40, 565, 43, 615.5, 53, 793.1, 55, 828.4, 61, 928.8, 67, 1026.1, 82, 1261.2, 87, 1337.5, 89, 1367.4, 90, 1381.1, 97, 1478.4, 98, 1494.9, 99, 1513.2, 100, 1532.3, 102,
    1575.2, 103, 1597, 104, 1617.3, 108, 1693.9, 109, 1712.5, 114, 1806.3, 116, 1845.4, 119, 1907.3, 128, 2098.9, 131, 2160.7, 136, 2256.7, 143, 2383, 145, 2418.1, 160, 2678.4, 160.36, 2684.6, 160.38, 2684.6, 162, 2712.9, 170, 2851.6,
    188, 3159.7, 206, 3453.2, 224, 3733.2 };
// the shoulder, seen from the chest, mm
const float SHOULDER_AT[] = {
    31, 300.4, 67.2, 92.7, 36, 308.3, 62.8, 94, 38, 311.3, 61.3, 94.5, 52, 310.4, 54, 95.8, 55, 307.9, 51.2, 96.2, 58, 304.8, 51, 96.7, 59, 303.6, 54.4, 97.1, 60, 302.2, 59.3, 97.4, 61, 300.9, 65.3, 97.6, 66, 291.9, 79.3, 96.9, 67, 290,
    76.7, 96.6, 72, 282.3, 57.7, 96.8, 81, 271.2, 25.1, 99.3, 88, 261.2, 10.7, 100.8, 95, 252.3, -3.6, 102.7, 96, 251, -5.1, 103, 99, 244.2, -3.3, 102.2, 100, 240.6, .2, 101.4, 102, 236.6, 1.9, 100.9, 103, 234.7, 2.9, 100.6, 104, 232.4,
    4.8, 99.8, 109, 225.8, 17.5, 95.8, 111, 225.8, 23.9, 95.5, 114, 227.5, 34.2, 96.6, 117, 230, 36.7, 100.6, 120, 231.6, 31.2, 104.9, 122, 231.8, 26.7, 106.8, 123, 231.7, 21.3, 107.5, 126, 232.2, -.7, 107.8, 127, 233.2, -5.1, 107.3,
    129, 237.3, -4.3, 106.4, 131, 242.6, 7.7, 106.2, 133, 247.3, 19.6, 106.1 };
// the wrist, seen from the gun, mm
const float HAND_AT[] = {
    31, 62.4, 31.7, -186.6, 33, 57.4, 29.9, -185.8, 34, 56.2, 31.9, -189, 35, 57.4, 37.6, -196.4, 36, 58.6, 42, -203, 37, 60, 46.7, -210.3, 38, 61.1, 47.6, -214, 39, 62.8, 45.8, -218, 40, 64, 42, -221.1, 41, 65, 40, -226.4, 42, 65.3,
    40, -234.6, 43, 64.7, 40, -244.9, 45, 67.7, 40.5, -269.4, 46, 74.3, 41.1, -280.3, 48, 89.8, 43.2, -299.1, 49, 96.7, 44.5, -307.3, 51, 107.1, 47.4, -320.6, 52, 111.3, 49.1, -325.7, 54, 118.7, 52.6, -334.4, 56, 124.1, 56.1, -346.7,
    57, 125.4, 58.2, -355, 60, 119.3, 66.6, -381.5, 61, 113.3, 69.2, -388.3, 63, 98.2, 72.7, -394.4, 64, 89.7, 73.3, -393.7, 68, 56.7, 67.8, -369.4, 69, 49.4, 65.5, -359.9, 72, 30.6, 59.9, -332.5, 73, 25.4, 58.3, -324.9, 77, 7.8, 51,
    -297.7, 78, 3.7, 48.8, -290.5, 84, -28.5, 40.6, -250, 85, -34, 39.6, -245.8, 89, -50.7, 32.5, -232.7, 90, -53.8, 30.5, -228.8, 93, -60, 27.4, -213.2, 94, -61, 27.3, -207, 97, -61.2, 27.6, -184.7, 98, -61.4, 27.7, -176.2, 99, -61.4,
    27.7, -167.3, 100, -61.4, 27.7, -167.3, 101, -61.4, 27.7, -167.3, 102, -61.4, 27.7, -167.3, 103, -63.6, 26.8, -169.4, 105, -74.1, 22.4, -183.9, 107, -82.3, 19.5, -210.9, 108, -81.6, 20.4, -228.9, 111, -57.7, 33.2, -293, 112, -45,
    39.6, -314.3, 114, -17.8, 53, -350, 116, 8.9, 65.9, -373.6, 120, 57.4, 89.7, -391.9, 123, 86.3, 105, -385.6, 125, 98.5, 112.3, -370.9, 127, 102.4, 115.9, -345.1, 130, 91.7, 112.6, -287.3, 131, 86, 109.6, -267.6, 132, 81, 106.2,
    -250.5, 133, 77.1, 102.4, -237.2 };
// how the hand is turned there
const float HAND_TURN[] = {
    31, -148.25, 22.2, 16.9, 32, -148.3, 20.25, 18.05, 33, -148.35, 19.05, 18.45, 34, -148.55, 19, 18.05, 35, -148.7, 21.4, 16.5, 36, -149.05, 23.05, 14.85, 37, -149.7, 24.75, 12.75, 38, -150.4, 24.75, 11.35, 39, -151.6, 23.15, 10.1,
    40, -152.2, 21.4, 9.65, 42, -152.4, 20.5, 9, 43, -151.5, 20.25, 8.85, 45, -146.8, 19.3, 9.15, 47, -139.35, 17.95, 9.55, 49, -127.3, 16.1, 9.75, 51, -111.05, 14.15, 8.95, 53, -92.25, 12.7, 6.45, 55, -73.4, 12.05, 2, 57, -56.85,
    12.15, -4.05, 58, -49.85, 12.3, -7.35, 62, -30.1, 13.1, -19.25, 63, -26.8, 13.1, -21.1, 65, -21.3, 12.65, -22.65, 67, -16.75, 11.35, -21.45, 70, -11.15, 8.5, -17.15, 72, -8.2, 6.75, -14.55, 75, -5, 4.35, -11.7, 77, -3.4, 2.6, -9.55,
    81, -.55, .2, -2.5, 82, 0, .15, -.5, 85, .4, .8, 4, 87, -.35, 1.35, 5.4, 92, -3.35, 2, 6.25, 96, -5.1, 2.25, 6.35, 99, -5.75, 2.35, 6.4, 101, -5.8, 2.35, 6.4, 105, -6.95, 2.15, 5.85, 108, -12.6, 1.35, 3.1, 109, -15.35, .85, 1.8,
    110, -18.45, -.2, .35, 113, -29.75, -6.9, -3.65, 115, -38.65, -13.1, -5.6, 118, -53.35, -22.7, -7, 120, -63.5, -28.05, -7.15, 123, -77.6, -32.7, -7.55, 124, -81.75, -33.1, -8.2, 125, -85.5, -33.05, -9.15, 126, -88.6, -31.5, -11.35,
    128, -92.25, -24.95, -19.65, 130, -92.85, -17.2, -29.45, 132, -91.65, -11.8, -36.05, 133, -91.25, -10.95, -36.95 };
// how far the elbow stands out from straight down, about the line from shoulder to wrist
const float ELBOW_OUT[] = {
    31, -55.1, 35, -52.5, 40, -50.2, 44, -49.9, 45, -49.7, 51, -42.4, 53, -38.6, 59, -27.3, 63, -22.3, 66, -20.9, 71, -23.6, 73, -25.3, 92, -39.1, 96, -41.6, 100, -43.4, 104, -46.5, 106, -49.9, 112, -68.2, 114, -74.9, 122, -93.8, 126,
    -96.9, 127, -97.5, 128, -98.6, 129, -99.7, 131, -102.6, 132, -103.5, 133, -104.3 };
// the magazine, seen from the gun, mm
const float CLIP_AT[] = {
    36, 1, 144.7, -111.4, 37, 1, 144.7, -111.4, 38, 1, 144.7, -111.4, 39, 1.5, 145, -114.8, 41, 1.3, 145, -127.5, 43, 2, 144.9, -145.4, 44, 4.8, 145, -155.6, 45, 12.2, 145.2, -165.7, 49, 72.4, 148.2, -191.3, 51, 109.3, 150.6, -201.6,
    53, 144.6, 154.3, -215.2, 54, 160, 156.6, -223.9, 57, 188, 165.5, -258.9, 58, 190.6, 169.4, -271.5, 61, 179.7, 180.7, -300.4, 63, 163.5, 185.9, -308.4, 68, 125.7, 191.8, -304.4, 70, 113.1, 192.4, -298.6, 77, 76.2, 189.1, -273.2, 84,
    49, 173.4, -244.5, 91, 28.8, 155.7, -211, 93, 25.4, 153.6, -197.9, 98, 24.7, 153.3, -158.1, 99, 24.5, 153.1, -148.8, 100, 24.6, 153.2, -148.8, 103, 24.6, 153.2, -148.8 };
// how it is turned
const float CLIP_TURN[] = {
    36, 4.8, -139.4, -63.4, 38, 4.7, -139.4, -63.4, 39, 4.4, -139.4, -63.5, 43, 3.4, -138.2, -63.5, 45, 5, -133.5, -61.9, 48, 8.8, -120.7, -57.2, 49, 10.4, -114.2, -54.6, 54, 13.3, -72.1, -35, 55, 12.2, -63.4, -30.3, 58, 5.8, -41.4,
    -18.1, 59, 3, -35.6, -14.8, 62, -4.3, -22.3, -7.5, 63, -5.9, -18.8, -5.8, 65, -6.8, -12.9, -3.4, 71, 1.2, 2.5, 0, 74, 5, 8.7, .8, 76, 7.1, 12.6, 1.2, 79, 12, 18.2, 2, 81, 16.1, 21.4, 3.4, 84, 21.2, 24.1, 6.5, 88, 23.8, 24.8, 8.6,
    89, 23.9, 24.9, 8.7, 90, 24, 24.7, 8.7, 93, 24, 24.9, 8.8, 94, 24, 24.8, 8.8, 95, 24, 24.8, 8.7, 96, 24, 26.5, 9.5, 97, 24, 24.8, 8.7, 98, 24, 24.8, 8.7, 103, 24, 24.8, 8.7 };
// the fingers' joints, from the thumb to the little one
const float FINGER_36[] = {
    30, -.5, 1.1, .2, 32, -.2, -.3, -.2, 33, -.2, -.3, -.2, 115, -.2, -.4, -.2, 119, -.2, -.4, -.2, 120, -.1, -.6, -.2, 124, 4.5, -13.2, -4.6, 125, 6.5, -18.7, -6.8, 126, 8.5, -24.4, -9.1, 129, 14.1, -39.9, -15.2, 131, 16.1, -45.1,
    -16.6, 134, 15.8, -43.3, -14.5, 135, 15.4, -41.8, -13.4, 138, 14.2, -37.6, -10.7, 140, 13.5, -35.5, -9.3 };
const float FINGER_37[] = {
    30, -18.2, 31, -19.6, 32, -19.4, 33, -12.6, 34, -2.6, 36, 4.3, 38, -.6, 39, -3.4, 42, -5, 44, -4.8, 55, -4.1, 61, -3.6, 73, -4.9, 77, -4, 83, -2.4, 86, .9, 91, 4.7, 96, 10.3, 102, 13.7, 104, 15.4, 107, 12.6, 114, 7.7, 118, 7.2, 129,
    8.5, 136, 15.1, 137, 15.6, 140, 15.4 };
const float FINGER_38[] = {
    30, -29.3, 32, -31.5, 35, -24.4, 37, -18.4, 40, -19.3, 49, -21.2, 53, -21.3, 65, -22, 68, -20, 71, -18.4, 75, -13.3, 82, -1.6, 85, 0, 91, -3.9, 93, -10.6, 101, -29.6, 104, -28.5, 110, -30.7, 126, -24.1, 129, -21.5, 134, -7.5, 136,
    -4.1, 140, -3.6 };
// index
const float FINGER_40[] = {
    30, -1.3, 18, 7.1, 32, -1.4, 18.3, 6.8, 34, -1.9, 17.8, 6.9, 36, -1.7, 16.8, 7.2, 37, -1.6, 16.2, 6.4, 38, -1.2, 13.5, 4.9, 39, -.7, 9.3, 3.1, 40, -.3, 6.4, 1.6, 43, 0, 4.5, 2.3, 46, 0, 4.4, 3.5, 49, 0, 4.4, 3.3, 51, 0, 4.4, 2.4,
    56, -.3, 5.2, .3, 59, -.7, 8.1, .1, 62, -.8, 8.3, .1, 64, -.7, 8.1, .1, 70, -.6, 7.1, .1, 72, -.6, 7.5, .1, 77, -1.1, 10.4, .1, 80, -.7, 7.9, .1, 81, -.2, 4.7, .1, 82, .1, 2.4, .1, 84, .4, .4, .1, 86, .7, -1.1, .1, 87, .8, -2, .1,
    89, 1.6, -6.9, .5, 90, 1.7, -7.5, 1, 92, 1.3, -4.3, 2.9, 93, 1, -2.2, 4.2, 95, 1.1, -1.4, 7, 97, 1.3, -1.8, 9.6, 99, 1.5, -3, 11.5, 102, .6, 3.1, 10.9, 104, -.5, 10.1, 10.6, 108, -1.4, 15.5, 9.8, 112, -2.1, 20, 8.6, 122, -3.9, 31.7,
    5.2, 128, -4.4, 37.9, 1.9, 130, -3.5, 40.6, 1.8, 132, -3.2, 47.1, 3.1, 133, -3.6, 51.4, 3.4, 135, -4.5, 56.4, 2.4, 136, -4.9, 58, 1.3, 137, -5.2, 58.1, .2, 138, -3.3, 57.1, -.7, 139, -.6, 53.2, -1.2, 140, -.4, 48, -1.6 };
const float FINGER_41[] = {
    30, -30.7, 32, -30.1, 34, -30, 35, -28.7, 36, -25.7, 39, -8.7, 40, -5.9, 41, -4.8, 44, -4.2, 50, -4, 56, -5.1, 59, -8.7, 65, -8.5, 70, -4.5, 74, -3.5, 78, -6.2, 80, -4.3, 81, -.6, 85, -.2, 87, -1.2, 88, .7, 89, 3.8, 91, 4.4, 93, 2,
    96, 5.1, 99, 7.1, 100, 5.2, 102, -2.9, 103, -11.2, 104, -21.1, 105, -28.7, 106, -33.6, 108, -41.3, 112, -53.9, 116, -58.4, 118, -58.1, 122, -56, 128, -48.8, 133, -36.3, 137, -27.1, 138, -23.7, 140, -19.4 };
const float FINGER_42[] = {
    30, 16, 33, 19.5, 34, 18.8, 37, 15.4, 41, 10.8, 50, 9.8, 53, 9.7, 61, 14.9, 63, 15.3, 73, -.4, 75, -4.7, 77, -4.5, 82, -4, 85, .2, 87, 1.6, 90, -6, 93, -10.6, 99, -29.3, 100, -27.9, 102, -27.1, 103, -30.9, 104, -36.3, 107, -42.5,
    108, -42.7, 116, -40.4, 126, -33.4, 129, -29.5, 137, 6.4, 138, 12, 140, 17.5 };
// middle
const float FINGER_44[] = {
    30, .1, -6.1, 0, 31, .1, -6.1, 0, 32, .1, -6.3, 0, 33, 0, -9.8, 0, 34, 0, -15.2, 0, 35, 0, -17.9, 0, 37, 0, -18.8, 0, 39, 0, -20.3, 0, 40, 0, -21.1, 0, 44, 0, -21.3, 0, 50, 0, -20.8, 0, 54, 0, -20.1, 0, 58, 0, -14.9, 0, 60, 0,
    -10.4, 0, 61, 0, -9.5, 0, 65, 0, -8.8, 0, 67, 0, -9, 0, 72, 0, -10.1, 0, 75, 0, -8.6, 0, 81, 0, -5.8, 0, 83, 0, -4.6, 0, 86, 0, 1, 0, 87, 0, 1.6, 0, 93, 0, .6, 0, 96, 0, -2, 0, 99, 0, -8, 0, 100, 0, -8.9, 0, 102, 0, -11.9, 0, 105,
    0, -28.5, 0, 106, 0, -29.2, 0, 107, 0, -28.3, 0, 110, 0, -22.9, 0, 116, 0, -12.4, 0, 126, .7, 1.6, -1, 129, 1.6, 5.4, -2.4, 130, 2.3, 7.4, -2.9, 131, 3, 11, -3.5, 134, 3.9, 26.3, -5.3, 136, 3.4, 30.6, -5.7, 137, 3, 32.8, -5.4, 138,
    3.4, 36.1, -4.6, 139, 3.8, 34.4, -3.8, 140, 3.1, 30.3, -3.3 };
const float FINGER_45[] = {
    30, 45.5, 31, 44.4, 32, 41.9, 33, 35.4, 34, 27.8, 40, 27, 41, 27, 44, 26.9, 50, 26.7, 56, 24.2, 58, 20.1, 60, 14.6, 65, 11.4, 69, 12.7, 70, 13.4, 78, 8.2, 80, 6.4, 84, 2.5, 85, -.5, 89, -2.9, 93, -.2, 96, 3.9, 99, 11.9, 101, 13.8,
    102, 13.2, 103, 9.5, 104, 3.5, 106, -1.7, 107, -1.2, 109, 1.4, 126, 17.2, 128, 17.6, 129, 16.9, 134, .4, 135, -2.1, 137, -1.1, 138, 4.7, 140, 13.4 };
const float FINGER_46[] = {
    30, 43, 32, 41.2, 35, 29.8, 37, 18.3, 40, .6, 44, -3.1, 50, -3.5, 54, -3.5, 55, -2.8, 67, 5.5, 71, 4.6, 85, .3, 101, -7, 103, -7, 105, -9.5, 107, -9.4, 130, 2.3, 137, 5, 139, 9.2, 140, 10.6 };
// ring
const float FINGER_48[] = {
    30, -2.5, 22.1, 5.3, 31, -2.6, 21.8, 5.4, 32, -2.4, 21, 5.7, 33, -.8, 17.2, 6.2, 34, -.4, 10.5, 6.1, 35, -.7, 3.4, 5.4, 36, -.9, -3.6, 4.4, 38, -.8, -10.1, 2.1, 39, -.8, -13.4, .8, 40, -.8, -16.4, 0, 43, -.9, -17.6, 0, 46, -.9,
    -17.8, 0, 50, -1, -19.2, 0, 55, -1.1, -22.2, -.1, 61, -1, -20, 0, 64, -.7, -17.3, -.5, 73, .9, -6.6, -5.1, 74, .9, -5.4, -5, 79, .4, -2.5, -1.6, 83, .2, -.3, .3, 89, .2, -.1, .4, 91, .1, -1.3, .5, 97, -.7, -14.8, .1, 99, -.9, -18,
    .1, 101, -1, -19, 0, 102, -1.1, -20.7, 0, 104, -1.3, -25.2, -.1, 105, -1.4, -25.5, -.1, 107, -1.2, -22.8, 0, 112, -.7, -14.3, .1, 114, -.5, -12.3, .2, 122, -.4, -10.2, 0, 126, 0, -9.1, -.3, 128, .4, -7.3, -.6, 130, .3, -3, -1.3,
    131, .3, 1.7, -1.2, 134, 1.3, 22.2, .1, 135, 1.7, 26.7, .5, 137, 2.5, 34.8, .8, 138, 2.1, 37.3, .4, 139, 1.4, 35.4, -.3, 140, 1.8, 31.9, -.9 };
const float FINGER_49[] = {
    30, 53.1, 32, 51.4, 35, 33.2, 36, 26.2, 37, 23, 38, 23.6, 40, 26.6, 41, 26.1, 49, 27.3, 57, 31.9, 63, 28, 65, 25.2, 73, 4, 74, 2, 80, -.2, 89, 2.6, 91, 5.4, 92, 7.9, 99, 26.4, 101, 27.1, 105, 30.4, 111, 29.6, 126, 10, 128, 8.5, 131,
    11.4, 133, 21.1, 135, 33.8, 136, 41.6, 137, 45.3, 139, 42.7, 140, 40.8 };
const float FINGER_50[] = {
    30, 6.9, 32, 4.4, 33, 3.2, 34, 4.8, 35, 3.6, 37, -10.3, 42, -12.5, 50, -13.6, 55, -14.8, 67, -6.1, 70, 8.8, 73, 19.3, 75, 19.3, 82, 4.5, 90, -7.9, 92, -11.7, 96, -13.8, 99, -14.6, 106, -6.1, 108, -5.1, 118, 1.2, 126, 5.5, 133, 8.2,
    135, 16.2, 137, 26.8, 138, 29.5, 140, 31.4 };
// little
const float FINGER_52[] = {
    30, -8.8, 23.3, 10.7, 31, -8.8, 22.8, 10.8, 32, -7.9, 21.5, 11, 33, -4.6, 15.3, 11.6, 34, -3.8, 4, 10.9, 35, -4.5, -6.8, 9.2, 38, -3.4, -17.8, 1.9, 39, -2.7, -18.8, -.4, 40, -2.2, -19.6, -1.9, 43, -1.7, -19.4, -2.1, 47, -1.5, -18.7,
    -2.5, 55, -.1, -15.5, -7, 65, 1.4, -12.7, -12.2, 70, 1.8, -9.1, -12.2, 72, 1.9, -7.4, -11.8, 76, 1.6, -2.7, -8.3, 80, 1, 1, -3.5, 82, .6, 1.8, -1.5, 85, 0, -.1, .5, 86, -.3, -1.3, 1.1, 88, -.6, -1.2, 2.2, 92, -.3, 3.8, 3.7, 96, .2,
    8.8, 4, 98, .4, 10.8, 4.1, 99, .5, 11.4, 4.1, 101, .3, 9.9, 4, 102, -.2, 5.3, 3.9, 103, -1.2, -4.5, 3.5, 104, -2.5, -16.4, 3.2, 105, -3.4, -24.2, 3, 107, -3.8, -28, 3, 109, -3.9, -28.1, 3, 119, -3, -20.8, 3.1, 122, -2.8, -17.3, 3,
    126, -2.1, -12.5, 3.6, 128, -1.6, -9.4, 3.7, 131, -2.7, .1, 2.6, 132, -2.7, 6.2, 2.7, 133, -2.3, 13.1, 3.2, 136, -.7, 29.2, 6.2, 137, -.3, 31.4, 6.8, 138, -2.4, 32.3, 6.3, 139, -5.1, 30.6, 5.1, 140, -4.5, 27.5, 4.6 };
const float FINGER_53[] = {
    30, 29.3, 31, 30.2, 32, 29.8, 33, 23.4, 34, 11.7, 35, 2.6, 38, -7.8, 40, -17.8, 41, -21.3, 42, -22.8, 44, -23.2, 50, -25.2, 55, -29.6, 65, -20.1, 69, -16.9, 73, -15.1, 77, -11.2, 78, -11.2, 85, 0, 86, 5.8, 91, 20.4, 93, 17.4, 98,
    6.1, 100, 2.7, 104, 2.3, 108, 0, 110, -1.5, 122, 5.3, 128, 12.2, 129, 13.6, 131, 20.1, 136, 50.1, 138, 56.6, 139, 56.4, 140, 54.9 };
const float FINGER_54[] = {
    30, 57.4, 32, 57.4, 35, 51.5, 38, 63.8, 44, 67.8, 49, 68.4, 54, 67.9, 56, 62.3, 64, 18.4, 66, 9.6, 70, -.2, 77, .9, 83, .3, 84, .2, 90, 5.3, 100, 33.6, 101, 34.5, 106, 45.3, 108, 44.2, 125, 31, 128, 30.1, 136, 41.3, 137, 43.7, 140,
    48.5 };
struct Curve { const float* k; int n, wide; template <size_t N> Curve(const float (&t)[N], int wide) : k(t), n((int)N / (wide + 1)), wide(wide) {}
    Vec at(R sec) const { // through every row, with the slope there of the parabola through it and its neighbours
        const int w = wide + 1; const R t = std::clamp(sec * 60, (R)k[0], (R)k[(n - 1) * w]); int i = 0; while (i < n - 2 && k[(i + 1) * w] <= t) i++; const R h = (R)k[(i + 1) * w] - k[i * w], u = (t - k[i * w]) / h; R v[3] = {};
        for (int c = 0; c < wide; c++) {
            auto slope = [&](int j) { return ((R)k[(j + 1) * w + c + 1] - k[j * w + c + 1]) / ((R)k[(j + 1) * w] - k[j * w]); };
            auto inner = [&](int j) { const R p = (R)k[j * w] - k[(j - 1) * w], q = (R)k[(j + 1) * w] - k[j * w]; return (slope(j - 1) * q + slope(j) * p) / (p + q); }; auto lean = [&](int j) { return n < 3 ? slope(0) : !j ? 2 * slope(0) - inner(1) : j == n - 1 ? 2 * slope(n - 2) - inner(n - 2) : inner(j); };
            v[c] = (2 * u * u * u - 3 * u * u + 1) * k[i * w + c + 1] + (u * u * u - 2 * u * u + u) * h * lean(i) + (3 * u * u - 2 * u * u * u) * k[(i + 1) * w + c + 1] + (u * u * u - u * u) * h * lean(i + 1);
        }
        return { v[0], v[1], v[2] };
    } };
struct Turning { Curve by; Turn from; int only = -1; Turn at(R t) const { Vec v = by.at(t); if (only == 1) v = { 0, v.x, 0 }; if (only == 2) v = { 0, 0, v.x }; const R a = std::sqrt(dot(v, v)), l = 1 / std::sqrt(from.x * from.x + from.y * from.y + from.z * from.z + from.w * from.w); const Turn f{ from.x * l, from.y * l, from.z * l, from.w * l }; return a < 1e-6 ? f : f * about(v * (1 / a), a * DEG); } };
const Curve CLOCKS{ CLOCK, 1 }, SHOULDERS{ SHOULDER_AT, 3 }, HANDS{ HAND_AT, 3 }, ELBOWS{ ELBOW_OUT, 1 }, CLIPS{ CLIP_AT, 3 }; const Turning HAND_TURNED{ { HAND_TURN, 3 }, { .59, .64, -.32, -.38 } }, CLIP_TURNED{ { CLIP_TURN, 3 }, { -.03, .88, .4, .23 } };
const struct { u32 bone; Turning t; } FINGERS[] = {
    { 36, { { FINGER_36, 3 }, { -.44, .46, .28, .72 } } }, { 37, { { FINGER_37, 1 }, { 0, 0, -.22, .98 }, 2 } }, { 38, { { FINGER_38, 1 }, { 0, 0, -.02, 1 }, 2 } },
    { 40, { { FINGER_40, 3 }, { 0, -.05, -.15, .99 } } }, { 41, { { FINGER_41, 1 }, { 0, .52, 0, .86 }, 1 } }, { 42, { { FINGER_42, 1 }, { 0, .43, 0, .9 }, 1 } },
    { 44, { { FINGER_44, 3 }, { 0, .23, 0, .97 } } }, { 45, { { FINGER_45, 1 }, { 0, .45, 0, .89 }, 1 } }, { 46, { { FINGER_46, 1 }, { 0, .26, 0, .96 }, 1 } },
    { 48, { { FINGER_48, 3 }, { -.02, .2, .06, .98 } } }, { 49, { { FINGER_49, 1 }, { 0, .38, 0, .92 }, 1 } }, { 50, { { FINGER_50, 1 }, { 0, .33, 0, .95 }, 1 } },
    { 52, { { FINGER_52, 3 }, { -.02, .22, .11, .97 } } }, { 53, { { FINGER_53, 1 }, { 0, .34, 0, .94 }, 1 } }, { 54, { { FINGER_54, 1 }, { 0, .01, 0, 1 }, 1 } } };
struct Flip {
    const Reload& r;
    static Bone arm(const Pose& p, u32 bone) { Bone b = p[bone]; if (bone == WRIST) b = p[LOWER] * b; if (bone >= LOWER) b = p[UPPER] * b; return p[SHOULDER] * b; } // seen from the chest, which the gun and the shoulders hang on
    Pose at(R t) const {
        Pose p = r.at(CLOCKS.at(t).x * .001); if (t >= CLIP_FROM && t < T_UNSEEN) p[CLIP] = { CLIP_TURNED.at(t), CLIPS.at(t) * .001 };
        if (t >= FINGERS_FROM && t <= FINGERS_TO) for (const auto& f : FINGERS) p[f.bone].q = f.t.at(t); if (t <= ARM_FROM || t >= ARM_TO) return p;
        const Bone gun = p[GUN], hand = gun * Bone{ HAND_TURNED.at(t), HANDS.at(t) * .001 }; const Vec s = SHOULDERS.at(t) * .001, reach = hand.p - s, way = unit(reach); const R upper = std::sqrt(dot(p[LOWER].p, p[LOWER].p)), lower = std::sqrt(dot(p[WRIST].p, p[WRIST].p));
        const R l = std::min(std::sqrt(dot(reach, reach)), (upper + lower) * .9999), along = (upper * upper + l * l - lower * lower) / (2 * l), off = std::sqrt(std::max(0., upper * upper - along * along)), a = ELBOWS.at(t).x * DEG;
        const Vec g{ 0, 0, -1 }, down = unit(g - way * dot(g, way)), side = cross(way, down), elbow = s + way * along + (down * std::cos(a) + side * std::sin(a)) * off, wrist = s + way * l, x = unit(elbow - s), x2 = unit(wrist - elbow), z = unit(cross(x, x2)); const Turn q = from_axes(x, cross(z, x), z);
        p[UPPER] = ~p[SHOULDER] * Bone{ q, s }; p[LOWER].q = about({ 0, 0, 1 }, std::acos(std::clamp(dot(x, x2), -1., 1.))); p[WRIST].q = ~(q * p[LOWER].q) * hand.q;
        R twist = std::remainder(2 * std::atan2(p[WRIST].q.x, p[WRIST].q.w), 2 * PI); if (twist < -2.2) twist += 2 * PI; p[TWIST_1].q = about({ 1, 0, 0 }, twist / 3); p[TWIST_2].q = about({ 1, 0, 0 }, twist * 2 / 3); p[HAND_ON_GUN] = ~gun * Bone{ hand.q, wrist }; return p;
    }
};
std::vector<u8> flipped(const u8* a) { // the whole animation, turned; a: the game's
    const Reload r = read(a); const Flip flip{ r }; constexpr u32 RATE = 3000; std::vector<u32> first; for (u32 f = 0; f <= 8000; f += 50) first.push_back(f); first.push_back(8018); first.push_back(8019); for (u32 f = 8100; f <= 11200; f += 100) first.push_back(f); // pictures of 1/3000 s, so that turning it back takes only one
    const u32 n = (u32)first.size(), still_t = field(a, 0x3C); std::vector<u8> d(a, a + still_t); const Pose& still = r.own[0]; // the head and the bones' numbers as they are, then those that keep still
    { Put o{ d, d.size() * 8 }; for (u32 j : r.still_t) put_turn(o, still[j].q); } d.resize((d.size() + 3) & ~3u); const u32 still_p = (u32)d.size(); { Put o{ d, d.size() * 8 }; for (u32 j : r.still_p) put_place(o, still[j].p); } d.resize((d.size() + 3) & ~3u);
    const u32 packs = (u32)d.size(), where = packs + (4 + MOVE) * 4, info = where + n * 8, head = (info + n * 4 + 15) & ~15u; d.insert(d.end(), a + field(a, 0x50), a + field(a, 0x50) + 16); d.resize(head);
    to32(&d[packs], TURN_PACK); to32(&d[packs + 4], PLACE_PACK); for (u32 c = 0; c < MOVE; c++) to32(&d[packs + 16 + c * 4], c < TURNS ? TURN_PACK : PLACE_PACK); to32(&d[0x40], still_p - 0x40); for (u32 at : { 0x44, 0x48, 0x50 }) to32(&d[at], packs - at);
    d.insert(d.end(), a + be32(a + 0x30), a + be32(a + 0x30) + 0x60); std::vector<u32> start; // how much each bone counts: the 96 bytes after the header
    const float rate = RATE; u32 w; memcpy(&w, &rate, 4); to32(&d[8], w); to16(&d[0xC], head); to16(&d[0x10], first.back() + 1); to16(&d[0x12], n); to32(&d[0x30], head); to32(&d[0x34], where - 0x34); to32(&d[0x38], info - 0x38);
    constexpr u32 T = TURNS * 6, P = PLACES * 9, KEYED = (16 + T + P + 7) & ~7u; for (u32 s = 0; s < n; s++) {
        const u32 at = (u32)d.size(), in = s + 1 < n ? first[s + 1] - first[s] - 1 : 0; start.push_back(at); d.resize(at + KEYED); to16(&d[at], T); to16(&d[at + 2], P); to16(&d[at + 4], KEYED - 16 - T - P);
        const Pose p = flip.at(first[s] / (R)RATE); Put o{ d, (at + 16) * (size_t)8 }; for (u32 c = 0; c < TURNS; c++) put_turn(o, p[r.bone[c]].q); for (u32 c = TURNS; c < MOVE; c++) put_place(o, p[r.bone[c]].p);
        const u32 marks = (in * MOVE + 7) / 8, four = (KEYED + marks + 3) & ~3u, all = (four + 15) & ~15u; d.resize(at + all); to16(&d[at + 12], four - KEYED - marks); to16(&d[at + 14], all - four); to16(&d[info + s * 4], first[s]); to16(&d[info + s * 4 + 2], in);
    }
    for (u32 s = 0; s < n; s++) { to32(&d[where + s * 8], s + 1 < n ? start[s + 1] + KEYED - start[s] : 0); to32(&d[where + s * 8 + 4], start[s]); } // a stretch is fetched with the keys of the next
    const u8* const end = a + field(a, 0x4C); to32(&d[0x4C], (u32)d.size() - 0x4C); d.insert(d.end(), end, end + 32); return d;
}
}
#ifndef KZ_FLIP_TEST
// sub_006402B0(a playing animation, the list for the SPU) is only called through pointers. +20 the length in seconds, +44 its handle (made at the first call), +152 how far it is, 0 to 1; handle +64 the animation's data.
static float guest_float(u32 a) { const u32 v = ld32(P(a)); float f; memcpy(&f, &v, 4); return f; }
static bool is_reload(u32 e) { return !(e & 15) && e >= 0x10000 && ld32(P(e)) == 0x45413032 && ld32(P(e + 4)) == 0x406EEEE1 && ld32(P(e + 12)) == (HEAD << 16 | BONES) && hash_of(P(e), HEAD) == HASH; }
static std::atomic<bool> fresh{ true };
// kbm.cpp calls this in every tick of the player's soldier. Has a mission begun or a game been loaded? Another soldier, another game, its clock (seconds) behind where it was, or well ahead after nobody asked for a while.
// A pause is none of that: the clock stands still. The next reload is then the first one again, and turns the magazine.
void reload_flip_tick(u32 who) {
    static u32 whose, game_was; static float clock_was; static double at; const u32 game = ld32(P(0xEFCF3C)); if (game < 0x10000 || game >= 0xE0000000) return;
    const float clock = guest_float(game + 0x124); const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (who != whose || game != game_was || clock < clock_was || (now > at + 1.5 && clock > clock_was + 1.5f)) fresh = true; whose = who; game_was = game; clock_was = clock; at = now;
}
// The handle is part of the playing animation and only borrows the data: nobody frees what +64 points to. The game's own animation is always found again as the constructor (6CA800) found it: the resource's (+8) +36.
static void played(PPUContext& __restrict ctx, u8* base) {
    const u32 o = (u32)ctx.r[3]; play(ctx, base); const bool on = gfx_now(GFX_FLIP) && !net_online(); if (!on) { if (!used) return; } // (with the switch off for good nothing else happens)
    static std::atomic<u32> made{ 0 }; const u32 h = ld32(P(o + 44)); if (!h) return; const u32 e = ld32(P(h + 64)); if (!e || (e != made && !is_reload(e))) return; const u32 res = ld32(P(o + 8)), own = res ? ld32(P(res + 36)) : 0; if (!own) return;
    static std::mutex m; std::lock_guard g(m); static float last = 1e9f, most = 0; static u32 done = 0; static bool turn = false; if (fresh.exchange(false)) done = 0, last = 1e9f, most = 0;
    if (on && !made) { const auto began = std::chrono::steady_clock::now(); const std::vector<u8> d = flipped(P(own)); const u32 at = svc_alloc((u32)d.size(), 128); if (!at) return; memcpy(P(at), d.data(), d.size()); made = at; kz_log("m82: the reload with the magazine turned round is made, %zu bytes, %.1f ms", d.size(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count()); }
    const float t = guest_float(o + 152) * std::fabs(guest_float(o + 20));
    if (t < .35f && last > t + .2f) { if (most > 1.5f) done++; if (!on) done = 0; turn = on && (each || !(done & 1)); most = 0; kz_log("m82: reload, %s", turn ? "the magazine turned round" : "as it was"); } // one that was broken off does not count
    turned_now = turn; if (turn) used = true; last = t; most = std::max(most, on ? t : 0.f); if (const u32 want = turn ? made.load() : own; want && want != e) st32(P(h + 64), want);
}
// Whatever plays an animation with events asks for them: +8 its resource, whose +16 are the events; +20 how many sounds, +24 the list {.., sound, time, ..}, read anew in every frame (422DE8, which each of these calls first,
// reads the same). So their times are changed with the animation.

static constexpr u32 SOUNDS = 6; static constexpr u32 players[] = { 0x63FFC0, 0x640738, 0x640AE8, 0x640EE0, 0x641460, 0x641B50, 0x642FE0, 0x643DD0, 0x644240, 0x6448D8, 0x645088 };
static constexpr u32 as_made[SOUNDS] = { 0, 0x3EBBBBC7, 0x3F5DDDE3, 0x3F9110F5, 0x3FE66666, 0x400CCCCD }; static u32 moved[SOUNDS]; static const float SOUND_AT[SOUNDS] = { 0, .467f, .867f, 1.267f, 1.817f, 2.19f }; // out, turned, in, the knock, the bolt
static PPUFunc* player_orig[std::size(players)];
static void sounds_follow(u32 o) {
    if (!used) return; const u32 res = o ? ld32(g_mem + o + 8) : 0, ev = res ? ld32(g_mem + res + 16) : 0; if (!ev || (ev & 3) || ld32(g_mem + ev + 20) != SOUNDS) return;
    const u32 list = ld32(g_mem + ev + 24); if (!list || (list & 3)) return; const bool turn = turned_now; bool a = true, b = true;
    for (u32 i = 0; i < SOUNDS; i++) { const u32 t = ld32(g_mem + list + i * 16 + 8); a &= t == as_made[i]; b &= t == moved[i]; } if ((!a && !b) || (turn ? b : a)) return;
    for (u32 i = 0; i < SOUNDS; i++) st32(g_mem + list + i * 16 + 8, turn ? moved[i] : as_made[i]);
    static std::atomic<int> said{ 0 }; if (said++ < 4) kz_log("m82: the reload's sounds %s", turn ? "follow the turned magazine" : "are as they were");
}
template <int N> static void player(PPUContext& __restrict ctx, u8* base) { sounds_follow((u32)ctx.r[3]); player_orig[N](ctx, base); }
template <int N> static void hook_player() { PPUFunc*& f = kz_func_table[(players[N] - kz_text_begin) / 4]; if (f) { player_orig[N] = f; f = player<N>; } }
template <int... N> static void hook_players(std::integer_sequence<int, N...>) { (hook_player<N>(), ...); }
void reload_flip_load() { // once, with the engine's function table filled
    if (const char* s = getenv("KZ_RELOAD_FLIP")) each = atoi(s) == 2; PPUFunc*& f = kz_func_table[(0x6402B0 - kz_text_begin) / 4]; if (!f) return; play = f; f = played;
    memcpy(moved, SOUND_AT, sizeof moved); hook_players(std::make_integer_sequence<int, (int)std::size(players)>());
}
#endif
