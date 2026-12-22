#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2D src;
layout(set = 1, binding = 1) uniform usampler2D sten;
layout(location = 0) out vec4 o;
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy); float d = texelFetch(src, p / aa, 0).r;
  o = depth_bytes(depth24(d), texelFetch(sten, p / aa, 0).r);
}
