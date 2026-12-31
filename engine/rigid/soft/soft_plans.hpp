// Ready plans for SoftBody.
#pragma once

#include <functional>

#include "engine/rigid/soft/soft_body.hpp"

namespace engine::rigid {

struct ClothPlan {
    float wide = 2, high = 2;     // metres
    int across = 20, down = 20;   // cells
    float weighs = 0.25f;         // kg a square metre: silk 0.05, cotton 0.15, canvas 0.5
    float stiff = 5000;           // newtons for each metre of width, pulled to twice its length: along the threads
    float slants = 0.15f;         // of that: how much it holds against being pulled aslant. Woven cloth little, a sheet of rubber much
    float bends = 2e-4f;          // newton metres: how much it holds against bending. Silk 1e-5, canvas 1e-3
};
// Upright, looks south (+z). The first point is the upper left one, seen from there, and then row by row: (across + 1) in each.
SoftPlan cloth(const ClothPlan& plan);

// A solid block of cells, from (0, 0, 0) to `cells`, each cut into six pieces; `place` says where each corner of the grid lies, so it can be a ball as
// well as a box. Seen from outside its skin has to face outwards: `place` must not mirror.
SoftPlan solid(std::array<int, 3> cells, const std::function<Vec3(Vec3 corner)>& place, float density, float stiff);
SoftPlan soft_box(Vec3 half, std::array<int, 3> cells, float density, float stiff);
SoftPlan soft_ball(float radius, int cells, float density, float stiff);

}  // namespace engine::rigid
