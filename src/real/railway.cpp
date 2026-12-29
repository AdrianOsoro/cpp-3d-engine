#include "real/railway.hpp"

#include <algorithm>
#include <cmath>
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

// The lowest block of whatever street, path or tram line passes over a track here, with the beams right under it.
int deck_over(const Survey& s, int storey, int rail, int x, int z) {
    constexpr float kParapet = 1.5F;
    constexpr int kBeams = 1;
    int lowest = kWorldTop;
    for (auto level = s.storeys.upper_bound(storey); level != s.storeys.end(); ++level) {
        for (const Sort sort : {Sort::road, Sort::lane, Sort::path, Sort::tram}) {
            const Near* near = level->second.find(sort, x, z);
            if (near == nullptr || near->course < 0 || near->out > kParapet) {
                continue;
            }
            const Sample p = s.courses[static_cast<std::size_t>(near->course)].at(near->s);
            const int deck = kSea + Ground::floor_half(half_blocks(p.base + p.raise));
            if (deck > rail + 1) {
                lowest = std::min(lowest, deck - kBeams);
            }
        }
    }
    return lowest;
}

void clear(World& world, const Ground& g) {
    for (const Course& c : g.survey->courses) {
        if (!is_train(c)) {
            continue;
        }
        for (float at = 0; at <= c.length(); at += kEvery) {
            const Metres p = c.at(at).at, ahead = c.ahead(at);
            const int rail = rail_block(g, c, at);
            for (double side = -kTrainRoom + 0.05; side < kTrainRoom; side += static_cast<double>(kEvery)) {
                const int x = column(p.x - ahead.z * side), z = column(p.z + ahead.x * side);
                if (!world.inside(x, rail, z) || !g.top.has(x, z)) {
                    continue;
                }
                // Under the hall of Flinders Street trains have just their own height: its floor lies right over them.
                constexpr int kUnderTheHall = 4;
                const int high = built::in_flinders_hall(x, z) ? kUnderTheHall : kTrainHigh;
                // A street or square above a tunnel stays whole.
                const int cover = c.storey < 0 ? kSea + Ground::floor_half(g.top.at(x, z)) - 1 : rail + high + 1;
                const int lid = std::min(cover, deck_over(*g.survey, c.storey, rail, x, z));
                for (int y = rail + 1; y <= rail + high && y < lid; ++y) {
                    if (world.inside(x, y, z) && world.get(x, y, z) != air && !belongs_to_wires(world.state(world.get(x, y, z)))) {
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
    clear(world, ground);
    lay_platforms(world, ground);
}

}  // namespace real
