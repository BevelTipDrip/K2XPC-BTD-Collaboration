#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2D src;
void main() {
  vec4 t = texelFetch(src, ivec2(gl_FragCoord.xy) * aa + ((flags & 4) != 0 ? cell_of(gl_SampleID, flags >> 8) : ivec2(0)), 0);
  if ((uint(round(t.b * 255.0)) & uint(bit)) == 0u) discard;
}
