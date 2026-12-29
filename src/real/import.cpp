#include "real/import.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <mutex>
#include <ostream>
#include <print>
#include <set>
#include <thread>
#include <tuple>

namespace real {
namespace {

constexpr std::size_t kLongOutline = 1500;      // points; longer ones are cut off out there too
constexpr float kLakeDepth = 2, kPoolDepth = 1.5f, kTidalDepth = 4;

bool is_water(AreaKind kind) { return kind == AreaKind::sea || kind == AreaKind::lake || kind == AreaKind::river || kind == AreaKind::swimming_pool; }

// What lies on what: the use of the land lowest, then what grows on it, then water, then what is laid out by hand.
int layer_of(AreaKind kind) {
    switch (kind) {
        case AreaKind::residential: case AreaKind::commercial: case AreaKind::industrial: case AreaKind::railway_land: case AreaKind::school: case AreaKind::hospital: case AreaKind::farmland:
            return 0;
        case AreaKind::sea: case AreaKind::lake: case AreaKind::river: return 2;
        case AreaKind::pitch: case AreaKind::playground: case AreaKind::parking: case AreaKind::plaza: case AreaKind::swimming_pool: return 3;
        default: return 1;
    }
}

void in_parallel(std::size_t count, int threads, const std::function<void(std::size_t)>& work) {
    std::atomic<std::size_t> next = 0;
    std::exception_ptr failure;
    std::mutex lock;
    {
        std::vector<std::jthread> crew;
        for (int t = 0; t < threads; ++t) {
            crew.emplace_back([&] {
                try {
                    for (std::size_t i = next++; i < count; i = next++) {
                        work(i);
                    }
                } catch (...) {
                    const std::lock_guard guard(lock);
                    failure = std::current_exception();
                    next = count;
                }
            });
        }
    }
    if (failure) {
        std::rethrow_exception(failure);
    }
}

// Calls use(column, row) for every cell of a grid whose middle lies inside the outline; the grid's cells are 1 wide.
template <typename Use>
void fill(const Outline& outline, const Box& within, Use&& use) {
    std::vector<const Line*> rings{&outline.outer};
    for (const Line& hole : outline.holes) {
        rings.push_back(&hole);
    }
    const Box box = box_of(outline.outer);
    const int first = static_cast<int>(std::ceil(std::max(box.z0, within.z0) - 0.5)), last = static_cast<int>(std::floor(std::min(box.z1, within.z1) - 0.5));
    if (last < first) {
        return;
    }
    std::vector<std::vector<double>> crossings(static_cast<std::size_t>(last - first + 1));
    for (const Line* ring : rings) {
        for (std::size_t i = 0; i < ring->size(); ++i) {
            const Metres a = (*ring)[i], b = (*ring)[(i + 1) % ring->size()];
            const int from = std::max(first, static_cast<int>(std::ceil(std::min(a.z, b.z) - 0.5))), to = std::min(last, static_cast<int>(std::ceil(std::max(a.z, b.z) - 0.5)) - 1);
            for (int row = from; row <= to; ++row) {
                crossings[static_cast<std::size_t>(row - first)].push_back(a.x + (b.x - a.x) * (row + 0.5 - a.z) / (b.z - a.z));
            }
        }
    }
    for (int row = first; row <= last; ++row) {
        auto& xs = crossings[static_cast<std::size_t>(row - first)];
        std::ranges::sort(xs);
        for (std::size_t i = 0; i + 1 < xs.size(); i += 2) {
            const int from = static_cast<int>(std::ceil(std::max(xs[i], within.x0) - 0.5)), to = static_cast<int>(std::ceil(std::min(xs[i + 1], within.x1) - 0.5)) - 1;
            for (int column = from; column <= to; ++column) {
                use(column, row);
            }
        }
    }
}

// Adds the share of each height cell that the outline covers.
void cover(std::vector<float>& layer, const LandHints& square, const Outline& outline, const CellMap& cells) {
    constexpr int kFine = 3;  // parts of a cell in each direction
    Outline fine;
    const auto turn = [&](const Line& ring) {
        Line out;
        out.reserve(ring.size());
        for (const Metres p : ring) {
            const Cell cell = cells.at(p);
            out.push_back({(cell.column - square.column0) * kFine, (cell.row - square.row0) * kFine});
        }
        return out;
    };
    fine.outer = turn(outline.outer);
    for (const Line& hole : outline.holes) {
        fine.holes.push_back(turn(hole));
    }
    const double side = square.side * kFine;
    fill(fine, {0, 0, side, side}, [&](int column, int row) { layer[static_cast<std::size_t>(row / kFine) * static_cast<std::size_t>(square.side) + static_cast<std::size_t>(column / kFine)] += 1.0f / (kFine * kFine); });
}

Outline box_outline(const Box& b) { return {{{b.x0, b.z0}, {b.x1, b.z0}, {b.x1, b.z1}, {b.x0, b.z1}}, {}}; }

// Where the tide reaches: the Yarra up to Dights Falls and the Maribyrnong up to Solomons Ford.
bool is_tidal(const Outline& outline) {
    struct Reach {
        Degrees south_west, north_east;
    };
    static constexpr Reach kReaches[]{{{-37.860, 144.880}, {-37.7965, 145.0005}}, {{-37.830, 144.860}, {-37.7700, 144.9150}}};
    const Box box = box_of(outline.outer);
    const Degrees at = Projection::to_degrees({(box.x0 + box.x1) / 2, (box.z0 + box.z1) / 2});
    return std::ranges::any_of(kReaches, [&](const Reach& r) { return at.lat > r.south_west.lat && at.lat < r.north_east.lat && at.lon > r.south_west.lon && at.lon < r.north_east.lon; });
}

}  // namespace

std::vector<std::array<int, 2>> regions_in(const MapData& map, const ImportOptions& options) {
    const auto& [low, high] = map.window;
    const auto& only = options.regions;
    Box box;
    for (const Degrees corner : {low, high, Degrees{low.lat, high.lon}, Degrees{high.lat, low.lon}}) {
        box.take(Projection::to_blocks(corner));
    }
    const auto floor = [](double v) { return static_cast<int>(std::floor(v / region_size)); };
    // In the state: the regions through which its border passes, and those with their middle inside.
    std::set<std::array<int, 2>> within;
    for (const Line& ring : map.state) {
        Outline small;
        for (std::size_t i = 0; i < ring.size(); ++i) {
            const Metres a = ring[i], b = ring[(i + 1) % ring.size()];
            const int steps = static_cast<int>(distance(a, b) / 100) + 1;
            for (int s = 0; s <= steps; ++s) {
                within.insert({floor(a.x + (b.x - a.x) * s / steps), floor(a.z + (b.z - a.z) * s / steps)});
            }
            small.outer.push_back({a.x / region_size, a.z / region_size});
        }
        fill(small, {-1e6, -1e6, 1e6, 1e6}, [&](int x, int z) { within.insert({x, z}); });
    }
    std::vector<std::array<int, 2>> regions;
    for (int z = floor(box.z0); z <= floor(box.z1); ++z) {
        for (int x = floor(box.x0); x <= floor(box.x1); ++x) {
            if (only && (x < (*only)[0] || z < (*only)[1] || x > (*only)[2] || z > (*only)[3])) {
                continue;
            }
            const Box tile = tile_box(x, z);
            const double away = std::hypot(x * 512.0 + 256, z * 512.0 + 256);
            if (away < options.nearest || away >= options.furthest) {
                continue;
            }
            const bool whole = std::ranges::all_of(std::array<Metres, 4>{{{tile.x0, tile.z0}, {tile.x1, tile.z0}, {tile.x0, tile.z1}, {tile.x1, tile.z1}}}, [&](Metres corner) {
                const Degrees at = Projection::to_degrees(corner);
                return at.lat >= low.lat && at.lat <= high.lat && at.lon >= low.lon && at.lon <= high.lon;
            });
            if (whole && (map.state.empty() || within.contains({x, z}))) {
                regions.push_back({x, z});
            }
        }
    }
    // Neighbours need the same pieces of land, so squares of about a piece's size are done one after another.
    constexpr int kSquare = 12;
    const auto square = [](int v) { return v >= 0 ? v / kSquare : -((-v + kSquare - 1) / kSquare); };
    std::ranges::stable_sort(regions, {}, [&](const std::array<int, 2>& r) { 
        const double x = square(r[0]) * kSquare + kSquare / 2, z = square(r[1]) * kSquare + kSquare / 2;
        return std::tuple{std::hypot(x, z), square(r[1]), square(r[0])};  // from the middle outwards
    });
    return regions;
}

namespace {
std::array<int, 4> bounds_of(const std::vector<std::array<int, 2>>& regions) {
    std::array<int, 4> all{regions.at(0)[0], regions[0][1], regions[0][0], regions[0][1]};
    for (const auto& [x, z] : regions) {
        all = {std::min(all[0], x), std::min(all[1], z), std::max(all[2], x), std::max(all[3], z)};
    }
    return all;
}
}  // namespace

TileMaker::TileMaker(MapData map, const std::filesystem::path& heights, const std::vector<std::array<int, 2>>& regions, std::optional<std::array<int, 4>> bounds)
    : map_(std::move(map)), regions_(bounds ? *bounds : bounds_of(regions)), cells_(regions_[0] - 1, regions_[1] - 1, regions_[2] + 1, regions_[3] + 1) {
    for (std::uint32_t i = 0; i < map_.ways.size(); ++i) {
        ways_.add(box_of(map_.ways[i].points), i);
    }
    for (std::uint32_t i = 0; i < map_.buildings.size(); ++i) {
        buildings_.add(box_of(map_.buildings[i].outline.outer), i);
    }
    sizes_.reserve(map_.areas.size());
    for (std::uint32_t i = 0; i < map_.areas.size(); ++i) {
        areas_.add(box_of(map_.areas[i].outline.outer), i);
        sizes_.push_back(area_of(map_.areas[i].outline));
    }
    for (std::uint32_t i = 0; i < map_.spots.size(); ++i) {
        spots_.add(box_of({map_.spots[i].at}), i);
    }
    for (std::uint32_t i = 0; i < map_.nameless.size(); ++i) {
        nameless_.add(box_of({map_.nameless[i].at}), i);
    }
    nameless_.finish();
    std::ranges::sort(map_.notes, {}, &AreaNote::area);
    for (std::uint32_t i = 0; i < map_.rules.size(); ++i) {
        rules_.add(box_of({map_.rule_places[i]}), i);
    }
    for (std::uint32_t i = 0; i < map_.coasts.size(); ++i) {
        for (std::size_t k = 1; k < map_.coasts[i].size(); ++k) {
            coasts_.add(box_of({map_.coasts[i][k - 1], map_.coasts[i][k]}), i);
        }
    }
    for (std::uint32_t i = 0; i < map_.lines.size(); ++i) {
        for (std::size_t k = 1; k < map_.lines[i].points.size(); ++k) {  // by the piece: power lines run for many kilometres
            lines_.add(box_of({map_.lines[i].points[k - 1], map_.lines[i].points[k]}), i);
        }
    }
    for (std::uint32_t i = 0; i < map_.poles.size(); ++i) {
        poles_.add(box_of({map_.poles[i].at}), i);
    }
    lines_.finish(), poles_.finish();
    ways_.finish(), buildings_.finish(), areas_.finish(), spots_.finish(), rules_.finish(), coasts_.finish();
    land_ = std::make_unique<Land>(heights, map_.feet, [this](LandHints& hints) { look(hints); });
    find_sea();
    find_stacks();
    find_levels(regions);
    find_line_ground(regions);
}

// A region without coast is all sea or all land: the nearest piece of coast tells. Asking the neighbours instead would be
// quicker, but where the file cuts the coast off, land and sea lie side by side without a coast between them.
void TileMaker::find_sea() {
    const int x0 = regions_[0] - 1, z0 = regions_[1] - 1, wide = regions_[2] - regions_[0] + 3, high = regions_[3] - regions_[1] + 3;
    all_sea_.assign(static_cast<std::size_t>(wide) * static_cast<std::size_t>(high), 0);
    if (map_.coasts.empty()) {
        return;
    }
    const auto box_at = [&](int x, int z, int regions) { return Box{x * 512.0, z * 512.0, (x + regions) * 512.0, (z + regions) * 512.0}.wider(kSeaMargin); };
    const auto has_coast = [&](const Box& box) { return std::ranges::any_of(coasts_.near(box), [&](std::uint32_t c) { return line_meets(map_.coasts[c], box); }); };
    const auto is_sea = [&](Metres p) {
        const Side side = side_of(map_.coasts, p);
        if (side != Side::unknown) {
            return side == Side::sea;
        }
        const Cell cell = to_cell(Projection::to_degrees(p));  // the height files know the depth of the sea
        return land_->raw(static_cast<int>(cell.column), static_cast<int>(cell.row)) < 0;
    };
    // Far from every coast a whole square of regions is asked at once.
    constexpr int kSquare = 16;
    const int across = (wide + kSquare - 1) / kSquare, down = (high + kSquare - 1) / kSquare;
    in_parallel(static_cast<std::size_t>(across) * static_cast<std::size_t>(down), static_cast<int>(std::max(1U, std::thread::hardware_concurrency() / 2)), [&](std::size_t i) {
        const int left = static_cast<int>(i % static_cast<std::size_t>(across)) * kSquare, top = static_cast<int>(i / static_cast<std::size_t>(across)) * kSquare;
        const bool coast_near = has_coast(box_at(x0 + left, z0 + top, kSquare));
        const bool middle = !coast_near && is_sea({(x0 + left + kSquare / 2) * 512.0, (z0 + top + kSquare / 2) * 512.0});
        for (int row = top; row < std::min(high, top + kSquare); ++row) {
            for (int column = left; column < std::min(wide, left + kSquare); ++column) {
                std::uint8_t sea_here = middle ? 3 : 0;
                if (coast_near) {
                    const int x = x0 + column, z = z0 + row;
                    // With a coast that matters only if it is an island's, all within: then the box's corner is as good as any place.
                    // The region has to be asked apart from its margin: a coast can touch that alone, and then the corners differ.
                    const Box wider = box_at(x, z, 1), alone = wider.wider(-kSeaMargin);
                    const Metres centre{x * 512.0 + 256, z * 512.0 + 256};
                    if (!has_coast(wider)) {
                        sea_here = is_sea(centre) ? 3 : 0;
                    } else {
                        const bool all_alone = is_sea(has_coast(alone) ? Metres{alone.x0, alone.z0} : centre);
                        sea_here = static_cast<std::uint8_t>((all_alone ? 1 : 0) | (is_sea({wider.x0, wider.z0}) ? 2 : 0));
                    }
                }
                all_sea_[static_cast<std::size_t>(row) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(column)] = sea_here;
            }
        }
    });
}

std::vector<Outline> TileMaker::sea(int region_x, int region_z, double margin) const {
    const Box box = Box{region_x * 512.0, region_z * 512.0, region_x * 512.0 + 512, region_z * 512.0 + 512}.wider(margin);
    std::vector<Line> near;
    for (const std::uint32_t i : coasts_.near(box)) {
        near.push_back(map_.coasts[i]);
    }
    int broken = 0;
    const std::size_t index = static_cast<std::size_t>(region_z - regions_[1] + 1) * static_cast<std::size_t>(regions_[2] - regions_[0] + 3) + static_cast<std::size_t>(region_x - regions_[0] + 1);
    return sea_in(near, box, (all_sea_.at(index) & (margin > 0 ? 2 : 1)) != 0, broken);
}

void TileMaker::look(LandHints& hints) const {
    constexpr double kCell = 30.9 * 24.4;  // square metres
    constexpr double kPerDegree = 1.0 / 3600;
    Box box;
    for (const int row : {hints.row0, hints.row0 + hints.side}) {
        for (const int column : {hints.column0, hints.column0 + hints.side}) {
            box.take(Projection::to_blocks({90 - row * kPerDegree, column * kPerDegree}));
        }
    }
    box = box.wider(60);  // the square's edges are not quite straight in blocks
    const auto add = [&](std::vector<float>& layer, long column, long row, float amount) {
        column -= hints.column0, row -= hints.row0;
        if (column >= 0 && row >= 0 && column < hints.side && row < hints.side) {
            layer[static_cast<std::size_t>(row) * static_cast<std::size_t>(hints.side) + static_cast<std::size_t>(column)] += amount;
        }
    };
    for (const std::uint32_t i : buildings_.near(box)) {
        const Building& b = map_.buildings[i];
        const double area = area_of(b.outline);
        const auto places = samples(b.outline, static_cast<int>(std::clamp(area / 100, 1.0, 200.0)));
        const double volume = area * static_cast<double>(b.height - b.from) / static_cast<double>(places.size());
        for (const Metres p : places) {
            const Cell cell = cells_.at(p);
            add(hints.roofs, std::lround(cell.column), std::lround(cell.row), static_cast<float>(volume / kCell));
        }
    }
    for (const std::uint32_t i : areas_.near(box)) {
        const Area& area = map_.areas[i];
        if (area.kind == AreaKind::forest) {
            cover(hints.trees, hints, area.outline, cells_);
        } else if (area.kind == AreaKind::quarry) {
            cover(hints.pit, hints, area.outline, cells_);
        } else if (area.kind == AreaKind::river) {
            const Line& edge = area.outline.outer;
            cover(hints.river, hints, area.outline, cells_);
            for (std::size_t k = 1; k < edge.size(); ++k) {  // a brook is far narrower than a cell
                const double step = distance(edge[k - 1], edge[k]);
                const int parts = static_cast<int>(step / 10) + 1;
                for (int part = 0; part < parts; ++part) {
                    const Cell cell = cells_.at(along({edge[k - 1], edge[k]}, step * part / parts));
                    add(hints.river, std::lround(cell.column), std::lround(cell.row), static_cast<float>(0.02 * step / parts));
                }
            }
        }
    }
    for (int z = std::max(regions_[1] - 1, static_cast<int>(std::floor(box.z0 / 512))); z <= std::min(regions_[3] + 1, static_cast<int>(std::floor(box.z1 / 512))); ++z) {
        for (int x = std::max(regions_[0] - 1, static_cast<int>(std::floor(box.x0 / 512))); x <= std::min(regions_[2] + 1, static_cast<int>(std::floor(box.x1 / 512))); ++x) {
            cover(hints.mapped, hints, box_outline({x * 512.0, z * 512.0, x * 512.0 + 512, z * 512.0 + 512}), cells_);
            for (const Outline& sea_here : sea(x, z, 0)) {
                cover(hints.sea, hints, sea_here, cells_);
            }
        }
    }
}

void TileMaker::find_levels(const std::vector<std::array<int, 2>>& regions) {
    std::vector<std::uint32_t> water;
    for (const auto& [x, z] : regions) {
        for (const std::uint32_t i : areas_.near(tile_box(x, z))) {
            if (is_water(map_.areas[i].kind)) {
                water.push_back(i);  // in the order of the regions, so that neighbours follow each other
            }
        }
    }
    std::vector<bool> seen(map_.areas.size());
    std::erase_if(water, [&](std::uint32_t i) {
        const bool again = seen[i];
        seen[i] = true;
        return again;
    });
    in_parallel(water.size(), static_cast<int>(std::max(1U, std::thread::hardware_concurrency() / 2)), [&](std::size_t i) {
        Area& area = map_.areas[water[i]];
        if (area.kind == AreaKind::river) {
            area.level = is_tidal(area.outline) ? 0 : std::numeric_limits<float>::quiet_NaN();
            return;
        }
        Line edge = area.outline.outer;
        edge.push_back(edge.front());
        const double around = length_of(edge), step = std::max(5.0, around / 400);
        float lowest = std::numeric_limits<float>::infinity();
        for (double at = 0; at < around; at += step) {
            lowest = std::min(lowest, land_->at(Land::ground, cells_.at(along(edge, at))));
        }
        const bool dock = area.name.ends_with("Dock") || area.name.ends_with("Harbour") || area.name.ends_with("Marina");
        const bool harbour = area.kind == AreaKind::lake && ((lowest >= 0 && lowest <= Land::kShore + 0.25f) || (dock && is_tidal(area.outline)));
        area.level = harbour ? 0 : lowest;
    });
}

// The Twelve Apostles are narrower than the radar's cells, which show 4 to 14 m there. By the Great Ocean Road Authority's page on
// the Twelve Apostles Marine National Park they rise "up to 45 meters above the water". No list of single heights was found, so
// the broad ones get that and the narrower ones less by their breadth: a guess.
void TileMaker::find_stacks() {
    constexpr double kTallest = 45, kBroad = 800, kLeast = 80, kMost = 3000;  // metres, and square metres on the map
    constexpr double kRound = 1200;
    const Metres middle = Projection::to_blocks({-38.6650, 143.1015});
    for (const Line& coast : map_.coasts) {
        if (coast.size() < 4 || distance(coast.front(), coast.back()) > 0.005 || distance(coast.front(), middle) > kRound) {
            continue;
        }
        const double area = std::abs(signed_area(coast));
        if (area >= kLeast && area <= kMost) {
            Outline outline;
            outline.outer = coast;
            stacks_.push_back({std::move(outline), static_cast<float>(std::round(kTallest * std::min(1.0, std::sqrt(area / kBroad))))});
        }
    }
}

Tile TileMaker::make(int region_x, int region_z) const {
    Tile tile;
    tile.region_x = region_x, tile.region_z = region_z;
    const Box box = tile_box(region_x, region_z);
    tile.land = land_->sheet(Land::ground, cells_, region_x, region_z);
    // Counted in the world's blocks, so that neighbours round every edge the same way.
    const auto lay = [&](const Outline& outline, auto&& height) {
        fill(outline, box, [&](int x, int z) {
            const std::size_t i = static_cast<std::size_t>(z - static_cast<int>(box.z0)) * kTileSide + static_cast<std::size_t>(x - static_cast<int>(box.x0));
            tile.land[i] = height(i);
        });
    };

    for (const auto& [outline, top] : stacks_) {
        if (outline_meets(outline, box)) {
            lay(outline, [&](std::size_t) { return top; });
        }
    }

    // Water: under the sea its bed, under still water two metres less than its level, and along a river the water itself.
    auto seas = sea(region_x, region_z, kSeaMargin);
    if (!seas.empty()) {
        const auto bed = land_->sheet(Land::bed, cells_, region_x, region_z);
        for (const Outline& outline : seas) {
            lay(outline, [&](std::size_t i) { return bed[i]; });
        }
    }
    struct Ranked {
        int layer = 2;
        double size = std::numeric_limits<double>::infinity();
        Area area;
        const Outline* whole = nullptr;
    };
    std::vector<Ranked> areas;
    for (std::size_t i = 0; i < seas.size(); ++i) {
        Ranked& ranked = areas.emplace_back();
        ranked.area.id = kFromCity * 2 + static_cast<std::int64_t>(i);
        ranked.area.kind = AreaKind::sea, ranked.area.level = 0;
        ranked.area.outline = std::move(seas[i]);
    }
    std::vector<float> river;
    for (const std::uint32_t i : areas_.near(box)) {
        const Area& area = map_.areas[i];
        if (!outline_meets(area.outline, box)) {
            continue;
        }
        Ranked ranked{layer_of(area.kind), sizes_[i], area, &area.outline};
        if (area.outline.outer.size() > kLongOutline) {
            const Box far = box.wider(kSeaMargin - kMargin);
            ranked.area.outline.outer = clip(area.outline.outer, far);
            std::erase_if(ranked.area.outline.holes, [&](const Line& hole) { return !box_of(hole).meets(far); });
        }
        areas.push_back(std::move(ranked));
    }
    std::ranges::stable_sort(areas, [](const Ranked& a, const Ranked& b) { return a.layer != b.layer ? a.layer < b.layer : a.size != b.size ? a.size > b.size : a.area.id < b.area.id; });
    for (Ranked& ranked : areas) {
        const Area& area = ranked.area;
        if (area.kind == AreaKind::river && std::isnan(area.level)) {
            if (river.empty()) {
                river = land_->sheet(Land::river, cells_, region_x, region_z);
            }
            lay(*ranked.whole, [&](std::size_t i) { return river[i]; });
        } else if (is_water(area.kind) && area.kind != AreaKind::sea) {
            const float depth = area.kind == AreaKind::river ? kTidalDepth : area.kind == AreaKind::lake ? kLakeDepth : kPoolDepth;
            // Below the sea lies only a lake at the bottom of an open cut. The map draws it round slopes that the radar, which is
            // older, shows high above the water: they stay dry, or the lake would stand at the foot of an upright wall.
            constexpr float kRadarNoise = 3;
            const bool in_a_pit = area.kind == AreaKind::lake && area.level < 0;
            lay(*ranked.whole, [&](std::size_t i) { return in_a_pit && tile.land[i] > area.level + kRadarNoise ? tile.land[i] : area.level - depth; });
        }
        tile.areas.push_back(std::move(ranked.area));
    }

    for (const std::uint32_t i : ways_.near(box)) {
        if (line_meets(map_.ways[i].points, box)) {
            Way& way = tile.ways.emplace_back(map_.ways[i]);
            way.ground.reserve(way.points.size());
            for (const Metres p : way.points) {
                way.ground.push_back(land_->at(Land::ground, cells_.at(p)));
            }
        }
    }
    for (const std::uint32_t i : buildings_.near(box)) {
        if (outline_meets(map_.buildings[i].outline, box)) {
            tile.buildings.push_back(map_.buildings[i]);
        }
    }
    for (const std::uint32_t i : spots_.near(box)) {
        if (box.holds(map_.spots[i].at)) {
            tile.spots.push_back(map_.spots[i]);
        }
    }
    for (const std::uint32_t i : rules_.near(box)) {
        if (box.holds(map_.rule_places[i])) {
            tile.turn_rules.push_back(map_.rules[i]);
        }
    }
    return tile;
}

// The land under every line that the regions hold. All at once and place by place: a power line crosses half the state, and
// asking for its land anew in every region that it passes would work out the same land a hundred times.
void TileMaker::find_line_ground(const std::vector<std::array<int, 2>>& regions) {
    struct Point {
        int column = 0, row = 0;  // a square of land
        std::uint32_t line = 0, at = 0;
        auto operator<=>(const Point&) const = default;
    };
    std::vector<bool> wanted(map_.lines.size());
    for (const auto& [x, z] : regions) {
        for (const std::uint32_t i : lines_.near(tile_box(x, z))) {
            wanted[i] = true;
        }
    }
    constexpr double kSquare = 4096;
    std::vector<Point> points;
    for (std::uint32_t i = 0; i < map_.lines.size(); ++i) {
        MapLine& line = map_.lines[i];
        line.ground.assign(line.points.size(), 0.0f);
        for (std::uint32_t k = 0; wanted[i] && k < line.points.size(); ++k) {
            points.push_back({static_cast<int>(std::floor(line.points[k].x / kSquare)), static_cast<int>(std::floor(line.points[k].z / kSquare)), i, k});
        }
    }
    std::ranges::sort(points);
    std::vector<std::size_t> starts;
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (i == 0 || points[i].column != points[i - 1].column || points[i].row != points[i - 1].row) {
            starts.push_back(i);
        }
    }
    starts.push_back(points.size());
    in_parallel(starts.size() - 1, static_cast<int>(std::max(1U, std::thread::hardware_concurrency() / 2)), [&](std::size_t s) {
        for (std::size_t i = starts[s]; i < starts[s + 1]; ++i) {
            MapLine& line = map_.lines[points[i].line];
            line.ground[points[i].at] = land_->at(Land::ground, cells_.at(line.points[points[i].at]));
        }
    });
}

TileNature TileMaker::nature(int region_x, int region_z) const {
    TileNature found;
    found.region_x = region_x, found.region_z = region_z;
    const Box box = tile_box(region_x, region_z);
    for (const std::uint32_t i : areas_.near(box)) {
        const auto note = std::ranges::lower_bound(map_.notes, map_.areas[i].id, {}, &AreaNote::area);
        if (note != map_.notes.end() && note->area == map_.areas[i].id && outline_meets(map_.areas[i].outline, box)) {
            found.notes.push_back(*note);
        }
    }
    std::ranges::sort(found.notes, {}, &AreaNote::area);
    for (const std::uint32_t i : nameless_.near(box)) {
        if (box.holds(map_.nameless[i].at)) {
            found.spots.push_back(map_.nameless[i]);
        }
    }
    return found;
}

TileLines TileMaker::lines(int region_x, int region_z) const {
    TileLines found;
    found.region_x = region_x, found.region_z = region_z;
    const Box box = tile_box(region_x, region_z);
    for (const std::uint32_t i : lines_.near(box)) {
        if (line_meets(map_.lines[i].points, box)) {
            found.lines.push_back(map_.lines[i]);
        }
    }
    for (const std::uint32_t i : poles_.near(box)) {
        if (box.holds(map_.poles[i].at)) {
            found.poles.push_back(map_.poles[i]);
        }
    }
    return found;
}

MapData import_map(const ImportOptions& options, std::ostream& log) {
    const auto start = std::chrono::steady_clock::now();
    const auto say = [&](std::string_view what) {
        std::println(log, "{:6.1f} s  {}", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), what);
        log.flush();
    };
    MapData map = read_map(options);
    say("map read");
    if (!options.city.empty()) {
        add_city(map, options.city);
        say("city's files added");
    }
    tidy(map);
    say("merged and filled in");
    ImportOptions whole = options;
    whole.regions.reset(), whole.nearest = 0, whole.furthest = 1e9;
    const auto everywhere = regions_in(map, whole);
    auto regions = regions_in(map, options);
    if (!options.list.empty() || options.near_coast >= 0) {
        std::set<std::array<int, 2>> wanted = options.list;
        for (const Line& coast : map.coasts) {
            std::array<int, 2> last{1 << 30, 0};
            for (std::size_t i = 1; options.near_coast >= 0 && i < coast.size(); ++i) {
                const double step = distance(coast[i - 1], coast[i]);
                const int parts = static_cast<int>(step / 100) + 1;
                for (int part = 0; part < parts; ++part) {
                    const Metres p = along({coast[i - 1], coast[i]}, step * part / parts);
                    const std::array<int, 2> at{static_cast<int>(std::floor(p.x / region_size)), static_cast<int>(std::floor(p.z / region_size))};
                    if (at == last) {
                        continue;
                    }
                    last = at;
                    for (int dz = -options.near_coast; dz <= options.near_coast; ++dz) {
                        for (int dx = -options.near_coast; dx <= options.near_coast; ++dx) {
                            wanted.insert({at[0] + dx, at[1] + dz});
                        }
                    }
                }
            }
        }
        std::erase_if(regions, [&](const std::array<int, 2>& r) { return !wanted.contains(r); });
    }
    if (options.keep && !options.only_lines && !options.only_nature) {
        const auto since = std::filesystem::last_write_time(options.osm);
        map.count["tiles that were there already"] = static_cast<long>(std::erase_if(regions, [&](const std::array<int, 2>& r) { return is_current(options.tiles, r[0], r[1], since); }));
    }
    if (regions.empty()) {
        say("there is nothing to make");
        return map;
    }
    map.count["lines of fences, cliffs, dams and power"] = static_cast<long>(map.lines.size());
    map.count["power towers and poles"] = static_cast<long>(map.poles.size());
    map.count["areas of which the map says what grows there"] = static_cast<long>(map.notes.size());
    map.count["lookouts, waterfalls and the like without a name"] = static_cast<long>(map.nameless.size());
    map.count["ways"] = static_cast<long>(map.ways.size());
    map.count["buildings"] = static_cast<long>(map.buildings.size());
    map.count["areas"] = static_cast<long>(map.areas.size());
    map.count["spots"] = static_cast<long>(map.spots.size());
    map.count["turn rules"] = static_cast<long>(map.rules.size());
    map.count["tiles"] = static_cast<long>(regions.size());
    const TileMaker maker(std::move(map), options.heights, regions, bounds_of(everywhere));
    say("land prepared");
    std::filesystem::create_directories(options.tiles);
    in_parallel(regions.size(), options.threads, [&](std::size_t i) {
        if (i % 1000 == 0) {
            if (const auto room = std::filesystem::space(options.tiles).available; room < options.room_kept) {
                throw std::runtime_error("stopped: only " + std::to_string(room >> 30) + " GiB are free");
            }
            if (i % 50000 == 0) {
                say(std::to_string(i) + " of " + std::to_string(regions.size()) + " tiles");
            }
        }
        save_nature(options.tiles, maker.nature(regions[i][0], regions[i][1]));
        if (options.only_nature) {
            return;
        }
        // These first, so that nobody builds a new region without them.
        save_lines(options.tiles, maker.lines(regions[i][0], regions[i][1]));
        if (!options.only_lines) {
            save_tile(options.tiles, maker.make(regions[i][0], regions[i][1]));
        }
    });
    say(std::to_string(regions.size()) + " tiles written");
    const auto [middle, spread] = maker.land().error_at_feet();
    std::println(log, "SRTM without roofs against the city's measured ground, before it is corrected: {:+.2f} m, spread {:.2f} m", middle, spread);
    MapData report;
    report.count = maker.map().count, report.problems = maker.map().problems, report.window = maker.map().window;
    return report;
}

}  // namespace real
