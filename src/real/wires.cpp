#include "real/wires.hpp"

#include <cmath>
#include <string>

namespace real {

void Wires::span(Metres from, double from_y, Metres to, double to_y, double sag) {
    const double length = distance(from, to);
    if (length < 1) {
        return;
    }
    along_line(from, to, [&](int x, int z) {
        const double t = std::clamp(((x + 0.5 - from.x) * (to.x - from.x) + (z + 0.5 - from.z) * (to.z - from.z)) / (length * length), 0.0, 1.0);
        hang(x, column(std::lerp(from_y, to_y, t) - 4 * sag * t * (1 - t)), z, axis_of(from, to));
    });
}

void Wires::draw(World& world, int clear) {
    std::erase_if(steps_, [&](const auto& step) {
        const std::array<int, 3>& at = step.first;
        if (!world.inside(at[0], at[1], at[2])) {
            return false;
        }
        for (int down = 0; down <= clear; ++down) {
            if (world.get(at[0], at[1] - down, at[2]) != air) {
                return true;
            }
        }
        return false;
    });
    for (const auto& [at, axes] : steps_) {
        const auto [x, y, z] = at;
        const auto joined = [&](Dir d) {
            const auto next = steps_.find({x + dx(d), y, z + dz(d)});
            const unsigned char axis = dx(d) != 0 ? along_x : along_z;
            return next != steps_.end() && (axes & next->second & axis) != 0;
        };
        std::string state = "tripwire[attached=false,disarmed=false";
        for (const Dir d : {Dir::east, Dir::north, Dir::south, Dir::west}) {
            state += (d == Dir::south ? ",powered=false," : ",") + std::string(name_of(d)) + (joined(d) ? "=true" : "=false");
        }
        world.set(x, y, z, world.id(state + "]"));
    }
}

}  // namespace real
