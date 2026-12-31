// Lists of commands for the card, natively: what the engine's three programs that write them have in common, the geometry pass (elf08, geometry.cpp), the forward pass (elf07, forward.cpp) and the shadow maps (elf06, shadows.cpp). Each of
// the three holds the same writer: blocks and gates, what the card has been told and need not be told again, programs with their constants, streams of vertices, light, matrices. The commands are written where the card reads them and
// are the same to the last bit, also where the programs put empty ones: they wrote in pieces of 16 KB, each filled up to 16 bytes, so the pieces are the same here.
//
// All numbers are big-endian, offsets hexadecimal.
// A record (F0), one object: +0 its matrix, +40 a second one, +80 and +90 its box, +A0 the point that it is sorted by, +B4 bits 7 to 3 how far it is faded in (1F: all there, F: not at all), bit 0 light probes; +B7 bit 1 the camera's
//   own things (weapon, hands): other matrices, first in order; +B8 bits 1, 0 which point the probes are asked for; +C0 a bit for each kind of drawing that it takes part in (kinds 2 to 17); +C4 what is drawn: kind of figure, two
//   streams of vertices, indices, first and last, what is added to each index; +E0 its mesh; +EC the card's question whether it is to be seen (-1: none).
// A mesh (90): +C bits 31 to 29 how many programs, +10 a table with 30 for each: +0 how the card is set (set_as), +4 which colours are written, +10 a float for the light map; +14 how far from here the programs are, 1C each:
//   {vertex program, fragment program, constants, sizes, -, -> where the parameters go, -, -, kind, size of that / 10}.
// A program: +0 its name, +A how many attributes, +C how many parameters, +10 the attributes {which of the stream, which of the card}, +12 the parameters, C each: +6 how many registers, +8 the first of them, +A a list of them; +16
//   the code. The code of a vertex program: +0 how many instructions, +2 where it stands in the card, +4, +8, +C what goes in and out, +12 the instructions, +14 how many of them jump and +10 which, +16 how many constants, +18 where they go.
//   Of a fragment program: +0 size, +4, +6, +8 how it is set, +10 the instructions, +18 for each constant where it is used: how many times, then the instruction. A constant is written into the instructions.
// Constants: size, then {how many words << 16 | which parameter (8000: of the fragment program), the words} or {0 << 16 | unit + 1, a texture in 8 words}.
// Where the parameters go: +10 to a table for the matrices, +14 to one for light and fog: for each the parameter that takes it, or 0.
// Light and fog, 160: +0 to +C0 numbers that a program may ask for, +80 the fog's colour, +D0 the picture's edges, +E0, +E8 its range of depth, the first of each for the camera's own things; +F0 a texture, the light on the object; +110 the
//   same for objects without; +130 the light map; +150 which range of depth is set.
// Where the commands go: halves.cpp. A block of 256 KB is filled from both ends: commands from the front, fragment programs and the probes' jobs from the back.
#pragma once
#include "halves.h"
#include "native.h"
#include "probes.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <thread>

namespace lists {
using native::Job;
constexpr u32 PARAMS = 0xB00, RECORD = 0xF0, PIECE = 0x3FFC, NONE = ~0u, LIGHT = 0x340, PROBE = 0x290, LISTS = 0x8000;
inline u32 w(const u8* p) { return ld32((u8*)p); }
inline u32 h(const u8* p) { return ld16((u8*)p); }
inline float f32(const u8* p) { const u32 v = w(p); float f; memcpy(&f, &v, 4); return f; }
inline __m128i turned(__m128i v) { return _mm_shuffle_epi8(v, _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12)); }
inline __m128 vec(const u8* p) { return native::Call::quad(p); }
struct Matrix { __m128 r[4]; };
inline Matrix matrix(const u8* p) { return { { vec(p), vec(p + 16), vec(p + 32), vec(p + 48) } }; }
// a row of b after the other through a, in the program's order: x, y, z, w
inline Matrix times(const Matrix& a, const Matrix& b) {
    const __m256 a0 = _mm256_broadcast_ps(&a.r[0]), a1 = _mm256_broadcast_ps(&a.r[1]), a2 = _mm256_broadcast_ps(&a.r[2]), a3 = _mm256_broadcast_ps(&a.r[3]); Matrix m;
    for (u32 k = 0; k < 4; k += 2) {
        const __m256 v = _mm256_set_m128(b.r[k + 1], b.r[k]);
        const __m256 o = _mm256_fmadd_ps(a3, _mm256_permute_ps(v, 0xFF), _mm256_fmadd_ps(a2, _mm256_permute_ps(v, 0xAA), _mm256_fmadd_ps(a1, _mm256_permute_ps(v, 0x55), _mm256_mul_ps(a0, _mm256_permute_ps(v, 0)))));
        _mm_store_ps((float*)&m.r[k], _mm256_castps256_ps128(o)); _mm_store_ps((float*)&m.r[k + 1], _mm256_extractf128_ps(o, 1));
    }
    return m;
}
inline void to_memory(u8* p, const Matrix& m) { for (u32 k = 0; k < 4; k++) native::Call::store(p + k * 16, _mm_add_ps(m.r[k], _mm_setzero_ps())); } // (no -0 on the SPU)

// Four numbers and what came before, mixed: the program knows a fragment program with its constants by the sum of this.
inline __m128i mixed(__m128i a, __m128i b) {
    const __m128i golden = _mm_set1_epi32((int)0x9E3779B9); __m128i c, x = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(a, golden), b), _mm_srli_epi32(b, 13)), y = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(golden, b), x), _mm_slli_epi32(x, 8));
    c = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(b, x), y), _mm_srli_epi32(y, 13)); x = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(x, y), c), _mm_srli_epi32(c, 12)); y = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(y, c), x), _mm_slli_epi32(x, 16));
    c = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(c, x), y), _mm_srli_epi32(y, 5)); x = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(x, y), c), _mm_srli_epi32(c, 3)); y = _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(y, c), x), _mm_slli_epi32(x, 10));
    return _mm_xor_si128(_mm_sub_epi32(_mm_sub_epi32(c, x), y), _mm_srli_epi32(y, 15));
}
struct Program { const u8 *p = nullptr, *code = nullptr; void is(const u8* at) { p = at; code = at + h(at + 0x16); } u32 name() const { return w(p); } const u8* parameter(u32 n) const { return p + h(p + 0x12) + ((int)(n & 0x3FFF) - 1) * 12; } };
struct Tables { u32 blend /* 18 for each: on, four factors, how they are joined */, stipple, sides, side, on, test, figure; }; // in the image of each program, at its own places: all that a run needs of it (AddJob: from the first of them to figure + 0x40, so that an index past the end of one finds the same as in the program)

struct Work { // what is too large for the stack; one for each worker
    alignas(64) u8 first[PIECE + 0x80]; alignas(64) u32 lists[LISTS]; alignas(64) u8 parts[2][0x8000], small[4][0x8000]; // lists: each program's own
    // the constants of the fragment program at hand that are not as in its code: `of` == now. sums: of the last programs, and with which constants
    struct Constant { __m128i v; u32 of; }; alignas(64) Constant constant[0x2000]; u32 now = 0; u16 changed[0x2000]; u32 changes = 0, run = 0; struct Sum { u32 run = 0, ea, n, sum; u16 which[12]; __m128i v[12]; } sums[64];
};
Work& work();
bool recorded(const SpuThread& t); // its transfers are written down: the program's own are wanted
struct Rounding { const u32 was = _mm_getcsr(); Rounding() { _mm_setcsr(kz::kSpuMxcsr); } ~Rounding() { _mm_setcsr(was); } };

struct Told { // what the card has been told
    alignas(32) u8 texture[16][32] = {}; alignas(32) u32 fragment_name[32], fragment_sum[32], fragment_ea[32]; u32 fragment_last = 0, fragment_now = 0; // the last fragment programs, each with its constants
    u32 address[16] = {}, format[16] = {}, used = 0; struct { u32 name = 0, place = 0; } vertex[12]; u32 vertex_used = 0, vertex_now = 0;
    u32 blend = 0, cull = 1, depth = 3, alpha = 7; u16 colours = 0xF; u8 blend_all = 0, dither = 0, reference = 0, depth_write = 1, stencil = 0;
    void no_fragments() { memset(fragment_name, 0xFF, sizeof fragment_name); memset(fragment_sum, 0xFF, sizeof fragment_sum); memset(fragment_ea, 0, sizeof fragment_ea); fragment_now = 0; }
    Told() { no_fragments(); }
};
struct List : Told {
    Job& j; SpuThread& t; Work& k; const Tables& tables;
    alignas(64) u8 P[PARAMS]; // the parameters: ours, as some change on the way
    // where the commands go
    u32 blocks, size, table, base, base_card, label, count_label, frame, semaphore, gate, back, end, mark, low, high, report, report_odd, vram, vram_size, map;
    u8 *from, *at, *limit; u32 ea; bool aside; // the piece being written, its address; aside: not there yet
    u32 pending = 0;                         // 1: a fragment program lies in this block that no command names yet; more: the mark that has to be reached before what the card has kept is let go
    List(Job& j, Work& k, const Tables& tables) : j(j), t(j.t), k(k), tables(tables) { k.run++; }
    void where(const u8* d) { // the description
        blocks = w(d); size = w(d + 4); table = w(d + 8); base = w(d + 0xC); base_card = w(d + 0x10); semaphore = w(d + 0x14); label = w(d + 0x18); frame = w(d + 0x1C); count_label = w(d + 0x24); gate = w(d + 0x30); back = w(d + 0x34);
        report_odd = w(d + 0x3C) & 1; ea = w(d + 0x44); end = w(d + 0x48); mark = w(d + 0x4C); low = w(d + 0x50); high = w(d + 0x54); report = w(d + 0x60); vram = w(d + 0x78); vram_size = w(d + 0x7C); map = w(d + 0x80); piece();
    }

    bool kept(u32 ea, u32 n) const { return t.before >= before::READS && before::any(ea, n); }
    // The small things are looked at once, all of each at a moment, as the program did, for the game may be changing them. While the particles of the next update are being worked out, the state before it is what the lists show
    // (before.h): what is there is taken first, then what is kept is put over it.
    const u8* see(u32 ea, u32 n, u8* to) const { memcpy(to, g_mem + ea, n); if (kept(ea, n)) before::show_kept(to, ea, n); return to; }
    // Programs: nobody writes into them, so they are read where they lie (unless a line of them is kept all the same)
    const u8* see_large(u32 ea, u32 n, u8* to) const { return kept(ea, n) ? see(ea, n, to) : g_mem + ea; }
    void add_kept(u32 ea, const u8* now, const u8* was, u32 n) { if (t.before >= before::READS && ea - before::LOW < before::END - before::LOW && before::active.load(std::memory_order_relaxed)) before::add_kept(ea, now, was, n); }
    void wrote(u32 ea, u32 n) { j.wrote(ea, n); add_kept(ea, g_mem + ea, nullptr, n); }
    template <class F> u32 change(u32 ea, F f) { // a word that others change, too; what it was
        u8 was[4], now[4]; line_update(ea & ~127u, [&](u8* l) { u8* p = l + (ea & 127); memcpy(was, p, 4); st32(now, f(ld32(p))); memcpy(p, now, 4); return true; }); add_kept(ea, now, was, 4); return ld32(was);
    }
    u32 count(u32 ea, int by) { return change(ea, [by](u32 v) { return v + by; }); }

    // ---- where the commands go
    u32 offset(u32 a, bool& local) const { local = a - vram < vram_size; if (local) return a - vram; if (a - base < blocks * size) return base_card + (a - base); return (u32)h(g_mem + map + (a >> 20) * 2) << 20 | (a & 0xFFFFF); }
    u32 offset(u32 a) const { bool l; return offset(a, l); }
    void put(u32 v) { st32(at, v); at += 4; }
    template <class... V> void put(u32 a, u32 b, V... v) { put(a); put(b, v...); }
    void number(float v) { u32 b; memcpy(&b, &v, 4); put(b == 0x80000000 ? 0 : b); }
    void put16(const u8* p) { _mm_storeu_si128((__m128i*)at, _mm_loadu_si128((const __m128i*)p)); at += 16; }
    void fits(u32 bytes) { if (at + bytes > limit) [[unlikely]] next(false); }
    void piece() { // the next one. The first of a block shares a line with the block's gate, whose count others change: it goes there in one go
        aside = !((ea ^ gate) & ~127u); from = at = aside ? k.first + (ea & 15) : g_mem + ea; limit = from + PIECE;
    }
    void send() { while ((at - from) & 15) put(0); if (const u32 n = (u32)(at - from)) { if (aside) memcpy(g_mem + ea, from, n); wrote(ea, n); ea += n; } piece(); }
    void next(bool other_block) { if (other_block || ea + ((u32)(at - from) + 15 & ~15u) + 0x4000 > end) block(); else send(); }
    void open(u32 g) { if (count(g + 4, -1) != 1) return; alignas(64) u8 l[128]; Job::look(g + 8, l); const u32 v = ld32(l + (g + 8 & 127)); change(g, [v](u32) { return v; }); } // the last one that writes behind a gate opens it
    u32 claim(u32 m) { // a free block, as the program finds it; there may be none for a while
        line_update(count_label & ~127u, [&](u8* l) { const u32 v = ld32(l + (count_label & 127)); if (!v) return false; st32(l + (count_label & 127), v - 1); return true; });
        for (u32 round = 0;; round++) {
            alignas(64) u8 l[128]; Job::look(label, l); const u32 card = ld32(l + (label & 127)), f = card >> 28;
            for (u32 i = 0; i < blocks; i++) {
                if (!(i & 31)) { Job::look(table + i * 4, l); if ((table & 127) != 0) for (u32 q = 0; q < 32 && i + q < blocks; q++) memcpy(l + q * 4, g_mem + table + (i + q) * 4, 4); }
                const u32 e = ld32(l + (i & 31) * 4), g = e >> 28, lately = f + (g > f ? 16 : 0); if (!(g == lately ? e <= card : g + 10 >= lately)) continue;
                const u32 a = table + i * 4; if (line_update(a & ~127u, [&](u8* q) { if (ld32(q + (a & 127)) != e) return false; st32(q + (a & 127), (frame & 0xF0000000) | m); return true; })) return base + i * size;
            }
            for (int i = 0; i < 64; i++) _mm_pause(); if (round > 100) std::this_thread::yield();
        }
    }
    void block() { // on to another block: the last command jumps there. (What waits belongs to this one's gate.) It begins with a gate, {a jump to itself, how many still write, the jump that replaces it, 0}, and then the gate before it opens
        hand_over(); const u32 done = mark; mark = low > mark + 1 ? low : std::min(mark + 1, high); const u32 b = claim(mark), before = gate; limit += 4;
        put(0x20000000 | offset(b)); gate = b; send(); ea = b; end = b + size; piece(); // (this one's commands may still lie aside: gate is the new one from here on, so that the next piece does)
        if (high > done) { if (!pending) forget(done); else pending = std::max(pending, done); }
        gate = ea + (u32)(at - from); put(0x20000000 | offset(gate)); put(1u, 0x20000000 | offset(gate + 12)); send(); if (before) open(before);
    }
    void forget(u32 m) { // the card is through with the block of this mark: its label says so from here on, and nothing that it had kept counts any more
        memset(texture, 0, sizeof texture); no_fragments(); memset(address, 0, sizeof address); stamped(m);
    }
    void stamped(u32 m) { // only the first of that
        fits(8); put(0x41800, asked(0x401) | 1u << 24); fits(8); put(0x41D6C, semaphore << 4); fits(8); put(0x41D74, m | (frame & 0xF0000000));
        fits(8); put(0x41FD8, 1); fits(8); put(0x41FD8, 2); fits(8); put(0x41714, 0); fits(8); put(0x41710, 0);
    }
    u32 asked(u32 n) const { return ((report_odd * 0x403 + n) << 4) + report; } // where the card puts the answer to its n-th question: by turns of two frames
    u32 room(u32 n, u32 align) { // at the end of the block. (Not in one that has no place for a piece of commands any more)
        const u32 m = ~(align - 1); u32 a = (end - n) & m; if (ea + 0x4000 > a) { next(true); a = (end - n) & m; } end = a; pending = std::max((int)pending, 1); return a;
    }

    // ---- constants
    void constants(const Program& f, u32 which, const u8* v, u32 n) { // of a vertex program
        u32 reg = h(f.parameter(which) + 8); fits((n & ~7u) + n * 16 + 8); for (; n >= 8; n -= 8, reg += 8, v += 128) { put(0x841EFC, reg); memcpy(at, v, 128); at += 128; }
        if (n) { put((n * 16 + 4) << 16 | 0x1EFC, reg); for (u32 i = 0; i < n; i++) put16(v + i * 16); }
    }
    void constant_matrix(const Program& v, u32 n, const Matrix& m) { fits(0x48); put(0x441EFC, h(v.parameter(n) + 8)); to_memory(at, m); at += 64; }
    // of the fragment program: put down, and written into its code if that is needed
    void changes(const Program& f, u32 n, const u8* v, u32 rows) {
        const u8* list = f.p + h(f.parameter(n) + 10);
        for (u32 i = 0; i < rows; i++, v += 16) { const u32 c = h(list + i * 2); if (c == 0xFFFF || !h(f.code + w(f.code + 0x18 + c * 4))) continue; auto& q = k.constant[c & 0x1FFF]; q.v = _mm_loadu_si128((const __m128i*)v); if (q.of != k.now) { q.of = k.now; k.changed[k.changes++] = (u16)c; } }
    }
    void changes(const Program& f, u32 n, const Matrix& m) { alignas(16) u8 b[64]; to_memory(b, m); changes(f, n, b, 4); }

    // ---- how the card is set
    u32 own(u32 at_) const { return ls32(t, at_); }
    void set8(u32 reg, u32 v) { fits(8); put(0x40000 | reg, v & 255); }
    void blended(u32 b) { auto q = [&](u32 i) { return own(tables.blend + b * 24 + i * 4); }; fits(16); put(0x40310, q(0) & 1, 0x4036C, q(0) & 14); fits(12); put(0x80314, q(3) << 16 | q(1), q(4) << 16 | q(2)); fits(8); put(0x40320, q(5) << 16 | q(5)); }
    void coloured(u32 c) { fits(16); put(0x40324, (c & 1) << 24 | (c & 2) << 15 | (c & 4) << 6 | (c & 8) >> 3, 0x40370, c & 0xFFF0); }
    void culled(u32 c) { set8(0x183C, t.ls[tables.sides + c]); fits(8); put(0x41830, 0x404); fits(8); put(0x41834, own(tables.side + c * 4)); }
    void tested(u32 d) { set8(0xA74, t.ls[tables.on + d]); fits(8); put(0x40A6C, own(tables.test + d * 4)); }
    void alphas(u32 a, u32 r) { set8(0x304, t.ls[tables.on + a]); fits(12); put(0x80308, own(tables.test + a * 4), r); }
    void coverage(u32 a, u32 b) { fits(8); put(0x41D78, a | b << 4); }
    void target(u32 v) { fits(8); put(0x40220, v > 1 ? v | 0x10 : v); }
    void textured(u32 n, const u8* q) { // unit n - 1
        const u32 u = (n & 0x3FFF) - 1; const __m256i v = _mm256_loadu_si256((const __m256i*)q); if (u < 16) { if (_mm256_movemask_epi8(_mm256_cmpeq_epi32(v, _mm256_load_si256((const __m256i*)texture[u]))) == -1) return; _mm256_store_si256((__m256i*)texture[u], v); }
        fits(0x28); put((u * 32 + 0x1A00) | 0x1C0000); _mm256_storeu_si256((__m256i*)at, v); at += 28; put((u * 4 + 0x1840) | 0x40000); memcpy(at, q + 28, 4); at += 4;
    }
    void viewport(u32 x, u32 y, u32 wide, u32 high_, float n, float m) {
        const float hw = (float)wide * 0.5f, hh = (float)high_ * 0.5f; u32 down; memcpy(&down, &hh, 4); fits(0x3C); put(0x80A00, wide << 16 | x, high_ << 16 | y, 0x80394); number(n); number(m);
        put(0x200A20); number(hw + (float)x); number(hh + (float)y); number((n + m) * 0.5f); put(0); number(hw); put(down ^ 0x80000000); number((m - n) * 0.5f); put(0);
    }
    void scissor(u32 x, u32 y, u32 wide, u32 high_) { fits(12); put(0x808C0, wide << 16 | x, high_ << 16 | y); }
    void begin();                   // what each program tells the card before anything else
    void surfaces(const u8* q);     // where the card draws to (54)
    void set_as(const u8* s);
    void stippled(u32 fade);        // fading in or out: only some of the pixels, until set8(0x147C, 0)

    // ---- one object
    struct Choice { const u8 *program, *setting; u32 ea; alignas(16) u8 mesh[0x90], settings[0x30]; }; bool choose(const u8* r, u32 what, Choice& c); // what its mesh has for this kind of drawing. false: nothing
    void draw(const u8* r, const Choice& c, u8* light, const u8* lamps = nullptr);
    void vertex_program(const Program& v), fragment_program(const Program& f, u32 ea_), fragment_used(const Program& f, u32 ea);
    void streams(const Program& v, const u8* r), stream(const Program& v, u32 ea), primitives(const u8* r), attributes_off(u32 which), in_order(u32 what, u32 first, u32 n), by_index(u32 what, u32 o, u32 how, u32 first, u32 n), ranges(u32 first, u32 n); void figure(const Program& v, const u8* r) { streams(v, r); primitives(r); } // r: from +C4 of the record
    void lit(const u8* r, const Program& v, const Program& f, const u8* to, float map_, u8* light), lamp(const Program& v, const Program& f, const u8* q, const u8* lamp), placed(const u8* r, const Program& v, const Program& f, const u8* to);
    const u32 at_once = line_others ? 1 : 8; u32 waiting[8], waiting_n = 0; // jobs for the light probes. (A tape is played look by look)
    probes::Here here; bool here_used = false; // or their work done here (KZ_PROBES_NATIVE=2)
    void start_task(const char* program, u32 function, u32 sp, u32 taskset, u32 elf, u32 a, u32 b, u32 c, u32 d) const; // with the program's own function, which is in the local store. a to d: the arguments of the task
    void probes(const u8* r, u8* taken), hand_over();
    void drawn() { if (pending > 1) forget(pending); pending = 0; } // an object is done
    void ahead(u32 ea, u32 kind, u32 how) const;
    void jump(u32 to) { put(0x20000000 | offset(to)); }
    void close() { hand_over(); if (here_used) count(w(P + PROBE + 0x78), -1); if (back) { limit += 4; jump(back); } send(); if (gate) open(gate); }
};
}
