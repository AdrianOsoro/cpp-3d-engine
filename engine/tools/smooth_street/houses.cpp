// All houses that have no file of their own: the slices that were measured, one on the other.
#include <algorithm>
#include <array>
#include <format>
#include <map>

#include "engine/tools/smooth_street/town.hpp"

namespace street {

namespace {

constexpr std::array<Stuff, 7> kWalls{Stuff::front_cream, Stuff::front_grey, Stuff::front_white, Stuff::front_brown, Stuff::front_grey, Stuff::front_concrete, Stuff::front_cream};

// These have a file of their own, or none: the last is the building site's shed, see square.cpp, and before it come the roofs of the tram stops.
constexpr std::array<std::int64_t, 15> kElsewhere{804817, 819362, 815722, 806667, 805928, 805929, 816359, 816815, 812338, 817391, 804834, 804835, 803791, 802351, 814434};

}  // namespace

void build_plain_houses(Town& to, const MapCut& cut, const Land& land) {
    std::map<std::int64_t, Slices> houses;
    for (const Slice& s : cut.slices) {
        if (s.kind == "Structure" && std::ranges::find(kElsewhere, s.structure) == kElsewhere.end()) {
            houses[s.structure].push_back(&s);
        }
    }
    for (const auto& [structure, slices] : houses) {
        Built house{.name = std::format("house {}", structure), .solid = {}};
        const Stuff stuff = kWalls[static_cast<std::size_t>(structure * 7919 % 1009) % kWalls.size()];
        for (const Slice* const s : slices) {
            const Line outline = tidy(s->outline);
            if (outline.empty()) {
                continue;
            }
            std::vector<Line> holes;
            for (const Line& hole : s->holes) {
                if (Line own = tidy(hole); !own.empty()) {
                    std::ranges::reverse(own);  // its walls look into it
                    holes.push_back(std::move(own));
                }
            }
            double low = s->low;
            if (s->low <= s->foot + 0.5) {  // it stands on the ground, wherever that is lowest round it
                for (const Point p : outline) {
                    low = std::min(low, land.height(p) - 0.5);
                }
            }
            walls(house.solid, stuff, outline, low, s->high);
            for (const Line& hole : holes) {
                walls(house.solid, stuff, hole, low, s->high);
            }
            lid(house.solid, Stuff::roof, outline, holes, s->high);
        }
        to.built.push_back(std::move(house));
    }
}

}  // namespace street
