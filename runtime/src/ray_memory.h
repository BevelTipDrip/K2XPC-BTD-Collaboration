// What the particles' rays have hit lately. A particle that lies on the ground casts the same short ray down in every frame, at 160 fps five times as often as at the 30 the game was
// made for. So a hit is kept for a while as a small piece of a plane, and a ray that starts within 5 mm of the one that found it, and meets that plane within 5 mm of the same point, gets its
// answer from there. Only hits are answered; "nothing there" is not, because a ray says nothing about the space beside it. In spurs.cpp: KZ_RAY_MEMORY.
#pragma once
#include <algorithm>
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

    // Particles in the air. Each casts a ray from where it is to where it will be, lowered by its radius (1 to 2 cm): its next ray starts that much above the end of this one. So the ray of the frame
    // before gives the radius and with it the way of the particle, and one long ray along that way answers for the short ones of the next frames, as long as the particle keeps within 1 cm of it.
    struct Way { float a[3], u[3], len, drop; }; // from a along u for len; drop: the radius
private:
    static constexpr float WIDE = .04f, ASIDE = .01f; static constexpr uint32_t WAY_BUCKETS = 8192, WAY_WAYS = 6, END_WAYS = 6;
    struct Free { Way w; uint64_t until; }; struct End { float b[3]; uint64_t at; };
    struct alignas(64) WayBucket { std::atomic<bool> taken{ false }; Free e[WAY_WAYS]; }; struct alignas(64) EndBucket { std::atomic<bool> taken{ false }; uint8_t next = 0; End e[END_WAYS]; };
    template <class B> struct Lock { B& b; Lock(B& b) : b(b) { while (b.taken.exchange(true, std::memory_order_acquire)) _mm_pause(); } ~Lock() { b.taken.store(false, std::memory_order_release); } };
    std::unique_ptr<WayBucket[]> ways{ new WayBucket[WAY_BUCKETS]() }; std::unique_ptr<EndBucket[]> ends{ new EndBucket[WAY_BUCKETS]() };
    static uint32_t place(const int* c) { return ((uint32_t)c[0] * 73856093u ^ (uint32_t)c[1] * 19349663u ^ (uint32_t)c[2] * 83492791u) % WAY_BUCKETS; }
    template <class F> static void around(const float* p, F f) { // the buckets of the eight cells next to p, each once
        int c[3], o[3]; for (int i = 0; i < 3; i++) { const float q = p[i] / WIDE, g = std::floor(q); c[i] = (int)g; o[i] = q - g > .5f ? 1 : -1; }
        for (int k = 0; k < 8; k++) { const int d[3] = { c[0] + (k & 1 ? o[0] : 0), c[1] + (k & 2 ? o[1] : 0), c[2] + (k & 4 ? o[2] : 0) }; if (f(place(d))) return; } }
    static bool on(const Way& w, const float* p, float down) { // is p (raised by down) within 1 cm of the way
        const float d[3] = { p[0] - w.a[0], p[1] - w.a[1], p[2] + down - w.a[2] }; float s = dot(d, w.u); if (s > w.len + 1e-4f) return false; s = (std::max)(s, 0.f);
        const float e[3] = { d[0] - s * w.u[0], d[1] - s * w.u[1], d[2] - s * w.u[2] }; return dot(e, e) < ASIDE * ASIDE; }
public:
    bool free_way(const uint8_t* ray, uint64_t now) { // has a long ray found nothing here
        float a[3], b[3]; if (!vec(ray, a) || !vec(ray + 16, b)) return false; bool yes = false;
        around(a, [&](uint32_t k) { WayBucket& u = ways[k]; Lock l(u); for (const Free& f : u.e) if (f.until > now && on(f.w, a, 0) && on(f.w, b, f.w.drop)) { yes = true; break; } return yes; });
        return yes;
    }
    bool foresee(const uint8_t* ray, uint64_t now, uint64_t ahead, uint8_t* longer, Way& w) { // the long ray to cast instead of this one, if the ray before it is known
        float a[3], b[3]; if (!vec(ray, a) || !vec(ray + 16, b)) return false; float best = .004f; uint64_t took = 0;
        around(a, [&](uint32_t k) { EndBucket& u = ends[k]; Lock l(u); for (const End& e : u.e) { const uint64_t d = now - e.at; if (e.at >= now || d < 1000000 || d > 25000000) continue;
            const float z = a[2] - e.b[2], x = (std::max)(std::fabs(a[0] - e.b[0]), std::fabs(a[1] - e.b[1])); if (z > .003f && z < .03f && x < best) { best = x; w.drop = z; took = d; } } return false; });
        if (!took) return false;
        const float v[3] = { b[0] - a[0], b[1] - a[1], b[2] + w.drop - a[2] }, step = std::sqrt(dot(v, v)); if (step < .001f) return false; // it lies, or nearly
        thread_local uint32_t seed = (uint32_t)(uintptr_t)&seed | 1; seed = seed * 1664525 + 1013904223;
        const float times = (std::min)((float)ahead / took * (600 + (seed >> 8) % 800) / 1000, 16.f); if (times < 1.5f) return false;
        w.len = (std::min)(step * times, 1.5f); if (w.len < step * 1.5f) return false; memcpy(longer, ray, 64);
        for (int i = 0; i < 3; i++) { w.a[i] = a[i]; w.u[i] = v[i] / step; const float e = a[i] + w.u[i] * w.len - (i == 2 ? w.drop : 0); uint32_t q; memcpy(&q, &e, 4); q = _byteswap_ulong(q); memcpy(longer + 16 + i * 4, &q, 4); }
        return true;
    }
    static float step(const uint8_t* ray, const Way& w) { float b[3]; if (!vec(ray + 16, b)) return 1e6f; const float d[3] = { b[0] - w.a[0], b[1] - w.a[1], b[2] + w.drop - w.a[2] }; return dot(d, w.u); }
    void found_free(const Way& w, uint64_t now, uint64_t ahead) { // nothing there for w.len
        const Free f{ w, now + ahead * 14 / 10 }; uint32_t was = ~0u;
        for (float s = 0; s <= w.len + WIDE / 2; s += WIDE / 2) { const float t = (std::min)(s, w.len); const int c[3] = { (int)std::floor((w.a[0] + w.u[0] * t) / WIDE), (int)std::floor((w.a[1] + w.u[1] * t) / WIDE), (int)std::floor((w.a[2] + w.u[2] * t) / WIDE) };
            const uint32_t k = place(c); if (k == was) continue; was = k; WayBucket& u = ways[k]; Lock l(u); Free* to = &u.e[0]; for (Free& e : u.e) if (e.until < to->until) to = &e; *to = f; }
    }
    void ended(const uint8_t* ray, uint64_t now) { // where a ray that hit nothing ended
        End e; if (!vec(ray + 16, e.b)) return; e.at = now; const int c[3] = { (int)std::floor(e.b[0] / WIDE), (int)std::floor(e.b[1] / WIDE), (int)std::floor(e.b[2] / WIDE) };
        EndBucket& u = ends[place(c)]; Lock l(u); u.e[u.next++ % END_WAYS] = e; }
};
