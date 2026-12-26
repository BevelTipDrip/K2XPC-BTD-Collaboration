#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2D src;
layout(location = 0) out vec4 o;
void main() { // the farthest depth among all texels that a cell of the grid (aa: its size) touches
  ivec2 size = textureSize(src, 0), p = ivec2(gl_FragCoord.xy), a = p * size / aa, b = ((p + 1) * size + aa - 1) / aa; float d = 0;
  for (int y = a.y; y < b.y; y++) for (int x = a.x; x < b.x; x++) d = max(d, texelFetch(src, ivec2(x, y), 0).r);
  o = vec4(d);
}
