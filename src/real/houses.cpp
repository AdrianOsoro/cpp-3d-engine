#include "real/houses.hpp"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cmath>
#include <exception>
#include <memory>
#include <mutex>
#include <numbers>
#include <set>
#include <stdexcept>
#include <thread>

#include "real/import.hpp"
#include "real/shapes.hpp"

namespace real {
namespace {

constexpr double kSmallest = 20, kLargest = 60'000;  // square metres
constexpr double kShed = 60;                          // smaller than this: a shed, a garage
constexpr double kApart = 1;                         // metres to any building of the map
constexpr double kReach = 60;                        // a house may stand out of its region so far; the tile knows 64

void share_out(std::size_t count, int threads, const std::function<void(std::size_t)>& work) {
    std::atomic<std::size_t> next = 0;
    std::exception_ptr failure;
    std::mutex lock;
    {
        std::vector<std::jthread> crew;
        for (int t = 0; t < std::max(1, threads); ++t) {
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

bool is_water(AreaKind kind) { return kind == AreaKind::sea || kind == AreaKind::lake || kind == AreaKind::river || kind == AreaKind::swimming_pool; }

double cross(Metres o, Metres a, Metres b) { return (a.x - o.x) * (b.z - o.z) - (a.z - o.z) * (b.x - o.x); }
bool segments_cross(Metres a, Metres b, Metres c, Metres d) {
    return (cross(a, b, c) > 0) != (cross(a, b, d) > 0) && (cross(c, d, a) > 0) != (cross(c, d, b) > 0);
}
// Whether a line, closed or not, comes nearer to a ring than `reach`, or lies in it.
bool comes_near(const Line& ring, const Line& line, bool closed, double reach) {
    if (line.empty() || inside(ring, line.front()) || (closed && inside(line, ring.front()))) {
        return !line.empty();
    }
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const Metres a = ring[i], b = ring[(i + 1) % ring.size()];
        for (std::size_t k = closed ? 0 : 1; k < line.size(); ++k) {
            const Metres c = line[k == 0 ? line.size() - 1 : k - 1], d = line[k];
            if (std::max(a.x, b.x) + reach < std::min(c.x, d.x) || std::max(c.x, d.x) + reach < std::min(a.x, b.x) || std::max(a.z, b.z) + reach < std::min(c.z, d.z) || std::max(c.z, d.z) + reach < std::min(a.z, b.z)) {
                continue;
            }
            if (segments_cross(a, b, c, d) || distance_to_segment(a, c, d) < reach || distance_to_segment(b, c, d) < reach || distance_to_segment(c, a, b) < reach || distance_to_segment(d, a, b) < reach) {
                return true;
            }
        }
    }
    return false;
}

Metres turned(Metres p, double angle) { return {p.x * std::cos(angle) - p.z * std::sin(angle), p.x * std::sin(angle) + p.z * std::cos(angle)}; }

// The next number in the text; false at anything that is not one.
bool number(std::string_view& text, double& out) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '[' || text.front() == ',')) {
        text.remove_prefix(1);
    }
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
    if (error != std::errc{} || !std::isfinite(out)) {
        return false;
    }
    text.remove_prefix(static_cast<std::size_t>(end - text.data()));
    return true;
}
double property(std::string_view line, std::string_view key, double otherwise) {
    const auto at = line.find(key);
    if (at == line.npos) {
        return otherwise;
    }
    std::string_view rest = line.substr(at + key.size());
    double value = otherwise;
    return number(rest, value) ? value : otherwise;
}

Metres middle_of(const Line& house) {
    const Metres c = centre_of(house);
    return {std::floor(c.x), std::floor(c.z)};
}
std::array<int, 2> home_of(const Line& house) {
    const Metres c = middle_of(house);
    return {static_cast<int>(std::floor(c.x / region_size)), static_cast<int>(std::floor(c.z / region_size))};
}

}  // namespace

bool read_footprint(std::string_view line, Footprint& out) {
    if (line.find("\"Polygon\"") == line.npos) {
        return false;
    }
    if (const double sure = property(line, "\"confidence\":", -1); sure >= 0 && sure < 0.5) {  // -1 and null: not known
        return false;
    }
    constexpr std::string_view kKey = "\"coordinates\":";
    const auto at = line.find(kKey);
    if (at == line.npos) {
        return false;
    }
    std::string_view rest = line.substr(at + kKey.size());
    const auto end = rest.find("]]");  // of the first ring
    if (end == rest.npos || rest.size() < 3 || rest.find("[[[") == rest.npos) {
        return false;
    }
    rest = rest.substr(0, end);
    out.outline.clear();
    double lon = 0, lat = 0;
    while (!rest.empty()) {
        if (!number(rest, lon) || !number(rest, lat) || std::abs(lat) > 90 || std::abs(lon) > 180) {
            return false;
        }
        out.outline.push_back(Projection::to_blocks({lat, lon}));
        const auto next = rest.find('[');
        rest = next == rest.npos ? std::string_view{} : rest.substr(next);
        if (out.outline.size() > 2000) {
            return false;
        }
    }
    if (out.outline.size() > 1 && distance(out.outline.front(), out.outline.back()) < 0.02) {
        out.outline.pop_back();
    }
    const double height = property(line, "\"height\":", 0);
    out.height = height >= 2.2 && height < 150 ? static_cast<float>(height) : 0;
    return out.outline.size() >= 3;
}

Line squared(const Line& outline) {
    // The direction of the walls: each votes with its length, and a quarter turn makes no difference.
    double sine = 0, cosine = 0;
    for (std::size_t i = 0; i < outline.size(); ++i) {
        const Metres a = outline[i], b = outline[(i + 1) % outline.size()];
        const double angle = 4 * std::atan2(b.z - a.z, b.x - a.x), length = distance(a, b);
        sine += std::sin(angle) * length, cosine += std::cos(angle) * length;
    }
    const double angle = std::atan2(sine, cosine) / 4;
    const Metres origin = outline.front();
    Line straight;
    for (const Metres p : outline) {
        straight.push_back(turned({p.x - origin.x, p.z - origin.z}, -angle));
    }
    const double area = std::abs(signed_area(straight));
    const Box box = box_of(straight);
    const double wide = box.x1 - box.x0, high = box.z1 - box.z0;
    if (area < 1 || wide < 1 || high < 1) {
        return {};
    }
    const auto back = [&](const Line& ring) {
        Line out;
        for (const Metres p : ring) {
            const Metres q = turned(p, angle);
            out.push_back({std::round((q.x + origin.x) * 100) / 100, std::round((q.z + origin.z) * 100) / 100});
        }
        return out;
    };
    const double filled = area / (wide * high);
    const auto rectangle = [&] {  // as large as the outline, round the same middle
        const double by = std::sqrt(filled), x = (box.x0 + box.x1) / 2, z = (box.z0 + box.z1) / 2, dx = wide / 2 * by, dz = high / 2 * by;
        return back({{x - dx, z - dz}, {x + dx, z - dz}, {x + dx, z + dz}, {x - dx, z + dz}});
    };
    if (filled > 0.85) {
        return rectangle();
    }
    // Every wall lies along or across; neighbours of the same sort become one, at the mean of their places.
    struct Wall {
        bool along;
        double at = 0, length = 0;
    };
    std::vector<Wall> walls;
    for (std::size_t i = 0; i < straight.size(); ++i) {
        const Metres a = straight[i], b = straight[(i + 1) % straight.size()];
        const double length = distance(a, b);
        if (length < 1) {
            continue;  // a bevelled corner
        }
        const bool along = std::abs(b.x - a.x) > std::abs(b.z - a.z);
        const double at = along ? (a.z + b.z) / 2 : (a.x + b.x) / 2;
        if (!walls.empty() && walls.back().along == along) {
            Wall& last = walls.back();
            last.at = (last.at * last.length + at * length) / (last.length + length), last.length += length;
        } else {
            walls.push_back({along, at, length});
        }
    }
    if (walls.size() > 1 && walls.front().along == walls.back().along) {
        Wall& first = walls.front();
        const Wall last = walls.back();
        first.at = (first.at * first.length + last.at * last.length) / (first.length + last.length), first.length += last.length;
        walls.pop_back();
    }
    if (walls.size() >= 4 && walls.size() % 2 == 0) {
        Line ring;
        for (std::size_t i = 0; i < walls.size(); ++i) {
            const Wall &a = walls[i], &b = walls[(i + 1) % walls.size()];
            ring.push_back(a.along ? Metres{b.at, a.at} : Metres{a.at, b.at});
        }
        bool simple = std::abs(std::abs(signed_area(ring)) / area - 1) < 0.15;
        for (std::size_t i = 0; simple && i < ring.size(); ++i) {
            for (std::size_t k = i + 2; simple && k < ring.size(); ++k) {
                simple = (i == 0 && k + 1 == ring.size()) || !segments_cross(ring[i], ring[(i + 1) % ring.size()], ring[k], ring[(k + 1) % ring.size()]);
            }
        }
        if (simple) {
            return back(ring);
        }
    }
    return filled > 0.6 ? rectangle() : Line{};
}

std::string why_not(const Tile& tile, const Line& house) {
    const Box box = box_of(house);
    const Box region{tile.region_x * 512.0, tile.region_z * 512.0, tile.region_x * 512.0 + 512, tile.region_z * 512.0 + 512}, reach = region.wider(kReach);
    if (box.x0 < reach.x0 || box.z0 < reach.z0 || box.x1 > reach.x1 || box.z1 > reach.z1) {
        return "reaches too far into the next region";
    }
    for (const Building& b : tile.buildings) {
        if (box_of(b.outline.outer).wider(kApart).meets(box) && comes_near(house, b.outline.outer, true, kApart)) {
            return "a building of the map is there";
        }
        if (b.id >= kFromCity && b.id < kFromPicture && distance(centre_of(b.outline.outer), centre_of(house)) < 80) {
            return "the city's survey knows every building there";
        }
    }
    for (const Way& way : tile.ways) {
        if (way.tunnel || way.points.size() < 2) {
            continue;
        }
        const bool rail = way.kind == WayKind::train || way.kind == WayKind::tram;
        const double half = rail ? 2.5 : way.kind == WayKind::disused_rail ? 0 : static_cast<double>(way.width) / 2 + (way.kind <= WayKind::residential ? 1 : 0);
        if (half > 0 && box_of(way.points).wider(half).meets(box) && comes_near(house, way.points, false, half)) {
            return rail ? "a railway is there" : "a road or path is there";
        }
    }
    Outline outline;
    outline.outer = house;
    const auto places = samples(outline, 40);
    for (const Area& a : tile.areas) {
        double most = 2;  // of the house's ground that may lie in such an area
        switch (a.kind) {
            case AreaKind::sea: case AreaKind::lake: case AreaKind::river: case AreaKind::swimming_pool: case AreaKind::pitch: case AreaKind::playground: case AreaKind::quarry: case AreaKind::railway_land:
                most = 0;
                break;
            case AreaKind::park: case AreaKind::garden: case AreaKind::golf: case AreaKind::cemetery: case AreaKind::wetland: case AreaKind::beach: case AreaKind::plaza: case AreaKind::sand: case AreaKind::parking:
                most = 0.1;  // the two sources lie a metre or two apart
                break;
            case AreaKind::scrub: case AreaKind::heath: case AreaKind::grass:
                most = a.name.empty() ? 2 : 0.1;  // a named one is a reserve
                break;
            default: break;
        }
        if (most > 1 || !box_of(a.outline.outer).meets(box)) {
            continue;
        }
        const auto in = static_cast<double>(std::ranges::count_if(places, [&](Metres p) { return inside(a.outline, p); }));
        if (in > most * static_cast<double>(places.size())) {
            return is_water(a.kind) ? "water is there" : "a park, a pitch or the like is there";
        }
    }
    return {};
}

std::string sort_by_ground(const Tile& tile, const Line& house) {
    const Box box = box_of(house);
    Outline outline;
    outline.outer = house;
    const auto places = samples(outline, 40);
    std::string sort = "yes";
    double smallest = 0;  // a school in an industrial quarter is a school
    for (const Area& a : tile.areas) {
        const char* its = a.kind == AreaKind::school ? "school" : a.kind == AreaKind::hospital ? "hospital" : a.kind == AreaKind::industrial ? "industrial" : a.kind == AreaKind::commercial ? "commercial" : nullptr;
        if (!its || !box_of(a.outline.outer).meets(box) || 2 * std::ranges::count_if(places, [&](Metres p) { return inside(a.outline, p); }) <= std::ssize(places)) {
            continue;
        }
        if (const double size = area_of(a.outline); sort == "yes" || size < smallest) {
            sort = its, smallest = size;
        }
    }
    return sort != "yes" && std::abs(signed_area(house)) < kShed ? "shed" : sort;
}

std::map<std::string, long> add_houses(const std::filesystem::path& footprints, const std::filesystem::path& tiles, const std::filesystem::path& to, const std::vector<std::array<int, 2>>& regions, int threads) {
    std::map<std::string, long> count;
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(footprints)) {
        if (entry.path().string().ends_with(".geojsonl.gz")) {
            files.push_back(entry.path());
        }
    }
    std::ranges::sort(files);
    if (files.empty()) {
        throw std::runtime_error("no *.geojsonl.gz in " + footprints.string());
    }
    const std::set<std::array<int, 2>> wanted(regions.begin(), regions.end());
    // Houses near the edge of what is made are read too, or a neighbour made later would come to another choice.
    const auto near_wanted = [&](std::array<int, 2> r) {
        for (int dz = -2; dz <= 2; ++dz) {
            for (int dx = -2; dx <= 2; ++dx) {
                if (wanted.contains({r[0] + dx, r[1] + dz})) {
                    return true;
                }
            }
        }
        return false;
    };
    std::mutex lock;
    std::vector<std::map<std::array<int, 2>, std::vector<Footprint>>> by_file(files.size());  // joined in the order of the files
    share_out(files.size(), threads, [&](std::size_t f) {
        const std::unique_ptr<gzFile_s, int (*)(gzFile)> file(gzopen(files[f].c_str(), "rb"), gzclose);
        if (!file) {
            throw std::runtime_error("cannot read " + files[f].string());
        }
        gzbuffer(file.get(), 1 << 17);
        std::vector<char> line(1 << 18);
        std::map<std::string, long> mine;
        std::map<std::array<int, 2>, std::vector<Footprint>> found;
        Footprint one;
        while (gzgets(file.get(), line.data(), static_cast<int>(line.size()))) {
            ++mine["outlines read"];
            if (!read_footprint(line.data(), one)) {
                ++mine["left out: damaged, unsure or not one ring"];
                continue;
            }
            if (!near_wanted(home_of(one.outline))) {
                ++mine["left out: outside"];
                continue;
            }
            one.outline = squared(one.outline);
            const double area = one.outline.empty() ? 0 : std::abs(signed_area(one.outline));
            if (area < kSmallest || area > kLargest) {
                ++mine[one.outline.empty() ? "left out: no sensible shape" : area < kSmallest ? "left out: under 20 square metres" : "left out: too large"];
                continue;
            }
            found[home_of(one.outline)].push_back(one);
        }
        int error = 0;
        const char* what = gzerror(file.get(), &error);
        if (error != Z_OK && error != Z_STREAM_END) {
            throw std::runtime_error(files[f].string() + ": " + what);
        }
        const std::lock_guard guard(lock);
        for (auto& [reason, n] : mine) {
            count[reason] += n;
        }
        by_file[f] = std::move(found);
    });
    std::map<std::array<int, 2>, std::vector<Footprint>> by_home;
    for (auto& found : by_file) {
        for (auto& [home, list] : found) {
            auto& all = by_home[home];
            all.insert(all.end(), std::make_move_iterator(list.begin()), std::make_move_iterator(list.end()));
        }
        found.clear();
    }

    // Each house is judged by the tile of the region that its middle lies in, so all tiles come to one answer.
    std::vector<std::pair<std::array<int, 2>, std::vector<Footprint>>> homes(std::make_move_iterator(by_home.begin()), std::make_move_iterator(by_home.end()));
    by_home.clear();
    share_out(homes.size(), threads, [&](std::size_t h) {
        auto& [home, list] = homes[h];
        std::map<std::string, long> mine;
        if (!has_tile(tiles, home[0], home[1])) {
            mine["left out: outside"] += static_cast<long>(list.size());
            list.clear();
        } else {
            const Tile tile = load_tile(tiles, home[0], home[1]);
            std::erase_if(list, [&](const Footprint& house) {
                const auto why = why_not(tile, house.outline);
                if (!why.empty()) {
                    ++mine["left out: " + why];
                }
                return !why.empty();
            });
            for (Footprint& house : list) {
                house.sort = sort_by_ground(tile, house.outline);
                if (house.sort != "yes") {
                    ++mine["on the ground of a school, a hospital, industry or shops"];
                }
            }
        }
        const std::lock_guard guard(lock);
        for (auto& [reason, n] : mine) {
            count[reason] += n;
        }
    });

    // Where two of them overlap the larger one stays.
    std::vector<Building> houses;
    for (auto& [home, list] : homes) {
        for (Footprint& f : list) {
            Building b;
            const Metres c = middle_of(f.outline);
            b.id = kFromPicture + ((static_cast<std::int64_t>(c.x) + (1 << 20)) << 21) + static_cast<std::int64_t>(c.z) + (1 << 20);
            b.outline.outer = std::move(f.outline);
            b.height = f.height, b.sort = std::move(f.sort);
            houses.push_back(std::move(b));
        }
        list = {};
    }
    std::vector<double> sizes;
    std::vector<std::uint32_t> order;
    Finder finder;
    for (std::uint32_t i = 0; i < houses.size(); ++i) {
        sizes.push_back(area_of(houses[i].outline)), order.push_back(i);
        finder.add(box_of(houses[i].outline.outer), i);
    }
    finder.finish();
    std::ranges::sort(order, [&](std::uint32_t a, std::uint32_t b) { return sizes[a] != sizes[b] ? sizes[a] > sizes[b] : houses[a].id < houses[b].id; });
    std::vector<bool> stands(houses.size());
    std::set<std::int64_t> numbers;  // one that stands in the corner of another can have its middle in the same square metre
    for (const std::uint32_t i : order) {
        const Line& mine = houses[i].outline.outer;
        const Box box = box_of(mine).wider(0.3);
        stands[i] = std::ranges::none_of(finder.near(box), [&](std::uint32_t k) { return stands[k] && box.meets(box_of(houses[k].outline.outer)) && comes_near(mine, houses[k].outline.outer, true, 0.3); });
        stands[i] = stands[i] && numbers.insert(houses[i].id).second;
        if (!stands[i]) {
            ++count["left out: a larger one of them is there"];
        }
    }
    for (std::uint32_t i = 0; i < houses.size(); ++i) {
        // The same guess as for a building of the map that has no height.
        const osm::Tag tag{"building", sizes[i] < 450 ? "yes" : houses[i].sort};
        const auto usual = building_from(Tags(std::span(&tag, 1)), sizes[i]);
        // A measured height counts only where it is a likely one for so large a house.
        houses[i].height_measured = houses[i].height > 0 && houses[i].height <= (sizes[i] < 60 ? 5.0f : sizes[i] < 450 ? 11.0f : 25.0f);
        houses[i].height = houses[i].height_measured ? std::round(houses[i].height * 10) / 10 : usual->height;
    }
    std::atomic<long> files_made = 0, with_height = 0;
    share_out(regions.size(), threads, [&](std::size_t r) {
        TileHouses out;
        out.region_x = regions[r][0], out.region_z = regions[r][1];
        const Box box = tile_box(out.region_x, out.region_z);
        for (const std::uint32_t i : finder.near(box)) {
            if (stands[i] && outline_meets(houses[i].outline, box)) {
                out.houses.push_back(houses[i]);
                const auto home = home_of(houses[i].outline.outer);
                with_height += houses[i].height_measured && home[0] == out.region_x && home[1] == out.region_z;
            }
        }
        std::ranges::sort(out.houses, {}, &Building::id);
        files_made += !out.houses.empty();
        save_houses(to, out);
    });
    count["houses added"] = std::ranges::count(stands, true);
    count["files of houses"] = files_made;
    count["of the houses with a measured height"] = with_height;
    return count;
}

}  // namespace real
