#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2D src;
layout(location = 0) out vec4 o;
// MSAA OFF: the image has one sample for the two texels of a pixel. color.xy as in ms_to_texel.frag
void main() { o = texelFetch(src, (ivec2(gl_FragCoord.xy) + ivec2(color.xy)) / aa, 0); }
