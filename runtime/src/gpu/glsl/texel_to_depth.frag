#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2D src;
void main() {
  vec4 t = texelFetch(src, ivec2(gl_FragCoord.xy) * aa + ((flags & 4) != 0 ? cell_of(gl_SampleID, flags >> 8) : ivec2(0)), 0);
  uvec4 b = uvec4(round(t * 255.0)); gl_FragDepth = (flags & 2) != 0 ? t.r : float(b.a << 16 | b.r << 8 | b.g) / 16777215.0;
}
