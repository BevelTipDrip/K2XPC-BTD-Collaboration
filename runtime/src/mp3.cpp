// The MP3 decoder of the game's music and speech (elf21, "Snd.MP3.Stereo"), a whole job done natively (native.h): KZ_MP3_NATIVE=1. One frame of MPEG-1 layer III a job, 1152 samples of one or two channels (ISO 11172-3). Music in 5.1
// goes on from its two channels to mp3_surround.cpp.
//
// It is the ordinary way: header, side information, codes (Huffman), x ^ 4/3 times the step of the band, middle and side, short blocks put in order, alias reduction, 32 bands of 18 lines back to 18 steps (36 or three times 12 values,
// windowed, half of them kept for the next time), 32 bands to 32 samples (a cosine transform and a window of 512). Eight at once: bands for the first transform, moments for the second.
//
// The arithmetic is the console's: single precision cut off, in the program's order; where the program adds in double precision (the last step of a transform, the middle and side, the window of one channel) rounded to the nearest. So the
// samples, and what goes on into the next frame, are the same to the last bit.
//
// Buffer 1 of the job: 0 new bytes of the stream; 2000 settings: 0 .. 24 become the job's answer (as floats), 1C 2: with bytes for the surround half, 24 channels to come (1, 6), 28 where the new bytes begin, 2C how many, 58 where the samples
// go, 5C where this buffer lies in memory, from 2000 on (B110 bytes); 2400 (HEAP) the decoder. In it: 257C what the frame is; 25B8 (RING) the stream's bytes, 2000 of them at 8CF4: size, .., bits in it, where to write, bits read, where to
// read (bits), header +2C; 264C (DEC): numbers of the code reader; +10C the halves kept, 900 a channel; +1310 the window's place and its 512 numbers a channel; +2378 the ring of the main data (800 bytes at 84E4), +23A4 the side information,
// +257C scale factors; +288C .. 5E8C lines and steps: only within a job; 8CF0 .. and ACF4 the stream: samples to leave out, its length, .., .., made so far, done. Out: samples; for the surround half its bytes behind them.
#include "mp3.h"
using namespace mp3; using kz::kSpuLsSize;

namespace {
using V = __m128; using D4 = __m256d;
constexpr u32 LINES = 576, STEPS = 18, BANDS = 32, SETTINGS = 0x2000, HEAP = 0x400, STATE = 0xB110, INFO = HEAP + 0x257C, RING = HEAP + 0x25B8, DEC = HEAP + 0x264C, MAIN = DEC + 0x2378, SIDE = DEC + 0x23A4, STREAM = HEAP + 0xACF4; // (from the settings on)
constexpr u32 SCALES = 98, PART = 27, GRAIN = 58; // numbers: scale factors of a channel; side information of a granule; of a channel
// The compiler does not know that the rounding is another one from here on: what is worked out before goes into memory before, and comes from there after
void nearest() { __asm__ volatile("" ::: "memory"); _mm_setcsr(kz::kSpuDpMxcsr); __asm__ volatile("" ::: "memory"); }
void cut() { __asm__ volatile("" ::: "memory"); _mm_setcsr(kz::kSpuMxcsr); __asm__ volatile("" ::: "memory"); }

// ---- what does not change from job to job, made once from the program's tables (44100 Hz)
struct Known {
    alignas(64) float window[512], block[4][36], power43[256], step[128]; u32 wide[23 + 14], * const narrow = wide + 23, more[22], sizes[2][16]; double turn[4]; u16 first[34], codes[9000]; u8 extra[34]; u32 used = 0; float ms;                       // ms: how long a frame is
    static constexpr u16 LINK = 0x8000, NONE = 0xFFFF;
    // The trees of codes: the program takes four bits at a time; here eight, then four. An entry: how long the code is, and its value (8 bits); or where the next four go
    void fill(const u8* all, const u8* node, u32 at, u32 bits, u32 deep) {
        for (u32 k = 0; k < 16; k++) {
            const u32 e = word(node + k * 4), room = 1u << (bits - 4); if (e & ~255u) { for (u32 i = 0; i < room; i++) codes[at + k * room + i] = (u16)((e >> 8 & 31) << 8 | (e & 255)); continue; }
            const u8* const next = all + (e & 255) * 64; if (!e || deep > 6) continue; if (bits > 4) { fill(all, next, at + k * room, bits - 4, deep + 1); continue; } if (used + 16 > std::size(codes)) return; const u32 to = used; used += 16; codes[at + k] = (u16)(LINK | to); fill(all, next, to, 4, deep + 1);
        }
    }
    explicit Known(const u8* ls) {
        float one = 1.f; __asm__("" : "+x"(one)); const auto numbers = [&](u32* to, u32 at, u32 n) { for (u32 i = 0; i < n; i++) to[i] = word(ls + at + i * 4); }; ms = _mm256_cvtss_f32(over(all(one * 1152000.f), all(one * 44100.f))); numbers(wide, 0x1C2BC, 37); numbers(more, 0x1C940, 22); numbers(sizes[0], 0x1C9A0, 32);
        for (u32 i = 0; i < 512; i++) window[i] = i % 64 == 16 ? 0.f : num(ls + 0x1CEC0 + i * 4); for (u32 i = 0; i < 144; i++) block[i / 36][i % 36] = num(ls + 0x1C680 + i * 4); // (16: the program puts a 0 into its samples for the time)
        power43[0] = 0; for (u32 i = 1; i < 256; i++) power43[i] = power(one * (float)i, bits(0x3FAAAAAA)); for (u32 i = 0; i < 128; i++) step[i] = power(one * 2.f, fused((float)i, -.25f * one, 15.f)); for (u32 i = 0; i < 4; i++) turn[i] = std::bit_cast<double>((u64)word(ls + 0x1C640 + i * 16) << 32 | word(ls + 0x1C644 + i * 16));
        memset(codes, 0, sizeof codes); for (u32 t = 0; t < 34; t++) { const u32 root = word(ls + 0x168A4 + t * 8); extra[t] = (u8)word(ls + 0x168A0 + t * 8); first[t] = NONE; if (!root) continue; for (u32 q = 0; q < t; q++) if (word(ls + 0x168A4 + q * 8) == root) first[t] = first[q]; if (first[t] == NONE) { first[t] = (u16)used; used += 256; fill(ls + root, ls + root, first[t], 8, 0); } }
    }
};

// ---- bits, the first one highest
struct Bits { const u8* p; u32 at; u64 look() const { u64 v; memcpy(&v, p + (at >> 3), 8); return __builtin_bswap64(v) << (at & 7); } u32 read(u32 n) { const u32 v = n ? (u32)(look() >> (64 - n)) : 0; at += n; return v; } };
struct Reader { u32 value, sign, extra, added; };                                                   // what the program's reader keeps from the last code: goes into the state
__forceinline u32 code(const Known& k, u32 first, u64& v, u32& len) { u32 e = k.codes[first + (v >> 56)]; for (u32 at = 52; e & Known::LINK; at -= 4) e = k.codes[(e & 0x7FFF) + (v >> at & 15)]; len = e >> 8; v <<= len; return e & 255; }

// The side information of a granule, as it lies in the state
enum : u32 { LEN, BIG, GAIN, SIZES, SWITCHED, KIND, MIXED, TABLE, LESS = 10, FIRST = 13, SECOND, MORE, COARSE, SMALL, LAST = 19, ONE_, WIDE, NARROW, EACH, BANDS_ = 26 };
struct Work {
    alignas(64) float x[LINES + 16], line[2][LINES + 16], sum[2][LINES + 16], kept[2][STEPS][BANDS], step[2][2 * STEPS][BANDS], v[2][2 * STEPS * BANDS + 512], half[4][18][8], turned_[4][18][8], out[LINES * 4 + 16]; alignas(64) double wave[4][3][6][2][4]; u8 frame[1600], main[4400]; u32 side[2 + 2 * GRAIN], scale[2][SCALES + 6];
    u32* part(u32 c, u32 g) { return side + 2 + c * GRAIN + 4 + g * PART; }
};

// Codes of a granule to numbers ^ 4/3 with their signs. False: damaged. (A second region that ends after the last band: the program looks on into the table of short blocks, which lies behind that of the long ones)
bool numbers(Work& w, const Known& k, Bits& b, u32* q, Reader& r, bool brief) {
    const u32 start = b.at, end = start + q[LEN], big = q[BIG] * 2, ends[3] = { std::min(big, brief ? 3 * k.narrow[(q[FIRST] + 1) / 3] : k.wide[q[FIRST] + 1]), std::min(big, brief ? LINES : k.wide[q[FIRST] + q[SECOND] + 2]), big }; float* const x = w.x; u32 i = 0;
    for (u32 z = 0; z < 3; z++) {
        const u32 t = q[TABLE + z], first = k.first[t], more = k.extra[t]; if (first == Known::NONE) { for (; i < ends[z]; i++) x[i] = 0; continue; } r.extra = more;
        for (; i < ends[z]; i += 2) {
            u64 v = b.look(); u32 len; const u32 e = code(k, first, v, len); r.value = e; u32 n[2] = { e >> 4, e & 15 };
            for (u32 h = 0; h < 2; h++) {
                float f; if (more && n[h] == 15) { r.added = (u32)(v >> (64 - more)); v <<= more; len += more; const u32 m = 15 + r.added; f = m < 256 ? k.power43[m] : power((float)m, bits(0x3FAAAAAA)); } else f = k.power43[n[h]];
                const u32 is = n[h] != 0, sign = (u32)(v >> 63) & is; v <<= is; len += is; if (is) r.sign = sign; x[i + h] = bits(std::bit_cast<u32>(f) | sign << 31);
            }
            b.at += len;
        }
        if (b.at > end) return false; // (the program goes on, and makes noise)
    }
    if (b.at > end) return false; const u32 first = k.first[32 + q[SMALL]]; // fours of 0 and 1
    while (i <= LINES - 4 && b.at < end) { u64 v = b.look(); u32 len; const u32 e = code(k, first, v, len); r.value = e; for (u32 h = 0; h < 4; h++) { const u32 is = e >> (3 - h) & 1, sign = (u32)(v >> 63) & is; v <<= is; len += is; if (is) r.sign = sign; x[i + h] = bits(is ? 0x3F800000 | sign << 31 : 0); } b.at += len; i += 4; }
    if (b.at > end) i -= 4; b.at = end; int last = (int)i - 1; while (last > 0 && x[last] == 0) last--; q[LAST] = (u32)(last + 1); for (u32 n = q[LAST]; n < LINES + 16; n++) x[n] = 0; return true;
}
// .. times the step of their band
void steps(Work& w, const Known& k, u32* q, const u32* scale, float* to, bool brief) {
    const u32 last = q[LAST], by = 2 * q[COARSE] + 2; const auto band = [&](u32 from, u32 end, u32 n) { const W s = all(n < 128 ? k.step[n] : 0.f); for (u32 i = from; i < end; i += 8) _mm256_storeu_ps(to + i, zero(_mm256_mul_ps(_mm256_loadu_ps(w.x + i), s))); }; u32 done; // (what goes over the end of a band is written again)
    if (!brief) {
        q[ONE_] = 1; u32 n = 0; if (last > k.wide[0]) for (n = 1; n < 22 && last > k.wide[n]; n++) {} q[WIDE] = n; for (u32 b = 0; b < n; b++) band(k.wide[b], k.wide[b + 1], by * (scale[b] + q[MORE] * k.more[b]) - q[GAIN] + 210); done = k.wide[n];
    } else {
        q[ONE_] = 0; u32 n = 0; while (n < 13 && last > 3 * k.narrow[n]) n++; q[NARROW] = q[EACH] = q[EACH + 1] = q[EACH + 2] = n; for (u32 c = 0; c < 3; c++) for (u32 b = n; b--;) { const u32 wide = k.narrow[b + 1] - k.narrow[b], at = 3 * k.narrow[b] + c * wide; bool any = false; for (u32 i = 0; i < wide; i++) any |= w.x[at + i] != 0; if (any) { q[EACH + c] = b + 1; break; } }
        for (u32 b = 0; b < n; b++) { const u32 wide = k.narrow[b + 1] - k.narrow[b]; for (u32 c = 0; c < 3; c++) band(3 * k.narrow[b] + c * wide, 3 * k.narrow[b] + (c + 1) * wide, by * scale[23 + c * 13 + b] + q[LESS + c] * 8 - q[GAIN] + 210); } done = 3 * k.narrow[n];
    }
    for (u32 i = std::min(done, last); i < LINES + 16; i++) to[i] = 0;
}
void apart(Work& w, u32 n) { // middle and side to left and right
    for (u32 i = 0; i < n; i += 8) { const W a = _mm256_load_ps(w.line[0] + i), b = _mm256_load_ps(w.line[1] + i); _mm256_store_ps(w.sum[0] + i, _mm256_add_ps(a, b)); _mm256_store_ps(w.sum[1] + i, _mm256_sub_ps(a, b)); } nearest(); const D4 half = _mm256_set1_pd(std::bit_cast<double>(0x3FE6A09E667F3BCDull));
    for (u32 c = 0; c < 2; c++) { u32 i = 0; for (; i + 4 <= n; i += 4) _mm_store_ps(w.line[c] + i, _mm256_cvtpd_ps(_mm256_mul_pd(_mm256_cvtps_pd(_mm_load_ps(w.sum[c] + i)), half))); if (i < n) { alignas(16) float t[4]; _mm_store_ps(t, _mm256_cvtpd_ps(_mm256_mul_pd(_mm256_cvtps_pd(_mm_load_ps(w.sum[c] + i)), half))); for (u32 q = 0; i + q < n; q++) w.line[c][i + q] = t[q]; } } cut();
}
void alias(float* x, u32 n) { // eight lines on each side of the border between two bands
    const W cs = _mm256_setr_ps(0.857492924f, 0.881741941f, 0.949628592f, 0.983314574f, 0.99551779f, 0.999160528f, 0.999899149f, 0.999993145f), ca = _mm256_setr_ps(-0.51449573f, -0.471731961f, -0.31337744f, -0.181913197f, -0.0945741907f, -0.0409655795f, -0.0141985677f, -0.00369997462f);
    for (u32 b = 1; b <= n; b++) { float* const m = x + b * STEPS; const W h = _mm256_loadu_ps(m), l = back(m - 8); _mm256_storeu_ps(m, _mm256_fmadd_ps(h, cs, _mm256_mul_ps(l, ca))); back(m - 8, _mm256_fmsub_ps(l, cs, _mm256_mul_ps(h, ca))); }
}

// ---- lines to steps in time: 18 lines of each of the 32 bands, eight bands at once
__forceinline void nine(const W* a, float (*o)[8]) { // of every other one. The last sums are left for later, as they are rounded another way
    const auto c = [](float v) { return all(v); }; const auto put = [&](u32 i, W v) { _mm256_store_ps(o[i], v); }; const W a0 = a[0], a1 = a[2], a2 = a[4], a3 = a[6], a4 = a[8], a5 = a[10], a6 = a[12], a7 = a[14], a8 = a[16], h = c(.5f), s3 = c(0.866025388f);
    put(0, _mm256_add_ps(_mm256_sub_ps(_mm256_add_ps(_mm256_sub_ps(a0, a2), a4), a6), a8)); put(1, _mm256_fmadd_ps(_mm256_sub_ps(_mm256_sub_ps(a2, a4), a8), h, _mm256_sub_ps(a0, a6))); put(2, _mm256_mul_ps(_mm256_sub_ps(_mm256_sub_ps(a1, a5), a7), s3)); const W a63 = _mm256_mul_ps(a6, h), a33 = _mm256_mul_ps(a3, s3);
    put(3, _mm256_add_ps(_mm256_fmadd_ps(a4, c(0.766044438f), a63), _mm256_fmadd_ps(a8, c(0.173648164f), _mm256_fmadd_ps(a2, c(0.939692616f), a0)))); put(4, _mm256_add_ps(_mm256_fmadd_ps(a1, c(0.98480773f), a33), _mm256_fmadd_ps(a5, c(0.642787576f), _mm256_mul_ps(a7, c(0.342020124f)))));
    put(5, _mm256_add_ps(_mm256_fnmadd_ps(a4, c(0.939692616f), _mm256_fnmadd_ps(a2, c(0.173648164f), a0)), _mm256_fmadd_ps(a6, h, _mm256_mul_ps(a8, c(0.766044438f))))); put(6, _mm256_fmadd_ps(a7, c(0.98480773f), _mm256_fnmadd_ps(a5, c(0.342020124f), _mm256_fmsub_ps(a1, c(0.642787576f), a33))));
    put(7, _mm256_fnmadd_ps(a8, c(0.939692616f), _mm256_add_ps(_mm256_fnmadd_ps(a2, c(0.766044438f), a0), _mm256_fmadd_ps(a4, c(0.173648164f), a63)))); put(8, _mm256_fnmadd_ps(a7, c(0.642787576f), _mm256_fmadd_ps(a5, c(0.98480773f), _mm256_fmsub_ps(a1, c(0.342020124f), a33))));
}
void in_time(Work& w, const Known& k, float* x, float (*kept)[BANDS], float (*to)[BANDS], u32 kind, u32 bands) {
    const u32 groups = (bands + 7) / 8; for (u32 i = bands * STEPS; i < groups * 8 * STEPS; i++) x[i] = 0; const W odd = _mm256_castsi256_ps(_mm256_setr_epi32(0, INT32_MIN, 0, INT32_MIN, 0, INT32_MIN, 0, INT32_MIN)); const auto out = [&](u32 i, u32 at, W v) { _mm256_store_ps(to[i] + at, i & 1 ? _mm256_xor_ps(v, odd) : v); }; // (every other band stands on its head. Above `bands` the program looks at nothing, also where something stands: middle and side of a long and a short block)
    alignas(32) W r[4][18]; for (u32 g = 0; g < groups; g++) for (u32 h = 0; h < 3; h++) { W t[8]; const u32 at = h == 2 ? 10 : h * 8; for (u32 b = 0; b < 8; b++) t[b] = _mm256_loadu_ps(x + (g * 8 + b) * STEPS + at); turned(t); for (u32 i = h == 2 ? 6 : 0; i < 8; i++) r[g][at + i] = t[i]; }
    if (kind != 2) {
        for (u32 g = 0; g < groups; g++) { W* const a = r[g]; const W last = a[17]; for (u32 i = 17; i--;) a[i] = _mm256_sub_ps(a[i], a[i + 1]); a[17] = last; for (u32 i = 15; i < 17; i -= 2) a[i] = _mm256_sub_ps(a[i], a[i + 2]); a[0] = _mm256_mul_ps(a[0], all(.5f)); a[1] = _mm256_mul_ps(a[1], all(.5f)); nine(a, w.half[g]); nine(a + 1, w.half[g] + 9); }
        nearest(); for (u32 g = 0; g < groups; g++) for (u32 h = 0; h < 18; h += 9) { const auto a = [&](u32 i) { return _mm256_load_ps(w.half[g][h + i]); }; float (*const o)[8] = w.turned_[g] + h; const auto two = [&](u32 p, u32 m, W s, W t) { _mm256_store_ps(o[p], _mm256_add_ps(s, t)); _mm256_store_ps(o[m], _mm256_sub_ps(s, t)); }; _mm256_store_ps(o[4], a(0)); two(1, 7, a(1), a(2)); two(0, 8, a(3), a(4)); two(2, 6, a(5), a(6)); two(3, 5, a(7), a(8)); } cut();
        static const float by[9] = { 1.99238932f, 1.93185163f, 1.81261551f, 1.638304f, 1.41421354f, 1.14715278f, 0.84523648f, 0.517638087f, 0.174311474f }; const float* const win = k.block[kind];
        for (u32 g = 0; g < groups; g++) for (u32 n = 0; n < 9; n++) {
            const W p = _mm256_load_ps(w.turned_[g][n]), q = _mm256_mul_ps(_mm256_load_ps(w.turned_[g][9 + n]), all(by[n])), d = _mm256_sub_ps(p, q), s = _mm256_add_ps(p, q); const u32 i = 8 - n, z = 9 + n, at = g * 8; float* const a = kept[i] + at, * const b = kept[z] + at;
            out(i, at, _mm256_fmadd_ps(d, all(win[i]), _mm256_load_ps(a))); out(z, at, _mm256_fmadd_ps(d, all(win[z]), _mm256_load_ps(b))); _mm256_store_ps(a, _mm256_mul_ps(s, all(win[18 + i]))); _mm256_store_ps(b, _mm256_mul_ps(s, all(win[18 + z])));
        }
    } else { // three short ones, six lines each, one after the other. In double precision
        for (u32 g = 0; g < groups; g++) for (u32 i = 0; i < 18; i++) _mm256_store_ps(w.half[g][i], r[g][i]); nearest(); const D4 K0 = _mm256_set1_pd(k.turn[0]), K1 = _mm256_set1_pd(k.turn[1]), K2 = _mm256_set1_pd(k.turn[2]), K3 = _mm256_set1_pd(k.turn[3]), m2 = _mm256_set1_pd(-2.0);
        for (u32 g = 0; g < groups; g++) for (u32 c = 0; c < 3; c++) for (u32 h = 0; h < 2; h++) {
            const auto b = [&](u32 n) { return _mm256_cvtps_pd(_mm_load_ps(w.half[g][c + n * 3] + h * 4)); }; const auto sub = [](D4 a, D4 b) { return _mm256_sub_pd(a, b); }; const auto add = [](D4 a, D4 b) { return _mm256_add_pd(a, b); }; const auto mul = [](D4 a, D4 b) { return _mm256_mul_pd(a, b); };
            const D4 t1 = b(5), t2 = sub(b(4), t1), t4 = sub(b(3), t2), t6 = sub(b(2), t4), t7 = sub(t4, t1), t8 = sub(b(1), t6), t9 = mul(t7, K0), t10 = mul(t6, K0), t11 = sub(t8, t7), t12 = sub(b(0), t8), t13 = add(t1, t11), t14 = add(t2, t12), t15 = add(t12, mul(t2, m2)), t16 = add(t10, t14), t17 = mul(add(t11, mul(t1, m2)), K1), t18 = sub(t14, t10), t19 = mul(add(t9, t13), K2), t20 = mul(sub(t13, t9), K3);
            float* const o = w.turned_[g][c * 6]; const auto put = [&](u32 n, D4 v) { _mm_store_ps(o + n * 8 + h * 4, _mm256_cvtpd_ps(v)); }; put(0, sub(t18, t20)); put(1, sub(t15, t17)); put(2, sub(t16, t19)); put(3, add(t18, t20)); put(4, add(t15, t17)); put(5, add(t16, t19)); // for samples 0 5, 1 4, 2 3, 6 11, 7 10, 8 9
        }
        cut(); static const u8 from[12] = { 0, 1, 2, 2, 1, 0, 3, 4, 5, 5, 4, 3 }; const float* const win = k.block[2];
        for (u32 g = 0; g < groups; g++) { W t[36]; for (W& v : t) v = _mm256_setzero_ps(); for (u32 c = 0; c < 3; c++) for (u32 i = 0; i < 12; i++) { W& v = t[6 + c * 6 + i]; v = _mm256_fmadd_ps(_mm256_load_ps(w.turned_[g][c * 6 + from[i]]), all(win[i]), v); } for (u32 i = 0; i < 18; i++) { float* const a = kept[i] + g * 8; out(i, g * 8, _mm256_add_ps(t[i], _mm256_load_ps(a))); _mm256_store_ps(a, t[18 + i]); } }
    }
    for (u32 g = groups; g < 4; g++) for (u32 i = 0; i < 18; i++) { out(i, g * 8, _mm256_load_ps(kept[i] + g * 8)); _mm256_store_ps(kept[i] + g * 8, _mm256_setzero_ps()); }
}

// ---- 32 bands to 32 samples: a cosine transform (eight moments at once), then what the last 16 of them made, by a window
template <u32 N> constexpr float COS[N / 2] = {}; template <> constexpr float COS<2>[1] = { 0.707106769f }; template <> constexpr float COS<4>[2] = { 0.541196048f, 1.3065629f }; template <> constexpr float COS<8>[4] = { 0.509795547f, 0.601344883f, 0.899976194f, 2.56291533f };
template <> constexpr float COS<16>[8] = { 0.502419233f, 0.522498608f, 0.566944003f, 0.646821737f, 0.788154602f, 1.06067765f, 1.72244704f, 5.10114861f }; template <> constexpr float COS<32>[16] = { 0.500602961f, 0.505470932f, 0.515447259f, 0.531042576f, 0.553103864f, 0.582934916f, 0.622504115f, 0.674808323f, 0.744536221f, 0.839349627f, 0.972568214f, 1.16943991f, 1.4841646f, 2.05778098f, 3.40760827f, 10.1900072f };
template <u32 N> __forceinline void cosines(W* x) {
    if constexpr (N > 1) { W a[N / 2], b[N / 2]; for (u32 i = 0; i < N / 2; i++) { a[i] = _mm256_add_ps(x[i], x[N - 1 - i]); b[i] = _mm256_mul_ps(_mm256_sub_ps(x[i], x[N - 1 - i]), all(COS<N>[i])); } cosines<N / 2>(a); cosines<N / 2>(b); for (u32 i = 0; i < N / 2; i++) { x[i * 2] = a[i]; x[i * 2 + 1] = i + 1 < N / 2 ? _mm256_add_ps(b[i], b[i + 1]) : b[i]; } }
}
void moments(Work& w, u32 channels) {
    for (u32 g = 0; g < (channels * 36 + 7) / 8; g++) {
        const auto which = [&](u32 k) { return g < 8 && g / 4 < channels ? std::pair{ g / 4, g % 4 * 8 + k } : std::pair{ (k >> 2) % channels, 32 + (k & 3) }; }; alignas(32) W x[32]; // (what is left of both channels goes together)
        for (u32 b = 0; b < 32; b += 8) { for (u32 k = 0; k < 8; k++) { const auto [c, t] = which(k); x[b + k] = _mm256_load_ps(w.step[c][t] + b); } turned(x + b); } cosines<32>(x);
        for (u32 b = 0; b < 32; b += 8) { W r[8]; for (u32 i = 0; i < 8; i++) { const u32 n = b + i; r[i] = zero(x[n && n < 16 ? 16 - n : n]); } turned(r); for (u32 k = 0; k < 8; k++) { const auto [c, t] = which(k); _mm256_store_ps(w.v[c] + (35 - t) * BANDS + b, r[k]); } }
    }
}
W head(W v, float f) { return _mm256_blend_ps(v, _mm256_castps128_ps256(_mm_load_ss(&f)), 1); }
void ends(float* o, u32 by, W a0, W a1, W b0, W b1) { // the second half stands the other way round
    const I way = _mm256_setr_epi32(0, 7, 6, 5, 4, 3, 2, 1); const W l = _mm256_permutevar8x32_ps(b0, way), h = _mm256_permutevar8x32_ps(b1, way); _mm256_storeu_ps(o, a0); _mm256_storeu_ps(o + 8 * by, a1); _mm256_storeu_ps(o + 16 * by, _mm256_blend_ps(h, l, 1)); _mm256_storeu_ps(o + 24 * by, _mm256_blend_ps(l, h, 1));
}
void samples_two(Work& w, const Known& k) {
    const W less = all(bits(0x38000000));
    for (u32 t = 0; t < 36; t++) {
        W s[2][4]; for (auto& c : s) for (W& v : c) v = _mm256_setzero_ps(); const float* m = k.window; const float* p[2] = { w.v[0] + (35 - t) * BANDS + 16, w.v[1] + (35 - t) * BANDS + 16 };
        for (u32 i = 0; i < 8; i++, m += 64) for (u32 c = 0; c < 2; c++) { const float* const a = p[c] + i * 64, * const b = a + 16; W* const v = s[c]; const W a0 = _mm256_loadu_ps(a), a1 = _mm256_loadu_ps(a + 8), b0 = _mm256_loadu_ps(b), b1 = _mm256_loadu_ps(b + 8);
            v[0] = _mm256_fmadd_ps(a0, _mm256_load_ps(m), v[0]); v[1] = _mm256_fmadd_ps(a1, _mm256_load_ps(m + 8), v[1]); v[2] = _mm256_fmadd_ps(a0, _mm256_load_ps(m + 16), v[2]); v[3] = _mm256_fmadd_ps(a1, _mm256_load_ps(m + 24), v[3]); v[0] = _mm256_fmadd_ps(head(b0, b[16]), _mm256_load_ps(m + 32), v[0]); v[1] = _mm256_fmadd_ps(b1, _mm256_load_ps(m + 40), v[1]); v[2] = _mm256_fmadd_ps(b0, _mm256_load_ps(m + 48), v[2]); v[3] = _mm256_fmadd_ps(b1, _mm256_load_ps(m + 56), v[3]); }
        alignas(32) float o[2][32]; for (u32 c = 0; c < 2; c++) ends(o[c], 1, _mm256_mul_ps(s[c][0], less), _mm256_mul_ps(s[c][1], less), _mm256_mul_ps(s[c][2], less), _mm256_mul_ps(s[c][3], less));
        for (u32 i = 0; i < 32; i += 8) { const W a = _mm256_load_ps(o[0] + i), b = _mm256_load_ps(o[1] + i), l = _mm256_unpacklo_ps(a, b), h = _mm256_unpackhi_ps(a, b); float* const d = w.out + t * 64 + i * 2; _mm256_store_ps(d, zero(_mm256_permute2f128_ps(l, h, 0x20))); _mm256_store_ps(d + 8, zero(_mm256_permute2f128_ps(l, h, 0x31))); }
    }
}
void samples_one(Work& w, const Known& k) { // of one channel the program adds up in double precision
    for (u32 t = 0; t < 36; t++) {
        alignas(64) float x[32][32]; const float* m = k.window, * p = w.v[0] + (35 - t) * BANDS + 16; for (u32 i = 0; i < 16; i += 2, m += 64, p += 64) { const W a0 = _mm256_loadu_ps(p), a1 = _mm256_loadu_ps(p + 8), b0 = _mm256_loadu_ps(p + 16), b1 = _mm256_loadu_ps(p + 24); const auto by = [&](u32 r, u32 at, W v, u32 n) { _mm256_store_ps(x[r] + at, _mm256_mul_ps(v, _mm256_load_ps(m + n))); };
            by(i, 0, a0, 0); by(i, 8, a1, 8); by(i, 16, a0, 16); by(i, 24, a1, 24); by(i + 1, 0, head(b0, p[32]), 32); by(i + 1, 8, b1, 40); by(i + 1, 16, b0, 48); by(i + 1, 24, b1, 56); }
        nearest(); alignas(32) float o[32]; const D4 less = _mm256_set1_pd(1. / 32768); for (u32 q = 0; q < 32; q += 16) { D4 s[4]; for (D4& v : s) v = _mm256_setzero_pd(); for (u32 i = 0; i < 16; i++) for (u32 n = 0; n < 4; n++) s[n] = _mm256_add_pd(s[n], _mm256_cvtps_pd(_mm_load_ps(x[i] + q + n * 4))); for (u32 n = 0; n < 4; n++) _mm_store_ps(o + q + n * 4, _mm256_cvtpd_ps(_mm256_mul_pd(s[n], less))); } cut();
        ends(w.out + t * 32, 1, _mm256_load_ps(o), _mm256_load_ps(o + 8), _mm256_load_ps(o + 16), _mm256_load_ps(o + 24));
    }
}

void bytes_of(u8* to, const u8* ring, u32 size, u32 at, u32 n) { at &= size - 1; const u32 a = std::min(n, size - at); memcpy(to, ring + at, a); memcpy(to + a, ring, n - a); }
void bytes_to(u8* ring, u32 size, u32 at, const u8* from, u32 n) { at &= size - 1; const u32 a = std::min(n, size - at); memcpy(ring + at, from, a); memcpy(ring, from + a, n - a); }
void words(u32* to, const u8* p, u32 n) { for (u32 i = 0; i < n; i++) to[i] = word(p + i * 4); }

bool decode(native::Job& j) {
    // ---- is it a job as we know it? Nothing is written yet, and nothing asked
    const u32 room = j.buffer(1), base = room + SETTINGS + HEAP; if (room < 0x4000 || room > kSpuLsSize - SETTINGS - STATE) return native::no("buffers"); const u8* const s = j.input(room + SETTINGS, STATE), * const h = s + HEAP, * const info = s + INFO, * const b = s + RING, * const d = s + DEC, * const m = s + MAIN, * const a = d + 0x2324, * const t = s + STREAM;
    const bool six = word(s + 0x1C) == 2; const u32 ch = six ? 2 : 1, ea = word(s + 0x5C), to = word(s + 0x58); if (word(s + 0x1C) != (six ? 2u : 0u) || word(s + 0x24) != (six ? 6u : 1u) || word(s + 0x34) != base || word(s + 0x54) || !ea || ea & 15 || !to || to & 15 || j.buffer(2) != room + 0xDC00) return native::no("arguments");
    if (word(h) != base + 0x257C || word(h + 8) != (six ? base + 0xAD0C : 0) || word(h + 0x10) != base + 0xACF4 || word(h + 0x14) != 1 || word(h + 0x2424) || (six && word(h + 0x2418) != 0x2400) || word(info) != 0x73697200 || word(info + 4) != base + 0x2584) return native::no("its heap");
    if (word(b + 4) || word(b + 8) != 0x2000 || word(b + 12) != 0x10000 || b[0x20] || word(b + 0x24) != base + 0x8CF4 || word(b + 0x90) || word(d + 0x2374) != base + 0x25B8 || word(d + 0x5E8C) || word(d + 0x5E94) || word(d + 0x130C) || word(d + 0x2314) != base + 0x499C || word(d + 0x2318) || word(d + 0x2320) || word(info + 8 + 0x6760) || word(info + 8 + 0x6764) || word(info + 8 + 0x6768)) return native::no("the reader's state");
    if ((word(a + 12) & 0xFFFF) != 0x101 || word(a + 16) != (six ? 0x10001u : 0u) || word(a + 20) || word(a + 24) || word(a + 28) || word(a + 36) || (six && word(a + 40) != 1) || word(m + 8) != 0x800 || word(m + 12) != 0x4000 || word(m + 0x24) != base + 0x84E4) return native::no("the decoder's state");

    // ---- the frame: what lies in the ring, and the new bytes behind it
    const u32 had = word(b + 16), write = word(b + 20), read = word(b + 28), from_ = word(s + 0x28), new_ = word(s + 0x2C); if (had > 0x10000 || had & 7 || read >= 0x10000 || read & 7 || write != ((read + had) >> 3 & 0x1FFF)) return native::no("the stream's ring"); const u32 got = std::min(new_, (0x10000 - had) / 8); if (from_ > 0x2000 || got > 0x2000 - from_) return native::no("what is new in the stream");
    const u8* const fresh = got ? j.input(room + from_, got) : nullptr, * const ring = h + 0x8CF4; const u32 have = had / 8 + got; static thread_local Work& w = *new (_mm_malloc(sizeof(Work), 64)) Work; const auto bytes = [&](u8* p, u32 at, u32 n) { const u32 o = at < had / 8 ? std::min(n, had / 8 - at) : 0; bytes_of(p, ring, 0x2000, read / 8 + at, o); if (n > o) memcpy(p + o, fresh + at + o - had / 8, n - o); };
    if (have < 4) return native::no("too little of the stream"); bytes(w.frame, 0, 4); const u32 head_ = word(w.frame), rate = head_ >> 12 & 15, mode = head_ >> 6 & 3, ext = head_ >> 4 & 3; if ((head_ & 0xFFFE0C00) != word(b + 0x84) || (head_ & 0xFFFF0C00) != 0xFFFB0000 || !rate || rate == 15 || (mode == 3 ? 1u : 2u) != ch || (mode == 1 && ext & 1)) return native::no("a frame's head"); // MPEG-1, layer III, 44100 Hz, no sum, no loudness from the angle
    static const u16 rates[15] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 }; const u32 long_ = rates[rate] * 1000 / 8 * 1152 / 44100 + (head_ >> 9 & 1), before = ch == 1 ? 17 : 32, n = long_ - 4 - before; if (have < long_ || long_ < 4 + before + 1) return native::no("less than a frame"); bytes(w.frame, 0, long_); memset(w.frame + long_, 0, 16);
    const u32 checks = word(b + 0x88); if (checks && have >= long_ + 4) { u8 next[4]; bytes(next, long_, 4); if ((word(next) & 0xFFFE0C00) != word(b + 0x84)) return native::no("the frame behind"); } // (the first frames of a stream: is there one more behind it)

    // ---- side information, and the main data: it begins up to 511 bytes before the frame
    words(w.side, s + SIDE, 2 + 2 * GRAIN); Bits q{ w.frame, 32 }; const u32 back_ = w.side[0] = q.read(9); w.side[1] = q.read(ch == 1 ? 5 : 3); for (u32 c = 0; c < ch; c++) for (u32 i = 0; i < 4; i++) w.side[2 + c * GRAIN + i] = q.read(1);
    for (u32 g = 0; g < 2; g++) for (u32 c = 0; c < ch; c++) {
        u32* const p = w.part(c, g); p[LEN] = q.read(12); p[BIG] = q.read(9); p[GAIN] = q.read(8); p[SIZES] = q.read(4); p[SWITCHED] = q.read(1); if (p[BIG] > 288) return native::no("more lines than there are");
        if (p[SWITCHED]) { p[KIND] = q.read(2); p[MIXED] = q.read(1); p[TABLE] = q.read(5); p[TABLE + 1] = q.read(5); p[TABLE + 2] = 0; for (u32 i = 0; i < 3; i++) p[LESS + i] = q.read(3); if (!p[KIND] || p[MIXED]) return native::no("a block of kind 0, or mixed"); p[FIRST] = p[KIND] == 2 ? 8 : 7; p[SECOND] = 20 - p[FIRST]; }
        else { for (u32 i = 0; i < 3; i++) p[TABLE + i] = q.read(5); p[FIRST] = q.read(4); p[SECOND] = q.read(3); p[KIND] = 0; } p[MORE] = q.read(1); p[COARSE] = q.read(1); p[SMALL] = q.read(1); for (u32 i = 18; i < PART; i++) p[i] = 0;
    }
    const u32 left = word(m + 16), put = word(m + 20), taken = word(m + 28); if (left > 0x4000 || put >= 0x800 || taken >= 0x4000 || (taken + left & 0x3FFF) != put * 8 || n > (0x4000 - left) / 8 || back_ > left / 8) return native::no("bits of the frames before"); const u32 aside = left / 8 - back_, avail = back_ + n; if (!six && aside) return native::no("bits left over"); // what the last frame did not use: bytes for the surround half
    const u8* const mains = h + 0x84E4; bytes_of(w.main, mains, 0x800, put - back_, back_); memcpy(w.main + back_, w.frame + 4 + before, n); bytes_of(w.main + avail, mains, 0x800, put + n, 16);
    for (u32 c = 0; c < ch; c++) words(w.scale[c], d + 0x257C + c * 0x188, SCALES);

    // ---- what is kept from the last frame. Numbers beyond ours: the program takes them
    static const Known k(j.input(0x16800, 0x6EC0) - 0x16800); I most = _mm256_setzero_si256(); const auto see = [&](W v) { most = _mm256_max_epi32(most, _mm256_and_si256(_mm256_castps_si256(v), _mm256_set1_epi32(0x7FFFFFFF))); return v; }; const u32 at = word(d + 0x1310); if (at > 511 || at & 31) return native::no("a place in the window"); // (as whole numbers, so one that is none counts as large)
    for (u32 c = 0; c < ch; c++) {
        const u8* const o = d + 0x10C + c * 0x900, * const v = d + 0x1314 + c * 0x800; for (u32 i = 0; i < 480; i += 8) _mm256_store_ps(w.v[c] + 36 * BANDS + i, see(eight(v + (at + i & 511) * 4)));
        for (u32 g = 0; g < BANDS; g += 8) for (u32 z = 0; z < 3; z++) { W r[8]; const u32 i0 = z == 2 ? 10 : z * 8; for (u32 i = 0; i < 8; i++) r[i] = see(eight(o + ((g + i) * STEPS + i0) * 4)); turned(r); for (u32 i = 0; i < 8; i++) _mm256_store_ps(w.kept[c][i0 + i] + g, r[i]); }
    }
    if (_mm256_movemask_epi8(_mm256_cmpgt_epi32(most, _mm256_set1_epi32(0x5F800000)))) return native::no("numbers too large"); // 2^64

    // ---- both granules
    Bits z{ w.main, 0 }; Reader r{ word(d + 0x10), word(d + 0x20), word(d + 0x28), word(d + 0x2C) }; u32 last = 0;
    for (u32 g = 0; g < 2; g++) {
        bool brief[2]; for (u32 c = 0; c < ch; c++) {
            u32* const p = w.part(c, g), * const f = w.scale[c]; brief[c] = p[SWITCHED] && p[KIND] == 2; const u32 start = z.at; if (start + p[LEN] > avail * 8) return native::no("more bits than there are"); last = 32 + p[SMALL];
            if (brief[c]) { for (u32 b_ = 0; b_ < 12; b_++) for (u32 i = 0; i < 3; i++) f[23 + i * 13 + b_] = z.read(k.sizes[b_ >= 6][p[SIZES]]); for (u32 i = 0; i < 3; i++) f[23 + i * 13 + 12] = 0; for (u32 i = 0; i < 13; i++) f[85 + i] = 7; }
            else { static const u8 to_[5] = { 0, 6, 11, 16, 21 }; for (u32 i = 0; i < 4; i++) if (!g || !w.side[2 + c * GRAIN + i]) for (u32 b_ = to_[i]; b_ < to_[i + 1]; b_++) f[b_] = z.read(k.sizes[i > 1][p[SIZES]]); f[21] = f[22] = 0; for (u32 i = 0; i < 23; i++) f[62 + i] = 7; }
            Bits y = z; const u32 used = z.at - start, len = p[LEN]; if (used > len) return native::no("more bits than there are"); p[LEN] = len - used; const bool fine = numbers(w, k, y, p, r, brief[c]); p[LEN] = len; if (!fine) return native::no("lines behind their bits"); z = y; steps(w, k, p, f, w.line[c], brief[c]);
        }
        if (mode == 1) { u32* const p = w.part(0, g), * const o = w.part(1, g); if (ext & 2) apart(w, brief[0] ? 3 * k.narrow[std::max(p[NARROW], o[NARROW])] : k.wide[std::max(p[WIDE], o[WIDE])]); for (u32 i : { u32(LAST), u32(WIDE), u32(NARROW), u32(EACH), EACH + 1u, EACH + 2u }) p[i] = o[i] = std::max(p[i], o[i]); }
        for (u32 c = 0; c < ch; c++) {
            u32* const p = w.part(c, g); float* const x = w.line[c]; if (brief[c]) { memcpy(w.x, x, LINES * 4); for (u32 b_ = 0; b_ < 13; b_++) { const u32 o = 3 * k.narrow[b_], wide = k.narrow[b_ + 1] - k.narrow[b_]; for (u32 i = 0; i < wide; i++) for (u32 c3 = 0; c3 < 3; c3++) x[o + i * 3 + c3] = w.x[o + c3 * wide + i]; } p[BANDS_] = (3 * k.narrow[p[NARROW]] + 17) / 18; }
            else { p[BANDS_] = (p[LAST] + 17) / 18; alias(x, std::min(p[BANDS_], 31u)); } in_time(w, k, x, w.kept[c], w.step[c] + g * STEPS, p[SWITCHED] ? p[KIND] : 0, std::min(p[BANDS_] + 1, 32u));
        }
    }
    moments(w, ch); if (six) samples_two(w, k); else samples_one(w, k);

    // ---- the first and the last samples of a stream are left out (of one channel; for six the surround half does it)
    u32 count = LINES * 2 * ch; const u32 total = word(t + 4), skip = word(t + 12), done = word(t + 16); bool over_ = false, trims = false; if (!six && total && total != ~0u) {
        if (word(t + 8) || word(t + 20) == 1 || skip >= count) return native::no("the stream's beginning"); trims = true; over_ = total <= count + done; if (over_ && (skip || total < done)) return native::no("the stream's end"); count = over_ ? total - done : count - skip; if (skip) memmove(w.out, w.out + skip, count * 4);
    }

    // ---- it is. What the program asks of the job manager; then the state, where it lies. What lives only within a job stays as it was
    j.manager(0x34, { 0, 1, 0, 1 }); j.manager(0x34, { 0, 2, 0, 1 }); j.manager(0x44, { j.context + 0x44 }); u8* const o = j.out(ea, STATE); if (o != s) memcpy(o, s, STATE); j.unread(ea + DEC + 0x288C, 0x900 * 6); j.unread(ea + DEC + 0x30, 0xDC); const auto set = [](u8* p, u32 v) { st32(p, v); }; const auto real = [](u8* p, float v) { st32(p, std::bit_cast<u32>(v)); };
    { u8* const p = o + INFO; const u32 kbit = rates[rate] * 1000, bit = long_ * 8, ms = std::bit_cast<u32>(k.ms), i[13] = { 3, 0, kbit, rate, ch, 44100, ch, 44100, 16, bit, ms, 0, 0 }; for (u32 q_ = 0; q_ < 13; q_++) set(p + 8 + q_ * 4, i[q_]);
      u8* const e = o + RING; bytes_to(o + HEAP + 0x8CF4, 0x2000, write, fresh, got); const u32 f[5] = { had + got * 8 - bit, write + got & 0x1FFF, bit, read + bit & 0xFFFF, 0 }; for (u32 q_ = 0; q_ < 4; q_++) set(e + 16 + q_ * 4, f[q_]); set(e + 0x8C, 0); if (checks) set(e + 0x88, checks - 1);
      const u32 v[21] = { 0x7FF, 1, 1, 3, 0, rate, 0, head_ >> 9 & 1, head_ >> 8 & 1, mode, ext, head_ >> 3 & 1, head_ >> 2 & 1, head_ & 3, 1, 0, ch, 44100, kbit, bit, ms }; for (u32 q_ = 0; q_ < 21; q_++) set(e + 0x30 + q_ * 4, v[q_]); }
    { u8* const p = o + DEC; set(p + 8, last); set(p + 0x10, r.value); set(p + 0x20, r.sign); set(p + 0x28, r.extra); set(p + 0x2C, r.added); set(p + 0x1310, at - 36 * BANDS & 511); const u32 v[8] = { ch, 0, long_ * 8, mode, ext, 32, 1, 0 }; for (u32 i = 0; i < 8; i++) set(p + 0x2350 + i * 4, v[i]);
      bytes_to(o + HEAP + 0x84E4, 0x800, put, w.frame + 4 + before, n); const u32 f[4] = { avail * 8 - z.at, put + n & 0x7FF, w.part(ch - 1, 1)[LEN], put * 8 - back_ * 8 + z.at & 0x3FFF }; for (u32 i = 0; i < 4; i++) set(o + MAIN + 16 + i * 4, f[i]); for (u32 i = 0; i < 2 + ch * GRAIN; i++) set(o + SIDE + i * 4, w.side[i]);
      for (u32 c = 0; c < ch; c++) { for (u32 i = 0; i < SCALES; i++) set(p + 0x257C + c * 0x188 + i * 4, w.scale[c][i]); u8* const y = p + 0x10C + c * 0x900, * const x = p + 0x1314 + c * 0x800; const u32 now = at - 36 * BANDS & 511; for (u32 i = 0; i < 512; i += 8) eight(x + (now + i & 511) * 4, _mm256_load_ps(w.v[c] + i));
          for (u32 g = 0; g < BANDS; g += 8) for (u32 z_ = 0; z_ < 3; z_++) { W q_[8]; const u32 i0 = z_ == 2 ? 10 : z_ * 8; for (u32 i = 0; i < 8; i++) q_[i] = zero(_mm256_load_ps(w.kept[c][i0 + i] + g)); turned(q_); for (u32 i = 0; i < 8; i++) eight(y + ((g + i) * STEPS + i0) * 4, q_[i]); } } }
    if (trims) { u8* const p = o + STREAM; if (over_) { set(p + 20, 1); set(p + 16, total); } else { set(p + 12, 0); set(p + 16, done + count); } }
    real(o, 0); real(o + 4, (float)got); real(o + 8, (float)count); real(o + 12, 0); real(o + 16, (float)(six ? aside : 0)); set(o + 20, base); real(o + 24, six ? (float)(int)std::bit_cast<u32>(w.out[1285]) : 0); real(o + 28, six ? (float)(int)std::bit_cast<u32>(w.out[1286]) : 0); real(o + 32, (float)(LINES * 8 * ch)); real(o + 36, (float)(int)word(h + 0x2418)); j.wrote(ea, STATE); // (24, 28: what the program finds there are two of its samples)

    // ---- the samples, and the bytes for the surround half
    const u32 size = count * 4 + 15 & ~15u; into(j.out(to, size), w.out, size / 4); j.wrote(to, size); if (six) { u8* const p = j.out(to + 0x2400, 0x4400); bytes_of(p, mains, 0x800, put - back_ - aside, aside); memset(p + aside, 0, 0x2000 - aside); j.unread(to + 0x4400, 0x2400); j.wrote(to + 0x2400, 0x4400); } return true; // (behind the bytes the program leaves what lay there)
}
__declspec(noinline) bool as_the_console(native::Job& j) { return decode(j); }
constinit native::Reasons given_back{ "KZ_MP3_NATIVE" };
bool run(native::Job& j) { const u32 was = _mm_getcsr(); _mm_setcsr(kz::kSpuMxcsr); const bool done = as_the_console(j); _mm_setcsr(was); return given_back.done(done); } // numbers are cut off, not rounded
const native::AddJob mine({ "elf21", 0x12040, "KZ_MP3_NATIVE", "MP3", run });
}
