#version 450
#extension GL_GOOGLE_include_directive : require
#extension GL_ARB_shader_texture_image_samples : require
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2DMS src;
layout(set = 1, binding = 1) uniform usampler2DMS sten;
layout(location = 0) out vec4 o;
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy); int s = sample_of(p % aa, textureSamples(src)); float d = texelFetch(src, p / aa, s).r;
  o = depth_bytes(depth24(d), texelFetch(sten, p / aa, s).r);
}
