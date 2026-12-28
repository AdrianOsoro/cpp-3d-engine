// What the ground is like round someone who drives, asked from the server a little ahead of time and remembered for a
// few seconds, because players may build and dig.
#pragma once

#include <map>
#include <set>
#include <utility>
#include <vector>

#include "life/orders.hpp"

namespace play {

class Terrain {
public:
    enum class Kind : std::uint8_t { unknown, ground, water, blocked };
    struct Cell {
        Kind kind = Kind::unknown;
        double height = 0;
        int depth = 0;        // of water
        bool asphalt = false; // smooth going
    };

    // The cell under a point, for something at about this height.
    Cell at(double x, double z, double y) const;
    // Asks for everything unknown or old within `reach` of a point, nearest first, at most `most` columns.
    void look_round(double x, double z, double y, double reach, double now, int most);

    std::vector<GroundQuestion> take_questions();
    void hear(const std::vector<Ground>& answers, double now);
    void forget_old(double now);

private:
    struct Known {
        Cell cell;
        double at_height, when;
    };
    using Key = std::pair<int, int>;
    std::map<Key, Known> known_;
    std::vector<GroundQuestion> to_ask_, asked_;
    std::set<Key> waiting_;
};

}  // namespace play
