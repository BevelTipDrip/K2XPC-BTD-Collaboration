// What the particles' rays have hit lately. A particle that lies on the ground casts the same short ray down in every frame, at 160 fps five times as often as at the 30 the game was
// made for. So a hit is kept for a while as a small piece of a plane, and a ray that starts within 5 mm of the one that found it, and meets that plane within 5 mm of the same point, gets its
// answer from there. Only hits are answered; "nothing there" is not, because a ray says nothing about the space beside it. In spurs.cpp: KZ_RAY_MEMORY.
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <immintrin.h>

class RayMemory {
    static constexpr float CELL = .01f, ACROSS = .005f; static constexpr uint32_t BUCKETS = 4096, WAYS = 4;
    struct Entry { uint64_t from, until; float a[3], x[3], n[3]; uint8_t result[80]; }; // a: where the ray began, x: the point it hit, n: the normal there
    struct alignas(64) Bucket { std::atomic<bool> taken{ false }; Entry e[WAYS]; };
    struct Hold { Bucket& b; Hold(Bucket& b) : b(b) { while (b.taken.exchange(true, std::memory_order_acquire)) _mm_pause(); } ~Hold() { b.taken.store(false, std::memory_order_release); } };
    std::unique_ptr<Bucket[]> table{ new Bucket[BUCKETS]() };
    static float number(const uint8_t* p) { uint32_t w; memcpy(&w, p, 4); w = _byteswap_ulong(w); float f; memcpy(&f, &w, 4); return f; }
    static bool vec(const uint8_t* p, float* v) { for (int i = 0; i < 3; i++) { v[i] = number(p + i * 4); if (!(std::fabs(v[i]) < 1e6f)) return false; } return true; }
    Bucket& at(int x, int y, int z) { return table[((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u) % BUCKETS]; }
    static float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
public:
    // ray: 64 bytes as in the game's memory (start, end); result: 80 bytes, as the ray program would write them (normal, +16 how far along the ray)
    bool ask(const uint8_t* ray, uint64_t now, uint8_t* result) {
        float a[3], b[3]; if (!vec(ray, a) || !vec(ray + 16, b)) return false;
        int c[3], o[3]; for (int i = 0; i < 3; i++) { const float q = a[i] / CELL, f = std::floor(q); c[i] = (int)f; o[i] = q - f > .5f ? 1 : -1; }
        Entry best; float near_ = ACROSS;
        for (int k = 0; k < 8; k++) { Bucket& u = at(c[0] + (k & 1 ? o[0] : 0), c[1] + (k & 2 ? o[1] : 0), c[2] + (k & 4 ? o[2] : 0)); Hold h(u);
            for (const Entry& e : u.e) { if (e.until <= now) continue; float d = 0; for (int i = 0; i < 3; i++) d = (std::max)(d, std::fabs(e.a[i] - a[i])); if (d < near_) { near_ = d; best = e; } } }
        if (near_ >= ACROSS) return false;
        float p[3], q[3]; for (int i = 0; i < 3; i++) { p[i] = a[i] - best.x[i]; q[i] = b[i] - best.x[i]; }
        const float over = dot(best.n, p), under = dot(best.n, q); if (!(over > 0) || !(under <= 0)) return false; // it does not go through
        const float f = over / (over - under); for (int i = 0; i < 3; i++) if (!(std::fabs(p[i] + (q[i] - p[i]) * f) < ACROSS)) return false;
        memcpy(result, best.result, 80); uint32_t w; memcpy(&w, &f, 4); w = _byteswap_ulong(w); memcpy(result + 16, &w, 4); return true;
    }
    void tell(const uint8_t* ray, const uint8_t* result, uint64_t now, uint64_t age) {
        Entry n; float b[3]; const float f = number(result + 16); if (!vec(ray, n.a) || !vec(ray + 16, b) || !vec(result, n.n) || !(f >= 0 && f <= 1) || std::fabs(dot(n.n, n.n) - 1) > .01f) return;
        for (int i = 0; i < 3; i++) n.x[i] = n.a[i] + (b[i] - n.a[i]) * f;
        thread_local uint32_t seed = (uint32_t)(uintptr_t)&seed | 1; seed = seed * 1664525 + 1013904223; // 0.6 to 1.4 of the age, so that what was learned in one frame is not asked again in one frame
        n.from = now; n.until = now + age * (600 + (seed >> 8) % 800) / 1000; memcpy(n.result, result, 80);
        Bucket& u = at((int)std::floor(n.a[0] / CELL), (int)std::floor(n.a[1] / CELL), (int)std::floor(n.a[2] / CELL)); Hold h(u); Entry* to = &u.e[0];
        for (Entry& e : u.e) {
            if (e.until > now && std::fabs(e.a[0] - n.a[0]) < ACROSS * .3f && std::fabs(e.a[1] - n.a[1]) < ACROSS * .3f && std::fabs(e.a[2] - n.a[2]) < ACROSS * .3f) { to = &e; break; }
            if (e.until < to->until) to = &e; }
        *to = n;
    }
};
