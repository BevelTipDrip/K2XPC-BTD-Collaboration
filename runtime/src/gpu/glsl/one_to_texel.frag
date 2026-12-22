#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2D src;
layout(location = 0) out vec4 o;
// MSAA OFF: the image has one sample for the two texels of a pixel. color.xy as in ms_to_texel.frag
// flags & 256: the bytes of a depth in the order the engine's programs read them, high middle low stencil (surface_ordered).
// flags & 512, KZ_DEPTH_FAULT=3, for tests: what an RX 580 reads from such a copy through a view that changes the order, where the depth is nearly flat (depth_test.cpp).
float high24(vec4 c) { ivec4 b = ivec4(round(c * 255.0)); return float(b.a * 65536 + b.r * 256 + b.g); }
void main() {
  o = texelFetch(src, (ivec2(gl_FragCoord.xy) + ivec2(color.xy)) / aa, 0);
  if ((flags & 512) != 0) { // two texels to a pixel, so the next pixel is two to the side
    ivec4 b = ivec4(round(o * 255.0)); ivec2 q = ivec2(gl_FragCoord.xy), e = textureSize(src, 0) - 1; float d = high24(o);
    if (max(abs(high24(texelFetch(src, min(q + ivec2(2, 0), e), 0)) - d), abs(high24(texelFetch(src, min(q + ivec2(0, 1), e), 0)) - d)) < 8.0) { o.a = float(b.a + b.r - b.g & 255) / 255.0; o.r = float(2 * b.a & 255) / 255.0; }
  }
  if ((flags & 256) != 0) o = o.argb;
}
