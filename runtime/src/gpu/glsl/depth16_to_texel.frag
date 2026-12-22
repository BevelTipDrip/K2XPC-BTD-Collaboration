#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2D src;
layout(location = 0) out vec4 o;
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy); float d = texelFetch(src, p / aa, 0).r;
  if ((flags & 64) != 0) { // KZ_DEPTH_FAULT=2, for tests: a D16 image is wrong where it hardly changes, as on an RX 580 (depth_test.cpp)
    ivec2 q = p / aa, e = textureSize(src, 0) - 1; float a = texelFetch(src, min(q + ivec2(4, 0), e), 0).r, b = texelFetch(src, min(q + ivec2(0, 4), e), 0).r;
    if (d < 1.0 && max(abs(a - d), abs(b - d)) < 1.5 / 65535.0) d = 1.0;
  }
  o = vec4(d);
}
