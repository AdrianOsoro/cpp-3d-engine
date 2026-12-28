#include "real/import.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <functional>
#include <limits>
#include <mutex>
#include <ostream>
#include <print>
#include <thread>

namespace real {
namespace {

constexpr double kSeaMargin = kMargin + 64;     // the sea is cut off this far outside a region, well beyond the tile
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

const Box kEverywhere{-1e9, -1e9, 1e9, 1e9};

// Adds the share of each height cell that the outline covers.
void cover(CellLayer& layer, const Outline& outline, const CellMap& cells) {
    constexpr int kFine = 3;  // parts of a cell in each direction
    Outline fine;
    const auto turn = [&](const Line& ring) {
        Line out;
        for (const Metres p : ring) {
            const Cell cell = cells.at(p);
            out.push_back({cell.column * kFine, cell.row * kFine});
        }
        return out;
    };
    fine.outer = turn(outline.outer);
    for (const Line& hole : outline.holes) {
        fine.holes.push_back(turn(hole));
    }
    fill(fine, kEverywhere, [&](int column, int row) { layer.add(column / kFine, row / kFine, 1.0f / (kFine * kFine)); });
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

std::vector<std::array<int, 2>> regions_in(const std::array<Degrees, 2>& window, const std::optional<std::array<int, 4>>& only) {
    const auto& [low, high] = window;
    Box box;
    for (const Degrees corner : {low, high, Degrees{low.lat, high.lon}, Degrees{high.lat, low.lon}}) {
        box.take(Projection::to_blocks(corner));
    }
    const auto floor = [](double v) { return static_cast<int>(std::floor(v / region_size)); };
    std::vector<std::array<int, 2>> regions;
    for (int z = floor(box.z0); z <= floor(box.z1); ++z) {
        for (int x = floor(box.x0); x <= floor(box.x1); ++x) {
            if (only && (x < (*only)[0] || z < (*only)[1] || x > (*only)[2] || z > (*only)[3])) {
                continue;
            }
            const Box tile = tile_box(x, z);
            const bool whole = std::ranges::all_of(std::array<Metres, 4>{{{tile.x0, tile.z0}, {tile.x1, tile.z0}, {tile.x0, tile.z1}, {tile.x1, tile.z1}}}, [&](Metres corner) {
                const Degrees at = Projection::to_degrees(corner);
                return at.lat >= low.lat && at.lat <= high.lat && at.lon >= low.lon && at.lon <= high.lon;
            });
            if (whole) {
                regions.push_back({x, z});
            }
        }
    }
    // Neighbours need the same pieces of land, so squares of about a piece's size are done one after another.
    constexpr int kSquare = 12;
    const auto square = [](int v) { return v >= 0 ? v / kSquare : -((-v + kSquare - 1) / kSquare); };
    std::ranges::stable_sort(regions, {}, [&](const std::array<int, 2>& r) { return std::array{square(r[1]), square(r[0])}; });
    return regions;
}

TileMaker::TileMaker(MapData map, const std::filesystem::path& heights, std::array<int, 4> regions)
    : map_(std::move(map)), regions_(regions), cells_(regions[0] - 1, regions[1] - 1, regions[2] + 1, regions[3] + 1) {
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
    for (std::uint32_t i = 0; i < map_.rules.size(); ++i) {
        rules_.add(box_of({map_.rule_places[i]}), i);
    }
    for (std::uint32_t i = 0; i < map_.coasts.size(); ++i) {
        for (std::size_t k = 1; k < map_.coasts[i].size(); ++k) {
            coasts_.add(box_of({map_.coasts[i][k - 1], map_.coasts[i][k]}), i);
        }
    }
    ways_.finish(), buildings_.finish(), areas_.finish(), spots_.finish(), rules_.finish(), coasts_.finish();
    find_sea();
    land_ = std::make_unique<Land>(heights, hints());
    find_levels();
}

// A region without coast is all sea or all land. One beside a coast sees which from the nearest piece of it; the others are
// like their neighbours.
void TileMaker::find_sea() {
    const int x0 = regions_[0] - 1, z0 = regions_[1] - 1, wide = regions_[2] - regions_[0] + 3, high = regions_[3] - regions_[1] + 3;
    const auto index = [&](int x, int z) { return static_cast<std::size_t>(z - z0) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(x - x0); };
    all_sea_.assign(static_cast<std::size_t>(wide) * static_cast<std::size_t>(high), 0);
    if (map_.coasts.empty()) {
        return;
    }
    std::vector<std::int8_t> known(all_sea_.size(), -1);  // -1 unknown, 2 has a coast
    const auto box_at = [&](int x, int z) { return Box{x * 512.0, z * 512.0, x * 512.0 + 512, z * 512.0 + 512}.wider(kSeaMargin); };
    for (int z = z0; z < z0 + high; ++z) {
        for (int x = x0; x < x0 + wide; ++x) {
            const Box box = box_at(x, z);
            for (const std::uint32_t i : coasts_.near(box)) {
                if (line_meets(map_.coasts[i], box)) {
                    known[index(x, z)] = 2;
                }
            }
        }
    }
    const auto is_sea = [&](Metres p) {
        double best = std::numeric_limits<double>::infinity();
        bool sea = false;
        for (const Line& coast : map_.coasts) {
            for (std::size_t k = 1; k < coast.size(); ++k) {
                const Metres a = coast[k - 1], b = coast[k];
                const double apart = distance_to_segment(p, a, b);
                const double side = (b.x - a.x) * (p.z - a.z) - (b.z - a.z) * (p.x - a.x);
                if (apart < best - 1e-6) {
                    best = apart, sea = side > 0;
                } else if (apart < best + 1e-6 && k > 1) {
                    // Nearest is the corner between two pieces: at an outward corner either side will do, at an inward one both must.
                    const Metres o = coast[k - 2];
                    const bool right_turn = (a.x - o.x) * (b.z - a.z) - (a.z - o.z) * (b.x - a.x) > 0;
                    sea = right_turn ? sea && side > 0 : sea || side > 0;
                }
            }
        }
        return sea;
    };
    for (int z = z0; z < z0 + high; ++z) {
        for (int x = x0; x < x0 + wide; ++x) {
            if (known[index(x, z)] != -1) {
                continue;
            }
            const std::int8_t sea = is_sea({x * 512.0 + 256, z * 512.0 + 256}) ? 1 : 0;
            std::deque<std::array<int, 2>> open{{x, z}};
            known[index(x, z)] = sea;
            while (!open.empty()) {
                const auto [cx, cz] = open.front();
                open.pop_front();
                for (const auto [nx, nz] : {std::array{cx - 1, cz}, std::array{cx + 1, cz}, std::array{cx, cz - 1}, std::array{cx, cz + 1}}) {
                    if (nx >= x0 && nz >= z0 && nx < x0 + wide && nz < z0 + high && known[index(nx, nz)] == -1) {
                        known[index(nx, nz)] = sea;
                        open.push_back({nx, nz});
                    }
                }
            }
        }
    }
    for (std::size_t i = 0; i < known.size(); ++i) {
        all_sea_[i] = known[i] == 1;
        if (known[i] == 2) {  // only islands within: the sea is all round them, or it is a basin and all is land
            const int x = x0 + static_cast<int>(i % static_cast<std::size_t>(wide)), z = z0 + static_cast<int>(i / static_cast<std::size_t>(wide));
            const Box box = box_at(x, z);
            all_sea_[i] = is_sea({box.x0, box.z0});
        }
    }
}

std::vector<Outline> TileMaker::sea(int region_x, int region_z, double margin) const {
    const Box box = Box{region_x * 512.0, region_z * 512.0, region_x * 512.0 + 512, region_z * 512.0 + 512}.wider(margin);
    std::vector<Line> near;
    for (const std::uint32_t i : coasts_.near(box)) {
        near.push_back(map_.coasts[i]);
    }
    int broken = 0;
    const std::size_t index = static_cast<std::size_t>(region_z - regions_[1] + 1) * static_cast<std::size_t>(regions_[2] - regions_[0] + 3) + static_cast<std::size_t>(region_x - regions_[0] + 1);
    return sea_in(near, box, all_sea_.at(index) != 0, broken);
}

LandHints TileMaker::hints() const {
    LandHints hints;
    constexpr double kCell = 30.9 * 24.4;  // square metres
    for (const Building& b : map_.buildings) {
        const auto places = samples(b.outline, static_cast<int>(std::clamp(area_of(b.outline) / 100, 1.0, 200.0)));
        const double volume = area_of(b.outline) * static_cast<double>(b.height - b.from) / static_cast<double>(places.size());
        for (const Metres p : places) {
            const Cell cell = cells_.at(p);
            hints.roofs.add(static_cast<int>(std::floor(cell.column + 0.5)), static_cast<int>(std::floor(cell.row + 0.5)), static_cast<float>(volume / kCell));
        }
    }
    for (const Area& area : map_.areas) {
        if (area.kind == AreaKind::forest) {
            cover(hints.trees, area.outline, cells_);
        } else if (area.kind == AreaKind::river) {
            const Line& edge = area.outline.outer;
            cover(hints.river, area.outline, cells_);
            const double all = length_of(edge);
            for (double at = 0; at < all; at += 10) {  // a brook is far narrower than a cell
                const Cell cell = cells_.at(along(edge, at));
                hints.river.add(static_cast<int>(std::lround(cell.column)), static_cast<int>(std::lround(cell.row)), 0.2f);
            }
        }
    }
    for (int z = regions_[1] - 1; z <= regions_[3] + 1; ++z) {
        for (int x = regions_[0] - 1; x <= regions_[2] + 1; ++x) {
            cover(hints.mapped, box_outline({x * 512.0, z * 512.0, x * 512.0 + 512, z * 512.0 + 512}), cells_);
            for (const Outline& sea_here : sea(x, z, 0)) {
                cover(hints.sea, sea_here, cells_);
            }
        }
    }
    hints.feet = map_.feet;
    return hints;
}

void TileMaker::find_levels() {
    std::vector<Area*> water;
    const Box box = tile_box(regions_[0], regions_[1]), last = tile_box(regions_[2], regions_[3]);
    const Box all{box.x0, box.z0, last.x1, last.z1};
    for (Area& area : map_.areas) {
        if (is_water(area.kind) && box_of(area.outline.outer).meets(all)) {
            water.push_back(&area);
        }
    }
    in_parallel(water.size(), static_cast<int>(std::max(1U, std::thread::hardware_concurrency() / 2)), [&](std::size_t i) {
        Area& area = *water[i];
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
        const bool harbour = area.kind == AreaKind::lake && (lowest <= Land::kShore + 0.25f || (dock && is_tidal(area.outline)));
        area.level = harbour ? 0 : lowest;
    });
}

Tile TileMaker::make(int region_x, int region_z) const {
    Tile tile;
    tile.region_x = region_x, tile.region_z = region_z;
    const Box box = tile_box(region_x, region_z);
    tile.land = land_->sheet(Land::ground, cells_, region_x, region_z);
    const auto at = [](int column, int row) { return static_cast<std::size_t>(row) * kTileSide + static_cast<std::size_t>(column); };
    const auto lay = [&](const Outline& outline, auto&& height) {
        Outline here = outline;
        const auto shift = [&](Line& ring) {
            for (Metres& p : ring) {
                p.x -= box.x0, p.z -= box.z0;
            }
        };
        shift(here.outer);
        std::ranges::for_each(here.holes, shift);
        fill(here, {0, 0, kTileSide, kTileSide}, [&](int column, int row) { tile.land[at(column, row)] = height(at(column, row)); });
    };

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
        Ranked ranked{layer_of(area.kind), sizes_[i], area};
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
            lay(area.outline, [&](std::size_t i) { return river[i]; });
        } else if (is_water(area.kind) && area.kind != AreaKind::sea) {
            const float depth = area.kind == AreaKind::river ? kTidalDepth : area.kind == AreaKind::lake ? kLakeDepth : kPoolDepth;
            lay(area.outline, [&](std::size_t) { return area.level - depth; });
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
    const auto regions = regions_in(map.window, options.regions);
    if (regions.empty()) {
        throw std::runtime_error("the map covers none of these regions");
    }
    std::array<int, 4> all{regions[0][0], regions[0][1], regions[0][0], regions[0][1]};
    for (const auto& [x, z] : regions) {
        all = {std::min(all[0], x), std::min(all[1], z), std::max(all[2], x), std::max(all[3], z)};
    }
    map.count["ways"] = static_cast<long>(map.ways.size());
    map.count["buildings"] = static_cast<long>(map.buildings.size());
    map.count["areas"] = static_cast<long>(map.areas.size());
    map.count["spots"] = static_cast<long>(map.spots.size());
    map.count["turn rules"] = static_cast<long>(map.rules.size());
    map.count["tiles"] = static_cast<long>(regions.size());
    const TileMaker maker(std::move(map), options.heights, all);
    say("land prepared");
    in_parallel(regions.size(), options.threads, [&](std::size_t i) { save_tile(options.tiles, maker.make(regions[i][0], regions[i][1])); });
    say(std::to_string(regions.size()) + " tiles written");
    const auto [middle, spread] = maker.land().error_at_feet();
    std::println(log, "SRTM without roofs against the city's measured ground, before it is corrected: {:+.2f} m, spread {:.2f} m", middle, spread);
    MapData report;
    report.count = maker.map().count, report.problems = maker.map().problems, report.window = maker.map().window;
    return report;
}

}  // namespace real
