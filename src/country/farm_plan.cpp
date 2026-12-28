// Decides where farms and fields go. Fields come in groups that share a direction, each cut into strips, the way open
// land was shared out round real villages; the groups are a function of world coordinates alone.
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <queue>
#include <span>
#include <tuple>

#include "aussie/area.hpp"
#include "country/farm_yard.hpp"
#include "country/farms.hpp"

namespace {

constexpr int kFromBorder = 10;      // of a yard, from the region's edge
constexpr int kFieldBorder = 3;      // a field that would come closer than this is left wild, so none is cut in half
constexpr int kSteadsApart = 96;
constexpr int kPlotsApart = 12;
constexpr double kFromVillage = 62;
constexpr int kApron = 9;            // over which a level yard slopes into the land
constexpr int kLongestTrack = 75;
constexpr int kLowest = sea_level + 3;
constexpr double kReach = 185;       // fields lie no further than this from their farm
constexpr int kGroupSize = 112;      // blocks between the middles of groups of fields
constexpr double kSteepest = 0.62;   // rise per block that is still farmed
constexpr double kNeedsTerraces = 0.24;
constexpr double kStillAustralian = 0.15;  // up to this share aussie::here() is false everywhere
constexpr int kSmallestField = 260, kSmallestInside = 110;

class Planner {
public:
    explicit Planner(const FarmLand& land) : l_(land), seed_(stream_seed(land.atlas.seed(), "farms")), rng_(hash_at(seed_, land.x0, 0, land.z0)) {
        if (const auto village = land.atlas.village(land.x0 / region_size, land.z0 / region_size)) {
            village_ = Point{village->x - land.x0, village->z - land.z0};
        }
    }

    FarmPlan run() {
        choose_plots();
        choose_fields();
        return std::move(plan_);
    }

private:
    int top(int x, int z) const { return static_cast<int>(l_.height(x, z)); }

    // ---- Yards ----

    struct Spot {
        Rect box;
        Dir front;
        int y;
        Climate climate;
    };

    void count_blocked() {
        for (int z = 0; z < region_size; ++z) {
            int row = 0;
            for (int x = 0; x < region_size; ++x) {
                const bool blocked = l_.used(x, z) != 0 || closed_(x, z) != 0 || top(x, z) < kLowest;
                row += blocked ? 1 : 0;
                blocked_[at(x + 1, z + 1)] = blocked_[at(x + 1, z)] + row;
            }
        }
    }
    static std::size_t at(int x, int z) { return static_cast<std::size_t>(z) * (region_size + 1) + static_cast<std::size_t>(x); }
    bool all_free(const Rect& r) const {
        if (r.x0 < kFromBorder || r.z0 < kFromBorder || r.x1 >= region_size - kFromBorder || r.z1 >= region_size - kFromBorder) {
            return false;
        }
        return blocked_[at(r.x1 + 1, r.z1 + 1)] - blocked_[at(r.x0, r.z1 + 1)] - blocked_[at(r.x1 + 1, r.z0)] + blocked_[at(r.x0, r.z0)] == 0;
    }

    struct Wish {
        std::array<std::optional<FarmKind>, 3> by_climate;  // mild, dry, cold
        double chance = 1;
        std::span<const int> setbacks;
    };

    void choose_plots() {
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                closed_(x, z) = l_.clear(x, z, 3) && aussie::share(l_.x0 + x, l_.z0 + z) <= kStillAustralian ? 0 : 1;
            }
        }
        static constexpr std::array kFar{8, 16, 28, 42, 58};
        static constexpr std::array kNear{4, 7};
        using enum FarmKind;
        std::vector<Wish> wishes;
        static constexpr std::array kMild{mixed, dairy, grain, hill, smallholding};
        static constexpr std::array kDry{finca, smallholding, finca, finca, smallholding};
        const int turn = rng_.pick(0, 4);
        for (int i = 0; i < 5; ++i) {
            const auto n = static_cast<std::size_t>((i + turn) % 5);
            wishes.push_back({{kMild[n], kDry[n], northern}, 1, kFar});
        }
        wishes.push_back({{farm_shop, farm_shop, farm_shop}, 0.75, kNear});
        wishes.push_back({{winery, winery, glasshouse}, 0.75, kFar});
        wishes.push_back({{mill, mill, mill}, 0.7, kFar});
        wishes.push_back({{glasshouse, glasshouse, glasshouse}, 0.55, kFar});
        wishes.push_back({{market, market, std::nullopt}, 0.6, kNear});
        wishes.push_back({{fishery, std::nullopt, fishery}, 0.65, kFar});
        wishes.push_back({{nursery, nursery, std::nullopt}, 0.55, kFar});
        for (const Wish& wish : wishes) {
            const bool wanted = rng_.chance(wish.chance);
            const std::uint64_t own = rng_.bits();
            if (wanted) {
                place(wish, own);
            }
        }
    }

    void place(const Wish& wish, std::uint64_t own) {
        count_blocked();
        std::array<std::optional<Yard>, 3> yards;
        std::vector<std::pair<double, Spot>> found;
        for (const auto& road : l_.roads.roads) {
            if (road->kind != RoadKind::paved && road->kind != RoadKind::dirt) {
                continue;
            }
            Climate climate = Climate::mild;
            for (std::size_t i = 4; i + 4 < road->points.size(); i += 5) {
                const RoadPoint& p = road->points[i];
                const double px = p.x - l_.x0, pz = p.z - l_.z0;
                if (p.carried != Carried::ground || px < 0 || pz < 0 || px >= region_size || pz >= region_size) {
                    continue;
                }
                if (i % 40 == 4 || found.empty()) {
                    climate = l_.atlas.climate(p.x, p.z);
                }
                const auto c = static_cast<std::size_t>(climate);
                if (!wish.by_climate[c]) {
                    continue;
                }
                const FarmKind kind = *wish.by_climate[c];
                if (!yards[c]) {
                    yards[c] = lay_out_yard(kind, climate, own);
                }
                for (const int side : {-1, 1}) {
                    const double nx = -p.along_z * side, nz = p.along_x * side;
                    const bool across = std::abs(nx) > std::abs(nz);
                    const Dir away = across ? (nx > 0 ? Dir::east : Dir::west) : (nz > 0 ? Dir::south : Dir::north);
                    for (const int setback : wish.setbacks) {
                        judge(kind, *yards[c], climate, px + nx * (half_width_of(road->kind) + setback), pz + nz * (half_width_of(road->kind) + setback), away, setback, found);
                    }
                }
            }
        }
        std::ranges::stable_sort(found, {}, [](const auto& entry) { return entry.first; });
        constexpr std::size_t kTries = 12;
        for (std::size_t i = 0; i < std::min(kTries, found.size()); ++i) {
            const Spot& spot = found[i].second;
            FarmPlot plot{*wish.by_climate[static_cast<std::size_t>(spot.climate)], spot.box, spot.y, spot.front, spot.climate, own, {}};
            if (settle(plot)) {
                plan_.plots.push_back(std::move(plot));
                return;
            }
        }
    }

    void judge(FarmKind kind, const Yard& yard, Climate climate, double fx, double fz, Dir away, int setback, std::vector<std::pair<double, Spot>>& found) const {
        const int x = static_cast<int>(fx), z = static_cast<int>(fz), w = yard.width, d = yard.depth;
        Rect box{};
        switch (away) {
            case Dir::east: box = {x, z - w / 2, x + d - 1, z - w / 2 + w - 1}; break;
            case Dir::west: box = {x - d + 1, z - w / 2, x, z - w / 2 + w - 1}; break;
            case Dir::south: box = {x - w / 2, z, x - w / 2 + w - 1, z + d - 1}; break;
            case Dir::north: box = {x - w / 2, z - d + 1, x - w / 2 + w - 1, z}; break;
        }
        if (!all_free({box.x0 - 2, box.z0 - 2, box.x1 + 2, box.z1 + 2})) {
            return;
        }
        const double cx = (box.x0 + box.x1) / 2.0, cz = (box.z0 + box.z1) / 2.0;
        double cost = setback * 0.03;
        for (const FarmPlot& other : plan_.plots) {
            const int gap = std::max({box.x0 - other.box.x1, other.box.x0 - box.x1, box.z0 - other.box.z1, other.box.z0 - box.z1});
            const double apart = std::hypot(cx - (other.box.x0 + other.box.x1) / 2.0, cz - (other.box.z0 + other.box.z1) / 2.0);
            if (gap < kPlotsApart || (is_farmstead(kind) && is_farmstead(other.kind) && apart < kSteadsApart)) {
                return;
            }
        }
        if (village_) {
            const double apart = std::hypot(cx - village_->x, cz - village_->z);
            if (is_farmstead(kind) && apart < kFromVillage) {
                return;
            }
            cost += kind == FarmKind::market ? apart * 0.05 : is_farmstead(kind) ? apart * 0.008 : 0;
        }
        std::array<int, 49> heights{};
        for (int i = 0; i < 7; ++i) {
            for (int k = 0; k < 7; ++k) {
                heights[static_cast<std::size_t>(i * 7 + k)] = top(box.x0 + (box.x1 - box.x0) * i / 6, box.z0 + (box.z1 - box.z0) * k / 6);
            }
        }
        std::ranges::sort(heights);
        const int uneven = heights.back() - heights.front(), most = kind == FarmKind::hill || kind == FarmKind::winery ? 13 : 9;
        if (uneven > most) {
            return;
        }
        cost += uneven * (kind == FarmKind::hill ? 0.4 : 1.0);
        cost += kind == FarmKind::mill ? -heights[24] * 0.35 : kind == FarmKind::fishery ? heights[24] * 0.1 : kind == FarmKind::hill ? -heights[24] * 0.15 : 0;
        cost += 2.5 * unit_at(seed_, l_.x0 + x, static_cast<int>(kind), l_.z0 + z);
        found.push_back({cost, {box, opposite(away), std::max(kLowest, heights[24]), climate}});
    }

    // Levels the yard and finds its track; puts everything back if there is no way to the road.
    bool settle(FarmPlot& plot) {
        const Rect around{std::max(0, plot.box.x0 - 1 - kApron), std::max(0, plot.box.z0 - 1 - kApron), std::min(region_size - 1, plot.box.x1 + 1 + kApron),
                          std::min(region_size - 1, plot.box.z1 + 1 + kApron)};
        std::vector<float> before;
        for (int z = around.z0; z <= around.z1; ++z) {
            for (int x = around.x0; x <= around.x1; ++x) {
                before.push_back(l_.height(x, z));
                const int off = std::max({plot.box.x0 - 1 - x, x - plot.box.x1 - 1, plot.box.z0 - 1 - z, z - plot.box.z1 - 1, 0});
                if (off == 0) {
                    l_.height(x, z) = static_cast<float>(plot.y);
                } else if (l_.used(x, z) == 0 && closed_(x, z) == 0) {
                    const auto share = static_cast<float>(smoothstep(0, 1, 1.0 - static_cast<double>(off) / (kApron + 1)));
                    l_.height(x, z) += (static_cast<float>(plot.y) + 0.5f - l_.height(x, z)) * share;
                }
            }
        }
        plot.track = find_track(plot);
        if (plot.track.empty()) {
            std::size_t i = 0;
            for (int z = around.z0; z <= around.z1; ++z) {
                for (int x = around.x0; x <= around.x1; ++x) {
                    l_.height(x, z) = before[i++];
                }
            }
            return false;
        }
        for (int z = plot.box.z0 - 1; z <= plot.box.z1 + 1; ++z) {
            for (int x = plot.box.x0 - 1; x <= plot.box.x1 + 1; ++x) {
                l_.used(x, z) = 1;
            }
        }
        lay_track(plot);
        return true;
    }

    bool on_road(int x, int z, float margin) const {
        const RoadCell& road = l_.roads.minor(x, z);
        const RoadCell& freeway = l_.roads.freeway(x, z);
        return road.point != nullptr && road.out <= margin && road.point->carried == Carried::ground && (freeway.point == nullptr || freeway.out > 3);
    }

    // The easiest way for a cart from the gate to the road.
    std::vector<std::pair<int, int>> find_track(const FarmPlot& plot) const {
        const Rect window{std::max(2, plot.box.x0 - kLongestTrack), std::max(2, plot.box.z0 - kLongestTrack), std::min(region_size - 3, plot.box.x1 + kLongestTrack),
                          std::min(region_size - 3, plot.box.z1 + kLongestTrack)};
        const int width = window.x1 - window.x0 + 1;
        const auto index = [&](int x, int z) { return (z - window.z0) * width + x - window.x0; };
        const auto count = static_cast<std::size_t>(width) * static_cast<std::size_t>(window.z1 - window.z0 + 1);
        std::vector<float> cost(count, std::numeric_limits<float>::max());
        std::vector<int> from(count, -1);
        // Ties are broken by the index, so the way found never depends on the library.
        std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> open;
        const auto [gx, gz] = gate_of(plot);
        const Rect yard{plot.box.x0 - 2, plot.box.z0 - 2, plot.box.x1 + 2, plot.box.z1 + 2};
        cost[static_cast<std::size_t>(index(gx, gz))] = 0;
        open.push({0, index(gx, gz)});
        while (!open.empty()) {
            const auto [so_far, here] = open.top();
            open.pop();
            if (so_far > cost[static_cast<std::size_t>(here)]) {
                continue;
            }
            const int x = here % width + window.x0, z = here / width + window.z0;
            if (on_road(x, z, 0.5f)) {
                std::vector<std::pair<int, int>> way;
                for (int i = here; i >= 0; i = from[static_cast<std::size_t>(i)]) {
                    way.push_back({i % width + window.x0, i / width + window.z0});
                }
                std::ranges::reverse(way);
                return way;
            }
            const int last = from[static_cast<std::size_t>(here)];
            for (const Dir d : all_dirs) {
                const int nx = x + dx(d), nz = z + dz(d);
                const bool leaving = std::abs(x - gx) + std::abs(z - gz) < 3 && d == plot.front;
                if (!window.contains(nx, nz) || l_.used(nx, nz) != 0 || (yard.contains(nx, nz) && !leaving) || (!l_.clear(nx, nz, 1) && !on_road(nx, nz, 1.6f))) {
                    continue;
                }
                const int climb = std::abs(top(nx, nz) - top(x, z));
                if (climb > 1) {
                    continue;
                }
                const bool bends = last >= 0 && here - last != index(nx, nz) - here;
                const float next = so_far + 1 + 3.0f * static_cast<float>(climb) + (bends ? 0.6f : 0);
                if (const auto i = static_cast<std::size_t>(index(nx, nz)); next < cost[i]) {
                    cost[i] = next;
                    from[i] = here;
                    open.push({next, index(nx, nz)});
                }
            }
        }
        return {};
    }

    static std::pair<int, int> gate_of(const FarmPlot& plot) {
        const int cx = (plot.box.x0 + plot.box.x1) / 2, cz = (plot.box.z0 + plot.box.z1) / 2;
        switch (plot.front) {
            case Dir::north: return {cx, plot.box.z0 - 1};
            case Dir::south: return {cx, plot.box.z1 + 1};
            case Dir::west: return {plot.box.x0 - 1, cz};
            default: return {plot.box.x1 + 1, cz};
        }
    }

    void lay_track(const FarmPlot& plot) {
        std::vector<float> levels;  // read before any of them changes
        for (const auto& [px, pz] : plot.track) {
            levels.push_back(l_.height(px, pz));
            plan_.track(px, pz) = on_road(px, pz, 0) ? 0 : 1;
            l_.used(px, pz) = 1;
        }
        for (std::size_t i = 0; i < plot.track.size(); ++i) {
            const auto [px, pz] = plot.track[i];
            for (int z = pz - 1; z <= pz + 1; ++z) {
                for (int x = px - 1; x <= px + 1; ++x) {
                    if (on_road(x, z, 0) || l_.used(x, z) != 0) {
                        continue;
                    }
                    plan_.track(x, z) = 1;
                    l_.used(x, z) = 1;
                    l_.height(x, z) = levels[i];
                }
            }
        }
    }

    // ---- Fields ----

    struct Group {
        double x, z;
        std::uint64_t id;
    };
    struct Parcel {
        int cells = 0;
        double slope = 0, height = 0, x = 0, z = 0;
        bool cut = false;  // by the region's edge
        std::uint64_t id = 0;
        std::uint64_t group = 0;
    };

    static bool is_turned(std::uint64_t group) { return (group & 1) != 0; }
    static double slant_of(std::uint64_t group) {
        static constexpr std::array kSlants{0.0, 0.0, 0.25, -0.25, 1.0 / 3, -1.0 / 3, 0.5, -0.5, 0.125, -0.125};
        return kSlants[(group >> 8) % kSlants.size()];
    }

    void choose_fields() {
        smooth_heights();
        find_parcels();
        accept_parcels();
        assign_parts();
        for (std::size_t i = 0; i < plan_.fields.size(); ++i) {
            dropped_.push_back(inside_[i] < kSmallestInside);
        }
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                if (const int f = plan_.field(x, z); f >= 0 && dropped_[static_cast<std::size_t>(f)]) {
                    plan_.field(x, z) = -1;
                }
            }
        }
        assign_parts();
        shape_fields();
        for (std::size_t i = 0; i < plan_.fields.size(); ++i) {
            if (!dropped_[i]) {
                add_gate(static_cast<int>(i));
            }
        }
    }

    // The mean over a small square, so that steps in the fields run in clean lines.
    void smooth_heights() {
        constexpr int kRadius = 3;
        std::vector<double> sums(static_cast<std::size_t>(region_size + 1) * (region_size + 1), 0.0);
        for (int z = 0; z < region_size; ++z) {
            double row = 0;
            for (int x = 0; x < region_size; ++x) {
                row += l_.height(x, z);
                sums[at(x + 1, z + 1)] = sums[at(x + 1, z)] + row;
            }
        }
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const int x0 = std::max(0, x - kRadius), x1 = std::min(region_size, x + kRadius + 1), z0 = std::max(0, z - kRadius), z1 = std::min(region_size, z + kRadius + 1);
                smooth_(x, z) = static_cast<float>((sums[at(x1, z1)] - sums[at(x0, z1)] - sums[at(x1, z0)] + sums[at(x0, z0)]) / ((x1 - x0) * (z1 - z0)));
            }
        }
    }

    double slope_at(int x, int z) const {
        constexpr int kSpan = 3;
        const int x0 = std::max(0, x - kSpan), x1 = std::min(region_size - 1, x + kSpan), z0 = std::max(0, z - kSpan), z1 = std::min(region_size - 1, z + kSpan);
        return std::hypot((smooth_(x1, z) - smooth_(x0, z)) / static_cast<float>(x1 - x0), (smooth_(x, z1) - smooth_(x, z0)) / static_cast<float>(z1 - z0));
    }

    void find_parcels() {
        const auto group_at = [&](int gx, int gz) {
            const std::uint64_t id = hash_at(seed_, gx, 7, gz);
            Rng own(id);
            return Group{(gx + own.range(0.12, 0.88)) * kGroupSize, (gz + own.range(0.12, 0.88)) * kGroupSize, id};
        };
        const int first_x = static_cast<int>(std::floor(static_cast<double>(l_.x0) / kGroupSize)) - 1, first_z = static_cast<int>(std::floor(static_cast<double>(l_.z0) / kGroupSize)) - 1;
        constexpr int kAcross = region_size / kGroupSize + 4;
        std::vector<Group> groups;
        for (int z = 0; z < kAcross; ++z) {
            for (int x = 0; x < kAcross; ++x) {
                groups.push_back(group_at(first_x + x, first_z + z));
            }
        }
        std::map<std::uint64_t, int> known;
        std::uint64_t last_id = 0;
        int last = -1;
        for (int z = 0; z < region_size; ++z) {
            const int wz = l_.z0 + z, cz = static_cast<int>(std::floor(static_cast<double>(wz) / kGroupSize)) - first_z;
            for (int x = 0; x < region_size; ++x) {
                parcel_(x, z) = -1;
                const int wx = l_.x0 + x, cx = static_cast<int>(std::floor(static_cast<double>(wx) / kGroupSize)) - first_x;
                double nearest = 1e18, second = 1e18;
                const Group* group = nullptr;
                const Group* other = nullptr;
                for (int gz = cz - 1; gz <= cz + 1; ++gz) {
                    for (int gx = cx - 1; gx <= cx + 1; ++gx) {
                        const Group& g = groups[static_cast<std::size_t>(gz * kAcross + gx)];
                        const double d = (g.x - wx) * (g.x - wx) + (g.z - wz) * (g.z - wz);
                        if (d < nearest) {
                            second = nearest;
                            other = group;
                            nearest = d;
                            group = &g;
                        } else if (d < second) {
                            second = d;
                            other = &g;
                        }
                    }
                }
                // Distance to the line between the two groups; some of these lines are farm lanes.
                const double to_line = (second - nearest) / (2 * std::hypot(group->x - other->x, group->z - other->z));
                between_(x, z) = to_line < 1.6 && (group->id ^ other->id) % 5 < 3 ? 1 : 0;
                const int u = is_turned(group->id) ? wz : wx, v = is_turned(group->id) ? wx : wz;
                const double a = u + std::floor(slant_of(group->id) * v);
                static constexpr std::array kWidths{22, 28, 34, 40};
                static constexpr std::array kLengths{54, 76, 98};
                const int width = kWidths[(group->id >> 16) % kWidths.size()], length = kLengths[(group->id >> 24) % kLengths.size()];
                const auto cut = [&](int line, int salt, int every) { return (line + 0.45 * (unit_at(group->id, line, salt, 0) - 0.5)) * every; };
                int strip = static_cast<int>(std::floor(a / width));
                strip += a >= cut(strip + 1, 1, width) ? 1 : a < cut(strip, 1, width) ? -1 : 0;
                int piece = static_cast<int>(std::floor(static_cast<double>(v) / length));
                piece += v >= cut(piece + 1, 2 + strip, length) ? 1 : v < cut(piece, 2 + strip, length) ? -1 : 0;
                const std::uint64_t id = hash_at(group->id, strip, 5, piece);
                if (last < 0 || id != last_id) {
                    const auto [entry, is_new] = known.try_emplace(id, static_cast<int>(parcels_.size()));
                    if (is_new) {
                        parcels_.push_back({});
                        parcels_.back().id = id;
                        parcels_.back().group = group->id;
                    }
                    last = entry->second;
                    last_id = id;
                }
                Parcel& parcel = parcels_[static_cast<std::size_t>(last)];
                if (x < kFieldBorder || z < kFieldBorder || x >= region_size - kFieldBorder || z >= region_size - kFieldBorder) {
                    parcel.cut = true;
                    continue;
                }
                if (l_.used(x, z) != 0 || closed_(x, z) != 0 || smooth_(x, z) < sea_level + 2.0f || top(x, z) <= sea_level) {
                    continue;
                }
                const double slope = slope_at(x, z);
                if (slope > kSteepest) {
                    continue;
                }
                parcel_(x, z) = last;
                ++parcel.cells;
                parcel.slope += slope;
                parcel.height += smooth_(x, z);
                parcel.x += x;
                parcel.z += z;
            }
        }
    }

    void accept_parcels() {
        const std::uint64_t woods = stream_seed(l_.atlas.seed(), "country green");  // where the forests are thick
        std::vector<int> field_of(parcels_.size(), -1);
        for (std::size_t i = 0; i < parcels_.size(); ++i) {
            Parcel& p = parcels_[i];
            if (p.cut || p.cells < kSmallestField) {
                continue;
            }
            p.x /= p.cells;
            p.z /= p.cells;
            p.slope /= p.cells;
            p.height /= p.cells;
            // The nearest farm works it; the village has land of its own.
            double nearest = kReach;
            FarmKind owner = FarmKind::mixed;
            for (const FarmPlot& plot : plan_.plots) {
                const double d = std::hypot(p.x - (plot.box.x0 + plot.box.x1) / 2.0, p.z - (plot.box.z0 + plot.box.z1) / 2.0);
                const double weighted = is_farmstead(plot.kind) ? d : d * 1.7;
                if (weighted < nearest && plot.kind != FarmKind::farm_shop && plot.kind != FarmKind::market) {
                    nearest = weighted;
                    owner = plot.kind;
                }
            }
            if (village_) {
                const double d = std::hypot(p.x - village_->x, p.z - village_->z);
                if (d < nearest) {
                    nearest = d;
                    owner = FarmKind::smallholding;
                }
            }
            const double wood = smoothstep(0.42, 0.66, fbm2(woods, (l_.x0 + p.x) / 85.0, (l_.z0 + p.z) / 85.0, 3));
            const double chance = (1 - 0.55 * smoothstep(80, kReach, nearest)) * (1 - 0.6 * wood * smoothstep(40, 110, nearest));
            Rng own(p.id);
            if (nearest >= kReach || !own.chance(chance)) {
                continue;
            }
            const Climate climate = l_.atlas.climate(l_.x0 + p.x, l_.z0 + p.z);
            FieldPlan field;
            field.owner = owner;
            field.climate = climate;
            field.turned = is_turned(p.group);
            field.slant = slant_of(p.group);
            field.seed = own.bits();
            field.crop = choose_crop(p, owner, climate, nearest, own);
            const bool stepped = field.crop == Crop::vines || field.crop == Crop::olives || field.crop == Crop::orchard || field.crop == Crop::rice || field.crop == Crop::lavender || field.crop == Crop::dates;
            field.terrace = stepped && p.slope > kNeedsTerraces ? (p.slope > 0.42 ? 3 : 2) : field.crop == Crop::rice ? 2 : 1;
            field_of[i] = static_cast<int>(plan_.fields.size());
            plan_.fields.push_back(field);
        }
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const int p = parcel_(x, z);
                plan_.field(x, z) = static_cast<std::int16_t>(p < 0 ? -1 : field_of[static_cast<std::size_t>(p)]);
            }
        }
    }

    static Crop choose_crop(const Parcel& p, FarmKind owner, Climate climate, double distance, Rng& own) {
        using enum Crop;
        using Choice = std::pair<Crop, double>;
        const auto draw = [&](std::initializer_list<Choice> choices) {
            double total = 0;
            for (const auto& [crop, weight] : choices) {
                total += weight;
            }
            double roll = own.unit() * total;
            for (const auto& [crop, weight] : choices) {
                if ((roll -= weight) < 0) {
                    return crop;
                }
            }
            return choices.begin()->first;
        };
        const bool steep = p.slope > kNeedsTerraces, wet = p.height < sea_level + 8 && p.slope < 0.13;
        if (climate == Climate::cold) {
            // Open water would freeze, so nothing here needs any.
            return draw({{pasture, 5}, {mown, 3}, {stubble, 1}, {berries, steep ? 0 : 1.5}});
        }
        if (climate == Climate::dry) {
            if (owner == FarmKind::winery) {
                return draw({{vines, 6}, {olives, 2}, {lavender, 2}});
            }
            return steep ? draw({{olives, 5}, {vines, 3}, {pasture, 2}})
                         : draw({{olives, 4}, {dates, 3.5}, {wheat, 3}, {melons, 1.5}, {vines, 1.5}, {lavender, 1}, {stubble, 1}, {pasture, 1.5}, {carrots, 0.8}});
        }
        if (wet && own.chance(0.55)) {
            return draw({{rice, 3}, {cranberries, 2}, {pasture, 2}});
        }
        if (steep) {
            return owner == FarmKind::winery ? draw({{vines, 8}, {orchard, 1}}) : owner == FarmKind::hill ? draw({{pasture, 6}, {mown, 2}}) : draw({{pasture, 4}, {vines, 1}, {orchard, 2.5}, {mown, 1.5}, {flax, 0.7}});
        }
        switch (owner) {
            case FarmKind::dairy: return draw({{pasture, 4.5}, {mown, 3}, {maize, 3}, {green_corn, 1}, {beets, 1}, {wheat, 1.2}});
            case FarmKind::grain: return draw({{wheat, 5}, {rape, 2.5}, {green_corn, 2}, {maize, 1.5}, {beets, 1}, {stubble, 1.2}, {ploughed, 1.2}, {sunflowers, 1.5}});
            case FarmKind::hill: return draw({{pasture, 5}, {mown, 2}, {potatoes, 1}, {wheat, 1}, {flax, 0.8}});
            case FarmKind::winery: return draw({{vines, 6}, {lavender, 1.5}, {orchard, 1}});
            case FarmKind::nursery: return draw({{tulips, 4}, {berries, 2}, {orchard, 2}, {lavender, 1}});
            case FarmKind::mill: return draw({{wheat, 5}, {green_corn, 1}, {stubble, 1}});
            case FarmKind::glasshouse: return draw({{tulips, 2}, {carrots, 1}, {pumpkins, 1}, {berries, 1}});
            case FarmKind::fishery: return draw({{pasture, 2}, {mown, 2}, {rice, 0.5}});
            case FarmKind::smallholding:
                if (distance < 90) {
                    return draw({{potatoes, 2}, {carrots, 2}, {beets, 1.5}, {pumpkins, 1.5}, {orchard, 2.5}, {berries, 1}, {pasture, 2.5}, {flax, 1}, {wheat, 1.5}, {hops, 1}});
                }
                [[fallthrough]];
            default:
                return draw({{wheat, 3}, {pasture, 3}, {mown, 1.5}, {orchard, 1.5}, {potatoes, 1.2}, {maize, 1.2}, {rape, 1.2}, {pumpkins, 0.8}, {sunflowers, 1}, {flax, 0.7}, {hops, 0.7}, {ploughed, 0.8}, {green_corn, 1}});
        }
    }

    int owner_of(int x, int z) const { return Map<int>::inside(x, z) ? plan_.field(x, z) : -1; }

    // Lanes first, then one unbroken line of edge cells round everything that remains.
    void assign_parts() {
        inside_.assign(plan_.fields.size(), 0);
        const auto kind = [&](int x, int z) { return owner_of(x, z) < 0 ? -1 : between_(x, z) != 0 ? -2 : owner_of(x, z); };
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const int own = kind(x, z);
                Part part = Part::none;
                if (own == -2) {
                    part = Part::lane;
                } else if (own >= 0) {
                    const bool edge = kind(x + 1, z) != own || kind(x, z + 1) != own || kind(x - 1, z) < 0 || kind(x, z - 1) < 0;
                    part = edge ? Part::edge : Part::inside;
                    inside_[static_cast<std::size_t>(own)] += edge ? 0 : 1;
                }
                plan_.part(x, z) = part;
            }
        }
    }

    void shape_fields() {
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const int f = plan_.field(x, z);
                if (f < 0) {
                    continue;
                }
                FieldPlan& field = plan_.fields[static_cast<std::size_t>(f)];
                const int step = plan_.part(x, z) == Part::lane ? 1 : field.terrace;
                const int y = step * static_cast<int>(std::floor(smooth_(x, z) / static_cast<float>(step)));
                l_.height(x, z) = static_cast<float>(std::max(y, sea_level + 1));
                l_.used(x, z) = 1;
                field.box = {std::min(field.box.x0, x), std::min(field.box.z0, z), std::max(field.box.x1, x), std::max(field.box.z1, z)};
                ++field.size;
            }
        }
    }

    void add_gate(int f) {
        const FieldPlan& field = plan_.fields[static_cast<std::size_t>(f)];
        double best = 1e9;
        int gx = -1, gz = -1;
        bool along_x = false;
        for (int z = field.box.z0; z <= field.box.z1; ++z) {
            for (int x = field.box.x0; x <= field.box.x1; ++x) {
                if (plan_.field(x, z) != f || plan_.part(x, z) != Part::edge) {
                    continue;
                }
                for (const Dir d : all_dirs) {
                    const int in_x = x - dx(d), in_z = z - dz(d), out_x = x + dx(d), out_z = z + dz(d);
                    const Dir side = turn(d, 1);
                    if (owner_of(in_x, in_z) != f || plan_.part(in_x, in_z) != Part::inside || !Map<int>::inside(out_x, out_z) || top(in_x, in_z) != top(x, z) || std::abs(top(out_x, out_z) - top(x, z)) > 1) {
                        continue;
                    }
                    if (plan_.part(x + dx(side), z + dz(side)) != Part::edge || plan_.part(x - dx(side), z - dz(side)) != Part::edge) {
                        continue;
                    }
                    const Part beyond = plan_.part(out_x, out_z);
                    if (beyond == Part::edge || (l_.used(out_x, out_z) != 0 && beyond == Part::none && plan_.track(out_x, out_z) == 0)) {
                        continue;
                    }
                    const double cost = (beyond == Part::lane || plan_.track(out_x, out_z) != 0 ? 0 : !l_.clear(out_x, out_z, 6) ? 5 : beyond == Part::none ? 20 : 30) + 8 * unit_at(field.seed, x, 0, z);
                    if (cost < best) {
                        best = cost;
                        gx = x;
                        gz = z;
                        along_x = dx(d) != 0;
                    }
                }
            }
        }
        if (gx >= 0) {
            plan_.part(gx, gz) = along_x ? Part::gate_x : Part::gate_z;
        }
    }

    const FarmLand& l_;
    std::uint64_t seed_;
    Rng rng_;
    std::optional<Point> village_;
    FarmPlan plan_;
    Map<unsigned char> closed_;  // near a road, under water, or Australian, where other farms are built
    Map<unsigned char> between_;
    Map<float> smooth_;
    Map<int> parcel_{-1};
    std::vector<int> blocked_ = std::vector<int>(static_cast<std::size_t>(region_size + 1) * (region_size + 1), 0);
    std::vector<Parcel> parcels_;
    std::vector<int> inside_;
    std::vector<bool> dropped_;
};

}  // namespace

std::string_view name_of(FarmKind kind) {
    static constexpr std::array<std::string_view, 14> kNames{"smallholding", "mixed farm", "dairy farm", "grain farm", "hill farm", "finca", "northern farm",
                                                             "winery", "windmill", "glasshouses", "tree nursery", "fishery", "farm shop", "farmers' market"};
    return kNames[static_cast<std::size_t>(kind)];
}

std::string_view name_of(Crop crop) {
    static constexpr std::array<std::string_view, 25> kNames{"pasture", "mown", "ploughed", "stubble", "wheat", "green corn", "maize", "potatoes", "carrots",
                                                             "beets", "pumpkins", "melons", "sunflowers", "rape", "lavender", "flax", "tulips", "rice",
                                                             "cranberries", "orchard", "olives", "dates", "vines", "berries", "hops"};
    return kNames[static_cast<std::size_t>(crop)];
}

FarmPlan plan_farms(const FarmLand& land) { return Planner(land).run(); }

Farms build_farms(World& world, const FarmLand& land, const FarmPlan& plan) {
    Farms farms;
    for (const FarmPlot& plot : plan.plots) {
        const auto [gx, gz] = plot.track.front();
        const auto [rx, rz] = plot.track.back();
        farms.steads.push_back({plot.kind, land.x0 + plot.box.x0, land.z0 + plot.box.z0, land.x0 + plot.box.x1, land.z0 + plot.box.z1, plot.y, plot.front,
                                {land.x0 + gx, static_cast<int>(land.height(gx, gz)) + 1, land.z0 + gz}, {land.x0 + rx, static_cast<int>(land.height(rx, rz)) + 1, land.z0 + rz}});
    }
    plant_fields(world, land, plan, farms);
    for (const FarmPlot& plot : plan.plots) {
        build_yard(world, plot, farms);
    }
    return farms;
}
