#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// Texels of a surface at another resolution. The samples of a pixel are neighbouring texels, so pixels are scaled and samples kept apart.
layout(set = 1, binding = 0) uniform sampler2D src;
layout(location = 0) out vec4 o;
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy), q = p / aa, n = textureSize(src, 0) / aa;
  o = texelFetch(src, min(ivec2((vec2(q) + 0.5) * color.xy), n - 1) * aa + p % aa, 0);
}
