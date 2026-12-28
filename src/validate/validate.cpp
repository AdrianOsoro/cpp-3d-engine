#include "validate/validate.hpp"

#include <algorithm>
#include <format>
#include <map>
#include <string_view>

#include "core/block_state.hpp"
#include "core/connect.hpp"

namespace {

constexpr int kFlatLimit = 5;         // walls may be flat up to 5x5
constexpr std::size_t kSmallestRoom = 6;  // standing places; fewer is the top of a cupboard, not a room
constexpr int kHighestCeiling = 14;

// The approved exceptions to "nothing floats": things that hang, sails, and leaves.
bool may_float(const BlockState& state) {
    return state.ends_with("_leaves") || state.name.contains("lantern") || state.ends_with("chain") || state.ends_with("_wool") ||
           state.name.contains("vine") || state.name == "water" || state.name == "light";
}

class Checks {
public:
    Checks(const World& world, const CityPlan& plan) : w_(world), plan_(plan), walker_(world) {
        for (const std::string& text : world.palette().states()) {
            states_.emplace_back(text);
        }
    }

    std::vector<Problem> run() {
        floating();
        overlaps();
        reachable();
        flat_walls();
        connections();
        return std::move(problems_);
    }

private:
    static std::size_t cell(int x, int y, int z) {
        return (static_cast<std::size_t>(z) * region_size + static_cast<std::size_t>(x)) * static_cast<std::size_t>(top_y - bottom_y) + static_cast<std::size_t>(y - bottom_y);
    }

    template <typename Belongs>
    std::vector<Vec3> flood(std::vector<bool>& seen, Vec3 start, Belongs belongs) const {
        std::vector<Vec3> found{start};
        seen[cell(start.x, start.y, start.z)] = true;
        for (std::size_t i = 0; i < found.size(); ++i) {
            const Vec3 at = found[i];
            for (int side = 0; side < 6; ++side) {
                const int step = side % 2 == 0 ? 1 : -1;
                const Vec3 next{at.x + (side / 2 == 0 ? step : 0), at.y + (side / 2 == 1 ? step : 0), at.z + (side / 2 == 2 ? step : 0)};
                if (w_.inside(next.x, next.y, next.z) && !seen[cell(next.x, next.y, next.z)] && belongs(next)) {
                    seen[cell(next.x, next.y, next.z)] = true;
                    found.push_back(next);
                }
            }
        }
        return found;
    }

    void floating() {
        std::vector<bool> seen(static_cast<std::size_t>(region_size) * region_size * static_cast<std::size_t>(top_y - bottom_y));
        const auto solid = [&](Vec3 v) {
            const BlockId id = w_.get(v.x, v.y, v.z);
            return id != air && states_[id].name != "water";
        };
        flood(seen, {0, bottom_y, 0}, solid);
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                for (int y = bottom_y; y < top_y; ++y) {
                    if (seen[cell(x, y, z)] || !solid({x, y, z})) {
                        continue;
                    }
                    const std::vector<Vec3> piece = flood(seen, {x, y, z}, solid);
                    const auto bad = std::ranges::find_if(piece, [&](Vec3 v) { return !may_float(states_[w_.get(v.x, v.y, v.z)]); });
                    if (bad != piece.end()) {
                        problems_.push_back({"floating", bad->x, bad->y, bad->z, std::format("{} blocks, with {}", piece.size(), states_[w_.get(bad->x, bad->y, bad->z)].name)});
                    }
                }
            }
        }
    }

    void overlaps() {
        Map<int> owner(-1);
        for (std::size_t i = 0; i < plan_.lots.size(); ++i) {
            const Lot& lot = plan_.lots[i];
            for (int z = lot.z0; z <= lot.z1; ++z) {
                for (int x = lot.x0; x <= lot.x1; ++x) {
                    if (owner(x, z) >= 0 || is_road(plan_.use(x, z))) {
                        problems_.push_back({"overlap", x, lot.y, z, owner(x, z) >= 0 ? "two buildings" : "a building on a road"});
                        x = lot.x1;
                        z = lot.z1;
                        break;
                    }
                    owner(x, z) = static_cast<int>(i);
                }
            }
        }
    }

    void reachable() {
        // Start on the road where it meets the edge of the map, outside the first gate.
        const RoadSample& start = plan_.roads[static_cast<std::size_t>(plan_.gates.front())].samples.back();
        const int sx = std::clamp(static_cast<int>(start.x), 0, region_size - 1), sz = std::clamp(static_cast<int>(start.z), 0, region_size - 1);
        walker_.explore_from(sx, plan_.ground(sx, sz), sz);

        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                for (int y = bottom_y; y < top_y; ++y) {
                    const BlockState& state = states_[w_.get(x, y, z)];
                    if (state.ends_with("_door") && state.get("half") == "lower" && !walker_.reached(x, y, z)) {
                        problems_.push_back({"door out of reach", x, y, z, state.name});
                    }
                }
            }
        }

        // Rooms: groups of places to stand, under a ceiling, that the walk never reached.
        std::vector<bool> seen(static_cast<std::size_t>(region_size) * region_size * static_cast<std::size_t>(top_y - bottom_y));
        const auto unreached = [&](Vec3 v) {
            const Use use = plan_.use(v.x, v.z);
            if ((use != Use::lot && use != Use::landmark) || walker_.reached(v.x, v.y, v.z)) {
                return false;
            }
            const int half = 2 * (v.y - bottom_y);
            if (!walker_.can_stand(v.x, half, v.z) && !walker_.can_stand(v.x, half + 1, v.z)) {
                return false;
            }
            for (int up = 2; up <= kHighestCeiling; ++up) {
                if (w_.get(v.x, v.y + up, v.z) != air) {
                    return true;
                }
            }
            return false;
        };
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                for (int y = bottom_y; y < top_y; ++y) {
                    if (!seen[cell(x, y, z)] && unreached({x, y, z})) {
                        const std::size_t size = flood(seen, {x, y, z}, unreached).size();
                        if (size >= kSmallestRoom) {
                            problems_.push_back({"room out of reach", x, y, z, std::format("{} places to stand", size)});
                        }
                    }
                }
            }
        }
    }

    void flat_walls() {
        std::vector<bool> full;
        for (const BlockState& state : states_) {
            const std::string_view n = state.name;
            full.push_back(n != "air" && n != "water" && !state.ends_with("_slab") && !state.ends_with("_stairs") && !state.ends_with("_pane") &&
                           !state.ends_with("_wall") && !state.ends_with("_fence") && !state.ends_with("_door") && !state.ends_with("_trapdoor") &&
                           !state.ends_with("_bars") && !state.ends_with("_leaves") && !n.contains("lantern") && !n.contains("vine") && !state.ends_with("_glass"));
        }
        Map<int> roof(bottom_y);
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                int y = top_y - 1;
                while (y > bottom_y && w_.get(x, y, z) == air) {
                    --y;
                }
                roof(x, z) = y;
            }
        }
        std::vector<bool> counted(static_cast<std::size_t>(region_size) * region_size * static_cast<std::size_t>(top_y - bottom_y));
        for (const Dir out : all_dirs) {
            const Dir along = turn(out, 1);
            std::ranges::fill(counted, false);
            const auto flat = [&](int x, int y, int z) {
                const int ox = x + dx(out), oz = z + dz(out);
                if (!w_.inside(x, y, z) || !w_.inside(ox, y, oz)) {
                    return false;
                }
                const Use use = plan_.use(x, z);
                return (use == Use::lot || use == Use::landmark || plan_.wall_distance(x, z) < 5) && y > plan_.ground(x, z) && full[w_.get(x, y, z)] &&
                       w_.get(ox, y, oz) == air && y > roof(ox, oz) && !counted[cell(x, y, z)];
            };
            for (int z = 0; z < region_size; ++z) {
                for (int x = 0; x < region_size; ++x) {
                    for (int y = bottom_y; y + kFlatLimit < roof(x, z); ++y) {
                        const auto square = [&](auto visit) {
                            for (int i = 0; i <= kFlatLimit; ++i) {
                                for (int h = 0; h <= kFlatLimit; ++h) {
                                    if (!visit(x + dx(along) * i, y + h, z + dz(along) * i)) {
                                        return false;
                                    }
                                }
                            }
                            return true;
                        };
                        if (square(flat)) {
                            square([&](int cx, int cy, int cz) { return counted[cell(cx, cy, cz)] = true; });
                            problems_.push_back({"flat wall", x, y, z, std::format("facing {}, {}", name_of(out), states_[w_.get(x, y, z)].name)});
                        }
                    }
                }
            }
        }
    }

    // Working out every connection again must change nothing.
    void connections() {
        World again = w_;
        connect_blocks(again);
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                for (int y = bottom_y; y < top_y; ++y) {
                    if (w_.get(x, y, z) != again.get(x, y, z)) {
                        problems_.push_back({"not connected", x, y, z, w_.state(w_.get(x, y, z))});
                    }
                }
            }
        }
    }

    const World& w_;
    const CityPlan& plan_;
    Walker walker_;
    std::vector<BlockState> states_;
    std::vector<Problem> problems_;
};

}  // namespace

std::vector<Problem> find_problems(const World& world, const CityPlan& plan) { return Checks(world, plan).run(); }
