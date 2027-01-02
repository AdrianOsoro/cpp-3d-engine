#include "engine/view/light_probes.hpp"

#include <algorithm>
#include <cmath>

namespace engine {

namespace {

constexpr float kAside = 0.3F;      // of the way between two probes: so far before a surface its light is looked up, or probes behind it would count
constexpr float kBeside = 0.015F;   // of the way between two probes: so far before a surface, and so far towards the eye, it is asked on which side of a wall that is
constexpr float kAtLeast = 0.02F;   // for so much what all probes say together counts, or the only one that sees a point would count for nothing if it is far

Vec3 on_side(const std::array<Vec3, 6>& light, Vec3 n) {  // as sky_light_on()
    return light[n.x >= 0 ? 0 : 1] * (n.x * n.x) + light[n.y >= 0 ? 2 : 3] * (n.y * n.y) + light[n.z >= 0 ? 4 : 5] * (n.z * n.z);
}

float nearness(Vec3 part, std::size_t k) { return ((k & 1) != 0 ? part.x : 1 - part.x) * ((k & 2) != 0 ? part.y : 1 - part.y) * ((k & 4) != 0 ? part.z : 1 - part.z); }

// Which of the eight of a cube count, and how much.
struct Seen {
    std::array<const Probe*, 8> probes{};
    ProbeShares counts{};
    float sum = 0;
    bool any = false;  // some would, if walls did not stand before them
};
Seen sees(const ProbeBox& box, std::span<const Probe> probes, Int3 cube, const ProbeShares* shares) {
    Seen seen;
    for (std::size_t k = 0; k < 8; ++k) {
        const int x = static_cast<int>(k & 1), y = static_cast<int>(k >> 1 & 1), z = static_cast<int>(k >> 2);
        const Probe& one = probes[static_cast<std::size_t>(((cube.y + y) * box.counts.z + cube.z + z) * box.counts.x + cube.x + x)];
        seen.probes[k] = &one, seen.any = seen.any || one.counts > 0;
        seen.counts[k] = one.counts * (shares == nullptr ? 1 : (*shares)[k]), seen.sum += seen.counts[k];
    }
    return seen;
}

struct Found {
    Vec3 light;
    float known = 0;  // how much of it counts; for the rest there is what lies round that grid
};

// `at`: from the box's low corner, in metres. `slowly`: there is something round this grid, and not only the sky.
Found look_up(const ProbeBox& box, std::span<const Probe> probes, const ProbeWalls* walls, std::span<const std::uint8_t> holds_of, bool slowly, Vec3 at, Vec3 normal, Vec3 to_eye) {
    const Vec3 in = (at + normal * (kAside * box.apart)) * (1 / box.apart);
    const Vec3 last{static_cast<float>(box.counts.x - 1), static_cast<float>(box.counts.y - 1), static_cast<float>(box.counts.z - 1)};
    const auto beyond = [](float x, float end) { return std::max(-x, x - end); };
    // What the last probes say holds on beyond them, less and less: upwards and downwards for one step, to the sides, where one walks, for more than half as far as
    // the grid is wide. So it is exact up to the last probe, and a walk over it never sees a line.
    constexpr float kHoldsOn = 0.6F, kMostSteps = 16;
    const auto holds = [&](float x, float end) { const float steps = slowly ? std::clamp(end * kHoldsOn, 1.0F, kMostSteps) : 1; return (0.5F + steps - beyond(x, end)) / steps; };
    const float inside = std::clamp(std::min({1.5F - beyond(in.y, last.y), holds(in.x, last.x), holds(in.z, last.z)}), 0.0F, 1.0F);
    if (inside == 0) {
        return {};
    }
    const Vec3 held{std::clamp(in.x, 0.0F, last.x), std::clamp(in.y, 0.0F, last.y), std::clamp(in.z, 0.0F, last.z)};
    const auto cell = [](float x, float end) { return std::min(static_cast<std::int32_t>(x), static_cast<std::int32_t>(end) - 1); };
    const Int3 low{cell(held.x, last.x), cell(held.y, last.y), cell(held.z, last.z)};
    const Vec3 part = held - Vec3{static_cast<float>(low.x), static_cast<float>(low.y), static_cast<float>(low.z)};
    const Vec3 before = at * (1 / box.apart) + (normal + to_eye) * kBeside;
    const ProbeShares* const seen = walls == nullptr || walls->empty() ? nullptr : walls->shares(low, before - (held - part));
    const Seen those = sees(box, probes, low, seen);
    if (!those.any) {
        return {};
    }
    // Nobody has looked far beyond the grid which side of a wall a point is on, and a probe that does not count lies in one. So there what the corners beside such a
    // cube say fades away, from kOutside to kFurthest.
    float holds_on = 1;
    if (const float outside = std::max({beyond(before.x, last.x), beyond(before.y, last.y), beyond(before.z, last.z)}) - ProbeWalls::kOutside; outside > 0) {
        const std::uint8_t corners = holds_of.empty() ? holding_corners(box, probes, walls, low) : holds_of[static_cast<std::size_t>((low.y * (box.counts.z - 1) + low.z) * (box.counts.x - 1) + low.x)];
        float of_them = 0;
        for (std::size_t k = 0; k < 8; ++k) {
            of_them += (corners >> k & 1) != 0 ? nearness(part, k) : 0;
        }
        holds_on = 1 - std::min(outside / (ProbeWalls::kFurthest - ProbeWalls::kOutside), 1.0F) * (1 - std::min(of_them, 1.0F));
    }
    if (holds_on == 0) {
        return {};
    }
    Found found{.light = {}, .known = inside * holds_on};
    const float in_all = those.sum > 0 && those.sum < 8 ? kAtLeast / those.sum : 0;  // where all eight count, as nearly everywhere, they need no such help
    float all = in_all * those.sum;
    for (std::size_t k = 0; k < 8 && those.sum > 0; ++k) {
        const float near_by = nearness(part, k);
        all += near_by * those.counts[k];
        if (const float share = (near_by + in_all) * those.counts[k]; share > 0) {
            found.light = found.light + on_side(those.probes[k]->light, normal) * share;
        }
    }
    found.light = found.light * (1 / std::max(all, kAtLeast));
    return found;
}

Vec3 over(const Found& found, Vec3 round) { return found.known == 1 ? found.light : found.light * found.known + round * (1 - found.known); }

}  // namespace

std::uint8_t holding_corners(const ProbeBox& box, std::span<const Probe> probes, const ProbeWalls* walls, Int3 cube) {
    if (walls == nullptr) {
        return 0xff;
    }
    // The 27 cubes round it and itself, as far as there are any: a corner holds if all eight that meet there are whole.
    std::uint32_t corners = 0xff;
    const Int3 cubes{box.counts.x - 1, box.counts.y - 1, box.counts.z - 1};
    for (std::int32_t y = std::max(cube.y - 1, 0); y <= std::min(cube.y + 1, cubes.y - 1); ++y) {
        for (std::int32_t z = std::max(cube.z - 1, 0); z <= std::min(cube.z + 1, cubes.z - 1); ++z) {
            for (std::int32_t x = std::max(cube.x - 1, 0); x <= std::min(cube.x + 1, cubes.x - 1); ++x) {
                bool whole = walls->empty() || walls->is_whole({x, y, z});
                for (std::int32_t k = 0; whole && k < 8; ++k) {
                    whole = probes[static_cast<std::size_t>(((y + (k >> 1 & 1)) * box.counts.z + z + (k >> 2)) * box.counts.x + x + (k & 1))].counts > 0;
                }
                if (!whole) {
                    const auto touches = [](std::int32_t step, std::uint32_t low, std::uint32_t high) { return step < 0 ? low : step > 0 ? high : low | high; };
                    corners &= ~(touches(x - cube.x, 0x55, 0xaa) & touches(y - cube.y, 0x33, 0xcc) & touches(z - cube.z, 0x0f, 0xf0));
                }
            }
        }
    }
    return static_cast<std::uint8_t>(corners);
}

std::vector<std::uint8_t> holding_corners(const ProbeBox& box, std::span<const Probe> probes, const ProbeWalls* walls) {
    std::vector<std::uint8_t> all;
    all.reserve(probes.size());
    for (std::int32_t y = 0; y + 1 < box.counts.y; ++y) {
        for (std::int32_t z = 0; z + 1 < box.counts.z; ++z) {
            for (std::int32_t x = 0; x + 1 < box.counts.x; ++x) {
                all.push_back(holding_corners(box, probes, walls, {x, y, z}));
            }
        }
    }
    return all;
}

std::optional<std::array<Probe, 8>> as_seen(const ProbeBox& box, std::span<const Probe> probes, Int3 cube, const ProbeShares* shares) {
    const Seen those = sees(box, probes, cube, shares);
    if (!those.any) {
        return {};
    }
    std::array<Probe, 8> eight;
    std::ranges::fill(eight, Probe{.light = {}, .counts = kAtLeast});
    for (std::size_t side = 0; side < 6 && those.sum > 0; ++side) {
        Vec3 sum{};
        for (std::size_t k = 0; k < 8; ++k) {
            eight[k].light[side] = those.probes[k]->light[side] * those.counts[k], sum = sum + eight[k].light[side];
        }
        for (Probe& one : eight) {
            one.light[side] = one.light[side] + sum * (kAtLeast / those.sum);
        }
    }
    for (std::size_t k = 0; k < 8; ++k) {
        eight[k].counts += those.counts[k];
    }
    return eight;
}

Vec3 light_within(const LightProbes& all, const Daylight& day, Vec3 at, Vec3 normal, Vec3 to_eye) {
    const Found fine = all.probes.empty() ? Found{} : look_up(all.box, all.probes, all.walls, all.holds, !all.wide_probes.empty(), at, normal, to_eye);
    if (fine.known == 1) {
        return fine.light;
    }
    const Found wide = all.wide_probes.empty() ? Found{} : look_up(all.wide, all.wide_probes, nullptr, {}, true, at - (all.wide.low - all.box.low), normal, to_eye);
    return over(fine, over(wide, sky_light_on(day, normal)));
}
Vec3 light_on(const LightProbes& all, const Daylight& day, Place point, Vec3 normal, Vec3 to_eye) {
    return light_within(all, day, point - all.box.low, normal, to_eye);
}

}  // namespace engine
