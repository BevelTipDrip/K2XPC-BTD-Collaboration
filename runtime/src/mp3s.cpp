// The decoder of the game's music (wws31, a module of the sound's mixer, wws27), written anew for mix.cpp (KZ_MIX_NATIVE=1). A frame is 1152 samples (26 ms) of six channels in 1044 bytes; one run of the mixer in 4.5 has to decode one.
//
// A frame is two things. First an ordinary MP3 frame, two channels: what kind of block, how loud each band is, the spectrum (Huffman codes, their values to the power of 4/3), back from 18 lines of a band to 18 moments (36 of them overlap), and from
// 32 bands to 32 samples (a window over the last 16). Behind it, where MP3 decoders look at nothing, 200 to 400 bits: for each of 20 bands and two moments how loud the other channels are, compared with the first (five differences, coded as
// steps from band to band or from moment to moment). With these the two channels become six: spectra of 1024 samples, every 576; the sum of both, or one of them, is given the loudness of each channel band by band, and brought back.
//
// The arithmetic is the console's, in the program's order and cut off, so that what goes on into the next frame is the same to the last bit. What it does for every frame anew, though it is always the same (the angles of the transforms), is done once here.
// Transforms run over eight lines, moments or bands side by side. The Huffman trees are the module's own, with a short cut for the first eight bits.
//
// What we do not know (read() says no, before anything is written, and the original does it): bits kept back from the frame before, other rates and numbers of channels, a frame in two pieces.
#include "mp3s.h"
#include "native.h"
#include <immintrin.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace {
using V = __m128; using W = __m256;
constexpr u32 LINES = 576, BANDS = 32, SPAN = 1024, HOP = 576, KEPT = SPAN - HOP, PARTS = 20, CUES = 5; // of a granule, .., of a spectrum, samples from one spectrum to the next, those that both have, bands of the surround part, numbers for each of them
constexpr float bits(u32 v) { return std::bit_cast<float>(v); }
u32 word(const u8* p) { u32 v; memcpy(&v, p, 4); return _byteswap_ulong(v); }
s32 half(const u8* p) { u16 v; memcpy(&v, p, 2); return (s16)_byteswap_ushort(v); }
float num(const u8* p) { return bits(word(p)); }
void set(u8* p, u32 v) { v = _byteswap_ulong(v); memcpy(p, &v, 4); }
const __m256i TURN = _mm256_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
W eight(const u8* p) { return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)p), TURN)); }
void eight(u8* p, W v) { _mm256_storeu_si256((__m256i*)p, _mm256_shuffle_epi8(_mm256_castps_si256(_mm256_add_ps(v, _mm256_setzero_ps())), TURN)); }    // (+ 0: the console knows no -0)
W all(float v) { return _mm256_set1_ps(v); }
W plus(W a, W b) { return _mm256_add_ps(a, b); }
W less(W a, W b) { return _mm256_sub_ps(a, b); }
W by(W a, W b) { return _mm256_mul_ps(a, b); }
W fma(W a, W b, W c) { return _mm256_fmadd_ps(a, b, c); }
W fms(W a, W b, W c) { return _mm256_fmsub_ps(a, b, c); }
W fnms(W a, W b, W c) { return _mm256_fnmadd_ps(a, b, c); }
W neg(W a) { return _mm256_xor_ps(a, all(-0.f)); }
float fused(float a, float b, float c) { return _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(a), _mm_set_ss(b), _mm_set_ss(c))); }
float later(float v) { __asm__ volatile("" : "+x"(v)); return v; } // a number that the compiler may not calculate with beforehand: it would round
float over(float n, float d) { const float r = 1.f / d, a = n * r, e = fused(-a, d, n); return fused(e, r, a); } // n / d, as the program gets it: an estimate, and one step nearer
W over(W n, W d) { const W r = _mm256_div_ps(all(1.f), d), a = by(n, r); return fma(fnms(a, d, n), r, a); }
W root(W v) { const W r = _mm256_div_ps(all(1.f), _mm256_sqrt_ps(v)), a = by(r, v), y = fma(fnms(r, a, all(bits(0x3F800001))), by(a, all(0.5f)), a); return _mm256_and_ps(y, _mm256_cmp_ps(v, _mm256_setzero_ps(), _CMP_GT_OQ)); }
void turned(W* r) { // 8 x 8
    const W a0 = _mm256_unpacklo_ps(r[0], r[1]), a1 = _mm256_unpackhi_ps(r[0], r[1]), a2 = _mm256_unpacklo_ps(r[2], r[3]), a3 = _mm256_unpackhi_ps(r[2], r[3]), a4 = _mm256_unpacklo_ps(r[4], r[5]), a5 = _mm256_unpackhi_ps(r[4], r[5]), a6 = _mm256_unpacklo_ps(r[6], r[7]), a7 = _mm256_unpackhi_ps(r[6], r[7]);
    const W b0 = _mm256_shuffle_ps(a0, a2, 0x44), b1 = _mm256_shuffle_ps(a0, a2, 0xEE), b2 = _mm256_shuffle_ps(a1, a3, 0x44), b3 = _mm256_shuffle_ps(a1, a3, 0xEE), b4 = _mm256_shuffle_ps(a4, a6, 0x44), b5 = _mm256_shuffle_ps(a4, a6, 0xEE), b6 = _mm256_shuffle_ps(a5, a7, 0x44), b7 = _mm256_shuffle_ps(a5, a7, 0xEE);
    r[0] = _mm256_permute2f128_ps(b0, b4, 0x20); r[1] = _mm256_permute2f128_ps(b1, b5, 0x20); r[2] = _mm256_permute2f128_ps(b2, b6, 0x20); r[3] = _mm256_permute2f128_ps(b3, b7, 0x20); r[4] = _mm256_permute2f128_ps(b0, b4, 0x31); r[5] = _mm256_permute2f128_ps(b1, b5, 0x31); r[6] = _mm256_permute2f128_ps(b2, b6, 0x31); r[7] = _mm256_permute2f128_ps(b3, b7, 0x31);
}

// ---- the three transforms, taken from the module's own code as formulas of single numbers. The first: 18 lines of a band become 18 moments o (with what is left from the last time, p) and what is left for the next (n); the second the same for
// three short blocks; the third: 32 bands become 33 numbers for the window's two halves
void eighteen(W* o, W* n, const W* x, const W* p, const W* c, const W* w) {
    const W t0 = plus(x[16], x[15]), t1 = plus(x[12], x[11]), t2 = fma(t1, c[25], x[0]), t3 = plus(x[4], x[3]), t4 = plus(x[8], x[7]), t5 = by(c[23], t4), t6 = fma(c[21], t3, t5), t7 = plus(t2, t6), t8 = fma(c[27], t0, t7);
    const W t9 = plus(x[14], x[13]), t10 = plus(x[10], x[9]), t11 = plus(x[2], x[1]), t12 = plus(x[6], x[5]), t13 = by(t12, c[22]), t14 = fma(c[20], t11, t13), t15 = fma(c[24], t10, t14), t16 = fma(c[26], t9, t15), t17 = less(t8, t16);
    const W t18 = plus(x[17], x[16]), t19 = plus(x[15], x[14]), t20 = plus(t18, t19), t21 = plus(x[13], x[12]), t22 = plus(x[11], x[10]), t23 = plus(t21, t22), t24 = plus(x[1], x[0]), t25 = fma(t23, c[25], t24), t26 = plus(x[5], x[4]);
    const W t27 = plus(x[3], x[2]), t28 = plus(t26, t27), t29 = plus(x[9], x[8]), t30 = plus(x[7], x[6]), t31 = plus(t29, t30), t32 = by(c[23], t31), t33 = fma(c[21], t28, t32), t34 = plus(t25, t33), t35 = fma(c[27], t20, t34);
    const W t36 = plus(t19, t21), t37 = plus(t22, t29), t38 = plus(t27, t24), t39 = plus(t30, t26), t40 = by(t39, c[22]), t41 = fma(c[20], t38, t40), t42 = fma(c[24], t37, t41), t43 = fma(c[26], t36, t42), t44 = less(t35, t43);
    const W t45 = by(c[15], t44), t46 = less(t17, t45), t47 = fma(t46, w[0], p[0]), t48 = less(t3, t4), t49 = less(t48, t0), t50 = fms(c[25], t49, t1), t51 = plus(x[0], t50), t52 = less(t11, t10), t53 = less(t52, t9);
    const W t54 = by(c[22], t53), t55 = less(t51, t54), t56 = less(t28, t31), t57 = less(t56, t20), t58 = fms(c[25], t57, t23), t59 = plus(t24, t58), t60 = less(t38, t37), t61 = less(t60, t36), t62 = by(c[22], t61), t63 = less(t59, t62);
    const W t64 = by(c[14], t63), t65 = less(t55, t64), t66 = fma(t65, w[1], p[1]), t67 = neg(t3), t68 = by(c[21], t4), t69 = fms(c[27], t67, t68), t70 = plus(t2, t69), t71 = fma(c[23], t0, t70), t72 = fms(c[24], t11, t13);
    const W t73 = fnms(c[26], t10, t72), t74 = fma(c[20], t9, t73), t75 = less(t71, t74), t76 = neg(t28), t77 = by(c[21], t31), t78 = fms(c[27], t76, t77), t79 = plus(t25, t78), t80 = fma(c[23], t20, t79), t81 = fms(c[24], t38, t40);
    const W t82 = fnms(c[26], t37, t81), t83 = fma(c[20], t36, t82), t84 = less(t80, t83), t85 = by(c[13], t84), t86 = less(t75, t85), t87 = fma(t86, w[2], p[2]), t88 = by(c[27], t4), t89 = fma(c[23], t67, t88), t90 = plus(t2, t89);
    const W t91 = fnms(c[21], t0, t90), t92 = fms(c[26], t11, t13), t93 = fma(c[20], t10, t92), t94 = fnms(c[24], t9, t93), t95 = less(t91, t94), t96 = by(c[27], t31), t97 = fma(c[23], t76, t96), t98 = plus(t25, t97);
    const W t99 = fnms(c[21], t20, t98), t100 = fms(c[26], t38, t40), t101 = fma(c[20], t37, t100), t102 = fnms(c[24], t36, t101), t103 = less(t99, t102), t104 = by(c[12], t103), t105 = less(t95, t104), t106 = fma(t105, w[3], p[3]);
    const W t107 = less(x[0], t3), t108 = plus(t4, t107), t109 = less(t108, t1), t110 = plus(t0, t109), t111 = less(t24, t28), t112 = plus(t31, t111), t113 = less(t112, t23), t114 = plus(t20, t113), t115 = by(c[11], t114);
    const W t116 = less(t110, t115), t117 = fma(t116, w[4], p[4]), t118 = plus(t94, t91), t119 = plus(t102, t99), t120 = by(c[10], t119), t121 = less(t118, t120), t122 = fma(t121, w[5], p[5]), t123 = plus(t74, t71);
    const W t124 = plus(t83, t80), t125 = by(c[9], t124), t126 = less(t123, t125), t127 = fma(t126, w[6], p[6]), t128 = plus(t54, t51), t129 = plus(t62, t59), t130 = by(c[8], t129), t131 = less(t128, t130), t132 = fma(t131, w[7], p[7]);
    const W t133 = plus(t16, t8), t134 = plus(t43, t35), t135 = by(c[7], t134), t136 = less(t133, t135), t137 = fma(t136, w[8], p[8]), t138 = fma(t136, w[9], p[9]), t139 = fma(t131, w[10], p[10]), t140 = fma(t126, w[11], p[11]);
    const W t141 = fma(t121, w[12], p[12]), t142 = fma(t116, w[13], p[13]), t143 = fma(t105, w[14], p[14]), t144 = fma(t86, w[15], p[15]), t145 = fma(t65, w[16], p[16]), t146 = fma(t46, w[17], p[17]), t147 = plus(t17, t45);
    const W t148 = by(w[18], t147), t149 = plus(t55, t64), t150 = by(w[19], t149), t151 = plus(t75, t85), t152 = by(w[20], t151), t153 = plus(t95, t104), t154 = by(w[21], t153), t155 = plus(t110, t115), t156 = by(w[22], t155);
    const W t157 = plus(t118, t120), t158 = by(w[23], t157), t159 = plus(t123, t125), t160 = by(w[24], t159), t161 = plus(t128, t130), t162 = by(w[25], t161), t163 = plus(t133, t135), t164 = by(w[26], t163), t165 = by(w[27], t163);
    const W t166 = by(w[28], t161), t167 = by(w[29], t159), t168 = by(w[30], t157), t169 = by(w[31], t155), t170 = by(w[32], t153), t171 = by(w[33], t151), t172 = by(w[34], t149), t173 = by(w[35], t147);
    o[0] = t47; o[1] = t66; o[2] = t87; o[3] = t106; o[4] = t117; o[5] = t122; o[6] = t127; o[7] = t132; o[8] = t137; o[9] = t138; o[10] = t139; o[11] = t140; o[12] = t141; o[13] = t142; o[14] = t143; o[15] = t144; o[16] = t145; o[17] = t146;
    n[0] = t148; n[1] = t150; n[2] = t152; n[3] = t154; n[4] = t156; n[5] = t158; n[6] = t160; n[7] = t162; n[8] = t164; n[9] = t165; n[10] = t166; n[11] = t167; n[12] = t168; n[13] = t169; n[14] = t170; n[15] = t171; n[16] = t172; n[17] = t173;
}
void three_times_six(W* o, W* n, const W* x, const W* p, const W* c, const W* w) {
    const W zero = _mm256_setzero_ps();
    const W t0 = plus(x[12], x[9]), t1 = fma(t0, c[6], x[0]), t2 = plus(x[6], x[3]), t3 = by(t2, c[5]), t4 = less(t1, t3), t5 = plus(x[15], x[12]), t6 = plus(x[9], x[6]), t7 = plus(t5, t6), t8 = plus(x[3], x[0]), t9 = fma(t7, c[6], t8);
    const W t10 = plus(t6, t8), t11 = by(t10, c[5]), t12 = less(t9, t11), t13 = by(t12, c[18]), t14 = less(t4, t13), t15 = fma(t14, w[0], p[6]), t16 = less(x[0], t0), t17 = less(t8, t7), t18 = by(t17, c[17]), t19 = less(t16, t18);
    const W t20 = fma(t19, w[1], p[7]), t21 = plus(t3, t1), t22 = plus(t11, t9), t23 = by(t22, c[16]), t24 = less(t21, t23), t25 = fma(t24, w[2], p[8]), t26 = fma(t24, w[3], p[9]), t27 = fma(t19, w[4], p[10]);
    const W t28 = fma(t14, w[5], p[11]), t29 = plus(x[13], x[10]), t30 = fma(t29, c[6], x[1]), t31 = plus(x[7], x[4]), t32 = by(t31, c[5]), t33 = less(t30, t32), t34 = plus(x[16], x[13]), t35 = plus(x[10], x[7]), t36 = plus(t34, t35);
    const W t37 = plus(x[4], x[1]), t38 = fma(t36, c[6], t37), t39 = plus(t35, t37), t40 = by(t39, c[5]), t41 = less(t38, t40), t42 = by(t41, c[18]), t43 = less(t33, t42), t44 = plus(t4, t13), t45 = fma(t44, w[6], p[12]);
    const W t46 = fma(t43, w[0], t45), t47 = less(x[1], t29), t48 = less(t37, t36), t49 = by(t48, c[17]), t50 = less(t47, t49), t51 = plus(t16, t18), t52 = fma(t51, w[7], p[13]), t53 = fma(t50, w[1], t52), t54 = plus(t32, t30);
    const W t55 = plus(t40, t38), t56 = by(t55, c[16]), t57 = less(t54, t56), t58 = plus(t21, t23), t59 = fma(t58, w[8], p[14]), t60 = fma(t57, w[2], t59), t61 = fma(t58, w[9], p[15]), t62 = fma(t57, w[3], t61);
    const W t63 = fma(t51, w[10], p[16]), t64 = fma(t50, w[4], t63), t65 = fma(t44, w[11], p[17]), t66 = fma(t43, w[5], t65), t67 = plus(x[14], x[11]), t68 = fma(t67, c[6], x[2]), t69 = plus(x[8], x[5]), t70 = by(t69, c[5]);
    const W t71 = less(t68, t70), t72 = plus(x[17], x[14]), t73 = plus(x[11], x[8]), t74 = plus(t72, t73), t75 = plus(x[5], x[2]), t76 = fma(t74, c[6], t75), t77 = plus(t73, t75), t78 = by(t77, c[5]), t79 = less(t76, t78);
    const W t80 = by(t79, c[18]), t81 = less(t71, t80), t82 = plus(t33, t42), t83 = by(t82, w[6]), t84 = fma(t81, w[0], t83), t85 = less(x[2], t67), t86 = less(t75, t74), t87 = by(t86, c[17]), t88 = less(t85, t87), t89 = plus(t47, t49);
    const W t90 = by(t89, w[7]), t91 = fma(t88, w[1], t90), t92 = plus(t70, t68), t93 = plus(t78, t76), t94 = by(t93, c[16]), t95 = less(t92, t94), t96 = plus(t54, t56), t97 = by(t96, w[8]), t98 = fma(t95, w[2], t97);
    const W t99 = by(t96, w[9]), t100 = fma(t95, w[3], t99), t101 = by(t89, w[10]), t102 = fma(t88, w[4], t101), t103 = by(t82, w[11]), t104 = fma(t81, w[5], t103), t105 = plus(t71, t80), t106 = by(t105, w[6]), t107 = plus(t85, t87);
    const W t108 = by(t107, w[7]), t109 = plus(t92, t94), t110 = by(t109, w[8]), t111 = by(t109, w[9]), t112 = by(t107, w[10]), t113 = by(t105, w[11]);
    o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; o[3] = p[3]; o[4] = p[4]; o[5] = p[5]; o[6] = t15; o[7] = t20; o[8] = t25; o[9] = t26; o[10] = t27; o[11] = t28; o[12] = t46; o[13] = t53; o[14] = t60; o[15] = t62; o[16] = t64; o[17] = t66;
    n[0] = t84; n[1] = t91; n[2] = t98; n[3] = t100; n[4] = t102; n[5] = t104; n[6] = t106; n[7] = t108; n[8] = t110; n[9] = t111; n[10] = t112; n[11] = t113; n[12] = zero; n[13] = zero; n[14] = zero; n[15] = zero; n[16] = zero; n[17] = zero;
}
void thirty_two(W* a, W* b, const W* x, const W* c) {
    const W t0 = plus(x[0], x[31]), t1 = plus(x[15], x[16]), t2 = plus(t0, t1), t3 = plus(x[7], x[24]), t4 = plus(x[8], x[23]), t5 = plus(t3, t4), t6 = plus(t2, t5), t7 = plus(x[3], x[28]), t8 = plus(x[12], x[19]), t9 = plus(t7, t8);
    const W t10 = plus(x[4], x[27]), t11 = plus(x[11], x[20]), t12 = plus(t10, t11), t13 = plus(t9, t12), t14 = plus(t6, t13), t16 = plus(x[1], x[30]), t17 = plus(x[14], x[17]), t18 = plus(t16, t17), t19 = plus(x[6], x[25]);
    const W t20 = plus(x[9], x[22]), t21 = plus(t19, t20), t22 = plus(t18, t21), t23 = plus(x[2], x[29]), t24 = plus(x[13], x[18]), t25 = plus(t23, t24), t26 = plus(x[5], x[26]), t27 = plus(x[10], x[21]), t28 = plus(t26, t27);
    const W t29 = plus(t25, t28), t30 = plus(t22, t29), t32 = less(t14, t30), t33 = by(t32, c[30]), t34 = less(x[15], x[16]), t35 = by(t34, c[0]), t36 = less(x[0], x[31]), t37 = by(t36, c[15]), t38 = plus(t35, t37);
    const W t39 = less(x[8], x[23]), t40 = by(t39, c[7]), t41 = less(x[7], x[24]), t42 = by(t41, c[8]), t43 = plus(t40, t42), t44 = plus(t38, t43), t45 = less(x[12], x[19]), t46 = by(t45, c[3]), t47 = less(x[3], x[28]);
    const W t48 = by(t47, c[12]), t49 = plus(t46, t48), t50 = less(x[11], x[20]), t51 = by(t50, c[4]), t52 = less(x[4], x[27]), t53 = by(t52, c[11]), t54 = plus(t51, t53), t55 = plus(t49, t54), t56 = plus(t44, t55);
    const W t58 = less(x[14], x[17]), t59 = by(t58, c[1]), t60 = less(x[1], x[30]), t61 = by(t60, c[14]), t62 = plus(t59, t61), t63 = less(x[9], x[22]), t64 = by(t63, c[6]), t65 = less(x[6], x[25]), t66 = by(t65, c[9]);
    const W t67 = plus(t64, t66), t68 = plus(t62, t67), t69 = less(x[13], x[18]), t70 = by(t69, c[2]), t71 = less(x[2], x[29]), t72 = by(t71, c[13]), t73 = plus(t70, t72), t74 = less(x[10], x[21]), t75 = by(t74, c[5]);
    const W t76 = less(x[5], x[26]), t77 = by(t76, c[10]), t78 = plus(t75, t77), t79 = plus(t73, t78), t80 = plus(t68, t79), t82 = less(t56, t80), t83 = by(t82, c[30]), t84 = less(t42, t40), t85 = by(t84, c[16]), t86 = less(t37, t35);
    const W t87 = by(t86, c[23]), t88 = plus(t85, t87), t89 = less(t53, t51), t90 = by(t89, c[19]), t91 = less(t48, t46), t92 = by(t91, c[20]), t93 = plus(t90, t92), t94 = plus(t88, t93), t96 = less(t66, t64), t97 = by(t96, c[17]);
    const W t98 = less(t61, t59), t99 = by(t98, c[22]), t100 = plus(t97, t99), t101 = less(t77, t75), t102 = by(t101, c[18]), t103 = less(t72, t70), t104 = by(t103, c[21]), t105 = plus(t102, t104), t106 = plus(t100, t105);
    const W t108 = less(t94, t106), t109 = by(t108, c[30]), t110 = less(t92, t90), t111 = by(t110, c[24]), t112 = less(t87, t85), t113 = by(t112, c[27]), t114 = plus(t111, t113), t116 = less(t104, t102), t117 = by(t116, c[25]);
    const W t118 = less(t99, t97), t119 = by(t118, c[26]), t120 = plus(t117, t119), t122 = less(t114, t120), t123 = by(t122, c[30]), t124 = less(t113, t111), t125 = by(t124, c[28]), t126 = less(t119, t117), t127 = by(t126, c[29]);
    const W t128 = plus(t125, t127), t130 = less(t125, t127), t131 = by(t130, c[30]), t132 = plus(t128, t131), t133 = plus(t123, t132), t134 = plus(t109, t133), t135 = plus(t83, t134), t136 = less(t3, t4), t137 = by(t136, c[16]);
    const W t138 = less(t0, t1), t139 = by(t138, c[23]), t140 = plus(t137, t139), t141 = less(t10, t11), t142 = by(t141, c[19]), t143 = less(t7, t8), t144 = by(t143, c[20]), t145 = plus(t142, t144), t146 = plus(t140, t145);
    const W t148 = less(t19, t20), t149 = by(t148, c[17]), t150 = less(t16, t17), t151 = by(t150, c[22]), t152 = plus(t149, t151), t153 = less(t26, t27), t154 = by(t153, c[18]), t155 = less(t23, t24), t156 = by(t155, c[21]);
    const W t157 = plus(t154, t156), t158 = plus(t152, t157), t160 = less(t146, t158), t161 = by(t160, c[30]), t162 = less(t144, t142), t163 = by(t162, c[24]), t164 = less(t139, t137), t165 = by(t164, c[27]), t166 = plus(t163, t165);
    const W t168 = less(t156, t154), t169 = by(t168, c[25]), t170 = less(t151, t149), t171 = by(t170, c[26]), t172 = plus(t169, t171), t174 = less(t166, t172), t175 = by(t174, c[30]), t176 = less(t165, t163), t177 = by(t176, c[28]);
    const W t178 = less(t171, t169), t179 = by(t178, c[29]), t180 = plus(t177, t179), t182 = less(t177, t179), t183 = by(t182, c[30]), t184 = plus(t180, t183), t185 = plus(t175, t184), t186 = plus(t161, t185), t187 = less(t49, t54);
    const W t188 = by(t187, c[24]), t189 = less(t38, t43), t190 = by(t189, c[27]), t191 = plus(t188, t190), t193 = less(t73, t78), t194 = by(t193, c[25]), t195 = less(t62, t67), t196 = by(t195, c[26]), t197 = plus(t194, t196);
    const W t199 = less(t191, t197), t200 = by(t199, c[30]), t201 = less(t190, t188), t202 = by(t201, c[28]), t203 = less(t196, t194), t204 = by(t203, c[29]), t205 = plus(t202, t204), t207 = less(t202, t204), t208 = by(t207, c[30]);
    const W t209 = plus(t205, t208), t210 = plus(t200, t209), t211 = plus(t210, t134), t212 = less(t9, t12), t213 = by(t212, c[24]), t214 = less(t2, t5), t215 = by(t214, c[27]), t216 = plus(t213, t215), t218 = less(t25, t28);
    const W t219 = by(t218, c[25]), t220 = less(t18, t21), t221 = by(t220, c[26]), t222 = plus(t219, t221), t224 = less(t216, t222), t225 = by(t224, c[30]), t226 = less(t215, t213), t227 = by(t226, c[28]), t228 = less(t221, t219);
    const W t229 = by(t228, c[29]), t230 = plus(t227, t229), t232 = less(t227, t229), t233 = by(t232, c[30]), t234 = plus(t230, t233), t235 = plus(t225, t234), t236 = less(t88, t93), t237 = by(t236, c[28]), t238 = less(t100, t105);
    const W t239 = by(t238, c[29]), t240 = plus(t237, t239), t242 = less(t237, t239), t243 = by(t242, c[30]), t244 = plus(t240, t243), t245 = plus(t244, t133), t246 = plus(t210, t245), t247 = less(t140, t145), t248 = by(t247, c[28]);
    const W t249 = less(t152, t157), t250 = by(t249, c[29]), t251 = plus(t248, t250), t253 = less(t248, t250), t254 = by(t253, c[30]), t255 = plus(t251, t254), t256 = plus(t255, t185), t257 = less(t44, t55), t258 = by(t257, c[28]);
    const W t259 = less(t68, t79), t260 = by(t259, c[29]), t261 = plus(t258, t260), t263 = less(t258, t260), t264 = by(t263, c[30]), t265 = plus(t261, t264), t266 = plus(t265, t245), t267 = less(t6, t13), t268 = by(t267, c[28]);
    const W t269 = less(t22, t29), t270 = by(t269, c[29]), t271 = plus(t268, t270), t273 = less(t268, t270), t274 = by(t273, c[30]), t275 = plus(t271, t274), t276 = plus(t114, t120), t278 = plus(t276, t132), t279 = plus(t244, t278);
    const W t280 = plus(t265, t279), t281 = plus(t166, t172), t283 = plus(t281, t184), t284 = plus(t255, t283), t285 = plus(t191, t197), t287 = plus(t285, t209), t288 = plus(t287, t279), t289 = plus(t216, t222), t291 = plus(t289, t234);
    const W t292 = plus(t94, t106), t294 = plus(t292, t278), t295 = plus(t287, t294), t296 = plus(t146, t158), t298 = plus(t296, t283), t299 = plus(t56, t80), t301 = plus(t299, t294), t302 = plus(t14, t30), t304 = plus(t123, t131);
    const W t305 = plus(t109, t304), t306 = plus(t83, t305), t307 = plus(t175, t183), t308 = plus(t161, t307), t309 = plus(t200, t208), t310 = plus(t309, t305), t311 = plus(t225, t233), t312 = plus(t243, t304), t313 = plus(t309, t312);
    const W t314 = plus(t254, t307), t315 = plus(t264, t312), t316 = plus(t243, t131), t317 = plus(t264, t316), t318 = plus(t254, t183), t319 = plus(t208, t316), t320 = plus(t208, t131);
    a[0] = t33; a[1] = t135; a[2] = t186; a[3] = t211; a[4] = t235; a[5] = t246; a[6] = t256; a[7] = t266; a[8] = t275; a[9] = t280; a[10] = t284; a[11] = t288; a[12] = t291; a[13] = t295; a[14] = t298; a[15] = t301; a[16] = t302;
    b[0] = t33; b[1] = t306; b[2] = t308; b[3] = t310; b[4] = t311; b[5] = t313; b[6] = t314; b[7] = t315; b[8] = t274; b[9] = t317; b[10] = t318; b[11] = t319; b[12] = t233; b[13] = t320; b[14] = t183; b[15] = t131;
}

// ---- what the module knows by heart
struct Tree { u32 more; const u8* root; u16 quick[256]; }; // more: bits behind a 15. quick, by the first eight bits: how many of them << 8 | the two values, or 8000 | where in the tree to go on
struct Known {
    const u8 *tables, *module; alignas(64) float power[256], gain[384], window[LINES], mirrored[LINES]; W shape[4][36], c36[28], c32[31]; alignas(32) float ca[8], cs[8], turn[4][6 * 256]; Tree tree[32];
    Known(const u8* t, const u8* m); bool of(const mp3s::Song& s) const { return s.tables == tables && s.module == module; }
};
constexpr u32 GAIN = 0x2B2C, LOWEST = 256; // where in the tables a loudness of 0 is, and how many softer ones we have
Known::Known(const u8* t, const u8* m) : tables(t), module(m) {
    for (u32 i = 0; i < 256; i++) power[i] = num(t + 0x1E6C + i * 4); for (u32 i = 0; i < 384; i++) gain[i] = num(t + GAIN - LOWEST * 4 + i * 4); for (u32 i = 0; i < 544; i++) window[i] = num(t + 0x1570 + i * 4); for (u32 i = 0; i < 544; i++) mirrored[i] = window[543 - i];
    for (u32 k = 0; k < 4; k++) for (u32 i = 0; i < 36; i++) { const float a = num(t + 0x22AC + k * 0x90 + i * 4), b = num(t + 0x24EC + k * 0x90 + i * 4); shape[k][i] = _mm256_setr_ps(a, b, a, b, a, b, a, b); } // (every other band is upside down)
    for (u32 i = 0; i < 28; i++) c36[i] = all(num(t + 0x2D00 + i * 4)); for (u32 i = 0; i < 31; i++) c32[i] = all(num(t + 0x1DF0 + i * 4)); for (u32 i = 0; i < 8; i++) { ca[i] = num(t + 0x226C + i * 4); cs[i] = num(t + 0x228C + i * 4); }
    static const u16 at[32] = { 0, 2, 0x10, 0x32, 0, 0x54, 0x92, 0xD0, 0x15E, 0x1EC, 0x27A, 0x378, 0x476, 0x574, 0, 0x972, 0xD70, 0xD70, 0xD70, 0xD70, 0xD70, 0xD70, 0xD70, 0xD70, 0x116E, 0x116E, 0x116E, 0x116E, 0x116E, 0x116E, 0x116E, 0x116E };
    for (u32 k = 0; k < 32; k++) {
        Tree& r = tree[k]; r.more = word(m + 0x13600 + k * 8); r.root = t + at[k];
        for (u32 v = 0; v < 256; v++) { const u8* p = r.root; s32 n = half(p); u32 d = 0; while (n < 0 && d < 8) { p += 2; if (v << d & 128) p -= 2 * n; n = half(p); d++; } r.quick[v] = (u16)(n < 0 ? 0x8000 | (p - t) >> 1 : d << 8 | n); }
    }
    for (u32 k = 0, q = 256; k < 4; k++, q >>= 2) { // the angles: for each of q places three cosines and three sines, downwards
        const float step = over(later(bits(0x40C90FDA)), (float)(4 * q)); for (u32 i = 0; i < q; i++) for (u32 h = 0; h < 3; h++) {
            const float a = (float)(i * (h + 1)) * step; const int n = (int)(a * bits(0x3F22F983) + 0.5f); const float f = (float)n, x = fused(-f, bits(0x33A22168), fused(-f, bits(0x3FC90FD9), a)), x2 = x * x;
            const float c = fused(fused(fused(x2, bits(0xBAB24992), bits(0x3D2AA035)), x2, bits(0xBEFFFFDF)), x2, 1.f), s = fused(fused(fused(x2, bits(0xB94C8C6D), bits(0x3C088342)), x2, bits(0xBE2AAAA1)), x2 * x, x);
            const float sine = n & 1 ? c : s, cosine = n + 1 & 1 ? c : s; turn[k][h * 2 * q + i] = n + 1 & 2 ? -cosine : cosine; turn[k][h * 2 * q + q + i] = n & 2 ? sine : -sine; }
    }
}

struct Spectrum { alignas(64) float re[SPAN + 16], im[SPAN + 16]; };
struct Granule { u32 bits, values, shift, second, gain, how, kind, mixed, softer[3], table[3], from[2], pre; u32 bands; }; // the length of its part of the frame, how many of its lines are in pairs, .., which of the two tables for the quarters, .., .., the kind of block (2: three short ones, or that but for the first two bands; softer: each of them), .. of the three regions, where they begin, ..; bands in which there is something
struct Work {
    alignas(64) float line[2][2][LINES], core[0x900], sound[2][mp3s::FRAME]; W moment[18][4]; Granule part[2][2]; const u8* after; u32 sum; // the spectrum; what goes on (first what the bands left, then the window's last 16 moments); two channels
    // the surround part: which channels are there, the cues of both moments, the steps they came in, those of the last frame
    u32 there[2], turned_, first, second; s32 cue[2][CUES][PARTS], step[2][CUES][PARTS], before[CUES][PARTS];
    Spectrum left, right, both, made;
};
Work& work() { static thread_local Work* const w = new (_mm_malloc(sizeof(Work), 64)) Work; return *w; }

// ---- reading
float large(u32 n) { // n to the power of 4/3 for what is not in the table, as the console's library works it out
    const float y = (float)n; const u32 u = std::bit_cast<u32>(y); float m = bits((u & 0x807FFFFF) | 0x3F000000); int e = (int)(u >> 23) - 126; if (bits(0x3F3504F3) > m) { m += m; e--; } const float a = m + 1.f, b = m - 1.f, r = 1.f / a, d = b * r, q = fused(fused(-a, r, bits(0x3F800001)), d, d), q2 = q * q;
    const float t = q * fused(fused(fused(q2, bits(0x3E990214), bits(0x3ECCAE10)), q2, bits(0x3F2AAABF)), q2, -b), l = fused(b, bits(0x3FB8AA3A), (float)e) + fused(b, bits(0x32A5705F), t * bits(0x3FB8AA3B)), x = bits(0x3FAAAAAA) * l; const int i = (int)(x + bits(0x3F7FFFFF)); const float p = ((float)i - x) * bits(0x3F317217), p2 = p * p;
    const float c = fused(p, fused(p, fused(p, bits(0xB9142E40), bits(0x3AAE4F6F)), bits(0xBC08026D)), bits(0x3D2AA0E5)), f = fused(p, fused(p, fused(p, bits(0xBE2AAA4F), bits(0x3EFFFFFD)), -1.f), 1.f); return fused(p2 * p2, c, f) * bits((u32)(i + 127) << 23);
}
struct Bits { const u8* p; u32 at = 0; u64 next() const { u64 v; memcpy(&v, p + (at >> 3), 8); return _byteswap_uint64(v) << (at & 7); } u32 get(u32 n) { const u32 v = (word(p + (at >> 3)) >> 8 << (at & 7) & 0xFFFFFF) >> (24 - n); at += n; return v; } }; // get: up to 17 (of more the last ones are 0, as with the original)
bool spectrum(const Known& k, const u8* p, u32& at, u32 over_, Granule& g, u32 sum, const u8* part, float* x) { // the loudness of each band (part), then the lines: pairs, then quarters
    const float* const gains = k.gain + LOWEST - g.gain + sum; const u32 end = at + g.bits; u32 band = 0, left = 0; s32 last[4] = { -1, -1, -1, -1 }, now = 0; float gain = 0; u32 which = 3, apart = 1; const bool three = g.kind == 2; float* const first = x; Bits b{ p, at };
    static const u8 usual[22] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 3, 3, 2, 0 };
    // which lines come next. Short blocks: a band of the first, of the second, of the third, and their lines lie in turns
    const u32 other = g.mixed ? 0 : 1; const u8 *const wide = k.module + (three ? other ? 0x10950 : 0x107F0 : 0x110E0), *const begins = k.module + (other ? 0x10D60 : 0x10AB0), *const whose = k.module + (other ? 0x11050 : 0x11020), *const number = k.module + (other ? 0x110B0 : 0x11080); if (three && g.mixed) last[0] = last[1] = last[2] = 2;
    auto next_band = [&] { left = wide[band]; if (three) { which = whose[band]; apart = which == 3 ? 1 : 3; now = number[band]; x = first + half(begins + band * 2); gain = gains[(which == 3 ? 0 : g.softer[which] * 8) + (part[band] << g.shift)]; } else if (band == 21) { gain = 0; now = 21; } else { gain = gains[(part[band] + (g.pre ? usual[band] : 0)) << g.shift]; now = band; } band++; };
    memset(x, 0, LINES * 4); const u32 parts[3] = { std::min(g.values, g.from[0]), g.values > g.from[0] ? std::min(g.values, g.from[1]) - g.from[0] : 0, g.values > g.from[1] ? g.values - g.from[1] : 0 };
    for (u32 r = 0; r < 3; r++) {
        const Tree& t = k.tree[g.table[r]]; for (u32 n = parts[r]; n; n--) {
            if (!left) next_band(); left--; u64 v = b.next(); u32 used, e = t.quick[v >> 56]; if (e & 0x8000) { const u8* q = k.tables + (e & 0x7FFF) * 2; s32 h = half(q); used = 8; while (h < 0) { q += 2; if (v << used >> 63) q -= 2 * h; h = half(q); used++; if (used > 24) return native::no("music: a code that is too long"); } e = (u32)h; } else { used = e >> 8; e &= 255; }
            v <<= used; if (e) last[which] = now; const u32 two[2] = { e >> 4, e & 15 };
            for (u32 m : two) { if (m == 15 && t.more) { m += (u32)(v >> (64 - t.more)); v <<= t.more; used += t.more; } float y = m > 255 ? large(m) : k.power[m]; if (m) { if (v >> 63) y = -y; v <<= 1; used++; } *x = y * gain; x += apart; } b.at += used; if (b.at > over_) return native::no("music: lines behind the frame"); // (behind the frame)
        }
    }
    // the quarters: four lines, each 0 or 1, until the bits or the lines are used up
    bool out = false; for (u32 n = (LINES / 2 - g.values) / 2; n; n--) {
        if (out = (s32)(end - b.at) <= 0; out) break;
        u64 v = b.next(); u32 some; if (g.second) { b.at += 4; some = ~(u32)(v >> 60) & 15; } else { static const u8 code[32] = { 0xB6, 0xF6, 0xD6, 0xE6, 0x76, 0x56, 0x95, 0x95, 0x65, 0x65, 0x35, 0x35, 0xA5, 0xA5, 0xC5, 0xC5, 0x24, 0x24, 0x24, 0x24, 0x14, 0x14, 0x14, 0x14, 0x44, 0x44, 0x44, 0x44, 0x84, 0x84, 0x84, 0x84 }; const u32 e = v >> 63 ? 1 : code[v >> 58]; b.at += e & 15; some = e >> 4; }
        if (out = (g.second || three) && (s32)(end - b.at) <= 0; out) break; v = b.next();
        for (u32 q = 0; q < 4; q++) { if (!(q & 1)) { if (!left) next_band(); left--; } if (some & 8 >> q) { if ((s32)(end - b.at) <= 0) return native::no("music: bits that end within a quarter"); *x = v >> 63 ? -gain : gain; v <<= 1; b.at++; last[which] = now; } x += apart; } // (the bits end within a quarter: that was not seen)
    }
    at = end + (!out && b.at > end && b.at - end & 7 ? 8 : 0); // (where the next one begins. If this one took more bits than it has and did not notice, the original is off by a byte)
    const s32 most = std::max({ last[0], last[1], last[2] }); g.bands = word(k.tables + (three && most >= 0 ? 0x30B8 + (most + 1) * 4 : 0x2D7C + (last[3] + 1) * 4)); return g.bands <= BANDS || native::no("music: more bands than there are");
}

// The cues: numbers -8 to 8 in pairs, by a tree for each largest number (2, 4, 6, 8) and each way they were made
bool pairs(Bits& b, const u8* tree, u32 most, s32* to, u32 count, u32 each) {
    static const u8 from[5] = { 0, 0, 16, 64, 160 }; tree += from[most / 2]; for (u32 k = 0; k < count; k += each, to += each * 2) {
        s32 n = 0; do { const u32 at = n * 2 + b.get(1); n = most == 8 ? half(tree + at * 2) : (s8)tree[at]; } while (n > 0); if (!n) return native::no("music: a cue without a code"); // (0: a pair for which there is no code)
        const s32 a = ~n >> 4, c = ~n & 15, sum = a + c, diff = a - c; s32 x = sum, y = diff; if (sum > (s32)most) { x = 2 * most - sum + 1; y = -diff; } if (x + y && b.get(1)) { x = -x; y = -y; } if (x != y && b.get(1)) std::swap(x, y); to[0] = x; to[1] = y;
    } return true;
}
bool cues(Bits& b, Work& w, const u8* module, u32 parts) {
    w.there[0] = b.get(6); w.there[1] = b.get(6); const u32 old = b.get(1); bool plain[CUES], every = true; for (bool& p : plain) every &= p = b.get(1); const bool backwards = !every && b.get(1); u32 how[2][CUES] = {};
    for (u32 j = 0; j < CUES; j++) {
        const u32 n = j == 2 ? 1 : parts;
        if (plain[j]) { static const u8 size[6] = { 0, 4, 7, 10, 13, 16 }; for (u32 at = 0, left = n * 2; left;) { const u32 m = std::min(left, 5u); u32 v = b.get(size[m]); for (u32 q = m; q--; v /= 9) w.cue[at + q & 1][j][at + q >> 1] = v % 9; at += m; left -= m; } continue; } // five numbers 0 to 8 in 16 bits
        const u32 f0 = !old || backwards ? b.get(1) : 0, f1 = backwards ? 0 : b.get(1); how[0][j] = f0; how[1][j] = f1; const bool time = n & 1 || b.get(1); const u32 most = b.get(2) * 2 + 2; s32 t[PARTS * 2 + 2];
        if (time) { if (!pairs(b, module + 0x11770 + 960 * (f0 | f1), most, t, n, 1)) return false; for (u32 p = 0; p < n; p++) { w.step[0][j][p] = t[p * 2]; w.step[1][j][p] = t[p * 2 + 1]; } }
        else for (u32 f = 0; f < 2; f++) { if (!pairs(b, module + 0x11590 + 960 * (f ? f1 : f0), most, t, n, 2)) return false; for (u32 p = 0; p < n; p += 2) { w.step[f][j][p] = t[p * 2]; w.step[f][j][p + 1] = t[p * 2 + 1]; } }
    }
    for (u32 i = 0; i < 2; i++) { // steps from band to band, or from the moment before (or behind)
        const u32 f = backwards ? 1 - i : i; for (u32 j = 0; j < CUES; j++) if (!plain[j]) { const u32 n = j == 2 ? 1 : parts; s32* const q = w.cue[f][j]; const s32* const d = w.step[f][j];
            if (!how[f][j]) { s32 v = 4; for (u32 p = 0; p < n; p++) q[p] = v += d[p]; } else if (backwards) { if (f) return native::no("music: cues from behind"); for (u32 p = 0; p < n; p++) q[p] = w.cue[1][j][p] - d[p]; } else { const s32* const a = f ? w.cue[0][j] : w.before[j]; for (u32 p = 0; p < n; p++) q[p] = a[p] + d[p]; } for (u32 p = 0; p < n; p++) if ((u32)q[p] > 8) return native::no("music: a cue out of range"); }
    }
    for (u32 j = 0; j < CUES; j++) memcpy(w.before[j], w.cue[1][j], (j == 2 ? 1 : parts) * 4);
    for (auto& c : w.cue) { // twice as fine: a bit for each that is not in the middle
        u32 n[CUES], sum = 0; for (u32 j = 0; j < CUES; j++) { n[j] = 0; for (u32 p = 0; p < (j == 2 ? 1 : parts); p++) n[j] += c[j][p] != 4; sum += n[j]; } const bool finer = sum && b.get(1);
        for (u32 j = 0; j < CUES; j++) { const u32 v = finer ? b.get(n[j]) : 0; u32 at = n[j] - 1; for (u32 p = 0; p < (j == 2 ? 1 : parts); p++) { s32 q = 2 * c[j][p]; if (q != 8) { const s32 f = at < 32 ? v >> at & 1 : 0; q += q > 7 ? -f : f; at--; } c[j][p] = std::clamp(q, 0, 17); } }
    }
    return true;
}
}

static const Known& known(const mp3s::Song& s) { static const Known k(s.tables, s.module); return k; }
bool mp3s::read(const Song& s) {
    const Known& k = known(s); Work& w = work(); const u8 *const f = s.frame, *const kind = s.kind; if (!k.of(s)) return native::no("music: other tables");
    // the song: six channels, 44100, how fast each channel's loudness and the cues follow, 3 .., spectra every 576 samples, two channels and one more
    if (word(kind) != CHANNELS || word(kind + 4) != 44100 || word(kind + 0x10) != 3 || word(kind + 0x14) != HOP || word(kind + 0x1C) != HOP || word(kind + 0x20) != 2 || word(s.bands + 0x110C) != PARTS) return native::no("music of another kind");
    const u32 h = word(f); if (h >> 17 != 0x7FFD || !(h >> 16 & 1) || (h >> 10 & 3) || (h >> 12 & 15) == 15 || !(h >> 12 & 15) || (h >> 6 & 3) == 3) return native::no("music: a frame's head"); // MPEG 1, layer 3, no check sum, 44100, two channels
    const u32 joint = (h >> 6 & 3) == 1 ? h >> 4 & 3 : 0; if (joint & 1) return native::no("music: loudness from an angle"); // (2: their sum and their difference)
    w.sum = joint; static const u16 rates[15] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 }; const u32 size = 144000 * rates[h >> 12 & 15] / 44100 + (h >> 9 & 1); if (size > s.size || size < 0x204) return native::no("music: a frame's size");
    Bits b{ f, 32 }; if (b.get(9)) return native::no("music: bits of the frame before"); b.get(3); u32 same[2]; for (u32& v : same) v = b.get(4); u32 total = 0; const u8* const edge = s.module + 0x112F0;
    for (u32 g = 0; g < 2; g++) for (u32 c = 0; c < 2; c++) {
        Granule& p = w.part[g][c]; p = {}; p.bits = b.get(12); p.values = b.get(9); p.gain = b.get(8); p.how = b.get(4);
        if (b.get(1)) { p.kind = b.get(2); p.mixed = b.get(1); if (!p.kind) return native::no("music: a block of kind 0"); for (u32 t = 0; t < 2; t++) p.table[t] = b.get(5); for (u32& t : p.softer) t = b.get(3); p.from[0] = 18; p.from[1] = LINES / 2; }
        else { for (u32& t : p.table) t = b.get(5); const u32 r0 = b.get(4), r1 = b.get(3); p.from[0] = half(edge + 2 * (r0 + 1)) >> 1; p.from[1] = half(edge + 2 * (r0 + r1 + 2)) >> 1; } p.pre = b.get(1); p.shift = b.get(1) + 1; p.second = b.get(1);
        if (p.values > LINES / 2) return native::no("music: more lines than there are"); total += p.bits;
    }
    if (b.at != 36 * 8 || 36 + (total + 7 >> 3) + 8 > s.size) return native::no("music: more bits than the frame has"); const u8* const core = s.core; __m256i most = _mm256_setzero_si256(); const __m256i plain = _mm256_set1_epi32(0x7FFFFFFF);
    for (u32 i = 0; i < 0x900; i += 8) { const W v = eight(core + i * 4); _mm256_store_ps(w.core + i, v); most = _mm256_max_epi32(most, _mm256_and_si256(_mm256_castps_si256(v), plain)); } if (_mm256_movemask_epi8(_mm256_cmpgt_epi32(most, _mm256_set1_epi32(0x53800000)))) return native::no("music: numbers too large");
    // each channel's part: how loud 21 bands are (or 12 for each of three short blocks), with so many bits each; of the second half perhaps the same as before; then its lines
    u8 part[40] = {}; for (u32 g = 0, at = 36 * 8; g < 2; g++) for (u32 c = 0; c < 2; c++) {
        Granule& p = w.part[g][c]; const u32 one = s.module[0x112E0 + p.how], two = s.module[0x112D0 + p.how]; b.at = at; static const u8 group[5] = { 0, 6, 11, 16, 21 };
        if (p.kind == 2) { const u32 low = p.mixed ? 17 : 18; for (u32 i = 0; i < low + 18; i++) { const u32 n = i < low ? one : two; part[i] = n ? (u8)b.get(n) : 0; } part[low + 18] = part[low + 19] = part[low + 20] = 0; }
        else { part[21] = 0; for (u32 q = 0; q < 4; q++) if (!g || !(same[c] & 8 >> q)) for (u32 i = group[q]; i < group[q + 1]; i++) { const u32 n = i < 11 ? one : two; part[i] = n ? (u8)b.get(n) : 0; } }
        p.bits -= b.at - at; at = b.at; if ((s32)p.bits < 0) return native::no("music: fewer bits than its bands take"); if (!spectrum(k, f, at, s.size * 8, p, joint, part, w.line[g][c])) return false;
    }
    // behind it: CF 3x .. .., then the cues
    w.after = f + size - 0x200; const u8* const q = f + 36 + (total + 7 >> 3); if (q[0] != 0xCF || q[1] >> 4 != 3) return native::no("music: no surround part"); b = { q + 4 }; b.get(1); w.turned_ = b.get(1); if (w.turned_ != word(s.own + 0xEC)) return native::no("music: the surround part turned"); w.first = b.get(1); if (w.first) { if (b.get(3)) return native::no("music: the surround part's beginning"); w.second = b.get(6); if (w.second == 1 || w.second == 2) return native::no("music: the surround part's beginning"); } else return native::no("music: the surround part's beginning");
    const u8* const r = s.room; for (u32 i = 0; i < 2 * CUES * PARTS; i++) { w.cue[0][0][i] = (s32)word(r + 0x2088 + i * 4); w.step[0][0][i] = (s32)word(r + 0x23A8 + i * 4); } for (u32 i = 0; i < CUES * PARTS; i++) w.before[0][i] = (s32)word(r + 0x26C8 + i * 4);
    return cues(b, w, s.module, PARTS) && (b.p + (b.at + 7 >> 3) <= f + s.size || native::no("music: cues behind the frame"));
}

namespace {
// ---- the MP3 part
void bands(const Known& k, float* x, float* left, const Granule& g, W moment[18][4]) { // 32 bands of 18 lines -> 18 moments of 32 bands
    const bool three = g.kind == 2; for (u32 n = 1, end = three ? g.mixed ? 2 : 0 : g.bands; n < end; n++) { float* const b = x + n * 18; const __m256i turn = _mm256_setr_epi32(7, 6, 5, 4, 3, 2, 1, 0); const W u = _mm256_loadu_ps(b), d = _mm256_permutevar8x32_ps(_mm256_loadu_ps(b - 8), turn), ca = _mm256_load_ps(k.ca), cs = _mm256_load_ps(k.cs); _mm256_storeu_ps(b - 8, _mm256_permutevar8x32_ps(fms(d, cs, by(u, ca)), turn)); _mm256_storeu_ps(b, fma(u, cs, by(d, ca))); }
    if (const u32 end = g.bands + 1 & ~1u; end & 7) memset(x + end * 18, 0, (8 - (end & 7)) * 18 * 4); // (the sum of two channels may reach further than the first one is said to)
    auto across = [](const float* f, W* o) { for (u32 i = 0; i < 16; i += 8) { for (u32 q = 0; q < 8; q++) o[i + q] = _mm256_loadu_ps(f + q * 18 + i); turned(o + i); } for (u32 i = 16; i < 18; i++) o[i] = _mm256_setr_ps(f[i], f[i + 18], f[i + 36], f[i + 54], f[i + 72], f[i + 90], f[i + 108], f[i + 126]); };
    for (u32 n = 0; n < 4; n++) {
        W p[18], o[18]; float* const l = left + n * 144; across(l, p); if (n * 8 >= g.bands && (n || !g.mixed)) { for (u32 i = 0; i < 18; i++) moment[i][n] = p[i]; memset(l, 0, 144 * 4); continue; }
        W y[18], next[24]; across(x + n * 144, y); if (three) three_times_six(o, next, y, p, k.c36, k.shape[2]); else eighteen(o, next, y, p, k.c36, k.shape[g.kind]); if (g.mixed && !n) { W o2[18], n2[18]; eighteen(o2, n2, y, p, k.c36, k.shape[0]); for (u32 i = 0; i < 18; i++) { o[i] = _mm256_blend_ps(o[i], o2[i], 3); next[i] = _mm256_blend_ps(next[i], n2[i], 3); } } for (u32 i = 0; i < 18; i++) moment[i][n] = o[i]; alignas(32) float t[2][8]; _mm256_store_ps(t[0], next[16]); _mm256_store_ps(t[1], next[17]); turned(next); turned(next + 8);
        for (u32 q = 0; q < 8; q++) { _mm256_storeu_ps(l + q * 18, next[q]); _mm256_storeu_ps(l + q * 18 + 8, next[8 + q]); l[q * 18 + 16] = t[0][q]; l[q * 18 + 17] = t[1][q]; }
    }
}
void window(const Known& k, const float* v, u32 off, float* to) { // v: 17 rows of the last 16 moments. Each sample is a row, weighed; those of the second half go through the rows backwards, and with the weights backwards
    const W odd = _mm256_setr_ps(0, -0.f, 0, -0.f, 0, -0.f, 0, -0.f); auto pick = [](const float* a, const float* b) { return _mm256_insertf128_ps(_mm256_castps128_ps256(_mm_loadu_ps(a)), _mm_loadu_ps(b), 1); };
    W s[8]; for (u32 i = 0; i < 16; i += 2) { const float *a = v + i * 16, *b = a + 16, *d = k.window + 16 - off + i * 32, *e = d + 32; W y = by(_mm256_xor_ps(pick(a, b), odd), pick(d, e)); for (u32 j = 4; j < 16; j += 4) y = fma(_mm256_xor_ps(pick(a + j, b + j), odd), pick(d + j, e + j), y); s[i >> 1] = y; }
    auto sums = [](const W* s, float* to) { const W a = _mm256_hadd_ps(_mm256_hadd_ps(s[0], s[1]), _mm256_hadd_ps(s[2], s[3])); _mm256_storeu_ps(to, _mm256_permutevar8x32_ps(a, _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7))); }; sums(s, to); sums(s + 4, to + 8);
    { const float *a = v + 256, *d = k.window + 528 - off; const V even = _mm_shuffle_ps(_mm_loadu_ps(a), _mm_loadu_ps(a + 4), 0x88), e2 = _mm_shuffle_ps(_mm_loadu_ps(a + 8), _mm_loadu_ps(a + 12), 0x88), w0 = _mm_shuffle_ps(_mm_loadu_ps(d), _mm_loadu_ps(d + 4), 0x88), w1 = _mm_shuffle_ps(_mm_loadu_ps(d + 8), _mm_loadu_ps(d + 12), 0x88); const V y = _mm_fmadd_ps(e2, w1, _mm_mul_ps(even, w0)), h = _mm_hadd_ps(y, y); to[16] = _mm_cvtss_f32(_mm_hadd_ps(h, h)); }
    for (u32 i = 0; i < 16; i += 2) { const u32 r = i == 14 ? 1 : 15 - i, q = i == 14 ? 1 : 14 - i; const float *a = v + r * 16, *b = v + q * 16, *d = k.mirrored + 528 - r * 32 - off, *e = k.mirrored + 528 - q * 32 - off; W y = _mm256_setzero_ps(); for (u32 j = 0; j < 16; j += 4) y = fnms(pick(d + j, e + j), pick(a + j, b + j), y); s[i >> 1] = y; } // (15 rows: the last one twice)
    float t[8]; sums(s, to + 17); sums(s + 4, t); memcpy(to + 25, t, 7 * 4);
}
void granule(const Known& k, Work& w, u32 g, u32& turn) {
    if (w.sum) { u32& n = w.part[g][1].bands; n = std::max(n, w.part[g][0].bands); for (u32 i = 0; i < n * 18; i += 8) { float *const a = w.line[g][0] + i, *const b = w.line[g][1] + i; const W x = _mm256_load_ps(a), y = _mm256_load_ps(b); _mm256_store_ps(a, plus(x, y)); _mm256_store_ps(b, less(x, y)); } }
    const u32 first = turn; for (u32 c = 0; c < 2; c++) {
        bands(k, w.line[g][c], w.core + c * LINES, w.part[g][c], w.moment); float* const past = w.core + 0x480 + c * LINES; float* to = w.sound[c] + g * LINES; turn = first;
        for (u32 t = 0; t < 18; t += 8) {
            W x[32]; const u32 n = std::min(18 - t, 8u); for (u32 b = 0; b < 4; b++) { for (u32 q = 0; q < 8; q++) x[b * 8 + q] = q < n ? w.moment[t + q][b] : _mm256_setzero_ps(); turned(x + b * 8); } alignas(32) W a[24], b[16]; thirty_two(a, b, x, k.c32); alignas(32) float up[17][8], down[16][8]; for (u32 i = 0; i < 17; i++) _mm256_store_ps(up[i], a[i]); for (u32 i = 0; i < 16; i++) _mm256_store_ps(down[i], b[i]);
            for (u32 q = 0; q < n; q++, to += 32) { // the newest moment goes over the oldest, into both halves; one of them is weighed
                turn = turn - 1 & 15; const u32 odd = turn & 1, at = turn + (odd ^ 1); float *const one = past + (turn + odd & 15) + odd * 288, *const other = past + (odd ^ 1) * 288; for (u32 i = 0; i < 17; i++) one[i * 16] = up[i][q]; for (u32 i = 0; i < 16; i++) other[at + i * 16] = down[i][q]; window(k, other, at, to); }
        }
    }
}

// ---- the surround part: spectra
template <class T> T load(const float* p) { if constexpr (sizeof(T) == 32) return _mm256_loadu_ps(p); else return _mm_loadu_ps(p); }
void keep(float* p, W v) { _mm256_storeu_ps(p, v); }
void keep(float* p, V v) { _mm_storeu_ps(p, v); }
V plus(V a, V b) { return _mm_add_ps(a, b); }
V less(V a, V b) { return _mm_sub_ps(a, b); }
V by(V a, V b) { return _mm_mul_ps(a, b); }
V fma(V a, V b, V c) { return _mm_fmadd_ps(a, b, c); }
V fnms(V a, V b, V c) { return _mm_fnmadd_ps(a, b, c); }
enum Shape { WHOLE, REAL, LOW }; // of what goes in: only real numbers; only the first half is not 0
template <class T, Shape S> void quarters(float* re, float* im, u32 q, const float* t) { // four numbers, q apart, become four; t: the angles
    constexpr u32 N = sizeof(T) / 4; for (u32 b = 0; b < SPAN; b += 4 * q) for (u32 i = 0; i < q; i += N) {
        float *const r = re + b + i, *const m = im + b + i; const T ra = load<T>(r), rb = load<T>(r + q), w1 = load<T>(t + i), v1 = load<T>(t + q + i), w2 = load<T>(t + 2 * q + i), v2 = load<T>(t + 3 * q + i), w3 = load<T>(t + 4 * q + i), v3 = load<T>(t + 5 * q + i);
        const T none = T{}, rc = S == LOW ? none : load<T>(r + 2 * q), rd = S == LOW ? none : load<T>(r + 3 * q), ia = S == REAL ? none : load<T>(m), ib = S == REAL ? none : load<T>(m + q), ic = S == WHOLE ? load<T>(m + 2 * q) : none, id = S == WHOLE ? load<T>(m + 3 * q) : none;
        const T rs = plus(ra, rc), rl = less(ra, rc), ru = plus(rb, rd), rm = less(rb, rd), is = plus(ia, ic), il = less(ia, ic), iu = plus(ib, id), in = less(ib, id);
        keep(r, plus(rs, ru)); keep(m, plus(is, iu)); const T a = less(rs, ru), c = less(is, iu), d = plus(rl, in), e = less(il, rm), f = less(rl, in), g = plus(il, rm);
        keep(r + q, fnms(c, v2, by(a, w2))); keep(m + q, fma(a, v2, by(c, w2))); keep(r + 2 * q, fnms(e, v1, by(d, w1))); keep(m + 2 * q, fma(d, v1, by(e, w1))); keep(r + 3 * q, fnms(g, v3, by(f, w3))); keep(m + 3 * q, fma(f, v3, by(g, w3)));
    }
}
void order(float* x) { // each digit of the place, to the base of 4, from the last to the first
    static const u8 swaps[36][2] = { { 0, 0 }, { 32, 1 }, { 16, 2 }, { 48, 3 }, { 8, 4 }, { 40, 5 }, { 24, 6 }, { 56, 7 }, { 36, 9 }, { 20, 10 }, { 52, 11 }, { 12, 12 }, { 44, 13 }, { 28, 14 }, { 60, 15 }, { 34, 17 }, { 18, 18 }, { 50, 19 }, { 42, 21 }, { 26, 22 }, { 58, 23 }, { 38, 25 }, { 54, 27 }, { 46, 29 }, { 30, 30 }, { 62, 31 }, { 33, 33 }, { 49, 35 }, { 41, 37 }, { 57, 39 }, { 53, 43 }, { 45, 45 }, { 61, 47 }, { 51, 51 }, { 59, 55 }, { 63, 63 } };
    auto take = [](const float* p, V* o) { const V a = _mm_load_ps(p), b = _mm_load_ps(p + 256), c = _mm_load_ps(p + 512), d = _mm_load_ps(p + 768), l = _mm_unpacklo_ps(a, c), h = _mm_unpackhi_ps(a, c), m = _mm_unpacklo_ps(b, d), n = _mm_unpackhi_ps(b, d); o[0] = _mm_movelh_ps(l, m); o[2] = _mm_movehl_ps(m, l); o[1] = _mm_movelh_ps(h, n); o[3] = _mm_movehl_ps(n, h); };
    for (auto& s : swaps) { V a[4], b[4]; float *const p = x + s[0] * 4, *const q = x + s[1] * 4; take(p, a); take(q, b); for (u32 k = 0; k < 4; k++) { _mm_store_ps(p + k * 256, b[k]); _mm_store_ps(q + k * 256, a[k]); } }
}
template <Shape S> void middle(const Known& k, float* re, float* im) { quarters<W, S>(re, im, 256, k.turn[0]); quarters<W, WHOLE>(re, im, 64, k.turn[1]); quarters<W, WHOLE>(re, im, 16, k.turn[2]); quarters<V, WHOLE>(re, im, 4, k.turn[3]); order(re); order(im); }
void there(const Known& k, float* re, float* im) { // of real numbers. Of what comes out only the first half is used
    middle<REAL>(k, re, im); for (u32 i = 0; i < 256; i += 8) { const W ra = _mm256_load_ps(re + i), rb = _mm256_load_ps(re + 256 + i), rc = _mm256_load_ps(re + 512 + i), rd = _mm256_load_ps(re + 768 + i), ia = _mm256_load_ps(im + i), ib = _mm256_load_ps(im + 256 + i), ic = _mm256_load_ps(im + 512 + i), id = _mm256_load_ps(im + 768 + i);
        _mm256_store_ps(re + i, plus(plus(ra, rb), plus(rc, rd))); _mm256_store_ps(re + 256 + i, plus(less(ra, rb), less(ic, id))); _mm256_store_ps(im + i, plus(plus(ia, ib), plus(ic, id))); _mm256_store_ps(im + 256 + i, less(less(ia, ib), less(rc, rd))); }
}
void back(const Known& k, float* re, float* im) { // of a spectrum whose second half is 0; only re comes out, as it is
    middle<LOW>(k, im, re); for (u32 i = 0; i < 256; i += 8) { const W rc = _mm256_load_ps(im + 512 + i), rd = _mm256_load_ps(im + 768 + i), ia = _mm256_load_ps(re + i), ib = _mm256_load_ps(re + 256 + i), ic = _mm256_load_ps(re + 512 + i), id = _mm256_load_ps(re + 768 + i);
        const W d = less(ia, ib), s = plus(ia, ib), l = less(rc, rd), u = plus(ic, id); _mm256_store_ps(re + i, plus(s, u)); _mm256_store_ps(re + 256 + i, less(d, l)); _mm256_store_ps(re + 512 + i, less(s, u)); _mm256_store_ps(re + 768 + i, plus(d, l)); }
}
void strength(const u8* bands_, const Spectrum& s, float* to) { // of each band, on average
    for (u32 p = 0, from = 0; p < PARTS; p++) {
        const u32 end = word(bands_ + 0x1110 + p * 4), n = end - from; V sum = _mm_setzero_ps(); for (u32 i = from & ~3u; i < end; i += 4) { const V a = _mm_load_ps(s.re + i), b = _mm_load_ps(s.im + i); V v = _mm_fmadd_ps(b, b, _mm_mul_ps(a, a)); if (i < from || i + 4 > end) { const __m128i at = _mm_add_epi32(_mm_set1_epi32((int)i), _mm_setr_epi32(0, 1, 2, 3)); v = _mm_and_ps(v, _mm_castsi128_ps(_mm_andnot_si128(_mm_cmpgt_epi32(_mm_set1_epi32((int)from), at), _mm_cmpgt_epi32(_mm_set1_epi32((int)end), at)))); } sum = _mm_add_ps(sum, v); }
        alignas(16) float t[4]; _mm_store_ps(t, sum); const float x = (float)n, r = 1.f / x; to[p] = ((t[0] + t[1]) + t[2] + t[3]) * (r * fused(-r, x, 2.f)); from = end; }
}
__m128i short_(W v) { v = by(v, all(32768.f)); v = _mm256_min_ps(_mm256_max_ps(v, all(-32768.f)), all(32767.f)); const __m256i i = _mm256_cvttps_epi32(v); return _mm_packs_epi32(_mm256_castsi256_si128(i), _mm256_extracti128_si256(i, 1)); }
const __m128i SWAP = _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14);
W wide(const u8* p) { return by(_mm256_cvtepi32_ps(_mm256_cvtepi16_epi32(_mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)p), SWAP))), all(1.f / 32768)); }
}

void mp3s::sound(const Song& s, u8* core, u8* room, u8* d, s16 to[CHANNELS][FRAME]) {
    const Known& k = known(s); Work& w = work();
    u32 turn = word(core + 0x2600); for (u32 g = 0; g < 2; g++) granule(k, w, g, turn); for (u32 i = 0; i < 0x900; i += 8) eight(core + i * 4, _mm256_load_ps(w.core + i)); set(core + 0x2600, turn); memcpy(core + 0x2400, w.after, 0x200);

    // what the decoder says of itself, and the pieces of the surround part, 14 each: the first is for us {1}, the second says that there are no more {its kind, .., 1}
    set(d + 0xD4, 44100u); set(d + 0xD8, HOP); set(d + 0xDC, 2u); set(d + 0xE0, CHANNELS); set(d + 0xEC, w.turned_); set(d + 0xF0, 1u); set(d + 0xF4, 1u); set(d + 0xF8, 2u); set(d + 0xFC, 2u); set(d + 0x100, 1u); set(d + 0x104, w.first); static const u32 one[10] = { 1, 0, 0, 0, 0, 0, 0, 1, 0, 0 }; for (u32 i = 0; i < 10; i++) if (i != 8) set(d + 0x108 + i * 4, one[i]); set(d + 0x11C, w.second); for (u32 i = 2; i < 8; i++) set(d + 0x108 + i * 0x14, 0u);
    // the cues: the state keeps them, the steps, and those that are compared with the next time
    for (u32 i = 0; i < 2 * CUES * PARTS; i++) { set(room + 0x2088 + i * 4, (u32)w.cue[0][0][i]); set(room + 0x23A8 + i * 4, (u32)w.step[0][0][i]); } for (u32 i = 0; i < CUES * PARTS; i++) set(room + 0x26C8 + i * 4, (u32)w.before[0][i]);

    const u8* const bands_ = s.bands; const float follow = over(1.f, over(over(later(44100.f) * bits(0x41953333), 1000.f), (float)HOP)), near_ = num(s.kind + 12); alignas(32) float strong[CHANNELS][24], loud[CHANNELS][24], raw[CHANNELS][24], sum[24];
    for (u32 f = 0; f < 2; f++) {
        // both channels: this piece and the end of the last one, weighed
        for (u32 c = 0; c < 2; c++) {
            Spectrum& x = c ? w.right : w.left; const float* const now = w.sound[c] + f * HOP; const u8* const old = room + c * 0x380;
            for (u32 i = 0; i < KEPT; i += 8) _mm256_store_ps(x.re + i, by(f ? _mm256_loadu_ps(now - KEPT + i) : wide(old + i * 2), eight(s.weigh + i * 4))); for (u32 i = 0; i < HOP; i += 8) _mm256_store_ps(x.re + KEPT + i, by(_mm256_loadu_ps(now + i), eight(s.weigh + (KEPT + i) * 4))); there(k, x.re, x.im);
        }
        for (u32 i = 0; i < SPAN / 2; i += 8) { _mm256_store_ps(w.both.re + i, plus(_mm256_load_ps(w.left.re + i), _mm256_load_ps(w.right.re + i))); _mm256_store_ps(w.both.im + i, plus(_mm256_load_ps(w.left.im + i), _mm256_load_ps(w.right.im + i))); }
        memset(strong, 0, sizeof strong); strength(bands_, w.left, strong[0]); strength(bands_, w.right, strong[1]); strength(bands_, w.both, strong[2]); memcpy(strong[3], strong[2], sizeof strong[3]); memcpy(strong[4], strong[0], sizeof strong[4]); memcpy(strong[5], strong[1], sizeof strong[5]);

        // how loud each channel is to be, band by band: by its cues, all six together as loud as 1
        u8* const index = room + 0x2010; for (u32 j = 0; j < CUES; j++) for (u32 p = 0; p < PARTS; p++) index[j * PARTS + p] = j == 2 && p ? 0x11 : (u8)w.cue[f][j][p]; memset(sum, 0, sizeof sum);
        for (u32 c = 0; c < CHANNELS; c++) {
            const u8* const cue = index + (c - 1) * PARTS; for (u32 p = 0; p < PARTS; p++) {
                float v = c ? (float)(s32)word(s.weigh + 0x1000 + (s8)cue[p] * 4) : 0.f; if (num(room + 0x1C00 + p * 4) > bits(0x3F4CCCCC)) v = fused(1.f - near_, num(room + 0x1E30 + c * 0x50 + p * 4), near_ * v); raw[c][p] = v;
                float g = 0; if (!c || (s8)cue[p] <= 16) { const float h = v + 0.5f; float n = (float)(s32)h; if (n > h) n -= 1.f; g = num(s.weigh + 0x10A8 + (s32)n * 4); } loud[c][p] = g; sum[p] = fused(g, g, sum[p]); }
        }
        for (u32 p = 0; p < PARTS; p += 8) _mm256_store_ps(sum + p, over(all(1.f), root(_mm256_blendv_ps(_mm256_load_ps(sum + p), all(1.f), _mm256_cmp_ps(_mm256_load_ps(sum + p), _mm256_setzero_ps(), _CMP_EQ_OQ)))));
        for (u32 c = 0; c < CHANNELS; c++) {
            u8* const env = room + 0x2A58 + c * 4; const float on = w.there[f] >> (5 - c) & 1 ? 1.f : 0.f, was = fused(1.f - follow, on, follow * num(env)), is = was > on ? was : on; const float g = (is > bits(0x3A83126E) ? is : 0.f) * bits(0x401CC470); set(room + 0x2A38 + c * 4, std::bit_cast<u32>(on)); set(env, std::bit_cast<u32>(is + 0.f));
            for (u32 p = 0; p < 24; p += 8) { const W n = by(plus(_mm256_load_ps(strong[0] + p), _mm256_load_ps(strong[1] + p)), all(bits(0x3F86AD3F))), q = root(over(n, plus(_mm256_load_ps(strong[c] + p), all(bits(0x2EDBE6FE))))); _mm256_store_ps(loud[c] + p, by(by(by(_mm256_load_ps(loud[c] + p), _mm256_load_ps(sum + p)), _mm256_min_ps(q, all(bits(0x404A62C1)))), all(g))); }
            auto kept = [&](u32 at, const float* v) { eight(room + at + c * 0x50, _mm256_load_ps(v)); eight(room + at + c * 0x50 + 32, _mm256_load_ps(v + 8)); const __m128 e = _mm_add_ps(_mm_load_ps(v + 16), _mm_setzero_ps()); _mm_storeu_si128((__m128i*)(room + at + c * 0x50 + 64), _mm_shuffle_epi8(_mm_castps_si128(e), _mm256_castsi256_si128(TURN))); }; kept(0x1C50, loud[c]); kept(0x1E30, raw[c]); kept(0x2858, strong[c]);
        }

        // each of the six: a spectrum with that loudness (the bands overlap), back to samples, weighed again, added to the end of the last piece
        for (u32 c = 0; c < CHANNELS; c++) {
            const Spectrum& x = c == 2 || c == 3 ? w.both : c & 1 ? w.right : w.left; Spectrum& y = w.made; memset(y.re, 0, SPAN / 2 * 4); memset(y.im, 0, SPAN / 2 * 4);
            for (u32 p = 0; p < PARTS; p++) {
                const u32 from = word(bands_ + p * 16), n = word(bands_ + p * 16 + 4); const u8* const h = bands_ + 0x140 + word(bands_ + p * 16 + 8) * 4; const W g = all(loud[c][p]);
                const float *const xr = x.re + from, *const xi = x.im + from; float *const yr = y.re + from, *const yi = y.im + from; auto put = [&](u32 i, W v) { _mm256_storeu_ps(yr + i, fma(_mm256_loadu_ps(xr + i), v, _mm256_loadu_ps(yr + i))); _mm256_storeu_ps(yi + i, fma(_mm256_loadu_ps(xi + i), v, _mm256_loadu_ps(yi + i))); };
                u32 i = 0; for (; i + 8 <= n; i += 8) put(i, by(eight(h + i * 4), g)); if (i < n) put(i, _mm256_and_ps(by(eight(h + i * 4), g), _mm256_castsi256_ps(_mm256_cmpgt_epi32(_mm256_set1_epi32((int)(n - i)), _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7))))); // (what is behind the band gets nothing more)
            }
            back(k, y.re, y.im); u8* const old = room + 0x700 + c * 0x380; s16* const o = to[c] + f * HOP; const W part = all(1.f / SPAN); auto weighed = [&](u32 i) { return by(by(_mm256_load_ps(y.re + i), part), eight(s.weigh + i * 4)); };
            for (u32 i = 0; i < KEPT; i += 8) _mm_storeu_si128((__m128i*)(o + i), short_(plus(weighed(i), wide(old + i * 2)))); for (u32 i = KEPT; i < HOP; i += 8) _mm_storeu_si128((__m128i*)(o + i), short_(weighed(i))); for (u32 i = 0; i < KEPT; i += 8) _mm_storeu_si128((__m128i*)(old + i * 2), _mm_shuffle_epi8(short_(weighed(HOP + i)), SWAP));
        }
    }
    for (u32 c = 0; c < 2; c++) for (u32 i = 0; i < KEPT; i += 8) _mm_storeu_si128((__m128i*)(room + c * 0x380 + i * 2), _mm_shuffle_epi8(short_(_mm256_loadu_ps(w.sound[c] + 2 * HOP - KEPT + i)), SWAP));
}
