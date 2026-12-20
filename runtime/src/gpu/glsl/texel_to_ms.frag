#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(set = 1, binding = 0) uniform sampler2D src;
layout(location = 0) out vec4 o;
// color.xy: where the part begins in src, less where it begins in the target (in texels)
void main() { o = texelFetch(src, ivec2(gl_FragCoord.xy) * aa + ivec2(color.xy) + cell_of(gl_SampleID, flags >> 8), 0); }
