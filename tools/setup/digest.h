// MD5 (RFC 1321), SHA-1 and SHA-256 (FIPS 180-4) for the shader collection, where the same bytes have to come out on Windows and Linux
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace digest {
using u8 = uint8_t; using u32 = uint32_t; using u64 = uint64_t;
inline u32 rol(u32 v, int n) { return v << n | v >> (32 - n); }
inline u32 be(const u8* p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
// The data in blocks of 64 bytes, with the padding all three have; the length at the end in bits, its first byte the highest (or, for MD5, the lowest)
template <class F> void blocks(const u8* d, size_t n, bool low_first, F f) {
    const size_t whole = n / 64 * 64; for (size_t at = 0; at < whole; at += 64) f(d + at);
    u8 end[128] = {}; const size_t left = n - whole, size = left < 56 ? 64 : 128; if (left) memcpy(end, d + whole, left); end[left] = 0x80; for (int k = 0; k < 8; k++) end[size - 8 + k] = (u8)((u64)n * 8 >> (low_first ? 8 * k : 56 - 8 * k)); f(end); if (size == 128) f(end + 64);
}
inline std::array<u8, 16> md5(const void* data, size_t n) {
    static const std::array<u32, 64> K = [] { std::array<u32, 64> k; for (int i = 0; i < 64; i++) k[i] = (u32)(u64)std::floor(std::fabs(std::sin((double)(i + 1))) * 4294967296.0); return k; }();
    static const int R[4][4] = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } }; u32 h[4] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476 };
    blocks((const u8*)data, n, true, [&](const u8* p) {
        u32 w[16], a = h[0], b = h[1], c = h[2], d = h[3]; for (int i = 0; i < 16; i++) w[i] = (u32)p[i * 4 + 3] << 24 | p[i * 4 + 2] << 16 | p[i * 4 + 1] << 8 | p[i * 4];
        for (int i = 0; i < 64; i++) { const u32 f = i < 16 ? (b & c) | (~b & d) : i < 32 ? (d & b) | (~d & c) : i < 48 ? b ^ c ^ d : c ^ (b | ~d); const int g = i < 16 ? i : i < 32 ? (5 * i + 1) & 15 : i < 48 ? (3 * i + 5) & 15 : (7 * i) & 15; const u32 t = d; d = c; c = b; b += rol(a + f + K[i] + w[g], R[i / 16][i & 3]); a = t; }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; });
    std::array<u8, 16> o; for (int i = 0; i < 16; i++) o[i] = (u8)(h[i / 4] >> 8 * (i & 3)); return o;
}
inline std::array<u8, 20> sha1(const void* data, size_t n) {
    u32 h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    blocks((const u8*)data, n, false, [&](const u8* p) {
        u32 w[80]; for (int i = 0; i < 16; i++) w[i] = be(p + i * 4); for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1); u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) { const u32 f = i < 20 ? (b & c) | (~b & d) : i < 40 || i >= 60 ? b ^ c ^ d : (b & c) | (b & d) | (c & d), k = i < 20 ? 0x5A827999 : i < 40 ? 0x6ED9EBA1 : i < 60 ? 0x8F1BBCDC : 0xCA62C1D6, t = rol(a, 5) + f + e + k + w[i]; e = d; d = c; c = rol(b, 30); b = a; a = t; }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; });
    std::array<u8, 20> o; for (int i = 0; i < 20; i++) o[i] = (u8)(h[i / 4] >> (24 - 8 * (i & 3))); return o;
}
inline std::array<u8, 32> sha256(const void* data, size_t n) {
    // The first 32 bits of the fractional parts of the cube roots of the first 64 primes
    static const u32 K[64] = { 0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
    u32 h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 }; auto ror = [](u32 v, int k) { return v >> k | v << (32 - k); };
    blocks((const u8*)data, n, false, [&](const u8* p) {
        u32 w[64], v[8]; for (int i = 0; i < 16; i++) w[i] = be(p + i * 4); for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ w[i - 2] >> 10);
        memcpy(v, h, 32); for (int i = 0; i < 64; i++) { const u32 a = v[0], e = v[4], t = v[7] + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & v[5]) ^ (~e & v[6])) + K[i] + w[i], s = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & v[1]) ^ (a & v[2]) ^ (v[1] & v[2])); memmove(v + 1, v, 28); v[4] += t; v[0] = t + s; }
        for (int i = 0; i < 8; i++) h[i] += v[i]; });
    std::array<u8, 32> o; for (int i = 0; i < 32; i++) o[i] = (u8)(h[i / 4] >> (24 - 8 * (i & 3))); return o;
}
}
