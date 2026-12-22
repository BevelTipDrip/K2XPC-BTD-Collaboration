#version 450
// depth_test.cpp: a sloping plane over the whole target. It is flat, so the card can keep its depth packed.
// From instance 2 on: planes that hardly change from pixel to pixel, as a wall that faces the camera (depth_test.cpp, flat()).
void main() {
  vec2 p = vec2(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0);
  if (gl_InstanceIndex >= 2) { int k = gl_InstanceIndex - 2; gl_Position = vec4(p, (k < 4 ? 0.9931 : 0.71) + float(k & 3) * 0.00015 * (p.x + p.y), 1.0); return; }
  gl_Position = vec4(p, gl_InstanceIndex == 0 ? 0.6 + 0.10 * p.x + 0.05 * p.y : 0.3 + 0.05 * p.x - 0.05 * p.y, 1.0);
}
