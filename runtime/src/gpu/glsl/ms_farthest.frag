#version 450
#extension GL_GOOGLE_include_directive : require
#extension GL_ARB_shader_texture_image_samples : require
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2DMS src;
layout(location = 0) out vec4 o;
void main() { // farthest.frag for a depth of several samples: all of them count
  ivec2 size = textureSize(src), p = ivec2(gl_FragCoord.xy), a = p * size / aa, b = ((p + 1) * size + aa - 1) / aa; int n = textureSamples(src); float d = 0;
  for (int y = a.y; y < b.y; y++) for (int x = a.x; x < b.x; x++) for (int s = 0; s < n; s++) d = max(d, texelFetch(src, ivec2(x, y), s).r);
  o = vec4(d);
}
