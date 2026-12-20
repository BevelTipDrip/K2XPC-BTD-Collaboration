// Reference evaluator for RSX programs: plain scalar C++ on a bit-exact register file. Shares no code with the translator.
#pragma once
#include <cstdint>
#include <functional>
#include <random>
namespace ref {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t;
struct Noise { // models the freedom a GPU has in the last bits: every result may be off by a few units
    float scale = 0; std::minstd_rand rng{ 1 };
    float rel(float v, float ulps) { return scale ? v * (1 + scale * ulps * 1.2e-7f * ((int)(rng() % 2001) - 1000) * 1e-3f) : v; }
    float abs(float v, float e) { return scale ? v + scale * e * ((int)(rng() % 2001) - 1000) * 1e-3f : v; }
};
using Texture = std::function<void(u32 unit, const float at[4], float out[4])>; // the whole operand: shadow lookups use its third component
struct Pixel { float in[15][4]{}; };                                   // 0 window position (w = 1/w), 1.. COL0 COL1 FOGC TEX0..9, 14 face
struct Result { float color[4][4]{}; u32 written = 0; float depth = 0; bool killed = false; };
// Four pixels of a quad: 0 1 / 2 3. uncertain is set when a program meets something the hardware leaves undefined.
void fragment(const u8* code, u32 control, const Pixel in[4], Result out[4], const Texture& tex, Noise& n);
struct Vertex { float out[16][4]; u32 written = 0; };
void vertex(const u8* code, u32 count, const float in[16][4], const float c[512][4], Vertex& out, Noise& n);
float half_round(float v);
}
