// Round and pointed things that several landmarks share. Middles are true places; every column asks how far it is from
// them, so nothing has holes. Heights count from `y`, the block below the first course.
#pragma once

#include <functional>
#include <string>

#include "real/site.hpp"

namespace real::built {

struct Point {
    double x, z;
};
// Turned like a building: u along its front.
struct Turned {
    Point c;
    double ux = 1, uz = 0;
    double u(int x, int z) const { return (x + 0.5 - c.x) * ux + (z + 0.5 - c.z) * uz; }
    double v(int x, int z) const { return -(x + 0.5 - c.x) * uz + (z + 0.5 - c.z) * ux; }
};
void each_column(const World& world, Point c, double reach, const std::function<void(int x, int z)>& act);

// A hollow drum with pilasters and windows, `high` courses up.
void drum(World& world, Point c, double radius, int y, int high, const std::string& wall, const std::string& trim, const std::string& glass, int windows);
// Half an ellipsoid with ribs, hollow.
void dome(World& world, Point c, double radius, int y, int high, const std::string& skin, const std::string& rib, int ribs);
// A solid point, square or eight-sided, that narrows to one block.
void spire(World& world, const Turned& t, double half, int y, int high, bool eight_sided, const std::string& skin, const std::string& edge);
// A square tower of masonry with buttressed corners and tall openings under its top.
void belfry(World& world, const Turned& t, double half, int y, int high, const std::string& wall, const std::string& trim);
// An open net of white steel that sweeps in from a wide skirt to a needle.
void steel_net(World& world, Point c, double skirt, double needle, int y, int high);
void rod(World& world, Point c, int y, int high);
// A clock on every side of a square tower with this half width; its middle at `y`. Faces are 5 by 5.
void clocks(World& world, const Turned& t, double half, int y);

}  // namespace real::built
