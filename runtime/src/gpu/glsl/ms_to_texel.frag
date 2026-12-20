#version 450
#extension GL_GOOGLE_include_directive : require
#extension GL_ARB_shader_texture_image_samples : require
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2DMS src;
layout(location = 0) out vec4 o;
// color.xy: where the part begins in src, less where it begins in the target (in texels)
// flags & 8: the mean of the samples that stand for this texel, for colours; otherwise one of them, for what cannot be averaged (normals are two 16-bit floats in four bytes)
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy) + ivec2(color.xy), c = p % aa; int n = textureSamples(src);
  if ((flags & 8) == 0 || n <= 2) { o = texelFetch(src, p / aa, sample_of(c, n)); return; }
  vec4 sum = vec4(0); for (int s = 0; s < n; s++) if (half_of(s, n) == c.x) sum += texelFetch(src, p / aa, s); o = sum * (2.0 / float(n));
}
