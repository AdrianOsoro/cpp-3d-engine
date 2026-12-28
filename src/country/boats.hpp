// Small craft for marinas and beaches. All lie along v with the bow towards the sea, and their middle at (u, v).
#pragma once

#include "building/frame.hpp"

void rowing_boat(const Frame& f, int u, int v, int y, std::string_view wood, std::string_view paint);  // y is the keel: the sand it lies on plus one, or the water's surface
void sailing_boat(const Frame& f, int u, int v, std::string_view paint, std::string_view sail);
void motor_yacht(const Frame& f, int u, int v, std::string_view paint);
