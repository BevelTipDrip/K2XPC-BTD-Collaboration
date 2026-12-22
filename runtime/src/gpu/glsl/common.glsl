layout(push_constant) uniform P { ivec2 aa; int flags; int bit; vec4 color; };
// Guest memory stores the samples of a pixel as neighbouring texels. Vulkan numbers the two samples of its standard pattern from the
// bottom right, RSX memory starts with the top left one. The four-sample patterns agree in order.
// With MSAA 4X or 8X (n samples; of the target: flags >> 8) half of them stand for each of the engine's two: the upper left ones for the first.
int rep(int k, int n) { return n == 8 ? (k == 0 ? 3 : 2) : n == 4 ? (k == 0 ? 0 : 3) : 1 - k; } // the one nearest to where the engine's sample is
int half_of(int s, int n) { return n == 1 ? 0 : n == 8 ? (s == 1 || s == 2 || s == 6 || s == 7 ? 1 : 0) : n == 4 ? s & 1 : 1 - s; } // which of the two a sample belongs to
int sample_of(ivec2 cell, int n) { int k = cell.x + cell.y * aa.x; return aa.x * aa.y == 2 ? rep(k, n) : k; }
ivec2 cell_of(int s, int n) { int k = aa.x * aa.y == 2 ? half_of(s, n) : s; return ivec2(k % aa.x, k / aa.x); }
// 24-bit depth from the float a D24 texture returns. v / (2^24 - 1) rounds to a float just above v / 2^24, hence the correction.
// flags & 1: the image is D32F and the value still has to be quantised.
uint depth24(float d) {
  if ((flags & 1) != 0) return min(uint(round(d * 16777215.0)), 16777215u);
  uint v = uint(d * 16777216.0); return d >= 0.5 ? v - 1u : v;
}
// A8R8G8B8 view of a D24S8 texel, as vec4(r, g, b, a)
vec4 depth_bytes(uint d, uint s) { return vec4(float(d >> 8 & 255u), float(d & 255u), float(s & 255u), float(d >> 16)) / 255.0; }
