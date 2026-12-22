#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// depth_test.cpp: the plane's depth, written by the program as the engine writes its half-size depth. color.x is 0; it keeps the compiler from leaving the write out.
void main() { gl_FragDepth = gl_FragCoord.z + color.x; }
