#include "hzb.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "rsx_backend.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <vector>

u64 gcm_time_ns();
namespace hzb {
const bool on = [] { const char* e = getenv("KZ_HZB"); return e && *e == '1'; }();
static const bool check = [] { const char* e = getenv("KZ_HZB_CHECK"); return e && *e == '1'; }();
static const int least = [] { const char* e = getenv("KZ_HZB_MARGIN"); return e ? atoi(e) : 1; }(); // cells of 1/512 of the picture's width around each box
static const int side = [] { const char* e = getenv("KZ_HZB_CELLS"); return e ? std::clamp(atoi(e), 1, 32) : 32; }(); // so many cells across at most are looked at, else a coarser level
constexpr u32 KEEP = 16, OLDEST = 5; // the renderer has eight pictures in turn
static std::atomic<u32> newest{ 0 };
static Camera cameras[KEEP]; static Hide ready[KEEP]; struct Map { std::atomic<u32> frame{ 0 }; std::vector<float> level[5], front[5], whole[5]; int arms[4]; }; /* whole: level with the weapon as something that covers, for the check against a frame's own depth only */ static Map maps[KEEP];
struct Gone { u32 frame = 0; std::vector<std::array<float, 12>> boxes; }; static Gone gones[KEEP]; static u32 checked; static std::mutex gones_lock; // (KZ_VIEW_SHARE: several workers find something hidden at the same time)
static struct { double ms = 0; u64 frames, with, age, boxes, hidden, parts, late, late_large, looked; } tally;

// Depth as near / distance: 1 at the near plane, 0 infinitely far. level: the smallest of four of the level below, how far one can see at most. front: the largest, how near the nearest thing is, but for the player's own weapon.
// That has the first tenth of the depths to itself (up to .28 m), and arms says where it is.
// The player's own weapon kicks with every shot, sways and comes up to the eye, and what it covered then lies beside it. In a picture that is old by the time it is used (100 ms at 30 frames a second) that is a mistake to be
// seen, so there it hides nothing: where it was one can see as far as one likes. In a young one (10 ms at 237) it hides like anything else: with all behind it drawn, four times as many frames came late in a fight.
// KZ_HZB_WEAPON: 1 it always hides, 2 never, 3 in turns of two seconds (hides in the even ones)
static const int arms_way = [] { const char* e = getenv("KZ_HZB_WEAPON"); return e ? atoi(e) : 0; }(); static std::atomic<float> seen_age{ 0 }; // ms, of the picture used last
static bool arms_hide() { static bool old = false; old = seen_age.load(std::memory_order_relaxed) > (old ? 20.f : 25.f); return arms_way == 3 ? !(gcm_time_ns() / 2000000000 & 1) : arms_way ? arms_way == 1 : !old; }
static void make(Map& m, u32 frame, const float* px) {
    const bool hides = arms_hide(); const float k = cameras[frame % KEEP].inverse; for (u32 l = 0, w = FAR_W, h = FAR_H; l < 5; l++, w /= 2, h /= 2) { m.level[l].resize(w * h); m.front[l].resize(w * h); }
    float *a = m.level[0].data(), *b = m.front[0].data(); int x0 = FAR_W, x1 = -1, y0 = FAR_H, y1 = -1; for (u32 y = 0; y < FAR_H; y++) { bool any = false; for (u32 x = 0, i = y * FAR_W; x < FAR_W; x++, i++) { const float q = 1 - px[i] * k; a[i] = q > .9f && !hides ? 0 : q; b[i] = q > .9f ? 0 : q; any |= q > .9f; }
        if (any) { y0 = std::min(y0, (int)y); y1 = (int)y; for (int x = 0; x < x0; x++) if (a[y * FAR_W + x] > .9f) { x0 = x; break; } for (int x = FAR_W - 1; x > x1; x--) if (a[y * FAR_W + x] > .9f) { x1 = x; break; } } }
    m.arms[0] = x0; m.arms[1] = x1; m.arms[2] = y0; m.arms[3] = y1;
    for (u32 l = 1, w = FAR_W / 2, h = FAR_H / 2; l < 5; l++, w /= 2, h /= 2) for (u32 y = 0; y < h; y++) {
        const float *p = m.level[l - 1].data() + y * 2 * w * 2, *q = p + w * 2, *r = m.front[l - 1].data() + y * 2 * w * 2, *t = r + w * 2; float *to = m.level[l].data() + y * w, *near_to = m.front[l].data() + y * w;
        for (u32 x = 0; x < w; x++) { to[x] = std::min(std::min(p[x * 2], p[x * 2 + 1]), std::min(q[x * 2], q[x * 2 + 1])); near_to[x] = std::max(std::max(r[x * 2], r[x * 2 + 1]), std::max(t[x * 2], t[x * 2 + 1])); } }
    if (check) for (u32 l = 0, w = FAR_W, h = FAR_H; l < 5; l++, w /= 2, h /= 2) { m.whole[l].resize(w * h); float* to = m.whole[l].data(); if (!l) { for (u32 i = 0; i < w * h; i++) to[i] = 1 - px[i] * k; continue; }
        const float* p = m.whole[l - 1].data(); for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) { const float* q = p + y * 2 * w * 2 + x * 2; to[y * w + x] = std::min(std::min(q[0], q[1]), std::min(q[w * 2], q[w * 2 + 1])); } }
}
static struct { std::atomic<u32> frame{ 0 }; std::atomic<const float*> px{ nullptr }; } next_one; // from the renderer's thread to the one that makes the maps: neither the renderer nor the engine's tasks wait for that
static void publish(u32 frame, const float* px) {
    static std::thread maker([] { SetThreadDescription(GetCurrentThread(), L"depth maps"); for (u32 last = 0;;) { next_one.frame.wait(last, std::memory_order_acquire); last = next_one.frame.load(std::memory_order_acquire); const float* p = next_one.px.load(std::memory_order_relaxed); if (cameras[last % KEEP].frame != last) continue;
        Map& m = maps[last % KEEP]; m.frame.store(0, std::memory_order_relaxed); std::atomic_thread_fence(std::memory_order_release); make(m, last, p); m.frame.store(last, std::memory_order_release); newest.store(last, std::memory_order_release); } });
    static const bool off = (maker.detach(), true); (void)off; next_one.px.store(px, std::memory_order_relaxed); next_one.frame.store(frame, std::memory_order_release); next_one.frame.notify_one();
}
static const bool told = on && (rsx_depth_ready = publish, true);
static bool there(u32 frame) { return frame && maps[frame % KEEP].frame.load(std::memory_order_acquire) == frame && cameras[frame % KEEP].frame == frame; }
static float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void upright(__m128 lo, __m128 hi, float (&x)[4][3]) { alignas(16) float a[4], b[4]; _mm_store_ps(a, lo); _mm_store_ps(b, hi); for (int i = 0; i < 3; i++) for (int k = 0; k < 4; k++) x[k][i] = !k ? (a[i] + b[i]) / 2 : k == i + 1 ? (b[i] - a[i]) / 2 : 0; }
alignas(32) static const s32 FIRST[16] = { -1, -1, -1, -1, -1, -1, -1, -1 }; static __m256i first(int n) { return _mm256_loadu_si256((const __m256i*)(FIRST + 8 - n)); } // the first n of eight
static u32 open_cells(const float* g, int n, __m256 z) { // a bit for each of n <= 32 cells through which one can see as far as z or farther
    u32 bits = 0; int i = 0; for (; i + 8 <= n; i += 8) bits |= (u32)_mm256_movemask_ps(_mm256_cmp_ps(_mm256_loadu_ps(g + i), z, _CMP_LE_OQ)) << i;
    if (i < n) bits |= ((u32)_mm256_movemask_ps(_mm256_cmp_ps(_mm256_maskload_ps(g + i, first(n - i)), z, _CMP_LE_OQ)) & ((1u << (n - i)) - 1)) << i; return bits;
}
static float largest(const float* f, int n) {
    __m256 most = _mm256_setzero_ps(); int i = 0; for (; i + 8 <= n; i += 8) most = _mm256_max_ps(most, _mm256_loadu_ps(f + i)); if (i < n) most = _mm256_max_ps(most, _mm256_maskload_ps(f + i, first(n - i)));
    __m128 h = _mm_max_ps(_mm256_castps256_ps128(most), _mm256_extractf128_ps(most, 1)); h = _mm_max_ps(h, _mm_movehl_ps(h, h)); return _mm_cvtss_f32(_mm_max_ss(h, _mm_shuffle_ps(h, h, 1)));
}
bool Hide::hidden(__m128 lo, __m128 hi, int* cells) const { float x[4][3]; upright(lo, hi, x); return hidden(x, cells); }
// KZ_HZB_PIECES=n: a box is held against the picture as one rectangle, and all of it as near as its nearest corner. For a wall that runs away from the eye that is far too much on both counts. So a box that is not hidden as a whole is cut in two across
// its longest side, up to n times, and is hidden if every piece is. Most boxes that can be seen are done with after one more test: if the middle of it is not covered, no piece with the middle in it can be.
static const int pieces = [] { const char* e = getenv("KZ_HZB_PIECES"); return e ? std::clamp(atoi(e), 0, 5) : 0; }(); static std::atomic<u64> cut_asked, cut_hidden;
bool Hide::in_pieces(const float (&box)[4][3], int left) const { // the box itself is not hidden
    if (left <= 0) return false; { float m[4][3]; memcpy(m[0], box[0], 12); for (int k = 1; k < 4; k++) for (int i = 0; i < 3; i++) m[k][i] = box[k][i] * .02f; if (!hidden(m, nullptr, true)) return false; }
    int far_ = 1; float most = 0; for (int k = 1; k < 4; k++) if (const float n = dot(box[k], box[k]); n > most) most = n, far_ = k;
    for (const float side_ : { -.5f, .5f }) { float p[4][3]; memcpy(p, box, sizeof p); for (int i = 0; i < 3; i++) p[0][i] += side_ * box[far_][i], p[far_][i] *= .5f; if (!hidden(p, nullptr, true) && !in_pieces(p, left - 1)) return false; }
    return true;
}
bool Hide::behind(const float (&box)[4][3]) const { if (hidden(box)) return true; if (!pieces) return false; cut_asked.fetch_add(1, std::memory_order_relaxed); if (!in_pieces(box, pieces)) return false; cut_hidden.fetch_add(1, std::memory_order_relaxed); return true; }
bool Hide::behind(__m128 lo, __m128 hi) const { float x[4][3]; upright(lo, hi, x); return behind(x); }
bool Hide::hidden(const float (&box)[4][3], int* cells, bool piece) const {
    float m[3]; for (int i = 0; i < 3; i++) m[i] = box[0][i] - c.pos[i]; const float z = dot(m, c.f), ze = std::fabs(dot(box[1], c.f)) + std::fabs(dot(box[2], c.f)) + std::fabs(dot(box[3], c.f)); if (!(z - ze > c.nearest * 1.01f)) return false; // around or behind the eye
    const __m256 sx = _mm256_setr_ps(-1, 1, -1, 1, -1, 1, -1, 1), sy = _mm256_setr_ps(-1, -1, 1, 1, -1, -1, 1, 1), sz = _mm256_setr_ps(-1, -1, -1, -1, 1, 1, 1, 1);
    auto along = [&](const float* d) { return _mm256_add_ps(_mm256_set1_ps(dot(m, d)), _mm256_add_ps(_mm256_add_ps(_mm256_mul_ps(sx, _mm256_set1_ps(dot(box[1], d))), _mm256_mul_ps(sy, _mm256_set1_ps(dot(box[2], d)))), _mm256_mul_ps(sz, _mm256_set1_ps(dot(box[3], d))))); };
    const __m256 q = _mm256_div_ps(_mm256_set1_ps(1), along(c.f)), x = _mm256_mul_ps(along(c.r), _mm256_mul_ps(q, _mm256_set1_ps(1 / c.tx))), y = _mm256_mul_ps(along(c.u), _mm256_mul_ps(q, _mm256_set1_ps(1 / c.ty)));
    auto least_of = [](__m256 v) { __m128 h = _mm_min_ps(_mm256_castps256_ps128(v), _mm256_extractf128_ps(v, 1)); h = _mm_min_ps(h, _mm_movehl_ps(h, h)); return _mm_cvtss_f32(_mm_min_ss(h, _mm_shuffle_ps(h, h, 1))); };
    const __m256 minus = _mm256_set1_ps(-0.f); const float x0 = least_of(x), x1 = -least_of(_mm256_xor_ps(x, minus)), y0 = least_of(y), y1 = -least_of(_mm256_xor_ps(y, minus));
    if ((x0 < -1 && left) || (x1 > 1 && right) || (y0 < -1 && bottom) || (y1 > 1 && top)) return false; // where the old picture shows nothing of it
    if (x1 < -1 || x0 > 1 || y1 < -1 || y0 > 1) { const float s = ((moved + walks) / (z - ze) + 2) * 2 / FAR_W; return piece && (x1 < -1 - s || x0 > 1 + s || y1 < -1 - s || y0 > 1 + s); } // beside the picture, and the view has not turned that way: of a box that is partly in it such a piece is not to be seen
    const int l0 = (int)std::floor((std::max(x0, -1.f) + 1) / 2 * FAR_W), r0 = (int)std::floor((std::min(x1, 1.f) + 1) / 2 * FAR_W), t0 = (int)std::floor((1 - std::min(y1, 1.f)) / 2 * FAR_H), d0 = (int)std::floor((1 - std::max(y0, -1.f)) / 2 * FAR_H);
    const float nearest_of_it = c.nearest / (z - ze) * 1.002f; float before_it = 0; // how near is the nearest of what stands before it
    struct Cells { int l, r, t, d; u32 n; }; // on level n
    auto around = [&](int m) { Cells a{ std::max(l0 - m, 0), std::min(r0 + m, (int)FAR_W - 1), std::max(t0 - m, 0), std::min(d0 + m, (int)FAR_H - 1), 0 }; if (cells) *cells = (a.r - a.l + 1) * (a.d - a.t + 1);
        while (a.n < 4 && (a.r - a.l >= side || a.d - a.t >= side)) { a.n++; a.l >>= 1; a.r >>= 1; a.t >>= 1; a.d >>= 1; } return a; };
    // Is everything there nearer than the box? A coarser level is asked first, eight cells across at most: what is covered there is covered. Only below its other cells the finer one is.
    auto covered = [&](const Cells& a) {
        const __m256 z = _mm256_set1_ps(nearest_of_it); u32 k = 0; while (a.n + k < 4 && ((a.r >> k) - (a.l >> k) >= 8 || (a.d >> k) - (a.t >> k) >= 8)) k++; const u32 w = FAR_W >> a.n;
        if (!k) { for (int v = a.t; v <= a.d; v++) if (open_cells(level[a.n] + v * w + a.l, a.r - a.l + 1, z)) return false; return true; }
        const int l = a.l >> k, wide = (a.r >> k) - l + 1; for (int v = a.t >> k; v <= a.d >> k; v++) for (int at = 0; at < wide; at += 32) {
            for (u32 bits = open_cells(level[a.n + k] + v * (w >> k) + l + at, std::min(wide - at, 32), z); bits; bits &= bits - 1) {
                const int u = l + at + (int)_tzcnt_u32(bits), x0 = std::max(a.l, u << k), x1 = std::min(a.r, (u + 1 << k) - 1);
                for (int y = std::max(a.t, v << k), y1 = std::min(a.d, (v + 1 << k) - 1); y <= y1; y++) if (open_cells(level[a.n] + y * w + x0, x1 - x0 + 1, z)) return false; } }
        return true; };
    if (check) { static std::atomic<u64> asked, other; const Cells a = around(margin); bool plain = true; const u32 w = FAR_W >> a.n; for (int v = a.t; v <= a.d; v++) for (int u = a.l; u <= a.r; u++) plain &= level[a.n][v * w + u] > nearest_of_it;
        if (plain != covered(a)) other++; if (++asked % 2000000 == 0) kz_log("KZ_HZB_CHECK: %llu boxes asked cell by cell as well, %llu answers differ", (unsigned long long)asked.load(), (unsigned long long)other.load()); }
    const Cells own = around(margin); if (!covered(own)) return false;
    if (moved > 0 || walks > 0) for (int v = own.t; v <= own.d; v++) before_it = std::max(before_it, largest(front[own.n] + v * (FAR_W >> own.n) + own.l, own.r - own.l + 1));
    // The eye has moved since. What stands before the object has shifted against it by so many cells, more the nearer it is: so far around the object nothing may be open either.
    // The weapon goes with the view: what it covered lies beside it once the view has turned. It also sways.
    float shift = moved * (before_it / c.nearest - 1 / (z + ze)) + walks * before_it / c.nearest; if (turned >= 0 && r0 >= arms[0] && l0 <= arms[1] && d0 >= arms[2] && t0 <= arms[3]) shift = std::max(shift, turned + 4); if (const int more = (int)std::ceil(shift); more > 0) return covered(around(margin + more));
    return true;
}

static bool camera_of(u8* k, Camera& c) { // near, far, left, top, right, bottom: planes whose insides are positive
    float p[6][4]; for (u32 i = 0; i < 24; i++) { const u32 w = ld32(k + i * 4); memcpy(&p[i / 4][i % 4], &w, 4); } for (u32 i = 0; i < 3; i++) { const u32 w = ld32(k + 0x100 + i * 4); memcpy(&c.pos[i], &w, 4); }
    memcpy(c.f, p[0], 12); c.nearest = dot(p[0], c.pos) + p[0][3]; c.nearest = -c.nearest; const float far_ = dot(p[1], c.pos) + p[1][3]; if (!(c.nearest > .001f && c.nearest < 10 && far_ > c.nearest * 4)) return false; c.inverse = (far_ - c.nearest) / far_;
    for (int i = 2; i < 6; i++) if (std::fabs(dot(p[i], c.pos) + p[i][3]) > .05f) return false; // the sides go through the eye
    auto side = [&](const float* a, float* dir, float& tangent) { const float s = dot(a, c.f), co = std::sqrt(std::max(1 - s * s, 0.f)); for (int i = 0; i < 3; i++) dir[i] = (a[i] - s * c.f[i]) / co; tangent = s / co; return s > .02f && co > .05f; };
    float other[3], t2; if (!side(p[2], c.r, c.tx) || !side(p[5], c.u, c.ty) || !side(p[4], other, t2) || std::fabs(t2 - c.tx) > .01f || dot(other, c.r) > -.99f || !side(p[3], other, t2) || std::fabs(t2 - c.ty) > .01f || dot(other, c.u) > -.99f || std::fabs(dot(c.r, c.u)) > .01f) return false;
    c.frame = ld32(k + 0x118); return c.frame != 0;
}
static void set(Hide& h, u32 from) { h.from = from; h.moved = h.walks = 0; h.turned = -1; h.c = cameras[from % KEEP]; const Map& m = maps[from % KEEP]; for (u32 l = 0; l < 5; l++) { h.level[l] = m.level[l].data(); h.front[l] = m.front[l].data(); } h.arms = m.arms; }
static void look_back() { // what was left out of a frame, held against that frame's own depth
    const u32 last = newest.load(std::memory_order_acquire); if (last > checked + 6) checked = last - 6;
    while (checked < last) { const u32 f = ++checked; Gone& g = gones[f % KEEP]; if (g.frame != f || !there(f)) continue; Hide h; set(h, f); for (u32 l = 0; l < 5; l++) h.level[l] = maps[f % KEEP].whole[l].data(); for (auto& b : g.boxes) { int cells = 0; float x[4][3]; memcpy(x, b.data(), sizeof x); if (!h.hidden(x, &cells) && cells && !h.in_pieces(x, pieces)) { tally.late++; tally.late_large += cells > 160; } } tally.looked++; }
}
// What stands in front may have moved since the older picture as well: a door, a vehicle. How far, nobody says; so everything is taken to move at this speed (m/s), and around an object as much more has to be covered as that is in the
// picture's age, seen from where the nearest thing in front stands. What is behind a door is drawn before the door is out of the way. Only something that vanishes from one frame to the next still hides for the age of the picture.
static const float moving = [] { const char* e = getenv("KZ_HZB_MOVING"); return e ? (float)atof(e) : 5.f; }(); // KZ_HZB_MOVING=0: only the camera's way counts, as before; below 0: in turns of two seconds, 0 in the even ones
void view(u8* k) {
    if (ld32(k + 0xF4) != 0x100 || ld32(k + 0xE0) || ld32(k + 0xC0) != 6) return; Camera c; if (!camera_of(k, c)) { static u32 n; if (n++ < 5) kz_log("KZ_HZB: a view that is no camera, frame %u", ld32(k + 0x118)); return; }
    const u32 n = c.frame; Camera& mine = cameras[n % KEEP]; mine.frame = 0; c.at = gcm_time_ns(); mine = c; Hide& h = ready[n % KEEP]; h.frame = 0; tally.frames++; if (check) { std::lock_guard lock(gones_lock); gones[n % KEEP].frame = n; gones[n % KEEP].boxes.clear(); look_back(); }
    u32 from = newest.load(std::memory_order_acquire); if (from >= n) from = n - 1; while (from && n - from <= OLDEST && !there(from)) from--; if (!from || n - from > OLDEST) return;
    const Camera& o = cameras[from % KEEP]; float moved[3]; for (int i = 0; i < 3; i++) moved[i] = c.pos[i] - o.pos[i]; const float way = std::sqrt(dot(moved, moved)); if (way > 2 || dot(c.f, o.f) < .7f || std::fabs(c.tx / o.tx - 1) > .3f) return; // another camera
    set(h, from); h.margin = least; h.moved = way < .0005f ? 0 : way * FAR_W / (2 * o.tx); const double age = std::min((double)(c.at - o.at) / 1e9, .25); const float walking = moving >= 0 ? moving : gcm_time_ns() / 2000000000 & 1 ? -moving : 0; h.walks = walking * (float)age * FAR_W / (2 * o.tx); seen_age.store((float)age * 1e3f, std::memory_order_relaxed); tally.ms += age * 1e3;
    float x0 = 9, x1 = -9, y0 = 9, y1 = -9; for (int i = 0; i < 4; i++) { float d[3]; for (int q = 0; q < 3; q++) d[q] = c.f[q] + (i & 1 ? 1 : -1) * c.tx * c.r[q] + (i & 2 ? 1 : -1) * c.ty * c.u[q]; const float z = dot(d, o.f), x = dot(d, o.r) / (z * o.tx), y = dot(d, o.u) / (z * o.ty); if (z < .05f) return; x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    h.turned = std::max(std::max(std::fabs(x0 + 1), std::fabs(x1 - 1)) * FAR_W, std::max(std::fabs(y0 + 1), std::fabs(y1 - 1)) * FAR_H) / 2;
    constexpr float HALF = 2.f / FAR_W; h.left = x0 < -1 - HALF; h.right = x1 > 1 + HALF; h.bottom = y0 < -1 - HALF; h.top = y1 > 1 + HALF; h.frame = n; tally.with++; tally.age += n - from;
    if (tally.frames % (check ? 300 : 2000) == 0) { const double w = (double)std::max<u64>(tally.with, 1); kz_log("KZ_HZB: %llu frames, %llu with an older picture, %.2f frames, %.1f ms old; each: %.0f objects in view, %.0f of them hidden and %.0f parts of others; held against their own frame (%llu): %.2f could be seen, %.2f of them large; in pieces: %.0f asked, %.0f hidden", (unsigned long long)tally.frames, (unsigned long long)tally.with, tally.age / w, tally.ms / w, tally.boxes / w, tally.hidden / w, tally.parts / w, (unsigned long long)tally.looked, tally.late / (double)std::max<u64>(tally.looked, 1), tally.late_large / (double)std::max<u64>(tally.looked, 1), cut_asked.load() / w, cut_hidden.load() / w); }
}
const Hide* find(u32 frame) { const Hide& h = ready[frame % KEEP]; return on && h.frame == frame ? &h : nullptr; }
void gone(const Hide& h, const float (&box)[4][3]) { if (!check) return; std::lock_guard lock(gones_lock); Gone& g = gones[h.frame % KEEP]; if (g.frame == h.frame) memcpy(g.boxes.emplace_back().data(), box, sizeof box); }
void gone(const Hide& h, __m128 lo, __m128 hi) { if (!check) return; float x[4][3]; upright(lo, hi, x); gone(h, x); }
void tested(u32 boxes, u32 hidden, u32 parts) { tally.boxes += boxes; tally.hidden += hidden; tally.parts += parts; }
}
