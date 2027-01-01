// The narrow line between the engine and the machine it runs on. Nothing else in the engine will know whether a window
// belongs to SDL or whether pictures are made by Vulkan, so either can be replaced, and tests need neither.
//   Painter: painter.hpp. Window: window.hpp. Who needs only one of them, or knows no cells, includes that one.
// This header is both, with the meshes and looks of cells.
#pragma once

#include "engine/platform/painter.hpp"
#include "engine/platform/window.hpp"
#include "engine/voxel/looks.hpp"
#include "engine/voxel/mesh.hpp"
