#include "real/freeways.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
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

bool built_within(const Survey& s, int x, int z, int reach) {
    for (int oz = -reach; oz <= reach; ++oz) {
        for (int ox = -reach; ox <= reach; ++ox) {
            if (s.built.has(x + ox, z + oz) && s.built.at(x + ox, z + oz) != 0) {
                return true;
            }
        }
    }
    return false;
}

// Along each side of each freeway, in steps of kStep: whether a sound wall stands there. It runs a good way past the houses, so
// that it closes the gaps between them and no short piece stands alone.
class Shielded {
public:
    explicit Shielded(const Survey& s) {
        constexpr double kHouses = 38;
        constexpr int kPast = 4;  // steps; together with kHouses less than what both regions of a border know
        for (const Course& c : s.courses) {
            if (!is_motorway(*c.way) || c.storey != 0) {
                continue;
            }
            const int steps = static_cast<int>(c.length() / kStep) + 1;
            for (const int side : {-1, 1}) {
                std::vector<bool> close(static_cast<std::size_t>(steps)), wall(close.size());
                for (int i = 0; i < steps; ++i) {
                    const float at = std::min(static_cast<float>(i) * kStep, c.length());
                    const Metres p = c.at(at).at, ahead = c.ahead(at);
                    const float out = static_cast<float>(side) * (c.half_at(at) + kSoundWall);
                    const Metres here{p.x - ahead.z * out, p.z + ahead.x * out};
                    close[static_cast<std::size_t>(i)] = std::ranges::any_of(s.tile->buildings, [&](const Building& b) { return near_outline(b.outline.outer, here, kHouses); });
                }
                for (int i = 0; i < steps; ++i) {
                    for (int k = std::max(0, i - kPast); k <= std::min(steps - 1, i + kPast) && !wall[static_cast<std::size_t>(i)]; ++k) {
                        wall[static_cast<std::size_t>(i)] = close[static_cast<std::size_t>(k)];
                    }
                }
                walls_[{&c, side}] = std::move(wall);
            }
        }
    }
    bool at(const Course& c, const Near& near) const {
        const auto found = walls_.find({&c, near.side > 0 ? 1 : -1});
        const auto step = static_cast<std::size_t>(std::max(0.f, near.s) / kStep);
        return found != walls_.end() && step < found->second.size() && found->second[step];
    }

private:
    static constexpr float kStep = 4;

    static bool near_outline(const Line& line, Metres p, double reach) {
        for (std::size_t i = 0; i < line.size(); ++i) {
            const Metres a = line[i], b = line[(i + 1) % line.size()];
            const double dx = b.x - a.x, dz = b.z - a.z, square = dx * dx + dz * dz;
            const double t = square > 0 ? std::clamp(((p.x - a.x) * dx + (p.z - a.z) * dz) / square, 0.0, 1.0) : 0;
            if (std::hypot(p.x - a.x - t * dx, p.z - a.z - t * dz) < reach) {
                return true;
            }
        }
        return false;
    }

    std::map<std::pair<const Course*, int>, std::vector<bool>> walls_;  // only looked up, never walked through
};

// Walls against the noise, where houses stand close by. The map shows no such walls: where they run and how they look is invented.
// They change their look every few hundred blocks, as they do where a freeway was built in parts.
void sound_walls(World& world, const Ground& g) {
    constexpr float kNearest = kSoundWall, kFarthest = kSoundWall + 1.2f;
    constexpr int kHigh = 5;
    constexpr double kStretch = 220;
    struct Style {
        std::string_view body, band, post;
    };
    static constexpr std::array kStyles{
        Style{"light_gray_concrete", "cyan_terracotta", "smooth_stone"},        Style{"spruce_planks", "spruce_planks", "andesite"},
        Style{"smooth_sandstone", "orange_terracotta", "cut_sandstone"},        Style{"white_concrete", "green_terracotta", "light_gray_concrete"},
        Style{"brown_terracotta", "brown_terracotta", "light_gray_terracotta"},
    };
    const Survey& s = *g.survey;
    const Shielded shielded(s);
    for (int z = s.z0; z < s.z0 + region_size; ++z) {
        for (int x = s.x0; x < s.x0 + region_size; ++x) {
            const Near* road = s.storeys.at(0).find(Sort::road, x, z);
            if (road == nullptr || road->course < 0 || road->out <= kNearest || road->out > kFarthest) {
                continue;
            }
            const Course& c = s.courses[static_cast<std::size_t>(road->course)];
            const Cover cover = g.cover.at(x, z);
            // Past the end of a way its edge runs round in a bow; no wall follows that.
            const bool beyond = road->s <= 1 || road->s >= c.length() - 1;
            if (!is_motorway(*c.way) || beyond || c.mouth_at(road->s) != nullptr || (cover != Cover::green && cover != Cover::strip) || !shielded.at(c, *road) || built_within(s, x, z, 2)) {
                continue;
            }
            int y = 0;
            if (!stand_on(world, g, x, z, y)) {
                continue;
            }
            const auto stretch = static_cast<int>(road->s / kStretch);
            const Style& style = kStyles[hash_at(stream_seed(1, "sound walls"), static_cast<int>(c.way->id % 1000003), stretch, road->side > 0 ? 1 : 0) % kStyles.size()];
            constexpr int kPosts = 6;
            const bool post = static_cast<int>(road->s) % kPosts == 0;
            for (int h = 0; h < kHigh && world.get(x, y + h, z) == air; ++h) {
                world.set(x, y + h, z, world.id(post ? style.post : h == kHigh - 2 ? style.band : style.body));
            }
        }
    }
}

// Where another freeway joins, the map has the end of its ramp part from this one for a moment; that is no exit.
bool is_on_ramp(const Way& way) { return way.name.ends_with(" On Ramp"); }

// The map's own name of the road that a ramp leads to, where it leaves this way at the node.
std::optional<std::string> exit_to(const Survey& s, const Course& from, std::int64_t node) {
    const auto starts = [&](std::int64_t at, const Course* not_this) {
        std::vector<const Course*> found;
        for (const Course& c : s.courses) {
            if (&c != not_this && c.samples.front().node == at && at != 0) {
                found.push_back(&c);
            }
        }
        return found;
    };
    for (const Course* ramp : starts(node, &from)) {
        if (!is_motorway(*ramp->way) || !ramp->way->one_way || ramp->way->lanes >= from.way->lanes || ramp->way->name == from.way->name || is_on_ramp(*ramp->way)) {
            continue;
        }
        constexpr std::string_view kOff = " Off Ramp";  // so the map calls most of them: "Warrigal Road Off Ramp"
        if (ramp->way->name.ends_with(kOff)) {
            return ramp->way->name.substr(0, ramp->way->name.size() - kOff.size());
        }
        // The ramp may be several ways in a row.
        constexpr int kWays = 6;
        const Course* at = ramp;
        for (int i = 0; i < kWays && at != nullptr; ++i) {
            const std::int64_t end = at->samples.back().node;
            for (const Junction& j : s.junctions) {
                if (j.node != end) {
                    continue;
                }
                for (const Arm& arm : j.arms) {
                    const Way& way = *s.courses[static_cast<std::size_t>(arm.course)].way;
                    if (!is_motorway(way) && !way.name.empty()) {
                        return way.name;
                    }
                }
            }
            const std::vector<const Course*> next = starts(end, at);
            at = nullptr;
            for (const Course* n : next) {
                if (!n->way->name.empty() && n->way->name != from.way->name && !is_on_ramp(*n->way)) {
                    return n->way->name;
                }
                at = is_motorway(*n->way) && at == nullptr ? n : at;
            }
        }
    }
    return std::nullopt;
}

// The map does not show the frames. Where exactly they stand is invented; what they say are the map's own names.
// False where there is no room for one.
bool frame(World& world, const Ground& g, const Course& c, float at, const std::string& upper, const std::string& lower) {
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
    say(beam + 3, upper);
    say(beam + 2, lower);
    return true;
}

}  // namespace

void dress_freeways(World& world, const Ground& g) {
    barriers(world, g);
    sound_walls(world, g);
    constexpr float kEvery = 600, kShortest = 160;
    for (const Course& c : g.survey->courses) {
        // Of a road for both directions the back of the panel would be empty; those are country roads without frames.
        if (!is_motorway(*c.way) || !c.way->one_way || c.storey != 0 || c.way->name.empty() || c.length() < kShortest || c.way->lanes < 2) {
            continue;
        }
        const auto near = [&](float middle, const std::string& upper, const std::string& lower) {
            const Metres planned = c.at(middle).at;
            if (!world.inside(column(planned.x), world.bottom(), column(planned.z))) {
                return;  // the region that holds this place builds it, also when it has to move
            }
            for (const float shift : {0.f, -12.f, 12.f, -24.f, 24.f, -36.f, 36.f, -48.f, 48.f}) {
                if (middle + shift > 0 && middle + shift < c.length() && frame(world, g, c, middle + shift, upper, lower)) {
                    return;
                }
            }
        };
        // Before each exit, as drivers need it there; not further than every region knows the ramp behind its border.
        constexpr float kBefore = 60, kLeast = 20;
        bool exits = false;
        for (const Sample& p : c.samples) {
            if (const std::optional<std::string> to = p.s > kLeast ? exit_to(*g.survey, c, p.node) : std::nullopt) {
                near(std::max(kLeast, p.s - kBefore), "Exit", *to);
                exits = true;
            }
        }
        if (exits) {
            continue;
        }
        const int count = std::max(1, static_cast<int>(c.length() / kEvery));
        for (int i = 0; i < count; ++i) {
            const float middle = c.length() * (static_cast<float>(i) + 0.5f) / static_cast<float>(count);
            near(middle, c.way->route, c.way->name);
        }
    }
}

}  // namespace real
