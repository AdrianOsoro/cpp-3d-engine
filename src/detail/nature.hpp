#pragma once

#include <cstdint>

#include "city/plan.hpp"

enum class Tree { oak, birch, spruce, pine, cypress, cherry, willow, fruit, poplar, dead };

// Grows one custom tree with its trunk's lowest block at y.
void grow_tree(World& world, int x, int y, int z, Tree kind, Rng rng);
// Forests on the hills, gardens in town, and grass, flowers and rocks everywhere between.
void plant_everything(World& world, const CityPlan& plan, std::uint64_t seed);
