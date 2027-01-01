#version 450
// As shape.vert, for materials that have SurfaceMaps.
#extension GL_GOOGLE_include_directive : require
#define MAPPED
#include "common.glsl"
#include "shape.glsl"
#include "shape_corner.glsl"

void main() { put_corner(); }
