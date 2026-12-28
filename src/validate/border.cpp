#include "validate/border.hpp"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <set>
#include <tuple>

namespace {

constexpr int kHeight = top_y - bottom_y;
constexpr int kStep = 2;            // the land may differ by this much between any two columns
constexpr int kLongestSeam = 48;    // columns along which the ground may look different on both sides
constexpr int kRoadShift = 2;       // roads cross the border at an angle, so look a little to both sides

std::string family_of(const Block& b) {
    const std::string_view n = b.name();
    if (n == "grass_block" || n == "moss_block" || n == "podzol" || n == "coarse_dirt" || n == "dirt" || n == "farmland" || n == "mud") {
        return "earth";
    }
    if (n.starts_with("snow") || n.ends_with("ice")) {
        return "snow";
    }
    if (n == "sand" || n == "smooth_sandstone" || n == "sandstone") {
        return "sand";
    }
    if (n.contains("terracotta") || n.starts_with("red_sand")) {
        return "red rock";
    }
    return "rock";
}

// The land's own height: not trees, plants or water. Buildings and bridges count, but their columns are left out below.
int land_height(const Scene& s, int x, int z) {
    for (int y = top_y - 1; y > bottom_y; --y) {
        const Block& b = s.at(x, y, z);
        if (b.cube && !b.leaves && !b.name().ends_with("_log") && !b.name().ends_with("_wood")) {
            return y;
        }
    }
    return bottom_y;
}

Vec3 on_edge(const World& w, Dir side, int i, int inwards) {
    switch (side) {
        case Dir::north: return {w.x0() + i, 0, w.z0() + inwards};
        case Dir::south: return {w.x0() + i, 0, w.z0() + region_size - 1 - inwards};
        case Dir::west: return {w.x0() + inwards, 0, w.z0() + i};
        case Dir::east: return {w.x0() + region_size - 1 - inwards, 0, w.z0() + i};
    }
    return {};
}

int along(Dir side, int x, int z) { return ((dx(side) != 0 ? z : x) % region_size + region_size) % region_size; }

// Joins faults in neighbouring columns into one report.
class Runs {
public:
    Runs(const Border& region, Dir side, std::string check, std::vector<Problem>& out) : region_(region), side_(side), check_(std::move(check)), out_(out) {}
    ~Runs() { close(); }
    Runs(const Runs&) = delete;
    Runs& operator=(const Runs&) = delete;
    void add(int i, int y, std::string detail) {
        if (count_ > 0 && i > last_ + 1) {
            close();
        }
        if (count_++ == 0) {
            first_ = i;
            y_ = y;
            detail_ = std::move(detail);
        }
        last_ = i;
    }

private:
    void close() {
        if (count_ > 0) {
            const int x0 = region_.region_x * region_size, z0 = region_.region_z * region_size;
            const int x = side_ == Dir::east ? x0 + region_size - 1 : x0 + first_, z = side_ == Dir::east ? z0 + first_ : z0 + region_size - 1;
            out_.push_back({check_, x, y_, z, std::format("{}, {} columns, to the {}", detail_, count_, name_of(side_))});
        }
        count_ = 0;
    }

    const Border& region_;
    Dir side_;
    std::string check_;
    std::vector<Problem>& out_;
    int count_ = 0, first_ = 0, last_ = 0, y_ = 0;
    std::string detail_;
};

// Where the kind of ground changes exactly along the border, everybody sees where one region ends.
void seams(const Border& region, const Border::Edge& a, const Border::Edge& b, const std::array<bool, region_size>& has_road, Dir towards, std::vector<Problem>& out) {
    int start = 0;
    const auto seam = [&](int i) {
        const auto c = static_cast<std::size_t>(i);
        return !has_road[c] && !a.surface[c].empty() && !b.surface[c].empty() && a.surface[c] != b.surface[c];
    };
    for (int i = 0; i <= region_size; ++i) {
        if (i < region_size && seam(i)) {
            continue;
        }
        if (i - start >= kLongestSeam) {
            Runs run(region, towards, "border: ground changes in a straight line", out);
            const auto c = static_cast<std::size_t>(start);
            for (int k = start; k < i; ++k) {
                run.add(k, a.ground[c], std::format("{} here, {} there", a.surface[c], b.surface[c]));
            }
        }
        start = i + 1;
    }
}

}  // namespace

Border border_of(const Scene& scene, std::vector<EdgePiece> pieces) {
    Border border;
    border.region_x = scene.w.x0() / region_size;
    border.region_z = scene.w.z0() / region_size;
    border.pieces = std::move(pieces);
    border.reports_roads = !scene.w.notes().roads.empty();
    for (const Dir side : all_dirs) {
        Border::Edge& edge = border.edges[static_cast<std::size_t>(side)];
        edge.cells.resize(static_cast<std::size_t>(region_size * kHeight));
        for (int i = 0; i < region_size; ++i) {
            const auto column = static_cast<std::size_t>(i);
            const Vec3 at = on_edge(scene.w, side, i, 0), in = on_edge(scene.w, side, i, 1);
            for (int y = bottom_y; y < top_y; ++y) {
                const Block& b = scene.at(at.x, y, at.z);
                const Block& under = scene.at(at.x, y - 1, at.z);
                const bool fluid = b.water || b.lava;
                const bool spreads = fluid && (b.whole & side_of(side)) == 0 && (b.flow == 0 || (b.flow < 7 && !under.water && !under.lava) || (b.flow >= 8 && under.solid));
                edge.cells[static_cast<std::size_t>(i * kHeight + y - bottom_y)] =
                    static_cast<std::uint8_t>((b.solid ? Border::kSolid : 0) | (b.washed ? Border::kOpen : 0) | (fluid ? Border::kFluid : 0) | (spreads ? Border::kSpreads : 0));
                if (b.name() == "water" || b.name() == "ice") {
                    edge.water[column] = y;
                }
            }
            edge.ground[column] = land_height(scene, at.x, at.z);
            edge.inner[column] = land_height(scene, in.x, in.z);
            edge.surface[column] = edge.water[column] > edge.ground[column] ? "" : family_of(scene.at(at.x, edge.ground[column], at.z));
        }
        for (const RoadNote& road : scene.w.notes().roads) {
            const Vec3 at = on_edge(scene.w, side, along(side, road.x, road.z), 0);
            if (at.x == road.x && at.z == road.z) {
                edge.roads.push_back(road);
            }
        }
    }
    return border;
}

void check_border(const Border& region, const Border& neighbour, Dir towards, std::vector<Problem>& out) {
    const Border::Edge& a = region.edges[static_cast<std::size_t>(towards)];
    const Border::Edge& b = neighbour.edges[static_cast<std::size_t>(opposite(towards))];
    std::array<bool, region_size> has_road{};
    for (const auto* edge : {&a, &b}) {
        for (const RoadNote& road : edge->roads) {
            // Railings, lamps and embankments beside a road are no measure of the land either.
            constexpr int kBeside = 4;
            const int i = along(towards, road.x, road.z);
            for (int k = std::max(0, i - kBeside); k <= std::min(region_size - 1, i + kBeside); ++k) {
                has_road[static_cast<std::size_t>(k)] = true;
            }
        }
    }
    {
        Runs steps(region, towards, "border: land does not join", out), levels(region, towards, "border: water level differs", out), leaks(region, towards, "border: fluid will run out", out);
        for (int i = 0; i < region_size; ++i) {
            const auto c = static_cast<std::size_t>(i);
            if (!has_road[c]) {
                // A cliff that runs along or across the border shows in the columns next to it as well.
                int slope = std::max(std::abs(a.ground[c] - a.inner[c]), std::abs(b.ground[c] - b.inner[c]));
                for (const int k : {i - 1, i + 1}) {
                    if (k >= 0 && k < region_size) {
                        const auto n = static_cast<std::size_t>(k);
                        slope = std::max({slope, std::abs(a.ground[c] - a.ground[n]), std::abs(b.ground[c] - b.ground[n])});
                    }
                }
                if (const int gap = std::abs(a.ground[c] - b.ground[c]); gap > kStep + 2 * slope) {
                    steps.add(i, a.ground[c], std::format("{} here, {} there", a.ground[c], b.ground[c]));
                }
            }
            if (a.water[c] != 0 && b.water[c] != 0 && a.water[c] != b.water[c]) {
                levels.add(i, a.water[c], std::format("{} here, {} there", a.water[c], b.water[c]));
            }
            for (int y = 0; y < kHeight; ++y) {
                const std::uint8_t mine = a.cells[c * kHeight + static_cast<std::size_t>(y)], theirs = b.cells[c * kHeight + static_cast<std::size_t>(y)];
                if (((mine & Border::kSpreads) != 0 && (theirs & Border::kOpen) != 0) || ((theirs & Border::kSpreads) != 0 && (mine & Border::kOpen) != 0)) {
                    leaks.add(i, bottom_y + y, (mine & Border::kSpreads) != 0 ? "out of this region" : "into this region");
                    break;
                }
            }
        }
    }
    if (region.reports_roads != neighbour.reports_roads && !(a.roads.empty() && b.roads.empty())) {
        const RoadNote& road = a.roads.empty() ? b.roads.front() : a.roads.front();
        out.push_back({"border: a region reports no roads", road.x, road.y, road.z, std::format("a road leads into region {},{}", (a.roads.empty() ? region : neighbour).region_x, (a.roads.empty() ? region : neighbour).region_z)});
        return seams(region, a, b, has_road, towards, out);
    }
    for (const bool mine : {true, false}) {
        // The run is always named on the first region's side, but both sides are looked at.
        Runs broken(region, towards, "border: road breaks off", out);
        std::vector<RoadNote> roads = mine ? a.roads : b.roads;
        std::ranges::sort(roads, {}, [&](const RoadNote& r) { return std::pair{along(towards, r.x, r.z), r.y}; });
        for (const RoadNote& road : roads) {
            const int i = along(towards, road.x, road.z);
            if (i < kRoadShift || i >= region_size - kRoadShift) {
                continue;  // the corner belongs to two other regions as well
            }
            int nearest = 1000;
            for (const RoadNote& other : mine ? b.roads : a.roads) {
                if (std::abs(along(towards, other.x, other.z) - i) <= kRoadShift) {
                    nearest = std::min(nearest, std::abs(other.y - road.y));
                }
            }
            if (nearest > 1) {
                broken.add(i, road.y, std::format("{}, {}", mine ? "continues here only" : "continues there only", nearest == 1000 ? "nothing on the other side" : std::format("{} blocks higher or lower", nearest)));
            }
        }
    }
    seams(region, a, b, has_road, towards, out);
}

std::map<std::pair<int, int>, std::vector<Problem>> loose_edge_pieces(const Borders& borders) {
    using Key = std::tuple<int, int, int>;
    std::map<Key, std::size_t> owner;  // which piece an edge cell belongs to
    std::vector<std::pair<std::pair<int, int>, const EdgePiece*>> pieces;
    for (const auto& [region, border] : borders) {
        for (const EdgePiece& piece : border.pieces) {
            for (const Vec3& v : piece.at_edge) {
                owner[{v.x, v.y, v.z}] = pieces.size();
            }
            pieces.emplace_back(region, &piece);
        }
    }
    std::vector<bool> held(pieces.size());
    const auto is_held = [&](std::size_t i) {
        const auto& [region, piece] = pieces[i];
        for (const Vec3& v : piece->at_edge) {
            for (const Dir d : all_dirs) {
                const int nx = v.x + dx(d), nz = v.z + dz(d);
                const std::pair next{nx >> 9, nz >> 9};
                static_assert(region_size == 1 << 9);
                if (next == region) {
                    continue;
                }
                const auto there = borders.find(next);
                if (there == borders.end()) {
                    return true;
                }
                const Border::Edge& edge = there->second.edges[static_cast<std::size_t>(opposite(d))];
                if ((edge.cells[static_cast<std::size_t>(along(d, nx, nz) * kHeight + v.y - bottom_y)] & Border::kSolid) == 0) {
                    continue;
                }
                const auto other = owner.find({nx, v.y, nz});
                if (other == owner.end() || held[other->second]) {
                    return true;
                }
            }
        }
        return false;
    };
    for (bool changed = true; changed;) {
        changed = false;
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            if (!held[i] && is_held(i)) {
                held[i] = changed = true;
            }
        }
    }
    std::map<std::pair<int, int>, std::vector<Problem>> loose;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        if (!held[i]) {
            loose[pieces[i].first].push_back(pieces[i].second->problem);
        }
    }
    return loose;
}
