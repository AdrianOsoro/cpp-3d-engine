#include "real/railway.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

#include "real/landmarks/landmarks.hpp"
#include "real/lanes.hpp"
#include "real/span.hpp"

namespace real {

namespace {

constexpr float kEvery = 0.45F;  // so that no column is missed on a slanted line

bool belongs_to_wires(const std::string& state) { return state.contains("iron_chain") || state.contains("iron_bars") || state.contains("tripwire"); }

bool is_train(const Course& c) { return c.way->kind == WayKind::train && c.samples.size() > 1; }

// The nearest track beside a place on a platform, and where.
struct Beside {
    const Course* course = nullptr;
    float at = 0;
    double away = 1e9;
};
Beside track_near(const Survey& s, double x, double z, double reach) {
    Beside best;
    for (const Course& c : s.courses) {
        if (!is_train(c)) {
            continue;
        }
        for (std::size_t i = 0; i + 1 < c.samples.size(); ++i) {
            const Sample &a = c.samples[i], &b = c.samples[i + 1];
            const double dx = b.at.x - a.at.x, dz = b.at.z - a.at.z, base = dx * dx + dz * dz;
            const double t = base > 0 ? std::clamp(((x - a.at.x) * dx + (z - a.at.z) * dz) / base, 0.0, 1.0) : 0;
            const double away = std::hypot(a.at.x + dx * t - x, a.at.z + dz * t - z);
            if (away < best.away && away < reach) {
                best = {&c, static_cast<float>(std::lerp(a.s, b.s, t)), away};
            }
        }
    }
    return best;
}

// The highest block that a train fills there. On a slope it lies half a block above the block with the rails, as the rails do; and
// a train rolls smoothly over the steps, so that its height depends on the rails six blocks before and behind, see RailNet::route.
int top_of_train(const Ground& g, const Course& c, float at) {
    constexpr int kHalves = 9;  // a train is just under four blocks high and stands on the block with the rails
    constexpr int kSmooth = 8;  // its six points lie a little more than a block apart
    const auto halves = [&](const Course& course, float there) {
        const Sample p = course.at(there);
        const float level = course.storey == 0 ? g.survey->land.near(column(p.at.x), column(p.at.z)) : p.base;
        return half_blocks(level + p.raise);
    };
    int highest = halves(c, at);
    for (int along = -kSmooth; along <= kSmooth; ++along) {
        const float there = at + static_cast<float>(along), beyond = std::max(-there, there - c.length());
        if (beyond <= 0) {
            highest = std::max(highest, halves(c, there));
            continue;
        }
        // The next piece of the line is another way on the map.
        const auto node = there < 0 ? c.samples.front().node : c.samples.back().node;
        for (const Course& next : g.survey->courses) {
            if (node == 0 || &next == &c || !is_train(next)) {
                continue;
            }
            if (next.samples.front().node == node) {
                highest = std::max(highest, halves(next, std::min(beyond, next.length())));
            }
            if (next.samples.back().node == node) {
                highest = std::max(highest, halves(next, std::max(0.F, next.length() - beyond)));
            }
        }
    }
    return kSea + Ground::floor_half(highest + kHalves);
}

// The lowest block of whatever street, path or tram line passes over a track here, with the beams right under it.
int deck_over(const Survey& s, int storey, int rail, int top, int x, int z) {
    constexpr float kParapet = 1.5F;
    constexpr int kBeams = 1;
    int lowest = kWorldTop;
    for (auto level = s.storeys.upper_bound(storey); level != s.storeys.end(); ++level) {
        for (const Sort sort : {Sort::road, Sort::lane, Sort::path, Sort::tram}) {
            const Near* near = level->second.find(sort, x, z);
            if (storey < 0 && level->first == 0 && sort == Sort::path) {
                continue;  // it goes up a step onto the roof of the track; see roof_over
            }
            if (near == nullptr || near->course < 0 || near->out > kParapet) {
                continue;
            }
            const Sample p = s.courses[static_cast<std::size_t>(near->course)].at(near->s);
            const int deck = kSea + Ground::floor_half(half_blocks(p.base + p.raise));
            if (deck > rail + 1) {
                // Where there is just room for a train there is none for beams.
                lowest = std::min(lowest, deck - kBeams > top ? deck - kBeams : deck);
            }
        }
    }
    return lowest;
}

// What the map calls a tunnel lies here and there hardly deeper than the land, as squares and buildings stand on decks over the
// tracks. There the track gets a roof right above the trains, and walls where it runs through the ground floor of a building.
// Where it lies nearly as high as open land it stays an open cutting.
enum class Over : std::uint8_t { ground, roof, box, sky };
Over over_tunnel(const Ground& g, int rail, int top, int x, int z) {
    const int cover = kSea + Ground::floor_half(g.top.at(x, z)) - rail;
    constexpr int kShallow = 3;
    if (rail + cover > top) {
        return Over::ground;
    }
    const bool building = g.cover.has(x, z) && g.cover.at(x, z) == Cover::building;
    return cover >= kShallow ? Over::roof : building ? Over::box : Over::sky;
}

void roof_over(World& world, const Ground& g) {
    constexpr double kWall = kTrainRoom + 1;
    const BlockId stone = world.id("smooth_stone");
    for (const Course& c : g.survey->courses) {
        if (!is_train(c) || c.storey >= 0) {
            continue;
        }
        for (float at = 0; at <= c.length(); at += kEvery) {
            const Metres p = c.at(at).at, ahead = c.ahead(at);
            const int rail = rail_block(g, c, at), top = top_of_train(g, c, at), roof = top + 1;
            for (double side = -kWall; side <= kWall; side += static_cast<double>(kEvery)) {
                const int x = column(p.x - ahead.z * side), z = column(p.z + ahead.x * side);
                if (!world.inside(x, roof, z) || !g.top.has(x, z) || deck_over(*g.survey, c.storey, rail, top, x, z) <= roof) {
                    continue;
                }
                const Over over = over_tunnel(g, rail, top, x, z);
                if (over == Over::roof || over == Over::box) {
                    world.set(x, roof, z, stone);
                }
                // Whatever of a wall stands in the next track goes again when that is cleared.
                for (int y = rail + 1; over == Over::box && std::abs(side) >= kTrainRoom && y < roof; ++y) {
                    world.set(x, y, z, stone);
                }
            }
        }
    }
}

void clear(World& world, const Ground& g) {
    for (const Course& c : g.survey->courses) {
        if (!is_train(c)) {
            continue;
        }
        for (float at = 0; at <= c.length(); at += kEvery) {
            const Metres p = c.at(at).at, ahead = c.ahead(at);
            const int rail = rail_block(g, c, at), top = top_of_train(g, c, at);
            for (double side = -kTrainRoom + 0.05; side < kTrainRoom; side += static_cast<double>(kEvery)) {
                const int x = column(p.x - ahead.z * side), z = column(p.z + ahead.x * side);
                if (!world.inside(x, rail, z) || !g.top.has(x, z)) {
                    continue;
                }
                // Under the hall of Flinders Street trains have just their own height: its floor lies right over them.
                const int high = built::in_flinders_hall(x, z) ? top - rail : kTrainHigh;
                // A street or square above a tunnel stays whole.
                int cover = rail + high + 1;
                if (c.storey < 0) {
                    const Over over = over_tunnel(g, rail, top, x, z);
                    cover = over == Over::ground ? kSea + Ground::floor_half(g.top.at(x, z)) : over == Over::sky ? cover : top + 1;
                }
                const int lid = std::min(cover, deck_over(*g.survey, c.storey, rail, top, x, z));
                for (int y = rail + 1; y <= rail + high && y < lid; ++y) {
                    // Wires and their posts may stay beside a train and above it, not where it goes.
                    constexpr double kTrainHalf = 1.55;
                    const bool in_train = y <= top && std::abs(side) < kTrainHalf;
                    if (world.inside(x, y, z) && world.get(x, y, z) != air && (in_train || !belongs_to_wires(world.state(world.get(x, y, z))))) {
                        world.set(x, y, z, air);
                    }
                }
            }
        }
    }
}

// Platforms that the map draws on their own; those within a station's building belong to that building.
void lay_platforms(World& world, const Ground& g) {
    const Survey& s = *g.survey;
    constexpr double kReach = 14, kEdge = kTrainRoom + 0.05, kLine = 1.0;
    const BlockId floor = world.id("smooth_stone"), line = world.id("yellow_concrete");
    for (const Building& b : s.tile->buildings) {
        if (b.sort != "platform" || b.name.starts_with("Stop ")) {
            continue;  // those are for trams
        }
        fill_outline(b.outline, world.x0(), world.z0(), 0, [&](int x, int z) {
            if (!world.inside(x, 0, z) || !g.top.has(x, z)) {
                return;
            }
            const Beside near = track_near(s, x + 0.5, z + 0.5, kReach);
            if (near.course == nullptr || near.course->storey < 0 || near.away < kEdge) {
                return;
            }
            const int top = rail_block(g, *near.course, near.at) + kPlatformHigh, ground = kSea + Ground::floor_half(g.top.at(x, z));
            for (int y = std::min(ground, top); y <= top; ++y) {
                world.set(x, y, z, y == top && near.away < kEdge + kLine ? line : floor);
            }
        });
    }
}

}  // namespace

int rail_block(const Ground& ground, const Course& course, float at) {
    const Sample p = course.at(at);
    const float level = course.storey == 0 ? ground.survey->land.near(column(p.at.x), column(p.at.z)) : p.base;
    return kSea + Ground::floor_half(half_blocks(level + p.raise));
}

void clear_railway(World& world, const Ground& ground) {
    roof_over(world, ground);
    clear(world, ground);
    lay_platforms(world, ground);
}

}  // namespace real
