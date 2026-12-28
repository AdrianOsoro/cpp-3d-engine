#include "validate/validate.hpp"

#include <algorithm>
#include <format>
#include <iterator>
#include <map>
#include <string_view>
#include <utility>

#include "core/block_state.hpp"
#include "core/columns.hpp"
#include "core/connect.hpp"

namespace {

constexpr int kFlatLimit = 5;         // walls may be flat up to 5x5
constexpr std::size_t kSmallestRoom = 6;  // standing places; fewer is the top of a cupboard, not a room
constexpr int kHighestCeiling = 14;

// The approved exceptions to "nothing floats": things that hang, sails, and leaves.
bool may_float(const BlockState& state) {
    return state.ends_with("_leaves") || state.name.contains("lantern") || state.ends_with("chain") || state.ends_with("_wool") ||
           state.name.contains("vine") || state.name == "water";
}

class Checks {
public:
    Checks(const World& world, const Layout& layout, std::vector<EdgePiece>* edge_pieces)
        : w_(world), x0_(world.x0()), z0_(world.z0()), layout_(layout), edge_pieces_(edge_pieces), walker_(world) {
        for (const std::string& text : world.palette().states()) {
            states_.emplace_back(text);
        }
    }

    std::vector<Problem> run() {
        floating();
        overlaps();
        reachable();
        places();
        flat_walls();
        connections();
        return std::move(problems_);
    }

private:
    std::size_t cell(int x, int y, int z) const {
        return (static_cast<std::size_t>(z - z0_) * region_size + static_cast<std::size_t>(x - x0_)) * static_cast<std::size_t>(top_y - bottom_y) + static_cast<std::size_t>(y - bottom_y);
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
        std::vector<bool> holds;
        for (const BlockState& state : states_) {
            holds.push_back(state.name != "air" && state.name != "water");
        }
        const auto solid = [&](Vec3 v) { return holds[w_.get(v.x, v.y, v.z)]; };
        rest_on_bedrock(seen, solid);
        each_column_block(w_, holds, [&](int x, int y, int z, BlockId) {
            if (seen[cell(x, y, z)]) {
                return;
            }
            const std::vector<Vec3> piece = flood(seen, {x, y, z}, solid);
            const auto bad = std::ranges::find_if(piece, [&](Vec3 v) { return !may_float(states_[w_.get(v.x, v.y, v.z)]); });
            if (bad != piece.end() && !drifts(piece)) {
                Problem problem{"floating", bad->x, bad->y, bad->z, std::format("{} blocks, with {}", piece.size(), states_[w_.get(bad->x, bad->y, bad->z)].name)};
                std::vector<Vec3> at_edge;
                std::ranges::copy_if(piece, std::back_inserter(at_edge), [&](Vec3 v) {
                    return v.x == x0_ || v.z == z0_ || v.x == x0_ + region_size - 1 || v.z == z0_ + region_size - 1;
                });
                if (edge_pieces_ != nullptr && !at_edge.empty()) {
                    edge_pieces_->push_back({std::move(problem), std::move(at_edge)});
                } else {
                    problems_.push_back(std::move(problem));
                }
            }
        });
    }

    // Ice and lily pads lie on water; nothing else does.
    bool drifts(const std::vector<Vec3>& piece) const {
        const auto name = [&](Vec3 v) -> std::string_view { return states_[w_.get(v.x, v.y, v.z)].name; };
        return std::ranges::all_of(piece, [&](Vec3 v) { return name(v) == "ice" || name(v) == "packed_ice" || name(v) == "blue_ice" || name(v) == "lily_pad"; }) &&
               std::ranges::any_of(piece, [&](Vec3 v) { return v.y > bottom_y && name({v.x, v.y - 1, v.z}) == "water"; });
    }

    // Marks everything that is joined to the bottom layer.
    template <typename Solid>
    void rest_on_bedrock(std::vector<bool>& seen, Solid solid) const {
        const auto each_column = [&](auto visit) {
            for (int z = z0_; z < z0_ + region_size; ++z) {
                for (int x = x0_; x < x0_ + region_size; ++x) {
                    visit(x, z);
                }
            }
        };
        bool complete = true;
        each_column([&](int x, int z) { complete = complete && solid(Vec3{x, bottom_y, z}); });
        if (!complete) {
            flood(seen, {x0_, bottom_y, z0_}, solid);
            return;
        }
        // The bottom layer joins all columns, so each is held up to its first gap. That is nearly everything; marking it
        // directly saves a list of many million places.
        Map<int> held(bottom_y);
        each_column([&](int x, int z) {
            int y = bottom_y;
            for (; y < top_y && solid(Vec3{x, y, z}); ++y) {
                seen[cell(x, y, z)] = true;
            }
            held(x - x0_, z - z0_) = y;
        });
        each_column([&](int x, int z) {
            for (const Dir d : all_dirs) {
                const int nx = x + dx(d), nz = z + dz(d);
                if (!w_.inside(nx, bottom_y, nz)) {
                    continue;
                }
                for (int y = at(held, nx, nz); y < at(held, x, z); ++y) {
                    if (!seen[cell(nx, y, nz)] && solid(Vec3{nx, y, nz})) {
                        flood(seen, {nx, y, nz}, solid);
                    }
                }
            }
        });
    }

    void overlaps() {
        Map<int> owner(-1);
        for (std::size_t i = 0; i < layout_.buildings.size(); ++i) {
            const Layout::Building& lot = layout_.buildings[i];
            for (int z = std::max(lot.z0, z0_); z <= std::min(lot.z1, z0_ + region_size - 1); ++z) {
                for (int x = std::max(lot.x0, x0_); x <= std::min(lot.x1, x0_ + region_size - 1); ++x) {
                    if (at(owner, x, z) >= 0 || at(layout_.roads, x, z) != 0) {
                        problems_.push_back({"overlap", x, lot.y, z, at(owner, x, z) >= 0 ? "two buildings" : "a building on a road"});
                        x = lot.x1;
                        z = lot.z1;
                        break;
                    }
                    owner(x - x0_, z - z0_) = static_cast<int>(i);
                }
            }
        }
    }

    void reachable() {
        for (const Vec3& start : layout_.starts) {
            walker_.explore_from(start.x, start.y, start.z);
        }

        std::vector<bool> doors;
        for (const BlockState& state : states_) {
            doors.push_back(state.ends_with("_door") && state.get("half") == "lower");
        }
        each_column_block(w_, doors, [&](int x, int y, int z, BlockId id) {
            if (!walker_.reached(x, y, z)) {
                problems_.push_back({"door out of reach", x, y, z, states_[id].name});
            }
        });

        // Rooms: groups of places to stand, under a ceiling, that the walk never reached.
        std::vector<bool> seen(static_cast<std::size_t>(region_size) * region_size * static_cast<std::size_t>(top_y - bottom_y));
        const auto unreached = [&](Vec3 v) {
            if (at(layout_.rooms, v.x, v.z) == 0 || walker_.reached(v.x, v.y, v.z)) {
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
        for (int z = z0_; z < z0_ + region_size; ++z) {
            for (int x = x0_; x < x0_ + region_size; ++x) {
                for (int y = bottom_y; y < top_y && at(layout_.rooms, x, z) != 0; ++y) {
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

    void places() {
        for (const PlaceNote& place : layout_.places) {
            if (!walker_.reached(place.x, place.y, place.z)) {
                problems_.push_back({"place out of reach", place.x, place.y, place.z, place.what});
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
        // Each column is visited from the bottom up, so the last block stays.
        each_column_block(w_, std::vector<bool>(states_.size(), true), [&](int x, int y, int z, BlockId) { roof(x - x0_, z - z0_) = y; });
        std::vector<bool> counted(static_cast<std::size_t>(region_size) * region_size * static_cast<std::size_t>(top_y - bottom_y));
        for (const Dir out : all_dirs) {
            const Dir along = turn(out, 1);
            std::ranges::fill(counted, false);
            const auto flat = [&](int x, int y, int z) {
                const int ox = x + dx(out), oz = z + dz(out);
                if (!w_.inside(x, y, z) || !w_.inside(ox, y, oz)) {
                    return false;
                }
                return at(layout_.walls, x, z) != 0 && y > at(layout_.ground, x, z) && full[w_.get(x, y, z)] &&
                       w_.get(ox, y, oz) == air && y > at(roof, ox, oz) && !counted[cell(x, y, z)];
            };
            for (int z = z0_; z < z0_ + region_size; ++z) {
                for (int x = x0_; x < x0_ + region_size; ++x) {
                    if (at(layout_.walls, x, z) == 0) {
                        continue;
                    }
                    for (int y = std::max(bottom_y, at(layout_.ground, x, z) + 1); y + kFlatLimit < at(roof, x, z); ++y) {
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
        const Vec3 count = w_.grid().sections();
        for (int sz = 0; sz < count.z; ++sz) {
            for (int sx = 0; sx < count.x; ++sx) {
                for (int sy = 0; sy < count.y; ++sy) {
                    const ConstSection before = w_.grid().section(sx, sy, sz), after = std::as_const(again).grid().section(sx, sy, sz);
                    if (std::ranges::equal(before, after)) {
                        continue;
                    }
                    for (int i = 0; i < static_cast<int>(section_cells); ++i) {
                        if (const BlockId id = before[static_cast<std::size_t>(i)]; id != after[static_cast<std::size_t>(i)]) {
                            problems_.push_back({"not connected", x0_ + sx * section_edge + (i & 15), bottom_y + sy * section_edge + (i >> 8),
                                                 z0_ + sz * section_edge + (i >> 4 & 15), w_.state(id)});
                        }
                    }
                }
            }
        }
    }

    template <typename T>
    const T& at(const Map<T>& map, int x, int z) const { return map(x - x0_, z - z0_); }

    const World& w_;
    int x0_, z0_;
    const Layout& layout_;
    std::vector<EdgePiece>* edge_pieces_;
    Walker walker_;
    std::vector<BlockState> states_;
    std::vector<Problem> problems_;
};

}  // namespace

Layout layout_of(const CityPlan& plan) {
    Layout layout;
    for (const Lot& lot : plan.lots) {
        layout.buildings.push_back({lot.x0, lot.z0, lot.x1, lot.z1, lot.y});
    }
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const Use use = plan.use(x, z);
            const bool built = use == Use::lot || use == Use::landmark;
            layout.rooms(x, z) = built;
            layout.walls(x, z) = built || plan.wall_distance(x, z) < 5;
            layout.roads(x, z) = is_road(use);
            layout.ground(x, z) = plan.ground(x, z);
        }
    }
    // Start on the road where it meets the edge of the map, outside the first gate.
    const RoadSample& start = plan.roads[static_cast<std::size_t>(plan.gates.front())].samples.back();
    const int x = std::clamp(static_cast<int>(start.x), 0, region_size - 1), z = std::clamp(static_cast<int>(start.z), 0, region_size - 1);
    layout.starts.push_back({x, plan.ground(x, z), z});
    return layout;
}

Layout layout_of(const World& world, std::optional<Vec3> start) {
    Layout layout;
    const Notes& notes = world.notes();
    for (const BuildingNote& b : notes.buildings) {
        layout.buildings.push_back({b.x0, b.z0, b.x1, b.z1, b.y});
        for (int z = std::max(b.z0 - world.z0(), 0); z <= std::min(b.z1 - world.z0(), region_size - 1); ++z) {
            for (int x = std::max(b.x0 - world.x0(), 0); x <= std::min(b.x1 - world.x0(), region_size - 1); ++x) {
                layout.rooms(x, z) = layout.walls(x, z) = 1;
                layout.ground(x, z) = b.y;
            }
        }
    }
    for (const RoadNote& road : notes.roads) {
        layout.roads(road.x - world.x0(), road.z - world.z0()) = 1;
        layout.starts.push_back({road.x, road.y, road.z});  // cars bring people to every road
    }
    if (layout.starts.empty() && start) {
        layout.starts.push_back(*start);
    }
    layout.places = notes.places;
    return layout;
}

std::vector<Problem> find_problems(const World& world, const Layout& layout, std::vector<EdgePiece>* edge_pieces) {
    return Checks(world, layout, edge_pieces).run();
}
std::vector<Problem> find_problems(const World& world, const CityPlan& plan) { return find_problems(world, layout_of(plan)); }
