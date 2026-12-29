#include "real/fences.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include "real/streets.hpp"
#include "real/wires.hpp"

namespace real {

namespace {

// Where a line may stand. It opens for every way and track: there is the gate.
bool free_ground(const Ground& g, int x, int z) {
    if (!g.cover.has(x, z)) {
        return false;
    }
    const Cover cover = g.cover.at(x, z);
    return cover == Cover::green || cover == Cover::strip || cover == Cover::island;
}

struct Look {
    BlockId low, top;  // of all but the highest block, and of that
    int high;
};

class Lines {
public:
    Lines(World& world, const Ground& g) : world_(world), g_(g) {}

    // `only` tells where it may stand; nullptr: wherever there is room.
    void barrier(const MapLine& line, const std::function<bool(int, int)>& only = nullptr);
    void paddocks();
    void cliff(const MapLine& line);
    void dam(const MapLine& line);

private:
    template <typename Action>
    static void along(const MapLine& line, Action action) {
        for (std::size_t i = 0; i + 1 < line.points.size(); ++i) {
            along_line(line.points[i], line.points[i + 1], [&](int x, int z) { action(x, z, i); });
        }
    }
    Look look_of(const MapLine& line) {
        const auto id = [&](std::string_view name) { return world_.id(name); };
        const auto high = [&](int usual, int most) { return line.height > 0 ? std::clamp(static_cast<int>(std::lround(line.height)), 1, most) : usual; };
        const std::string& d = line.detail;
        if (line.kind == LineKind::hedge) {
            const BlockId leaves = id("oak_leaves[distance=7,persistent=true,waterlogged=false]");
            return {leaves, leaves, high(2, 4)};
        }
        if (line.kind == LineKind::wall) {
            const BlockId body = d.contains("brick") ? id("bricks") : id("stone_bricks"), top = d.contains("brick") ? id("brick_wall") : id("stone_brick_wall");
            return {body, top, high(2, 6)};
        }
        if (d.contains("chain") || d.contains("metal") || d.contains("railing") || d.contains("bars")) {
            return {id("iron_bars"), id("iron_bars"), high(2, 4)};
        }
        // Posts and wire on farms, palings in town: both are wood here.
        return {id("oak_fence"), id("oak_fence"), high(1, 3)};
    }

    World& world_;
    const Ground& g_;
};

// The map shows no gates in most fences, so these are invented: one in the middle, and one every kGateEvery blocks along a
// long line. Without them nobody could enter a paddock.
void Lines::barrier(const MapLine& line, const std::function<bool(int, int)>& only) {
    constexpr std::size_t kGateEvery = 60, kShortest = 12;
    const Look look = look_of(line);
    std::vector<std::pair<int, int>> columns;
    along(line, [&](int x, int z, std::size_t) {
        if (columns.empty() || columns.back() != std::pair(x, z)) {
            columns.emplace_back(x, z);
        }
    });
    std::vector<char> gate(columns.size(), 0);  // 1: the fence runs along x here, 2: along z
    const std::size_t gates = columns.size() < kShortest ? 0 : columns.size() / kGateEvery + 1;
    for (std::size_t n = 0; n < gates; ++n) {
        // A gate joins its fence only where that runs straight.
        for (std::size_t k = (2 * n + 1) * columns.size() / (2 * gates); k + 1 < columns.size(); ++k) {
            const auto [x, z] = columns[k];
            if (k > 0 && columns[k - 1].second == z && columns[k + 1].second == z) {
                gate[k] = 1;
                break;
            }
            if (k > 0 && columns[k - 1].first == x && columns[k + 1].first == x) {
                gate[k] = 2;
                break;
            }
        }
    }
    // A short one from house to house closes the way into a yard: it is a gate.
    const auto at_house = [&](std::pair<int, int> end) {
        constexpr int kNear = 2;
        for (int oz = -kNear; oz <= kNear; ++oz) {
            for (int ox = -kNear; ox <= kNear; ++ox) {
                if (g_.cover.has(end.first + ox, end.second + oz) && g_.cover.at(end.first + ox, end.second + oz) == Cover::building) {
                    return true;
                }
            }
        }
        return false;
    };
    if (gates == 0 && !columns.empty() && line.kind != LineKind::hedge && at_house(columns.front()) && at_house(columns.back())) {
        const auto [fx, fz] = columns.front();
        const auto [bx, bz] = columns.back();
        const bool along_x = std::abs(bx - fx) > std::abs(bz - fz);
        // As near the middle as it runs straight: beside a corner the next post would stand before the gate.
        const auto in_line = [&](std::size_t k, std::size_t other) { return along_x ? columns[k].second == columns[other].second : columns[k].first == columns[other].first; };
        const std::size_t middle = columns.size() / 2;
        const auto off = [&](std::size_t k) { return k > middle ? k - middle : middle - k; };
        std::size_t best = columns.size();
        for (std::size_t k = 0; k < columns.size(); ++k) {
            const bool straight = (k == 0 || in_line(k, k - 1)) && (k + 1 == columns.size() || in_line(k, k + 1));
            if (straight && (best == columns.size() || off(k) < off(best))) {
                best = k;
            }
        }
        if (best < columns.size()) {
            gate[best] = along_x ? 1 : 2;
        }
    }
    const std::string in_wall = line.kind == LineKind::wall ? "true" : "false";
    for (std::size_t k = 0; k < columns.size(); ++k) {
        const auto [x, z] = columns[k];
        if (!world_.inside(x, world_.bottom(), z) || !free_ground(g_, x, z) || (only && !only(x, z))) {
            continue;
        }
        const int y = g_.y_on(x, z);
        if (gate[k] != 0) {
            world_.set(x, y, z, world_.id(std::string("oak_fence_gate[facing=") + (gate[k] == 1 ? "north" : "east") + ",in_wall=" + in_wall + ",open=false,powered=false]"));
            continue;
        }
        for (int h = 0; h < look.high; ++h) {
            if (h == 0 || world_.get(x, y + h, z) == air) {
                world_.set(x, y + h, z, h + 1 == look.high ? look.top : look.low);
            }
        }
    }
}

// The map seldom knows the fences of paddocks, but farmland along a country road always has one. These are invented: they follow
// the road at the width of its reserve, and stand only where the map shows farmland.
void Lines::paddocks() {
    constexpr float kReserve = 7, kKeepOff = 4;
    const Survey& s = *g_.survey;
    for (const Course& c : s.courses) {
        if (!is_country_road(*c.way) || c.storey != 0) {
            continue;
        }
        for (const float way : {-1.f, 1.f}) {
            // The whole way, also what lies outside, so that both regions of a border put the gates in the same places.
            MapLine line;
            line.id = c.way->id;
            line.kind = LineKind::fence;
            for (const Sample& p : c.samples) {
                const Metres ahead = c.ahead(p.s);
                const float side = way * (c.half_at(p.s) + kReserve);
                line.points.push_back({p.at.x - ahead.z * side, p.at.z + ahead.x * side});
            }
            barrier(line, [&](int x, int z) {
                const Near* road = s.storeys.at(0).find(Sort::road, x, z);
                const std::int16_t area = s.area.at(x, z);
                return area >= 0 && s.tile->areas[static_cast<std::size_t>(area)].kind == AreaKind::farmland && (road == nullptr || road->out >= kKeepOff);
            });
        }
    }
}

// The land already falls here; what is steep of it shows bare rock, or earth on an embankment.
void Lines::cliff(const MapLine& line) {
    // The land's heights are smooth, so a cliff can be a stair of single blocks: its slope is measured over two.
    constexpr int kBeside = 3, kSteep = 2, kOver = 2;
    const Mix rock = line.kind == LineKind::cliff ? world_.mix({{"stone", 4}, {"andesite", 2}, {"tuff", 1}}) : world_.mix({{"coarse_dirt", 2}, {"dirt", 3}});
    along(line, [&](int x, int z, std::size_t) {
        for (int oz = -kBeside; oz <= kBeside; ++oz) {
            for (int ox = -kBeside; ox <= kBeside; ++ox) {
                const int px = x + ox, pz = z + oz;
                if (!world_.inside(px, world_.bottom(), pz) || !free_ground(g_, px, pz)) {
                    continue;
                }
                const int y = g_.y_on(px, pz) - 1;
                int lowest = y;
                for (const Dir d : all_dirs) {
                    if (g_.top.has(px + dx(d), pz + dz(d))) {
                        lowest = std::min(lowest, g_.y_on(px + dx(d), pz + dz(d)) - 1);
                    }
                }
                int below = y;
                for (int bz = pz - kOver; bz <= pz + kOver; ++bz) {
                    for (int bx = px - kOver; bx <= px + kOver; ++bx) {
                        if (g_.top.has(bx, bz)) {
                            below = std::min(below, g_.y_on(bx, bz) - 1);
                        }
                    }
                }
                const bool steep = y - below >= kSteep;
                for (int py = std::min(lowest + 1, y); py <= y && steep; ++py) {
                    world_.set(px, py, pz, rock.at(px, py, pz));
                }
                if (steep) {
                    world_.set(px, y + 1, pz, air);  // no grass grows on it
                }
            }
        }
    });
}

// A wall from the bed up to a level crest. Its ends climb the banks, so the crest is the height of most of its points, not of the
// highest. A closed line is the outline of a dam of earth: the land has its body already.
void Lines::dam(const MapLine& line) {
    constexpr int kHalf = 1, kDeepest = 90;
    const bool closed = line.points.size() > 2 && distance(line.points.front(), line.points.back()) < 0.01;
    if (line.ground.empty()) {
        return;
    }
    if (closed) {
        // High dams are piled up from rock, low ones are banks of earth with grass on them; the height that parts them is judged.
        constexpr float kOfRock = 60;
        const auto [least, most] = std::ranges::minmax(line.ground);
        if (most - least < kOfRock) {
            return;
        }
        const Mix rock = world_.mix({{"stone", 4}, {"andesite", 3}, {"cobblestone", 2}});
        fill_outline({line.points, {}}, world_.x0(), world_.z0(), 0, [&](int x, int z) {
            if (free_ground(g_, x, z)) {
                const int y = g_.y_on(x, z) - 1;
                for (int py = y - 2; py <= y; ++py) {
                    world_.set(x, py, z, rock.at(x, py, z));
                }
                world_.set(x, y + 1, z, air);  // no grass grows on it
            }
        });
        return;
    }
    std::vector<float> heights = line.ground;
    std::ranges::nth_element(heights, heights.begin() + static_cast<std::ptrdiff_t>(heights.size() / 2));
    const float crest = heights[heights.size() / 2];
    const Mix concrete = world_.mix({{"light_gray_concrete", 4}, {"andesite", 1}});
    along(line, [&](int x, int z, std::size_t) {
        for (int oz = -kHalf; oz <= kHalf; ++oz) {
            for (int ox = -kHalf; ox <= kHalf; ++ox) {
                const int px = x + ox, pz = z + oz;
                if (!world_.inside(px, world_.bottom(), pz) || !g_.cover.has(px, pz)) {
                    continue;
                }
                const Cover cover = g_.cover.at(px, pz);
                if (!free_ground(g_, px, pz) && cover != Cover::water) {
                    continue;  // a road along the crest keeps its surface
                }
                // Where the land lies too low for the wall, the water beside it tells how high it must be.
                constexpr int kShore = 4;
                int top = kSea + column(crest), foot = g_.y_on(px, pz);
                for (int wz = pz - kShore; wz <= pz + kShore; ++wz) {
                    for (int wx = px - kShore; wx <= px + kShore; ++wx) {
                        if (g_.cover.has(wx, wz) && g_.cover.at(wx, wz) == Cover::water) {
                            top = std::max(top, g_.y_on(wx, wz) + 1);
                        } else if (g_.top.has(wx, wz)) {
                            foot = std::min(foot, g_.y_on(wx, wz));  // no soil shows in the wall's face
                        }
                    }
                }
                for (int py = std::max(world_.bottom() + 1, top - kDeepest); py <= top; ++py) {
                    const BlockId there = world_.get(px, py, pz);
                    if (py >= foot || cover == Cover::water || there == air) {
                        world_.set(px, py, pz, concrete.at(px, py, pz));
                    }
                }
            }
        }
    });
}

struct Support {
    Metres at;
    double foot;  // the ground's height, as a block's y
};

// The supports of a line in order: every point of it, and evenly spaced ones where the map leaves a long gap. The map's own
// poles are such points; which of them this tile knows must not matter, or its neighbour would string the wires otherwise.
std::vector<Support> supports_of(const MapLine& line, double every) {
    std::vector<Support> all;
    for (std::size_t i = 0; i < line.points.size(); ++i) {
        all.push_back({line.points[i], kSea + 1.0 + line.ground[i]});
        if (i + 1 < line.points.size()) {
            const Metres a = line.points[i], b = line.points[i + 1];
            const int more = static_cast<int>(distance(a, b) / (every * 1.5));
            for (int k = 1; k <= more; ++k) {
                const double t = k / (more + 1.0);
                all.push_back({{std::lerp(a.x, b.x, t), std::lerp(a.z, b.z, t)}, kSea + 1.0 + std::lerp(line.ground[i], line.ground[i + 1], t)});
            }
        }
    }
    return all;
}

}  // namespace

void build_lines(World& world, const Ground& ground, const TileLines& lines) {
    Lines builder(world, ground);
    for (const MapLine& line : lines.lines) {
        switch (line.kind) {
            case LineKind::fence:
            case LineKind::wall:
            case LineKind::hedge: builder.barrier(line); break;
            case LineKind::cliff:
            case LineKind::embankment: builder.cliff(line); break;
            case LineKind::dam_wall: builder.dam(line); break;
            case LineKind::power_line:
            case LineKind::street_power_line: break;
        }
    }
    builder.paddocks();
}

void string_power_lines(World& world, const Ground& g, const TileLines& lines) {
    constexpr double kTowerEvery = 350, kPoleEvery = 45;
    constexpr int kTowerHigh = 38, kPoleHigh = 9;
    Wires wires;
    // In a substation many lines bend many times within a few metres: they share what already stands there.
    constexpr double kTowersApart = 24, kPolesApart = 6;
    std::vector<Metres> towers, poles;
    for (const MapLine& line : lines.lines) {
        const bool high = line.kind == LineKind::power_line;
        if ((!high && line.kind != LineKind::street_power_line) || line.points.size() < 2 || line.ground.size() != line.points.size()) {
            continue;
        }
        const std::vector<Support> supports = supports_of(line, high ? kTowerEvery : kPoleEvery);
        const int tall = line.height > 0 ? std::clamp(static_cast<int>(std::lround(line.height)), 6, 44) : high ? kTowerHigh : kPoleHigh;
        const double wire_y = tall - (high ? 6 : 1);
        for (std::size_t i = 0; i < supports.size(); ++i) {
            const Metres here = supports[i].at, before = supports[i == 0 ? 0 : i - 1].at, after = supports[std::min(i + 1, supports.size() - 1)].at;
            const double length = std::max(1e-6, distance(before, after));
            const Metres across{-(after.z - before.z) / length, (after.x - before.x) / length};
            const int arm = high ? 6 : 2;  // nearer together the wires would touch
            if (i + 1 < supports.size()) {
                // Each wire keeps one direction from support to support, square to the stretch between them.
                const Support& next = supports[i + 1];
                const double stretch = std::max(1e-6, distance(here, next.at));
                const Metres side{-(next.at.z - here.z) / stretch, (next.at.x - here.x) / stretch};
                const double sag = std::min(high ? 9.0 : 1.0, stretch / 40);
                for (const int out : {-arm, 0, arm}) {
                    if (out == 0 && !high) {
                        continue;
                    }
                    const double up = wire_y + (out == 0 && high ? 5 : 0);
                    wires.span({here.x + side.x * out, here.z + side.z * out}, supports[i].foot + up, {next.at.x + side.x * out, next.at.z + side.z * out}, next.foot + up, sag);
                }
            }
            const int x = column(here.x), z = column(here.z);
            const Cover under = g.cover.has(x, z) ? g.cover.at(x, z) : Cover::building;
            if (under == Cover::building || (!high && (under == Cover::road || under == Cover::lane || under == Cover::tram || under == Cover::train || brushes_cars(*g.survey, x, z)))) {
                continue;  // on a roof or in a lane the map's place is not exact enough for a pole
            }
            std::vector<Metres>& standing = high ? towers : poles;
            if (std::ranges::any_of(standing, [&](Metres other) { return distance(other, here) < (high ? kTowersApart : kPolesApart); })) {
                continue;
            }
            standing.push_back(here);
            const int foot = g.y_on(x, z), top = static_cast<int>(supports[i].foot) + tall;
            if (!high) {
                for (int y = foot; y <= top; ++y) {
                    world.set(x, y, z, world.id("stripped_spruce_log[axis=y]"));
                }
            } else {
                // Four legs that lean together, tied every six blocks.
                for (int y = foot - 1; y <= top; ++y) {
                    const double t = static_cast<double>(y - foot) / std::max(1, top - foot);
                    const int half = std::max(0, static_cast<int>(std::lround(3.2 * (1 - 1.3 * t))));
                    const bool tie = (y - foot) % 6 == 5;
                    for (int oz = -half; oz <= half; ++oz) {
                        for (int ox = -half; ox <= half; ++ox) {
                            const bool leg = std::abs(ox) == half && std::abs(oz) == half, rim = std::abs(ox) == half || std::abs(oz) == half;
                            // A tower's true width is guessed: over a road or track its legs begin above the traffic.
                            const bool wheels = !free_ground(g, x + ox, z + oz) || brushes_cars(*g.survey, x + ox, z + oz);
                            constexpr int kTraffic = 6;
                            if ((leg || (tie && rim)) && (!wheels || y >= foot + kTraffic)) {
                                world.set(x + ox, y, z + oz, world.id("iron_bars"));
                            }
                        }
                    }
                }
            }
            const int arm_y = static_cast<int>(supports[i].foot + wire_y) + 1;
            along_line({here.x - across.x * arm, here.z - across.z * arm}, {here.x + across.x * arm, here.z + across.z * arm}, [&](int px, int pz) {
                world.set_if_air(px, arm_y, pz, world.id(high ? "iron_bars" : "spruce_fence"));
            });
        }
    }
    wires.draw(world, 1);
}

}  // namespace real
