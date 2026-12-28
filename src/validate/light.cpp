#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <utility>

#include "validate/scene.hpp"

namespace {

constexpr int kHeight = top_y - bottom_y;
constexpr int kDarkStretch = 16;           // how far from any light a street may run
constexpr std::size_t kSmallestStretch = 24;  // columns; fewer is a shadow at the kerb between two lamps
constexpr int kLitStreet = 4;              // light level that counts as lit
constexpr int kMeltsAbove = 11;            // ice and snow layers melt in brighter light
constexpr int kHighestCeiling = 14;
constexpr std::size_t kSmallestRoom = 6;   // standing places; fewer is the top of a cupboard, not a room

// Light from lamps in every cell, spread the way the game does it. Daylight is left out: at night it is gone.
class LightMap {
public:
    explicit LightMap(const Scene& scene) : s_(scene), level_(static_cast<std::size_t>(region_size) * region_size * kHeight) {
        std::array<std::vector<std::uint32_t>, 16> waiting;
        scene.each_block([&](int x, int y, int z, BlockId id) {
            if (const std::uint8_t glow = scene.blocks[id].glow; glow > 0) {
                const std::size_t at = index(x - scene.w.x0(), y - bottom_y, z - scene.w.z0());
                level_[at] = glow;
                waiting[glow].push_back(static_cast<std::uint32_t>(at));
            }
        });
        for (int level = 15; level > 1; --level) {
            auto& now = waiting[static_cast<std::size_t>(level)];
            for (std::size_t i = 0; i < now.size(); ++i) {
                const std::uint32_t from = now[i];
                if (level_[from] != level) {
                    continue;  // a brighter light got here first
                }
                const int y = static_cast<int>(from % kHeight), x = static_cast<int>(from / kHeight % region_size), z = static_cast<int>(from / kHeight / region_size);
                const Block& here = block(x, y, z);
                for (int side = 0; side < 6; ++side) {
                    const int nx = x + (side == 1) - (side == 3), nz = z + (side == 2) - (side == 0), ny = y + (side == 4) - (side == 5);
                    if (nx < 0 || nz < 0 || ny < 0 || nx >= region_size || nz >= region_size || ny >= kHeight) {
                        continue;
                    }
                    const Block& there = block(nx, ny, nz);
                    const int back = side < 4 ? (side + 2) % 4 : 9 - side;
                    if ((here.glow == 0 && (here.dark >> side & 1) != 0) || (there.dark >> back & 1) != 0) {
                        continue;
                    }
                    const int next = level - 1 - there.dims;
                    const std::size_t to = index(nx, ny, nz);
                    if (next > level_[to]) {
                        level_[to] = static_cast<std::uint8_t>(next);
                        waiting[static_cast<std::size_t>(next)].push_back(static_cast<std::uint32_t>(to));
                    }
                }
            }
            now = {};
        }
    }

    int at(int x, int y, int z) const { return s_.inside(x, y, z) ? level_[index(x - s_.w.x0(), y - bottom_y, z - s_.w.z0())] : 0; }

private:
    static std::size_t index(int x, int y, int z) {
        return (static_cast<std::size_t>(z) * region_size + static_cast<std::size_t>(x)) * kHeight + static_cast<std::size_t>(y);
    }
    const Block& block(int x, int y, int z) const { return s_.blocks[s_.w.grid().at(x, y, z)]; }

    const Scene& s_;
    std::vector<std::uint8_t> level_;
};

void check_streets(const Scene& scene, const LightMap& light, std::vector<Problem>& out) {
    // Distances spread from every lit place over the whole map, so a lamp beside the road counts as well.
    constexpr int kFar = 1000;
    Map<int> distance(kFar);
    Map<int> surface(0);
    std::vector<std::pair<int, int>> queue;
    const int x0 = scene.w.x0(), z0 = scene.w.z0();
    for (const RoadNote& road : scene.w.notes().roads) {
        if (road.use != RoadUse::street && road.use != RoadUse::freeway && road.use != RoadUse::ramp) {
            continue;
        }
        const int x = road.x - x0, z = road.z - z0;
        surface(x, z) = std::max(surface(x, z), road.y);
        if (distance(x, z) != 0 && (light.at(road.x, road.y + 1, road.z) >= kLitStreet || light.at(road.x, road.y + 2, road.z) >= kLitStreet)) {
            distance(x, z) = 0;
            queue.emplace_back(x, z);
        }
    }
    for (std::size_t i = 0; i < queue.size(); ++i) {
        const auto [x, z] = queue[i];
        for (const Dir d : all_dirs) {
            const int nx = x + dx(d), nz = z + dz(d);
            if (Map<int>::inside(nx, nz) && distance(nx, nz) > distance(x, z) + 1) {
                distance(nx, nz) = distance(x, z) + 1;
                queue.emplace_back(nx, nz);
            }
        }
    }
    Map<unsigned char> seen;
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const auto dark = [&](int nx, int nz) { return Map<int>::inside(nx, nz) && seen(nx, nz) == 0 && surface(nx, nz) != 0 && distance(nx, nz) > kDarkStretch; };
            if (!dark(x, z)) {
                continue;
            }
            std::vector<std::pair<int, int>> stretch{{x, z}};
            seen(x, z) = 1;
            // The next region's lamps are unknown, so only what is dark further in counts.
            bool inner = false;
            for (std::size_t i = 0; i < stretch.size(); ++i) {
                const auto [cx, cz] = stretch[i];
                inner |= std::min({cx, cz, region_size - 1 - cx, region_size - 1 - cz}) > kDarkStretch;
                for (const Dir d : all_dirs) {
                    if (dark(cx + dx(d), cz + dz(d))) {
                        seen(cx + dx(d), cz + dz(d)) = 1;
                        stretch.emplace_back(cx + dx(d), cz + dz(d));
                    }
                }
            }
            if (inner && stretch.size() >= kSmallestStretch) {
                const auto [mx, mz] = stretch[stretch.size() / 2];
                out.push_back({"street without light", x0 + mx, surface(mx, mz), z0 + mz, std::format("{} columns further than {} from any light", stretch.size(), kDarkStretch)});
            }
        }
    }
}

void check_rooms(const Scene& scene, const Layout& layout, const LightMap& light, std::vector<Problem>& out) {
    const Walker walker(scene.w);
    const int x0 = scene.w.x0(), z0 = scene.w.z0();
    std::vector<bool> seen(static_cast<std::size_t>(region_size) * region_size * kHeight);
    const auto cell = [&](Vec3 v) {
        return (static_cast<std::size_t>(v.z - z0) * region_size + static_cast<std::size_t>(v.x - x0)) * kHeight + static_cast<std::size_t>(v.y - bottom_y);
    };
    const auto dark = [&](Vec3 v) {
        if (!scene.inside(v.x, v.y, v.z) || layout.rooms(v.x - x0, v.z - z0) == 0 || seen[cell(v)] || light.at(v.x, v.y, v.z) > 0 || light.at(v.x, v.y + 1, v.z) > 0) {
            return false;
        }
        const int half = 2 * (v.y - bottom_y);
        if (!walker.can_stand(v.x, half, v.z) && !walker.can_stand(v.x, half + 1, v.z)) {
            return false;
        }
        for (int up = 2; up <= kHighestCeiling; ++up) {
            if (scene.w.get(v.x, v.y + up, v.z) != air) {
                return true;
            }
        }
        return false;
    };
    for (int z = z0; z < scene.z1(); ++z) {
        for (int x = x0; x < scene.x1(); ++x) {
            if (layout.rooms(x - x0, z - z0) == 0) {
                continue;
            }
            for (int y = bottom_y; y < top_y; ++y) {
                if (!dark({x, y, z})) {
                    continue;
                }
                std::vector<Vec3> room{{x, y, z}};
                seen[cell(room.front())] = true;
                for (std::size_t i = 0; i < room.size(); ++i) {
                    const Vec3 at = room[i];
                    for (int side = 0; side < 6; ++side) {
                        const Vec3 next{at.x + (side == 1) - (side == 3), at.y + (side == 4) - (side == 5), at.z + (side == 2) - (side == 0)};
                        if (dark(next)) {
                            seen[cell(next)] = true;
                            room.push_back(next);
                        }
                    }
                }
                if (room.size() >= kSmallestRoom) {
                    out.push_back({"dark room", x, y, z, std::format("{} places to stand", room.size())});
                }
            }
        }
    }
}

}  // namespace

void check_light(const Scene& scene, const Layout& layout, std::vector<Problem>& out) {
    const LightMap light(scene);
    std::vector<bool> melts;
    for (const Block& b : scene.blocks) {
        melts.push_back(b.name() == "ice" || b.name() == "snow");
    }
    scene.each_block([&](int x, int y, int z, BlockId id) {
        if (!melts[id]) {
            return;
        }
        // Light does not enter a complete block, so look at what falls on it.
        int bright = light.at(x, y, z);
        for (const auto& [ox, oy, oz] : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, -1, 0}, Vec3{0, 0, 1}, Vec3{0, 0, -1}}) {
            bright = std::max(bright, light.at(x + ox, y + oy, z + oz) - 1);
        }
        if (bright > kMeltsAbove) {
            out.push_back({"ice will melt", x, y, z, std::format("{} in light {}", scene.blocks[id].name(), bright)});
        }
    });
    check_streets(scene, light, out);
    check_rooms(scene, layout, light, out);
}
