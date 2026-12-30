#version 450
// Shapes of triangles. One draw call shows all things that have the same shape.
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "shape.glsl"
#include "shape_corner.glsl"

void main() { put_corner(); }
