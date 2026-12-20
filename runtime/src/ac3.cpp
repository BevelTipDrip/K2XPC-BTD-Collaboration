// Written from ATSC A/52 ("Digital Audio Compression Standard"); section numbers below refer to it. Only 48 kHz is supported, which is what every
// movie on the disc uses: the hearing threshold tables of the other rates are not included, and such a stream is refused with a message.
#include "ac3.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using s16 = int16_t; using s32 = int32_t;

// ---- 5.4.1.4, table 5.18: frame sizes in 16-bit words at 48 kHz for each bit rate, and for the other rates the factor
static const int kbps[19] = { 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 576, 640 };
static const int nfchans[8] = { 2, 1, 2, 3, 3, 4, 4, 5 };
bool ac3_header(const u8* d, size_t n, Ac3Frame& f) {
    if (n < 7 || d[0] != 0x0B || d[1] != 0x77) return false; int fs = d[4] >> 6, fr = d[4] & 63; if (fs == 3 || fr >= 38 || d[5] >> 3 > 8) return false;
    f.rate = fs == 0 ? 48000 : fs == 1 ? 44100 : 32000; int k = kbps[fr >> 1]; // a frame is 1536 samples long; at 44.1 kHz an odd code adds one word
    f.bytes = fs == 0 ? k * 4 : fs == 2 ? k * 6 : 2 * (k * 1000 * 96 / 44100 + (fr & 1));
    f.acmod = d[6] >> 5; int bit = 3; if ((f.acmod & 1) && f.acmod != 1) bit += 2; if (f.acmod & 4) bit += 2; if (f.acmod == 2) bit += 2;
    u32 w = (u32)d[6] << 16 | (u32)(n > 7 ? d[7] : 0) << 8 | (n > 8 ? d[8] : 0); f.lfe = w >> (23 - bit) & 1; f.dialnorm = w >> (18 - bit) & 31; f.channels = nfchans[f.acmod] + f.lfe; return true;
}

// ---- 7.2.2 bit allocation tables
static const u8 band_start[51] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 31, 34, 37, 40, 43, 46, 49, 55, 61, 67, 73, 79, 85, 97, 109, 121, 133, 157, 181, 205, 229, 253 };
static const s16 slow_decay[4] = { 0x0F, 0x11, 0x13, 0x15 }, fast_decay[4] = { 0x3F, 0x53, 0x67, 0x7B }, slow_gain[4] = { 0x540, 0x4D8, 0x478, 0x410 }, db_per_bit[4] = { 0x000, 0x700, 0x900, 0xB00 };
static const s16 floors[8] = { 0x2F0, 0x2B0, 0x270, 0x230, 0x1F0, 0x170, 0x0F0, -0x800 }, fast_gain[8] = { 0x080, 0x100, 0x180, 0x200, 0x280, 0x300, 0x380, 0x400 };
static const s16 hearing48[50] = { // absolute threshold per band
    0x4D0, 0x4D0, 0x440, 0x400, 0x3E0, 0x3C0, 0x3B0, 0x3B0, 0x3A0, 0x3A0, 0x3A0, 0x3A0, 0x3A0, 0x390, 0x390, 0x390, 0x380, 0x380, 0x370, 0x370, 0x360, 0x360, 0x350, 0x350, 0x340,
    0x340, 0x330, 0x320, 0x310, 0x300, 0x2F0, 0x2F0, 0x2F0, 0x2F0, 0x300, 0x310, 0x340, 0x390, 0x3E0, 0x420, 0x460, 0x490, 0x4A0, 0x460, 0x440, 0x440, 0x520, 0x800, 0x840, 0x840 };
static const u8 bap_of[64] = { 0, 1, 1, 1, 1, 1, 2, 2, 3, 3, 3, 4, 4, 5, 5, 6, 6, 6, 6, 7, 7, 7, 7, 8, 8, 8, 8, 9, 9, 9, 9, 10, 10, 10, 10, 11, 11, 11, 11, 12, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 14, 14, 14, 14, 14, 15, 15, 15, 15, 15, 15, 15, 15, 15 };
static const u8 log_add_lo[145] = { // gain of a sum of two powers over the larger one, by half their distance
    64, 63, 62, 61, 60, 59, 58, 57, 56, 55, 54, 53, 52, 52, 51, 50, 49, 48, 47, 47, 46, 45, 44, 44, 43, 42, 41, 41, 40, 39, 38, 38, 37, 36, 36, 35, 35, 34, 33, 33, 32, 32, 31, 30, 30, 29, 29, 28, 28, 27, 27, 26, 26, 25, 25, 24, 24, 23, 23, 22, 22,
    21, 21, 21, 20, 20, 19, 19, 19, 18, 18, 18, 17, 17, 17, 16, 16, 16, 15, 15, 15, 14, 14, 14, 13, 13, 13, 13, 12, 12, 12, 12, 11, 11, 11, 11, 10, 10, 10, 10, 10, 9, 9, 9, 9, 9, 8, 8, 8, 8, 8, 8, 7, 7, 7, 7, 7, 7,
    6, 6, 6, 6, 6, 6, 6, 6, 5, 5, 5, 5, 5, 5, 5, 5, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4 };
static int log_add(int a, int b) { int d = std::min(std::abs(a - b) >> 1, 255), g = d < 145 ? log_add_lo[d] : d < 159 ? 3 : d < 178 ? 2 : d < 210 ? 1 : 0; return std::max(a, b) + g; }

struct Bits {
    const u8* d; size_t n, at = 0; // bit position; reading past the end gives zeros and sets over
    bool over = false;
    u32 get(int k) { if (at + k > n * 8) { over = true; at = n * 8; return 0; } u32 v = 0; while (k) { int have = 8 - (int)(at & 7), t = std::min(have, k); v = v << t | (d[at >> 3] >> (have - t) & ((1 << t) - 1)); at += t; k -= t; } return v; }
    bool bit() { return get(1) != 0; }
};

enum { CPL = 5, LFE = 6, NCH = 7 };
struct Ac3Decoder::State {
    // carried from block to block
    float coef[NCH][256]; u8 expo[NCH][256], bap[NCH][256]; int start[NCH], end[NCH], bwcod[5]; bool in_cpl[5], cpl_on, phase_on, phase[18]; int cpl_begin, cpl_end, cpl_sub, cpl_bands; u8 cpl_len[18]; float cpl_co[5][18]; int master[5];
    bool remat[4]; int sdecay, fdecay, sgain, dbknee, floor_, csnr, fsnr[NCH], fgcod[NCH], fleak, sleak; int delta_mode[NCH], delta_n[NCH]; u8 delta_off[NCH][8], delta_len[NCH][8], delta_val[NCH][8];
    float gain[2]; bool short_block[5], dither[5]; float tail[6][256]; u32 rnd = 1; float window[256]; // rising half of the 512-sample window
    State() { // 7.9.5: Kaiser-Bessel derived window, alpha 5
        auto i0 = [](double x) { double s = 1, t = 1; for (int k = 1; k < 60; k++) { t *= x / 2 / k; s += t * t; } return s; };
        double w[257], sum = 0; for (int i = 0; i <= 256; i++) { double r = (i - 128) / 128.0; w[i] = i0(3.14159265358979323846 * 5 * std::sqrt(std::max(0.0, 1 - r * r))); sum += w[i]; }
        double c = 0; for (int i = 0; i < 256; i++) { c += w[i]; window[i] = (float)std::sqrt(c / sum); } clear();
    }
    void clear() { memset(tail, 0, sizeof tail); memset(expo, 0, sizeof expo); memset(bap, 0, sizeof bap); cpl_on = false; for (auto& m : delta_mode) m = 2; memset(remat, 0, sizeof remat); gain[0] = gain[1] = 1; }
    float noise() { rnd = rnd * 1664525 + 1013904223; return (float)(s32)rnd * (0.70710678f / 2147483648.0f); }
    bool exponents(Bits& b, int ch, int strategy);
    void allocate(int ch, bool& ok);
    void mantissas(Bits& b, int ch, float* out, struct Groups& g, bool dith);
    void synth(const float* x, float* tail, bool two, float* out, int stride, float gain);
};

// ---- 7.1 exponents: differences in groups of three, shared by 1, 2 or 4 bins
bool Ac3Decoder::State::exponents(Bits& b, int ch, int strat) {
    int per = strat == 3 ? 4 : strat, s = start[ch], e = end[ch], n, v, i; // per: bins that share one exponent
    if (ch == CPL) { v = (int)b.get(4) << 1; n = (e - s) / (3 * per); i = s; } else { v = (int)b.get(4); expo[ch][0] = (u8)v; n = ch == LFE ? 2 : per == 1 ? (e - 1) / 3 : per == 2 ? (e + 2) / 6 : (e + 8) / 12; i = 1; }
    for (int g = 0; g < n; g++) { int c = (int)b.get(7); if (c >= 125) return false; int dv[3] = { c / 25, c / 5 % 5, c % 5 }; for (int x : dv) { v += x - 2; if (v < 0 || v > 24) return false; for (int k = 0; k < per; k++, i++) if (i < 256) expo[ch][i] = (u8)v; } }
    return true;
}

// ---- 7.2 bit allocation, computed the same way by encoder and decoder
static int low_comp(int a, int b0, int b1, int band) { if (band < 7) return b0 + 256 == b1 ? 384 : b0 > b1 ? std::max(0, a - 64) : a; if (band < 20) return b0 + 256 == b1 ? 320 : b0 > b1 ? std::max(0, a - 64) : a; return std::max(0, a - 128); }
void Ac3Decoder::State::allocate(int ch, bool& ok) {
    int s = start[ch], e = end[ch]; if (e <= s) return; int psd[256], band[50], ex[50], bs = 0, be; while (band_start[bs + 1] <= s) bs++; be = bs; while (band_start[be] < e) be++;
    for (int i = s; i < e; i++) psd[i] = 3072 - (expo[ch][i] << 7);
    for (int k = bs; k < be; k++) { int i = std::max<int>(band_start[k], s), last = std::min<int>(band_start[k + 1], e); int v = psd[i++]; for (; i < last; i++) v = log_add(v, psd[i]); band[k] = v; }
    int fg = fast_gain[fgcod[ch]], snr = (((csnr - 15) << 4) + fsnr[ch]) << 2, begin, fast = 0, slow = 0;
    if (bs == 0) {
        int lc = low_comp(0, band[0], band[1], 0); ex[0] = band[0] - fg - lc; lc = low_comp(lc, band[1], band[2], 1); ex[1] = band[1] - fg - lc; begin = 7;
        for (int k = 2; k < 7; k++) { bool more = be != 7 || k != 6; if (more) lc = low_comp(lc, band[k], band[k + 1], k); fast = band[k] - fg; slow = band[k] - sgain; ex[k] = fast - lc; if (more && band[k] <= band[k + 1]) { begin = k + 1; break; } }
        for (int k = begin; k < std::min(be, 22); k++) { if (be != 7 || k != 6) lc = low_comp(lc, band[k], band[k + 1], k); fast = std::max(fast - fdecay, band[k] - fg); slow = std::max(slow - sdecay, band[k] - sgain); ex[k] = std::max(fast - lc, slow); }
        begin = 22;
    } else { begin = bs; fast = (fleak << 8) + 768; slow = (sleak << 8) + 768; }
    for (int k = begin; k < be; k++) { fast = std::max(fast - fdecay, band[k] - fg); slow = std::max(slow - sdecay, band[k] - sgain); ex[k] = std::max(fast, slow); }
    int mask[50]; for (int k = bs; k < be; k++) { int v = ex[k]; if (band[k] < dbknee) v += (dbknee - band[k]) >> 2; mask[k] = std::max<int>(v, hearing48[k]); }
    if (delta_mode[ch] != 2) for (int i = 0, k = bs; i < delta_n[ch]; i++) { k += delta_off[ch][i]; int dv = delta_val[ch][i]; dv = (dv >= 4 ? dv - 3 : dv - 4) * 128; for (int j = 0; j < delta_len[ch][i]; j++, k++) { if (k >= 50) { ok = false; return; } if (k < be) mask[k] += dv; } }
    for (int k = bs, i = s; k < be; k++) { int m = (std::max(mask[k] - snr - floor_, 0) & 0x1FE0) + floor_, last = std::min<int>(band_start[k + 1], e); for (; i < last; i++) bap[ch][i] = bap_of[std::clamp((psd[i] - m) >> 5, 0, 63)]; }
}

// ---- 7.3 mantissas. The grouped quantisers share one code between values of any channels, so the leftovers are kept per block.
struct Groups { float v1[3], v2[3], v4[2]; int n1 = 0, n2 = 0, n4 = 0; };
static float symmetric(int code, int levels) { return (float)(2 * code - (levels - 1)) / levels; }
void Ac3Decoder::State::mantissas(Bits& b, int ch, float* out, Groups& g, bool dith) {
    static const float* scale = [] { static float t[32]; for (int i = 0; i < 32; i++) t[i] = std::ldexp(1.0f, -i); return t; }();
    for (int i = start[ch]; i < end[ch]; i++) {
        float v; int bp = bap[ch][i];
        switch (bp) {
        case 0: v = dith ? noise() : 0; break;
        case 1: if (!g.n1) { int c = (int)b.get(5); g.v1[2] = symmetric(c / 9, 3); g.v1[1] = symmetric(c / 3 % 3, 3); g.v1[0] = symmetric(c % 3, 3); g.n1 = 3; } v = g.v1[--g.n1]; break;
        case 2: if (!g.n2) { int c = (int)b.get(7); g.v2[2] = symmetric(c / 25, 5); g.v2[1] = symmetric(c / 5 % 5, 5); g.v2[0] = symmetric(c % 5, 5); g.n2 = 3; } v = g.v2[--g.n2]; break;
        case 3: v = symmetric((int)b.get(3), 7); break;
        case 4: if (!g.n4) { int c = (int)b.get(7); g.v4[1] = symmetric(c / 11, 11); g.v4[0] = symmetric(c % 11, 11); g.n4 = 2; } v = g.v4[--g.n4]; break;
        case 5: v = symmetric((int)b.get(4), 15); break;
        default: { int n = bp < 14 ? bp - 1 : bp == 14 ? 14 : 16; v = (float)((s32)(b.get(n) << (32 - n))) / 2147483648.0f; }
        }
        out[i] = v * scale[expo[ch][i]];
    }
}

// ---- 7.9 inverse transform with overlap-add. 8.2.3.2 defines the forward one; its inverse is -2 * sum X[k] cos(...), which for all three phases
// (long, first short, second short) is a DCT-IV, C(n) = sum X[k] cos(pi / M (n + 1/2)(k + 1/2)), continued by symmetry.
static const double PI = 3.14159265358979323846;
template <int M> struct Dct4 { // through one M/2-point complex FFT
    static constexpr int H = M / 2; using C = std::complex<float>; C rot[H], tw[H]; int rev[H];
    Dct4() { int bits = 0; while (1 << bits < H) bits++; for (int i = 0; i < H; i++) { double a = -PI * (8 * i + 1) / (8 * M), b = -2 * PI * i / H; rot[i] = C((float)std::cos(a), (float)std::sin(a)); tw[i] = C((float)std::cos(b), (float)std::sin(b)); int r = 0; for (int k = 0; k < bits; k++) r |= (i >> k & 1) << (bits - 1 - k); rev[i] = r; } }
    static C mul(C a, C b) { return C(a.real() * b.real() - a.imag() * b.imag(), a.real() * b.imag() + a.imag() * b.real()); }
    void run(const float* X, int step, float* out) const {
        C z[H]; for (int i = 0; i < H; i++) z[rev[i]] = mul(C(X[2 * i * step], X[(M - 1 - 2 * i) * step]), rot[i]);
        for (int len = 2; len <= H; len *= 2) for (int k = 0; k < len / 2; k++) { C w = tw[k * (H / len)]; for (int s = k; s < H; s += len) { C t = mul(z[s + len / 2], w), a = z[s]; z[s] = a + t; z[s + len / 2] = a - t; } }
        for (int i = 0; i < H; i++) { C y = mul(z[i], rot[i]); out[2 * i] = y.real(); out[M - 1 - 2 * i] = -y.imag(); }
    }
};
void ac3_dct4_256(const float* X, float* out) { static const Dct4<256> d; d.run(X, 1, out); } // for the tests
void Ac3Decoder::State::synth(const float* x, float* prev, bool two, float* out, int stride, float g) {
    static const Dct4<256> big; static const Dct4<128> small; float y[512];
    if (!two) { float c[256]; big.run(x, 1, c); for (int n = 0; n < 128; n++) y[n] = -2 * c[n + 128]; for (int n = 128; n < 384; n++) y[n] = 2 * c[383 - n]; for (int n = 384; n < 512; n++) y[n] = 2 * c[n - 384]; }
    else { float a[128], b[128]; small.run(x, 2, a); small.run(x + 1, 2, b); for (int n = 0; n < 128; n++) { y[n] = -2 * a[n]; y[255 - n] = 2 * a[n]; y[256 + n] = y[511 - n] = 2 * b[127 - n]; } }
    for (int n = 0; n < 256; n++) { out[n * stride] = g * (y[n] * window[n] + prev[n]); prev[n] = y[256 + n] * window[255 - n]; }
}

Ac3Decoder::Ac3Decoder() : s_(new State) {}
Ac3Decoder::~Ac3Decoder() = default;
void Ac3Decoder::reset() { s_->clear(); }

// 7.7.1: X.Y with X a signed power of two and Y a fraction between 0.5 and 1 -> gain
static float range_gain(u32 v) { return std::ldexp((float)(32 + (v & 31)) / 64.0f, ((s32)(v << 24) >> 29) + 1); }

const char* Ac3Decoder::decode(const u8* d, size_t n, int oc, float* out) {
    State& s = *s_; memset(out, 0, 1536 * oc * sizeof(float)); Ac3Frame f;
    auto fail = [&](const char* m) { memset(out, 0, 1536 * oc * sizeof(float)); s.clear(); return m; };
    if (oc != 2 && oc != 6) return "unsupported output layout"; if (!ac3_header(d, n, f)) return "not an AC-3 frame"; if (f.rate != 48000) return "only 48 kHz is supported"; if ((size_t)f.bytes > n) return "frame is cut off";
    Bits b{ d, (size_t)f.bytes }; b.at = 40; int bsid = (int)b.get(5); b.get(3); int ac = (int)b.get(3), nf = nfchans[ac]; bool fold = false; (void)bsid;
    if ((ac & 1) && ac != 1) b.get(2); if (ac & 4) b.get(2); if (ac == 2) b.get(2); bool lfe = b.bit(); // weights for the other kind of fold-down, see below
    for (int i = 0; i < (ac ? 1 : 2); i++) { b.get(5); if (b.bit()) b.get(8); if (b.bit()) b.get(8); if (b.bit()) b.get(7); }
    b.get(2); if (b.bit()) b.get(14); if (b.bit()) b.get(14); if (b.bit()) { int k = (int)b.get(6) + 1; while (k--) b.get(8); }

    // Where each coded channel goes (7.8). Two channels: the console's movie player asks for, and a recording of a PS3 playing GameIntro shows, the
    // matrix-encoded fold-down with fixed weights: Lt = L + 0.707 C - 0.707 (Ls + Rs), Rt = R + 0.707 C + 0.707 (Ls + Rs), scaled by 1 / (1 + 0.707 + 0.707).
    float mix[6][2] = {}; int slot[6]; static const int front[8][5] = { {0, 2}, {1}, {0, 2}, {0, 1, 2}, {0, 2, 3}, {0, 1, 2, 3}, {0, 2, 3, 4}, {0, 1, 2, 3, 4} }; // slots: L C R Ls Rs LFE
    for (int c = 0; c < nf; c++) slot[c] = front[ac][c]; slot[nf] = 5; bool mono_surround = ac == 4 || ac == 5;
    if (oc == 2) {
        fold = true; const float k = 0.70710678f, norm = ac == 1 ? 1 : 1 / (1 + (ac & 1 ? k : 0) + (ac & 4 ? k : 0));
        for (int c = 0; c < nf; c++) { float* m = mix[c]; switch (slot[c]) { case 0: m[0] = norm; break; case 2: m[1] = norm; break; case 1: m[0] = m[1] = k * norm; break; default: m[0] = -k * norm; m[1] = k * norm; } }
    }

    for (int blk = 0; blk < 6; blk++) {
        for (int c = 0; c < nf; c++) s.short_block[c] = b.bit(); for (int c = 0; c < nf; c++) s.dither[c] = b.bit();
        for (int i = 0; i < (ac ? 1 : 2); i++) if (b.bit()) s.gain[i] = range_gain(b.get(8)); else if (!blk) s.gain[i] = 1; if (ac) s.gain[1] = s.gain[0];
        if (b.bit()) { // coupling strategy
            s.cpl_on = b.bit(); for (bool& x : s.in_cpl) x = false;
            if (s.cpl_on) {
                if (ac < 2) return fail("coupling in a mono frame"); for (int c = 0; c < nf; c++) s.in_cpl[c] = b.bit(); s.phase_on = ac == 2 && b.bit(); s.cpl_begin = (int)b.get(4); s.cpl_end = (int)b.get(4) + 3; s.cpl_sub = s.cpl_end - s.cpl_begin; if (s.cpl_sub <= 0) return fail("bad coupling range");
                s.cpl_bands = 0; for (int i = 0; i < s.cpl_sub; i++) if (i && b.bit()) s.cpl_len[s.cpl_bands - 1]++; else s.cpl_len[s.cpl_bands++] = 1; s.start[CPL] = 37 + 12 * s.cpl_begin; s.end[CPL] = 37 + 12 * s.cpl_end;
            }
        } else if (!blk) return fail("no coupling strategy in the first block");
        if (s.cpl_on) { bool any = false; for (int c = 0; c < nf; c++) if (s.in_cpl[c]) { if (b.bit()) { any = true; s.master[c] = 3 * (int)b.get(2); for (int i = 0; i < s.cpl_bands; i++) { int e = (int)b.get(4), m = (int)b.get(4); s.cpl_co[c][i] = std::ldexp(e == 15 ? m / 16.0f : (m + 16) / 32.0f, 3 - e - s.master[c]); } } else if (!blk) return fail("no coupling coordinates in the first block"); }
            if (s.phase_on && any) for (int i = 0; i < s.cpl_bands; i++) s.phase[i] = b.bit(); }
        if (ac == 2) { if (b.bit()) { int k = !s.cpl_on || s.cpl_begin > 2 ? 4 : s.cpl_begin > 0 ? 3 : 2; for (int i = 0; i < 4; i++) s.remat[i] = i < k && b.bit(); } else if (!blk) return fail("no rematrixing strategy in the first block"); }
        int strat[NCH] = {}; if (s.cpl_on) strat[CPL] = (int)b.get(2); for (int c = 0; c < nf; c++) strat[c] = (int)b.get(2); if (lfe) strat[LFE] = (int)b.get(1);
        for (int c = 0; c < nf; c++) { s.start[c] = 0; if (s.in_cpl[c]) { if (strat[c]) s.end[c] = s.start[CPL]; } else if (strat[c]) { int w = (int)b.get(6); if (w > 60) return fail("bad bandwidth"); s.end[c] = 37 + 3 * (w + 12); } if (!blk && !strat[c]) return fail("no exponents in the first block"); }
        s.start[LFE] = 0; s.end[LFE] = 7;
        if (strat[CPL] && !s.exponents(b, CPL, strat[CPL])) return fail("bad coupling exponents"); for (int c = 0; c < nf; c++) if (strat[c]) { if (!s.exponents(b, c, strat[c])) return fail("bad exponents"); b.get(2); } if (strat[LFE] && !s.exponents(b, LFE, 1)) return fail("bad LFE exponents");
        if (b.bit()) { s.sdecay = slow_decay[b.get(2)]; s.fdecay = fast_decay[b.get(2)]; s.sgain = slow_gain[b.get(2)]; s.dbknee = db_per_bit[b.get(2)]; s.floor_ = floors[b.get(3)]; } else if (!blk) return fail("no bit allocation in the first block");
        if (b.bit()) { s.csnr = (int)b.get(6); auto one = [&](int c) { s.fsnr[c] = (int)b.get(4); s.fgcod[c] = (int)b.get(3); }; if (s.cpl_on) one(CPL); for (int c = 0; c < nf; c++) one(c); if (lfe) one(LFE); } else if (!blk) return fail("no SNR offsets in the first block");
        if (s.cpl_on) { if (b.bit()) { s.fleak = (int)b.get(3); s.sleak = (int)b.get(3); } else if (!blk) return fail("no coupling leak in the first block"); }
        if (b.bit()) { int m[NCH] = { 2, 2, 2, 2, 2, 2, 2 }; if (s.cpl_on) m[CPL] = (int)b.get(2); for (int c = 0; c < nf; c++) m[c] = (int)b.get(2);
            auto segs = [&](int c) { if (m[c] == 3) return false; if (m[c] == 1) { s.delta_n[c] = (int)b.get(3) + 1; for (int i = 0; i < s.delta_n[c]; i++) { s.delta_off[c][i] = (u8)b.get(5); s.delta_len[c][i] = (u8)b.get(4); s.delta_val[c][i] = (u8)b.get(3); } s.delta_mode[c] = 1; } else if (m[c] == 2) s.delta_mode[c] = 2; return true; };
            if (s.cpl_on && !segs(CPL)) return fail("bad delta bit allocation"); for (int c = 0; c < nf; c++) if (!segs(c)) return fail("bad delta bit allocation");
        } else if (!blk) for (int& m : s.delta_mode) m = 2;
        if (b.bit()) { int k = (int)b.get(9); b.at += k * 8; }

        bool ok = true, silent = s.csnr == 0; for (int c = 0; c < nf; c++) silent &= s.fsnr[c] == 0; if (s.cpl_on) silent &= s.fsnr[CPL] == 0; if (lfe) silent &= s.fsnr[LFE] == 0; // 7.2.2.8
        if (silent) memset(s.bap, 0, sizeof s.bap); else { if (s.cpl_on) s.allocate(CPL, ok); for (int c = 0; c < nf; c++) s.allocate(c, ok); if (lfe) s.allocate(LFE, ok); } if (!ok) return fail("bad delta bit allocation");
        Groups g; bool cpl_read = false; memset(s.coef, 0, sizeof s.coef);
        for (int c = 0; c < nf; c++) {
            s.mantissas(b, c, s.coef[c], g, s.dither[c]); if (!s.in_cpl[c]) continue;
            if (!cpl_read) { s.mantissas(b, CPL, s.coef[CPL], g, false); cpl_read = true; }
            for (int band = 0, i = s.start[CPL]; band < s.cpl_bands; band++) { float k = s.cpl_co[c][band]; if (c == 1 && s.phase_on && s.phase[band]) k = -k; for (int j = 0; j < 12 * s.cpl_len[band]; j++, i++) s.coef[c][i] = k * (s.bap[CPL][i] || !s.dither[c] ? s.coef[CPL][i] : std::ldexp(s.noise(), -s.expo[CPL][i])); } // 7.3.4: each coupled channel gets its own dither
        }
        if (lfe) s.mantissas(b, LFE, s.coef[LFE], g, false); if (b.over) return fail("frame ends inside a block");
        if (ac == 2) { static const int edge[5] = { 13, 25, 37, 61, 253 }; int top = std::max(s.end[0], s.end[1]); if (s.cpl_on) top = std::max(top, s.end[CPL]); for (int r = 0; r < 4; r++) if (s.remat[r]) { int hi = std::min(edge[r + 1], s.cpl_on ? s.start[CPL] : top); for (int i = edge[r]; i < hi; i++) { float l = s.coef[0][i], q = s.coef[1][i]; s.coef[0][i] = l + q; s.coef[1][i] = l - q; } } }

        float* o = out + blk * 256 * oc, pcm[256];
        for (int c = 0; c < nf + lfe; c++) {
            bool is_lfe = c == nf; s.synth(s.coef[is_lfe ? (int)LFE : c], s.tail[is_lfe ? 5 : c], !is_lfe && s.short_block[c], pcm, 1, s.gain[!ac && c == 1]);
            if (!fold) { float k = mono_surround && slot[c] == 3 ? 0.70710678f : 1; if (ac == 1) { for (int i = 0; i < 256; i++) o[i * oc + 1] += pcm[i]; } else for (int i = 0; i < 256; i++) { o[i * oc + slot[c]] += k * pcm[i]; if (mono_surround && slot[c] == 3) o[i * oc + 4] += k * pcm[i]; } }
            else if (!is_lfe) for (int i = 0; i < 256; i++) { o[i * 2] += mix[c][0] * pcm[i]; o[i * 2 + 1] += mix[c][1] * pcm[i]; } // the standard leaves LFE out of a fold-down
        }
    }
    return nullptr;
}
