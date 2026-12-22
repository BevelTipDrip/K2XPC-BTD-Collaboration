#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// The FPS counter (counter.cpp) and the trophies (trophies.cpp), drawn one to one over the picture: color.xy is where the image's top left corner lies, color.z how far it is faded. Premultiplied alpha.
layout(set = 1, binding = 0) uniform sampler2D src;
layout(location = 0) out vec4 o;
void main() { o = texelFetch(src, ivec2(gl_FragCoord.xy) - ivec2(color.xy), 0) * (1.0 - color.z); }
