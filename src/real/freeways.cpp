#include "real/freeways.hpp"

#include <cmath>
#include <string>
#include <vector>

#include "real/streets.hpp"

namespace real {

namespace {

// One block high, so that people can still climb over: a freeway with walls would cut the land in two.
void barriers(World& world, const Ground& g) {
    constexpr float kNearest = 1, kFarthest = 2.1f;
    const Survey& s = *g.survey;
    const BlockId concrete = world.id("light_gray_concrete");
    for (int z = s.z0; z < s.z0 + region_size; ++z) {
        for (int x = s.x0; x < s.x0 + region_size; ++x) {
            const Near* road = s.storeys.at(0).find(Sort::road, x, z);
            if (road == nullptr || road->course < 0 || road->out <= kNearest || road->out > kFarthest) {
                continue;
            }
            const Course& c = s.courses[static_cast<std::size_t>(road->course)];
            const Cover cover = g.cover.at(x, z);
            // Not across a path that meets the road, nor where another road joins it.
            if (!is_motorway(*c.way) || c.mouth_at(road->s) != nullptr || (cover != Cover::green && cover != Cover::strip) || brushes_cars(s, x, z)) {
                continue;
            }
            int y = 0;
            if (stand_on(world, g, x, z, y) && world.get(x, y, z) == air) {
                world.set(x, y, z, concrete);
            }
        }
    }
}

// The map does not show the frames. Where they stand is invented; what they say is the map's name and route of this very road.
// False where there is no room for one.
bool frame(World& world, const Ground& g, const Course& c, float at) {
    constexpr int kClear = 7, kPanel = 3;  // a tall lorry passes below
    const Survey& s = *g.survey;
    const Metres middle = c.at(at).at, ahead = c.ahead(at);
    const float reach = c.half_at(at) + 2.5f;
    const auto place = [&](float side) { return std::pair{column(middle.x - ahead.z * side), column(middle.z + ahead.x * side)}; };
    // Between close carriageways there is no room for a foot: then the beam reaches out from the one on the left.
    for (const float side : {-reach - 1, reach + 1}) {
        const auto [x, z] = place(side);
        if (!world.inside(x, world.bottom(), z)) {
            return false;  // half a frame would end at the border
        }
    }
    int deck = -10000;
    std::vector<float> feet;
    for (const float side : {-reach, reach}) {
        const auto [x, z] = place(side);
        int y = 0;
        const Near* road = s.storeys.at(0).find(Sort::road, x, z);
        if (!g.cover.has(x, z) || (road != nullptr && road->out <= 0.5f) || brushes_cars(s, x, z) || !stand_on(world, g, x, z, y)) {
            continue;
        }
        deck = std::max(deck, y);
        feet.push_back(side);
    }
    if (feet.empty() || feet.front() > 0) {
        return false;
    }
    const float last = feet.size() == 2 ? reach : 3;
    const int beam = deck + kClear;
    const auto put = [&](int x, int y, int z, std::string_view block) {
        if (world.inside(x, y, z) && world.get(x, y, z) == air) {
            world.set(x, y, z, world.id(block));
        }
    };
    // Nothing may hang here already: a bridge over the road serves as well.
    for (float side = -reach; side <= last; side += 0.5f) {
        const auto [x, z] = place(side);
        for (int y = beam - 2; y <= beam + kPanel; ++y) {
            if (world.inside(x, y, z) && world.get(x, y, z) != air) {
                return false;
            }
        }
    }
    for (const float side : feet) {
        const auto [x, z] = place(side);
        for (int y = g.y_on(x, z); y <= beam; ++y) {
            put(x, y, z, "andesite_wall");
        }
    }
    for (float side = -reach; side <= last; side += 0.5f) {
        const auto [x, z] = place(side);
        put(x, beam, z, "smooth_stone");
        if (std::abs(side) <= 3) {
            for (int y = beam + 1; y <= beam + kPanel; ++y) {
                put(x, y, z, "green_concrete");
            }
        }
    }
    // The words hang on the side that drivers see, one line of the panel above the other.
    const bool along_x = std::abs(ahead.x) > std::abs(ahead.z);
    const int dx = along_x ? (ahead.x > 0 ? -1 : 1) : 0, dz = along_x ? 0 : (ahead.z > 0 ? -1 : 1);
    const std::string facing = dx < 0 ? "west" : dx > 0 ? "east" : dz < 0 ? "north" : "south";
    const auto say = [&](int y, const std::string& text) {
        const auto [mx, mz] = place(0);
        const int x = mx + dx, z = mz + dz;
        if (text.empty() || !world.inside(x, y, z) || world.get(x, y, z) != air || world.get(mx, y, mz) == air) {
            return;
        }
        constexpr std::size_t kWide = 15;
        SignText sign;
        sign.front.ink = Dye::white;
        sign.front.glowing = true;
        std::size_t line = 1;
        std::string_view rest = text;
        while (!rest.empty() && line < sign.front.lines.size()) {
            std::size_t cut = rest.size();
            if (cut > kWide) {
                const std::size_t space = rest.substr(0, kWide + 1).rfind(' ');
                cut = space == rest.npos ? rest.find(' ') : space;
                cut = std::min(cut, rest.size());
            }
            sign.front.lines[line++] = std::string(rest.substr(0, cut));
            rest.remove_prefix(std::min(rest.size(), cut + 1));
        }
        world.set(x, y, z, world.id("warped_wall_sign[facing=" + facing + ",waterlogged=false]"));
        world.write_on(x, y, z, sign);
    };
    say(beam + 3, c.way->route);
    say(beam + 2, c.way->name);
    return true;
}

}  // namespace

void dress_freeways(World& world, const Ground& g) {
    barriers(world, g);
    constexpr float kEvery = 600, kShortest = 160;
    for (const Course& c : g.survey->courses) {
        // Of a road for both directions the back of the panel would be empty; those are country roads without frames.
        if (!is_motorway(*c.way) || !c.way->one_way || c.storey != 0 || c.way->name.empty() || c.length() < kShortest || c.way->lanes < 2) {
            continue;
        }
        const int count = std::max(1, static_cast<int>(c.length() / kEvery));
        for (int i = 0; i < count; ++i) {
            const float middle = c.length() * (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
            const Metres planned = c.at(middle).at;
            if (!world.inside(column(planned.x), world.bottom(), column(planned.z))) {
                continue;  // the region that holds this place builds it, also when it has to move
            }
            for (const float shift : {0.f, -12.f, 12.f, -24.f, 24.f, -36.f, 36.f, -48.f, 48.f}) {
                if (frame(world, g, c, middle + shift)) {
                    break;
                }
            }
        }
    }
}

}  // namespace real
