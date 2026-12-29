// The importer: small maps made by hand, one for each rule, and then the real one where data/ is there.
#include <zlib.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <format>
#include <fstream>
#include <functional>
#include <map>
#include <numbers>
#include <print>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "check.hpp"
#include "real/bytes.hpp"
#include "real/houses.hpp"
#include "real/import.hpp"

using namespace real;

namespace {

const std::filesystem::path kFolder = std::filesystem::temp_directory_path() / ("import_test_" + std::to_string(std::hash<std::string>{}(PROJECT_DIR)));

// ---- a map file by hand ----

using Pairs = std::vector<std::pair<std::string, std::string>>;

struct MapWriter {
    struct Thing {
        std::int64_t id;
        Pairs tags;
        Metres at{};
        std::vector<std::int64_t> refs;
        std::vector<std::tuple<std::int64_t, int, std::string>> members;
    };
    std::vector<Thing> nodes, ways, relations;
    std::int64_t next = 1;

    std::int64_t node(Metres at, Pairs tags = {}) {
        nodes.push_back({next, std::move(tags), at, {}, {}});
        return next++;
    }
    // A closed way when the first point is given again at the end.
    std::int64_t way(const Line& line, Pairs tags) {
        std::vector<std::int64_t> refs;
        for (const Metres p : line) {
            const auto same = std::ranges::find_if(nodes, [&](const Thing& n) { return n.at.x == p.x && n.at.z == p.z; });
            refs.push_back(same != nodes.end() ? same->id : node(p));
        }
        ways.push_back({next, std::move(tags), {}, std::move(refs), {}});
        return next++;
    }
    std::int64_t relation(std::vector<std::tuple<std::int64_t, int, std::string>> members, Pairs tags) {
        relations.push_back({next, std::move(tags), {}, {}, std::move(members)});
        return next++;
    }

    static void field(ByteWriter& out, unsigned number, const ByteWriter& content) {
        out.count(number << 3 | 2);
        out.text({reinterpret_cast<const char*>(content.bytes().data()), content.bytes().size()});
    }
    static void number(ByteWriter& out, unsigned field, std::uint64_t value) {
        out.count(field << 3);
        out.count(value);
    }
    static void blob(std::ofstream& file, const std::string& sort, const ByteWriter& raw, bool packed) {
        ByteWriter body;
        if (packed) {
            std::vector<std::uint8_t> small(compressBound(raw.bytes().size()));
            uLongf size = small.size();
            CHECK(compress(small.data(), &size, raw.bytes().data(), raw.bytes().size()) == Z_OK);
            number(body, 2, raw.bytes().size());
            body.count(3 << 3 | 2);
            body.text({reinterpret_cast<const char*>(small.data()), size});
        } else {
            field(body, 1, raw);
        }
        ByteWriter header;
        header.count(1 << 3 | 2);
        header.text(sort);
        number(header, 3, body.bytes().size());
        const auto n = static_cast<std::uint32_t>(header.bytes().size());
        for (int shift = 24; shift >= 0; shift -= 8) {
            file.put(static_cast<char>(n >> shift));
        }
        for (const ByteWriter* part : {&header, &body}) {
            file.write(reinterpret_cast<const char*>(part->bytes().data()), static_cast<std::streamsize>(part->bytes().size()));
        }
    }

    void write(const std::filesystem::path& path) const {
        std::ofstream file(path, std::ios::binary);
        ByteWriter box, head;
        const auto nano = [](double degrees) { return fold_sign(std::llround(degrees * 1e9)); };
        number(box, 1, nano(144.9)), number(box, 2, nano(145.05)), number(box, 3, nano(-37.75)), number(box, 4, nano(-37.9));
        field(head, 1, box);
        head.count(4 << 3 | 2);
        head.text("DenseNodes");
        blob(file, "OSMHeader", head, true);
        for (int kind = 0; kind < 3; ++kind) {
            std::vector<std::string> texts{""};
            const auto text = [&](const std::string& s) {
                const auto found = std::ranges::find(texts, s);
                if (found == texts.end()) {
                    texts.push_back(s);
                    return static_cast<std::uint64_t>(texts.size() - 1);
                }
                return static_cast<std::uint64_t>(found - texts.begin());
            };
            ByteWriter group;
            if (kind == 0) {
                ByteWriter ids, lats, lons, pairs, dense;
                std::int64_t id = 0, lat = 0, lon = 0;
                for (const Thing& n : nodes) {
                    const Degrees at = Projection::to_degrees(n.at);
                    const std::int64_t y = std::llround(at.lat * 1e7), x = std::llround(at.lon * 1e7);
                    ids.whole(n.id - id), lats.whole(y - lat), lons.whole(x - lon);
                    id = n.id, lat = y, lon = x;
                    for (const auto& [k, v] : n.tags) {
                        pairs.count(text(k)), pairs.count(text(v));
                    }
                    pairs.count(0);
                }
                field(dense, 1, ids), field(dense, 8, lats), field(dense, 9, lons), field(dense, 10, pairs);
                field(group, 2, dense);
            }
            for (const Thing& t : kind == 1 ? ways : kind == 2 ? relations : std::vector<Thing>{}) {
                ByteWriter keys, values, refs, roles, ids, kinds, thing;
                for (const auto& [k, v] : t.tags) {
                    keys.count(text(k)), values.count(text(v));
                }
                std::int64_t last = 0;
                for (const std::int64_t r : t.refs) {
                    refs.whole(r - last), last = r;
                }
                last = 0;
                for (const auto& [id, sort, role] : t.members) {
                    ids.whole(id - last), last = id;
                    kinds.count(static_cast<std::uint64_t>(sort)), roles.count(text(role));
                }
                number(thing, 1, static_cast<std::uint64_t>(t.id));
                field(thing, 2, keys), field(thing, 3, values);
                if (kind == 1) {
                    field(thing, 8, refs);
                } else {
                    field(thing, 8, roles), field(thing, 9, ids), field(thing, 10, kinds);
                }
                field(group, kind == 1 ? 3 : 4, thing);
            }
            ByteWriter table, block;
            for (const std::string& s : texts) {
                table.count(1 << 3 | 2);
                table.text(s);
            }
            field(block, 1, table), field(block, 2, group);
            blob(file, "OSMData", block, kind != 1);  // one block unpacked: the format allows both
        }
    }
};

Line square(double x, double z, double side) { return {{x, z}, {x + side, z}, {x + side, z + side}, {x, z + side}, {x, z}}; }

MapData read_back(const MapWriter& writer, bool tidied = true) {
    const auto path = kFolder / "map.osm.pbf";
    writer.write(path);
    ImportOptions options;
    options.osm = path;
    MapData map = read_map(options);
    if (tidied) {
        tidy(map);
    }
    return map;
}
bool near(double a, double b, double by) { return std::abs(a - b) <= by; }

// ---- one rule at a time ----

void there_and_back() {
    for (double lat = -39.2; lat < -33.9; lat += 0.35) {
        for (double lon = 140.9; lon < 150.1; lon += 0.45) {
            const Metres p = Projection::to_blocks({lat, lon}), q = Projection::to_blocks(Projection::to_degrees(p));
            CHECK(distance(p, q) < 0.01);
            const Degrees d = Projection::to_degrees(p);
            CHECK(near(d.lat, lat, 1e-7) && near(d.lon, lon, 1e-7));
        }
    }
    const CellMap cells(-20, -20, 20, 20);
    for (double x = -9000; x < 9000; x += 777) {
        const Cell quick = cells.at({x, x / 3}), exact = to_cell(Projection::to_degrees({x, x / 3}));
        CHECK(near(quick.column, exact.column, 0.001) && near(quick.row, exact.row, 0.001));  // 3 cm
    }
}

Tile small_tile() {
    Tile tile;
    tile.region_x = -3, tile.region_z = 7;
    for (int i = 0; i < kTileSide * kTileSide; ++i) {
        // The remainder first: i * 7919 would pass the end of int, and then the compiler may let this loop run for ever.
        tile.land.push_back(static_cast<float>((i % 4001 * 7919 % 4001) - 600) / 32);
    }
    Way way;
    way.id = 1'400'000'123, way.kind = WayKind::tram, way.points = {{-1200.25, 3600.5}, {-1100, 3700.01}}, way.ground = {3.5f, -0.25f};
    way.name = "Swanston Street", way.turn_lanes = "left|through", way.parking_right = true, way.layer = -2, way.nodes = {5, 9'000'000'000};
    tile.ways.push_back(way);
    Building b;
    b.id = -77, b.outline = {square(-1300, 3650, 20), {square(-1295, 3655, 5)}}, b.height = 297.5f, b.from = 12.25f, b.storeys = 91, b.roof = RoofKind::spire, b.part = true;
    tile.buildings.push_back(b);
    Area area;
    area.kind = AreaKind::river, area.outline.outer = square(-1500, 3500, 100);
    tile.areas.push_back(area);
    tile.spots.push_back({kFromCity + 5, SpotKind::place_name, {-1000.5, 3600}, "St Kilda", "suburb", 2.5f});
    tile.turn_rules.push_back({1, 2, 3, true});
    return tile;
}

void files_of_tiles() {
    const Tile tile = small_tile();
    CHECK(!has_tile(kFolder, -3, 7));
    CHECK(throws<std::runtime_error>([] { load_tile(kFolder, -3, 7); }));
    save_tile(kFolder, tile);
    CHECK(has_tile(kFolder, -3, 7));
    const Tile back = load_tile(kFolder, -3, 7);
    CHECK(back.land == tile.land && back.region_x == -3 && back.region_z == 7);
    CHECK(back.ways.size() == 1 && back.ways[0].id == 1'400'000'123 && back.ways[0].kind == WayKind::tram && back.ways[0].name == "Swanston Street");
    CHECK(back.ways[0].points[1].z == 3700.01 && back.ways[0].ground == tile.ways[0].ground && back.ways[0].nodes == tile.ways[0].nodes);
    CHECK(back.ways[0].layer == -2 && back.ways[0].parking_right && !back.ways[0].parking_left && back.ways[0].turn_lanes == "left|through");
    CHECK(back.buildings[0].id == -77 && back.buildings[0].height == 297.5f && back.buildings[0].from == 12.25f && back.buildings[0].part && back.buildings[0].roof == RoofKind::spire);
    CHECK(back.buildings[0].outline.holes.size() == 1 && back.buildings[0].storeys == 91);
    CHECK(std::isnan(back.areas[0].level) && back.areas[0].kind == AreaKind::river);
    CHECK(back.spots[0].name == "St Kilda" && back.spots[0].at.x == -1000.5 && back.spots[0].size == 2.5f);
    CHECK(back.turn_rules.size() == 1 && back.turn_rules[0].only && back.turn_rules[0].to_way == 3);
    CHECK(back.height(-3 * 512, 7 * 512) == tile.land[kMargin * kTileSide + kMargin]);
    CHECK(back.height(-99999, -99999) == tile.land[0]);

    // Every damaged file is refused, whichever byte is wrong and wherever it ends.
    const auto path = kFolder / "-3_7.bin";
    const auto now = std::filesystem::last_write_time(path);
    CHECK(is_current(kFolder, -3, 7, now) && !is_current(kFolder, -3, 7, now + std::chrono::seconds(1)) && !is_current(kFolder, 9, 9, now));
    std::filesystem::last_write_time(path, now - std::chrono::hours(1));
    save_tile(kFolder, tile);  // the same again: the file stays
    CHECK(std::filesystem::last_write_time(path) == now - std::chrono::hours(1));
    Tile changed = tile;
    changed.spots[0].name = "Elwood";
    save_tile(kFolder, changed);
    CHECK(std::filesystem::last_write_time(path) >= now && load_tile(kFolder, -3, 7).spots[0].name == "Elwood");
    std::ifstream in(path, std::ios::binary);
    const std::string whole{std::istreambuf_iterator<char>(in), {}};
    in.close();
    for (std::size_t i = 0; i < whole.size(); i += i < 40 ? 1 : 997) {
        for (const bool cut : {false, true}) {
            std::string bad = cut ? whole.substr(0, i) : whole;
            if (!cut) {
                bad[i] = static_cast<char>(bad[i] ^ 0x10);
            }
            std::ofstream(path, std::ios::binary) << bad;
            CHECK(throws<std::runtime_error>([] { load_tile(kFolder, -3, 7); }));
        }
    }
    std::ofstream(kFolder / "4_4.bin", std::ios::binary) << whole;  // a tile under another's name
    CHECK(throws<std::runtime_error>([] { load_tile(kFolder, 4, 4); }));
    for (const auto& entry : std::filesystem::directory_iterator(kFolder)) {
        CHECK(entry.path().extension() != ".part");
    }
}

// ---- houses from aerial pictures ----

std::string feature(const Line& ring, const std::string& height = "-1.0", const std::string& sure = "null") {
    std::string points;
    for (std::size_t i = 0; i <= ring.size(); ++i) {
        const Degrees d = Projection::to_degrees(ring[i % ring.size()]);
        points += std::format("{}[{:.12f}, {:.12f}]", i ? ", " : "", d.lon, d.lat);
    }
    return R"({"type": "Feature", "properties": { "height": )" + height + R"(, "confidence": )" + sure + R"(},"geometry": {"type": "Polygon","coordinates": [[)" + points + "]]}}";
}
Line block_at(double x, double z, double wide = 12, double deep = 10) { return {{x, z}, {x + wide, z}, {x + wide, z + deep}, {x, z + deep}}; }

void houses() {
    Footprint one;
    CHECK(read_footprint(feature(block_at(100, 100), "4.5"), one) && one.outline.size() == 4 && one.height == 4.5f);
    CHECK(distance(one.outline[2], {112, 110}) < 0.01);
    CHECK(read_footprint(feature(block_at(100, 100), "0.0", "0.9"), one) && one.height == 0);
    CHECK(!read_footprint(feature(block_at(100, 100), "4", "0.3"), one));
    // Whatever stands in the file, it is refused or read, and never more than that.
    const std::string whole = feature(block_at(100, 100), "4.5");
    for (std::size_t i = 0; i < whole.size(); ++i) {
        read_footprint(whole.substr(0, i), one);
        for (const char c : {'[', ']', '"', '9', '-', 'e', ' '}) {
            std::string bad = whole;
            bad[i] = c;
            read_footprint(bad, one);
        }
    }
    CHECK(!read_footprint("", one) && !read_footprint("{}", one) && !read_footprint(whole.substr(0, whole.size() - 30), one));

    // Walls become straight and square, whichever way the house stands.
    const auto square = [](const Line& ring) {
        for (std::size_t i = 0; i < ring.size(); ++i) {
            const Metres a = ring[i], b = ring[(i + 1) % ring.size()], c = ring[(i + 2) % ring.size()];
            if (std::abs((b.x - a.x) * (c.x - b.x) + (b.z - a.z) * (c.z - b.z)) > 0.02 * distance(a, b) * distance(b, c)) {
                return false;
            }
        }
        return true;
    };
    for (const double angle : {0.0, 0.3, 0.8, 1.5}) {
        const auto turn = [&](Line ring) {
            for (Metres& p : ring) {
                p = {1000 + p.x * std::cos(angle) - p.z * std::sin(angle), 2000 + p.x * std::sin(angle) + p.z * std::cos(angle)};
            }
            return ring;
        };
        const Line plain = squared(turn({{0, 0}, {15, 0.4}, {14.7, 10}, {0.3, 9.8}}));
        CHECK(plain.size() == 4 && square(plain) && std::abs(std::abs(signed_area(plain)) - 143) < 6);
        const Line bent = squared(turn({{0, 0}, {20, 0.3}, {20, 8}, {8.2, 8.2}, {8, 20}, {0.2, 20}}));
        CHECK(bent.size() == 6 && square(bent) && std::abs(std::abs(signed_area(bent)) - 256) < 12);
    }
    CHECK(squared({{0, 0}, {30, 0}, {0, 0.1}}).empty());

    // What stands in the way.
    Tile tile;
    tile.region_x = 2, tile.region_z = 2;
    tile.land.assign(static_cast<std::size_t>(kTileSide) * kTileSide, 5);
    Building theirs;
    theirs.id = 7, theirs.outline.outer = block_at(1100, 1100), theirs.height = 5;
    tile.buildings = {theirs};
    Way road;
    road.id = 8, road.kind = WayKind::residential, road.width = 8, road.points = {{1024, 1200}, {1536, 1200}}, road.ground = {5, 5};
    Way rails = road;
    rails.id = 9, rails.kind = WayKind::train, rails.points = {{1024, 1300}, {1536, 1300}};
    Way below = road;
    below.id = 10, below.tunnel = true, below.points = {{1024, 1400}, {1536, 1400}};
    tile.ways = {road, rails, below};
    const auto area = [](std::int64_t id, AreaKind kind, const Line& ring) {
        Area a;
        a.id = id, a.kind = kind, a.outline.outer = ring;
        return a;
    };
    tile.areas = {area(11, AreaKind::lake, block_at(1300, 1050, 50, 50)), area(12, AreaKind::park, block_at(1400, 1050, 50, 50)), area(13, AreaKind::pitch, block_at(1470, 1050, 50, 50)),
                  area(14, AreaKind::quarry, block_at(1300, 1450, 50, 50)), area(15, AreaKind::residential, block_at(1024, 1024, 512, 512))};
    CHECK(why_not(tile, block_at(1150, 1100)).empty() && why_not(tile, block_at(1113.5, 1100)).empty() && why_not(tile, block_at(1150, 1395)).empty());
    CHECK(!why_not(tile, block_at(1112.5, 1100)).empty() && !why_not(tile, block_at(1103, 1103, 4, 4)).empty() && !why_not(tile, block_at(1090, 1090, 40, 40)).empty());
    CHECK(!why_not(tile, block_at(1150, 1195)).empty() && !why_not(tile, block_at(1150, 1296)).empty());
    CHECK(!why_not(tile, block_at(1345, 1060)).empty() && !why_not(tile, block_at(1410, 1060)).empty() && !why_not(tile, block_at(1480, 1060)).empty() && !why_not(tile, block_at(1310, 1460)).empty());
    CHECK(why_not(tile, block_at(1530, 1440, 60)).empty() && !why_not(tile, block_at(1530, 1440, 70)).empty());

    CHECK(sort_by_ground(tile, block_at(1150, 1100)) == "yes");
    tile.areas.push_back(area(16, AreaKind::industrial, block_at(1400, 1210, 130, 80))), tile.areas.push_back(area(17, AreaKind::school, block_at(1460, 1210, 50, 50)));
    tile.areas.push_back(area(18, AreaKind::hospital, block_at(1400, 1310, 50, 50)));
    CHECK(sort_by_ground(tile, block_at(1410, 1220)) == "industrial" && sort_by_ground(tile, block_at(1470, 1220)) == "school" && sort_by_ground(tile, block_at(1410, 1320)) == "hospital");
    CHECK(sort_by_ground(tile, block_at(1470, 1220, 6, 5)) == "shed" && sort_by_ground(tile, block_at(1392, 1220)) == "yes" && sort_by_ground(tile, block_at(1396, 1220)) == "industrial");

    // From files to files: one house on the border is in both tiles, the larger of two that overlap stays, and again gives the same.
    const auto tiles = kFolder / "houses", pictures = kFolder / "pictures";
    std::filesystem::create_directories(tiles), std::filesystem::create_directories(pictures);
    save_tile(tiles, tile);
    Tile beside;
    beside.region_x = 3, beside.region_z = 2, beside.land = tile.land;
    save_tile(tiles, beside);
    const std::vector<std::string> lines{feature(block_at(1528, 1450)), feature(block_at(1150, 1100), "6.04"), feature(block_at(1155, 1105, 20, 20)), feature(block_at(1100, 1100)), feature(block_at(1200, 1100, 4, 4)), "not a house", feature(block_at(9000, 9000))};
    const auto write = [&](const std::string& name, const std::vector<std::string>& some) {
        const gzFile file = gzopen((pictures / name).c_str(), "wb");
        for (const auto& line : some) {
            gzputs(file, (line + "\n").c_str());
        }
        gzclose(file);
    };
    write("a.geojsonl.gz", lines);
    const std::vector<std::array<int, 2>> both{{2, 2}, {3, 2}};
    auto count = add_houses(pictures, tiles, tiles, both, 2);
    CHECK(count["outlines read"] == 7 && count["houses added"] == 2 && count["left out: a larger one of them is there"] == 1 && count["left out: under 20 square metres"] == 1);
    const auto here = load_houses(tiles, 2, 2), there = load_houses(tiles, 3, 2);
    CHECK(here.houses.size() == 2 && there.houses.size() == 1 && here.houses[0].id < here.houses[1].id && here.houses[0].id >= kFromPicture);
    CHECK(here.houses[1].id == there.houses[0].id && std::ranges::equal(here.houses[1].outline.outer, there.houses[0].outline.outer, [](Metres a, Metres b) { return a.x == b.x && a.z == b.z; }) && here.houses[1].height == there.houses[0].height);
    CHECK(here.houses[1].height == 5.5f && !here.houses[1].height_measured && here.houses[1].sort == "yes");
    CHECK(load_houses(tiles, 5, 5).houses.empty());
    // A small house in the corner of one shaped like an L has its middle in the same square metre, and so the same number: only
    // the larger one stays.
    const auto corner = kFolder / "corner", corner_pictures = kFolder / "corner_pictures";
    std::filesystem::create_directories(corner), std::filesystem::create_directories(corner_pictures);
    const Line bent{{1200, 1400}, {1224, 1400}, {1224, 1403}, {1203, 1403}, {1203, 1424}, {1200, 1424}};
    const gzFile pair = gzopen((corner_pictures / "a.geojsonl.gz").c_str(), "wb");
    gzputs(pair, (feature(bent) + "\n" + feature(block_at(1204.7, 1404.7, 4.8, 4.8)) + "\n").c_str());
    gzclose(pair);
    add_houses(corner_pictures, tiles, corner, {{2, 2}}, 1);
    const auto alike = load_houses(corner, 2, 2).houses;
    CHECK(alike.size() == 1 && alike[0].outline.outer.size() == 6);
    // Each house has one owner, the tile its middle lies in: a neighbour made alone comes to the same, and what the owner's map
    // refuses is in neither, though the neighbour's own map would let it stand.
    const auto alone = kFolder / "alone";
    std::filesystem::create_directories(alone);
    add_houses(pictures, tiles, alone, {{3, 2}}, 1);
    const auto file_text = [](const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string{std::istreambuf_iterator<char>(in), {}};
    };
    CHECK(!file_text(houses_file(alone, 3, 2)).empty() && file_text(houses_file(alone, 3, 2)) == file_text(houses_file(tiles, 3, 2)));
    Tile owner = tile;
    owner.buildings.push_back(theirs);
    owner.buildings.back().id = 70, owner.buildings.back().outline.outer = block_at(1520, 1450, 7.5);
    save_tile(tiles, owner);
    add_houses(pictures, tiles, alone, both, 2);
    CHECK(load_houses(alone, 2, 2).houses.size() == 1 && load_houses(alone, 3, 2).houses.empty());
    save_tile(tiles, tile);
    const auto bytes = [](const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string{std::istreambuf_iterator<char>(in), {}};
    };
    const std::string first = bytes(houses_file(tiles, 2, 2));
    std::filesystem::remove(pictures / "a.geojsonl.gz");
    write("a.geojsonl.gz", {lines.rbegin(), lines.rbegin() + 3}), write("b.geojsonl.gz", {lines.begin(), lines.begin() + 4});  // another order, other files
    add_houses(pictures, tiles, tiles, {{2, 2}}, 1);
    CHECK(bytes(houses_file(tiles, 2, 2)) == first);
    std::filesystem::create_directories(kFolder / "again");
    std::size_t refused = 0, unseen = 0;
    for (std::size_t i = 0; i < first.size(); ++i) {
        std::string bad = first;
        bad[i] = static_cast<char>(bad[i] ^ 0x10);
        for (const std::string& text : {bad, first.substr(0, i)}) {
            std::ofstream(houses_file(tiles, 2, 2), std::ios::binary) << text;
            // Only the last, unused bits of the packed part may change unseen: then every house is still the same.
            std::string seen = "refused";
            try {
                const auto read = load_houses(tiles, 2, 2);
                save_houses(kFolder / "again", read);
                seen = bytes(houses_file(kFolder / "again", 2, 2)) == first && text.size() == first.size() ? "the same" : "changed";
            } catch (const std::runtime_error&) {
            }
            CHECK(seen != "changed");
            refused += seen == "refused", unseen += seen == "the same";
        }
    }
    CHECK(unseen <= 1 && refused + unseen == 2 * first.size());
    save_houses(tiles, {2, 2, {}});
    CHECK(!std::filesystem::exists(houses_file(tiles, 2, 2)));
}

void roads() {
    MapWriter w;
    w.way({{0, 0}, {100, 0}}, {{"highway", "primary"}, {"oneway", "-1"}, {"name", "Back\u00a0 Street"}, {"lanes", "3"}, {"sidewalk", "left"}, {"turn:lanes", "left||right"}, {"maxspeed", "60"}});
    w.way({{0, 50}, {100, 50}}, {{"highway", "residential"}, {"width", "7.5 m"}, {"parking:left", "lane"}});
    w.way({{0, 90}, {100, 90}}, {{"highway", "service"}, {"service", "alley"}});
    w.way({{0, 120}, {100, 120}}, {{"highway", "footway"}, {"indoor", "yes"}});
    w.way({{0, 150}, {50, 150}, {100, 150}}, {{"highway", "tertiary"}, {"lanes", "2"}});
    w.way({{0, 150.5}, {100, 150.5}}, {{"railway", "tram"}});
    w.way({{0, 200}, {100, 200}}, {{"highway", "construction"}});
    const auto from = w.ways[0].id, to = w.ways[1].id;
    const auto via = w.nodes[0].id;
    w.relation({{from, 1, "from"}, {via, 0, "via"}, {to, 1, "to"}}, {{"type", "restriction"}, {"restriction", "no_left_turn"}});
    const MapData map = read_back(w);
    CHECK(map.ways.size() == 5);
    const Way& back = map.ways[0];
    CHECK(back.one_way && near(back.points[0].x, 100, 0.02) && near(back.points[1].x, 0, 0.02) && back.nodes[1] == via);
    CHECK(back.name == "Back Street" && back.lanes == 3 && back.lanes_back == 0 && back.speed == 60 && back.turn_lanes == "left||right");
    CHECK(!back.footpath_left && back.footpath_right);  // turned round with the way
    CHECK(map.ways[1].width == 7.5f && map.ways[1].parking_left && !map.ways[1].parking_right && map.ways[1].lanes == 1 && map.ways[1].lanes_back == 1);
    CHECK(map.ways[2].kind == WayKind::laneway && map.ways[2].width > 0);
    CHECK(map.ways[3].tram_inside && map.ways[3].width >= 13);
    CHECK(!map.ways[1].tram_inside && map.ways[4].kind == WayKind::tram);
    CHECK(map.rules.size() == 1 && map.rules[0].from_way == from && map.rules[0].node == via && !map.rules[0].only);
}

void outlines() {
    MapWriter w;
    // A ring in two pieces, one of them backwards, with a courtyard; the outer way repeats the relation's tags.
    const auto a = w.way({{0, 0}, {40, 0}, {40, 40}}, {});
    const auto b = w.way({{0, 0}, {0, 40}, {40, 40}}, {});
    const auto hole = w.way(square(10, 10, 10), {});
    w.relation({{a, 1, "outer"}, {b, 1, "outer"}, {hole, 1, "inner"}}, {{"type", "multipolygon"}, {"building", "yes"}, {"height", "12"}});
    const auto whole = w.way(square(100, 0, 20), {{"building", "yes"}});
    w.relation({{whole, 1, "outer"}}, {{"type", "multipolygon"}, {"building", "yes"}});
    const auto open = w.way({{200, 0}, {220, 0}, {220, 20}}, {});
    w.relation({{open, 1, "outer"}}, {{"type", "multipolygon"}, {"natural", "water"}});
    const MapData map = read_back(w);
    CHECK(map.buildings.size() == 2);
    const auto yard = std::ranges::find_if(map.buildings, [](const Building& x) { return x.outline.holes.size() == 1; });
    CHECK(yard != map.buildings.end() && near(area_of(yard->outline), 1500, 2) && yard->height == 12 && yard->height_measured && yard->id < 0);
    CHECK(map.areas.empty() && map.problems.size() == 1);
}

void buildings() {
    MapWriter w;
    w.way(square(0, 0, 10), {{"building", "house"}, {"name", "The Smiths"}, {"addr:housenumber", "12"}});
    w.way(square(50, 0, 30), {{"building", "train_station"}, {"layer", "-2"}, {"name", "Town Hall Station"}});
    w.way(square(50, 50, 30), {{"building", "yes"}, {"level", "-2;-1"}});
    w.way(square(50, 100, 30), {{"building", "yes"}, {"building:levels:underground", "3"}});
    w.way(square(50, 150, 30), {{"building", "office"}, {"building:levels", "10"}, {"building:levels:underground", "3"}});
    w.way(square(0, 50, 10), {{"building", "house"}, {"height", "36"}});  // the roof's height above the sea
    w.way(square(0, 100, 20), {{"building", "roof"}});
    w.way(square(0, 150, 20), {{"railway", "platform"}});
    w.way(square(100, 0, 40), {{"building", "yes"}, {"name", "Tower"}});  // drawn by its parts
    w.way({{100, 0}, {140, 0}, {140, 40}, {100, 40}, {100, 0}}, {{"building:part", "yes"}, {"height", "10"}});
    w.way(square(110, 10, 10), {{"building:part", "yes"}, {"height", "60"}, {"min_height", "10"}, {"building:levels", "18"}});
    w.node({5, 55}, {{"addr:housenumber", "7a"}, {"addr:street", "Hosier Lane"}});
    w.node({300, 300}, {{"natural", "tree"}, {"species", "Platanus \u00d7 acerifolia"}});
    const MapData map = read_back(w);
    std::map<std::string, std::vector<const Building*>> by;
    for (const Building& b : map.buildings) {
        by[b.sort].push_back(&b);
        CHECK(b.height > b.from);
    }
    CHECK(!by.contains("train_station") && by["office"].size() == 1 && by["office"][0]->storeys == 10 && !by["office"][0]->height_measured);
    CHECK(by["house"].size() == 2 && by["house"][0]->name.empty() && by["house"][0]->house_number == "12");
    CHECK(by["house"][1]->height < 14 && !by["house"][1]->height_measured && by["house"][1]->house_number == "7a" && by["house"][1]->street == "Hosier Lane");
    CHECK(by["roof"].size() == 1 && by["roof"][0]->from > 2 && by["platform"].size() == 1 && by["platform"][0]->height < 1.5f);
    CHECK(by["yes"].size() == 2 && by["yes"][0]->part && by["yes"][1]->part && by["yes"][0]->name == "Tower" && by["yes"][1]->from == 10);
}

void coasts() {
    const Box box{0, 0, 100, 100};
    int broken = 0;
    // Sea on the right of the line: a coast that runs east has it in the south.
    auto seas = sea_in({{{-10, 60}, {110, 60}}}, box, false, broken);
    CHECK(seas.size() == 1 && near(area_of(seas[0]), 4000, 1) && inside(seas[0], {50, 80}) && !inside(seas[0], {50, 40}));
    seas = sea_in({{{110, 60}, {-10, 60}}}, box, false, broken);
    CHECK(seas.size() == 1 && near(area_of(seas[0]), 6000, 1) && inside(seas[0], {50, 40}));
    // Two coasts: a strait between them, and two seas with a spit between them.
    seas = sea_in({{{-10, 20}, {110, 20}}, {{110, 70}, {-10, 70}}}, box, false, broken);
    CHECK(seas.size() == 1 && near(area_of(seas[0]), 5000, 1));
    seas = sea_in({{{110, 20}, {-10, 20}}, {{-10, 70}, {110, 70}}}, box, false, broken);
    CHECK(seas.size() == 2 && near(area_of(seas[0]) + area_of(seas[1]), 5000, 1));
    // An island, its land on the left all the way round.
    const Line island{{40, 40}, {40, 60}, {60, 60}, {60, 40}, {40, 40}};
    seas = sea_in({island}, box, true, broken);
    CHECK(seas.size() == 1 && seas[0].holes.size() == 1 && near(area_of(seas[0]), 9600, 1) && !inside(seas[0], {50, 50}));
    CHECK(sea_in({}, box, false, broken).empty() && near(area_of(sea_in({}, box, true, broken).at(0)), 10000, 1));
    CHECK(broken == 0);
    // An island that reaches over the edge.
    seas = sea_in({{{80, 40}, {80, 60}, {120, 60}, {120, 40}, {80, 40}}}, box, true, broken);
    CHECK(seas.size() == 1 && near(area_of(seas[0]), 9600, 1));
    // A long pier, wherever its line begins: off its tip lies the sea, though each of its long sides alone would say land.
    Line pier{{50, 90}, {52, 0}, {48, 0}};
    for (int start = 0; start < 3; ++start) {
        Line ring = pier;
        ring.push_back(ring.front());
        for (const Metres p : {Metres{50, 200}, {58, 200}, {42, 200}, {0, 50}}) {
            CHECK(side_of({ring}, p) == Side::sea);
        }
        CHECK(side_of({ring}, {50, 20}) == Side::land);
        std::ranges::rotate(pier, pier.begin() + 1);
    }
    CHECK(near(area_of({clip(square(-50, -50, 100), box), {}}), 2500, 0.01));
}

void damaged_maps() {
    MapWriter w;
    w.way({{0, 0}, {100, 0}}, {{"highway", "primary"}});
    const auto path = kFolder / "bad.pbf";
    w.write(path);
    std::ifstream in(path, std::ios::binary);
    const std::string whole{std::istreambuf_iterator<char>(in), {}};
    for (std::size_t i = 1; i < whole.size(); ++i) {
        std::string bad = whole;
        bad[i] = static_cast<char>(bad[i] ^ 0x5a);
        std::ofstream(path, std::ios::binary) << bad;
        try {  // it may still be a map, but must never read past its end or hang
            osm::read_pbf(path, {}, [](const osm::Block&) {});
        } catch (const std::runtime_error&) {
        }
    }
    std::ofstream(path, std::ios::binary) << whole.substr(0, whole.size() - 3);
    CHECK(throws<std::runtime_error>([&] { osm::read_pbf(path, {}, [](const osm::Block&) {}); }));
}

// The file cuts a coast off in the middle of the map: beyond its end nothing parts the land from the sea, but that must not
// change what the regions beside the coast are.
// What a park is covered with where the map does not say: by its name, else open bush.
void parks() {
    MapWriter w;
    double x = 0;
    const auto park = [&](std::vector<std::pair<std::string, std::string>> tags) { w.way(square(x, 0, 50), tags), x += 100; };
    park({{"leisure", "nature_reserve"}, {"name", "Terrick Terrick Grassland Reserve"}});
    park({{"leisure", "nature_reserve"}, {"name", "Kinglake National Park"}});
    park({{"boundary", "national_park"}, {"name", "Little Desert National Park"}});
    park({{"leisure", "nature_reserve"}, {"natural", "wood"}, {"name", "Reedy Swamp"}});
    park({{"leisure", "nature_reserve"}, {"name", "Reedy Swamp"}});
    park({{"leisure", "nature_reserve"}, {"name", "Creswick Forest"}});
    park({{"leisure", "nature_reserve"}, {"name", "Point Addis Marine National Park"}});
    park({{"historic", "mine"}, {"name", "Anglesea Coal Mine"}});
    const MapData map = read_back(w);
    std::vector<AreaKind> kinds;
    for (const Area& a : map.areas) {
        kinds.push_back(a.kind);
    }
    CHECK(kinds == std::vector({AreaKind::grass, AreaKind::scrub, AreaKind::heath, AreaKind::forest, AreaKind::wetland, AreaKind::forest, AreaKind::quarry}));
    CHECK(map.areas[1].sport == "open bush" && map.areas[0].sport.empty());
}

// Fences and power lines: read, laid into every tile they pass, and kept in a file of their own.
void lines() {
    MapWriter w;
    w.way({{100, 100}, {100, 150}, {150, 150}, {100, 100}}, {{"barrier", "fence"}, {"fence_type", "chain_link"}, {"height", "1.8"}, {"landuse", "farmland"}});
    w.way({{0, 300}, {5000, 300}}, {{"natural", "cliff"}});
    w.way({{0, 400}, {40, 400}}, {{"waterway", "dam"}, {"name", "Eildon Dam"}});
    w.way({{0, 410}, {40, 410}}, {{"man_made", "embankment"}});
    w.way({{0, 420}, {40, 420}}, {{"barrier", "hedge"}});
    w.way({{0, 430}, {40, 430}}, {{"barrier", "retaining_wall"}});
    w.way({{0, 440}, {40, 440}}, {{"barrier", "kerb"}});
    w.way({{0, 450}, {40, 450}}, {{"power", "minor_line"}});
    w.way({{0, 460}, {40, 460}}, {{"power", "line"}, {"location", "underground"}});
    w.node({600, 500}, {{"power", "tower"}, {"height", "40"}});
    w.node({20, 450}, {{"power", "pole"}});
    w.way({{600, 500}, {3000, 500}}, {{"power", "line"}});
    const MapData map = read_back(w);
    CHECK(map.lines.size() == 8 && map.poles.size() == 2);
    CHECK(map.areas.size() == 1 && map.areas[0].kind == AreaKind::farmland);  // the fence does not take the paddock away
    std::vector<std::array<int, 2>> regions;
    for (int x = -3; x <= 11; ++x) {
        regions.push_back({x, 0});
    }
    const TileMaker maker(map, kFolder, regions);
    const TileLines here = maker.lines(0, 0), beside = maker.lines(1, 0), far = maker.lines(9, 0), none = maker.lines(-3, 0);
    CHECK(here.lines.size() == 7 && here.poles.size() == 1);  // the tower and its line begin 24 m beyond the margin
    CHECK(beside.lines.size() == 2 && beside.poles.size() == 1 && beside.poles[0].height == 40);
    CHECK(far.lines.size() == 1 && far.lines[0].points.size() == 2 && near(far.lines[0].points[0].x, 0, 0.02));  // whole in every tile
    CHECK(none.empty());
    CHECK(here.lines[0].ground.size() == here.lines[0].points.size());
    TileLines hilly = here;
    hilly.lines[0].ground[1] = 123.5f;
    save_lines(kFolder, hilly);
    CHECK(load_lines(kFolder, 0, 0).lines[0].ground == hilly.lines[0].ground);

    save_lines(kFolder, here);
    const auto path = lines_file(kFolder, 0, 0);
    const TileLines back = load_lines(kFolder, 0, 0);
    CHECK(back.lines.size() == 7 && back.poles.size() == 1 && back.poles[0].kind == PoleKind::pole);
    const auto fence = std::ranges::find(back.lines, LineKind::fence, &MapLine::kind);
    CHECK(fence != back.lines.end() && fence->detail == "chain_link" && fence->height == 1.8f && fence->points.size() == 4);
    CHECK(std::ranges::find(back.lines, LineKind::dam_wall, &MapLine::kind)->name == "Eildon Dam");
    CHECK(std::ranges::find(back.lines, LineKind::wall, &MapLine::kind)->detail == "retaining_wall");
    CHECK(std::ranges::count(back.lines, LineKind::street_power_line, &MapLine::kind) == 1);
    const auto old = std::filesystem::last_write_time(path) - std::chrono::hours(1);
    std::filesystem::last_write_time(path, old);
    save_lines(kFolder, here);
    CHECK(std::filesystem::last_write_time(path) == old);  // nothing new: the file stays
    CHECK(load_lines(kFolder, 77, 77).empty());            // no file: no lines
    std::filesystem::resize_file(path, std::filesystem::file_size(path) - 3);
    bool refused = false;
    try {
        load_lines(kFolder, 0, 0);
    } catch (const std::runtime_error& problem) {
        refused = std::string(problem.what()).contains("0_0.lines");
    }
    CHECK(refused);
    TileLines empty;
    save_lines(kFolder, empty);
    CHECK(!std::filesystem::exists(path));
}

// Hotels, museums, capes: named, though no kind is their own.
void known_places() {
    MapWriter w;
    w.node({10, 10}, {{"tourism", "hotel"}, {"name", "Hotel Windsor"}});
    w.node({20, 10}, {{"leisure", "sports_centre"}, {"name", "Collingwood Leisure Centre"}});
    w.node({30, 10}, {{"natural", "cape"}, {"name", "Cape Otway"}});
    w.node({40, 10}, {{"tourism", "viewpoint"}});                                // no name, nothing to show
    w.node({50, 10}, {{"amenity", "dentist"}, {"name", "Dr. Example"}});         // often a private person
    w.node({60, 10}, {{"office", "lawyer"}, {"name", "Example and Partners"}});
    w.way(square(100, 100, 30), {{"building", "yes"}, {"tourism", "museum"}, {"name", "Immigration Museum"}});
    const MapData map = read_back(w);
    const auto has = [&](SpotKind kind, std::string_view detail, std::string_view name) {
        return std::ranges::count_if(map.spots, [&](const Spot& s) { return s.kind == kind && s.detail == detail && s.name == name; }) == 1;
    };
    CHECK(map.spots.size() == 4);
    CHECK(has(SpotKind::shop, "hotel", "Hotel Windsor") && has(SpotKind::shop, "sports_centre", "Collingwood Leisure Centre"));
    CHECK(has(SpotKind::place_name, "cape", "Cape Otway") && has(SpotKind::shop, "museum", "Immigration Museum"));
    CHECK(map.buildings.size() == 1 && map.buildings[0].name == "Immigration Museum");
}

void nature() {
    MapWriter w;
    w.way(square(0, 0, 30), {{"landuse", "forest"}, {"leaf_type", "needleleaved"}});
    w.way(square(40, 0, 30), {{"landuse", "forest"}, {"name", "Kentbruck Plantation"}});
    w.way(square(80, 0, 30), {{"landuse", "forest"}, {"name", "Hill Plantation"}, {"leaf_type", "broadleaved"}});
    w.way(square(120, 0, 30), {{"natural", "wood"}, {"leaf_type", "broadleaved"}});
    w.way(square(160, 0, 30), {{"natural", "wood"}});
    w.way(square(0, 40, 30), {{"landuse", "farmland"}, {"crop", "Canola;wheat"}});
    w.way(square(480, 40, 100), {{"natural", "wetland"}, {"wetland", "saltmarsh"}});  // across the border of the region
    w.node({500, 300}, {{"tourism", "viewpoint"}});
    w.node({20, 300}, {{"waterway", "waterfall"}, {"height", "30"}});
    w.node({30, 300}, {{"tourism", "camp_site"}, {"name", "Tidal River"}});
    const auto path = kFolder / "map.osm.pbf";
    w.write(path);
    ImportOptions options;
    options.osm = path;
    const TileMaker maker(read_map(options), kFolder, {{0, 0}, {1, 0}});
    const auto here = maker.nature(0, 0), east = maker.nature(1, 0);
    const Tile tile = maker.make(0, 0);
    std::multiset<std::string> details;
    for (const AreaNote& note : here.notes) {
        details.insert(note.detail);
        CHECK(std::ranges::count(tile.areas, note.area, &Area::id) == 1);
    }
    CHECK(details == std::multiset<std::string>({"pine", "pine", "eucalypt", "canola", "saltmarsh"}));
    CHECK(east.notes.size() == 1 && east.notes[0].detail == "saltmarsh" && std::ranges::count(here.notes, east.notes[0].area, &AreaNote::area) == 1);
    CHECK(here.spots.size() == 2 && east.spots.size() == 1 && east.spots[0].detail == "viewpoint" && east.spots[0].name.empty());
    CHECK(std::ranges::count(tile.spots, SpotKind::place_name, &Spot::kind) == 1);

    save_nature(kFolder, here);
    const auto file = nature_file(kFolder, 0, 0);
    const auto back = load_nature(kFolder, 0, 0);
    CHECK(back.notes.size() == 5 && back.notes[0].area == here.notes[0].area && back.spots.size() == 2 && back.spots[1].id == here.spots[1].id && load_nature(kFolder, 7, 7).notes.empty());
    std::ifstream in(file, std::ios::binary);
    const std::string whole{std::istreambuf_iterator<char>(in), {}};
    in.close();
    for (std::size_t i = 0; i < whole.size(); ++i) {
        std::ofstream(file, std::ios::binary) << whole.substr(0, i);
        CHECK(throws<std::runtime_error>([] { load_nature(kFolder, 0, 0); }));
    }
    save_nature(kFolder, {0, 0, {}, {}});
    CHECK(!std::filesystem::exists(file));
}

// A coast that passes through a region's margin but not through the region: the region is all land, however much of its
// margin is sea. The land is smoothed by the region alone, the tile shows the margin too.
void coast_beside_a_region() {
    MapWriter w;
    w.way({{2850, -3000}, {-3000, 2850}}, {{"natural", "coastline"}});  // the sea is in the north-west, x + z < -150
    const auto path = kFolder / "map.osm.pbf";
    w.write(path);
    ImportOptions options;
    options.osm = path;
    std::vector<std::array<int, 2>> regions;
    for (int z = -2; z <= 2; ++z) {
        for (int x = -2; x <= 2; ++x) {
            regions.push_back({x, z});
        }
    }
    const TileMaker maker(read_map(options), kFolder, regions);
    for (const auto& [x, z] : regions) {
        for (const double margin : {0.0, TileMaker::kSeaMargin}) {
            const auto sea = maker.sea(x, z, margin);
            for (const Metres at : {Metres{20, 20}, {256, 256}, {490, 490}, {20, 490}, {490, 20}}) {
                const Metres p{x * 512 + at.x, z * 512 + at.z};
                CHECK(std::ranges::any_of(sea, [&](const Outline& o) { return inside(o, p); }) == (p.x + p.z < -150));
            }
        }
    }
}

// The radar shows a pit in the west and high ground in the east; the map's lake covers both.
void lake_in_a_pit() {
    const auto heights = kFolder / "pit";
    std::filesystem::create_directories(heights);
    const int middle = static_cast<int>((Projection::to_degrees({256, 256}).lon - 144) * 3600);
    std::string raw;
    for (int row = 0; row <= 3600; ++row) {
        for (int column = 0; column <= 3600; ++column) {
            const auto h = static_cast<std::uint16_t>(static_cast<std::int16_t>(column < middle ? -40 : 40));
            raw += static_cast<char>(h >> 8), raw += static_cast<char>(h & 255);
        }
    }
    const gzFile file = gzopen((heights / "S38E144.hgt.gz").c_str(), "wb1");
    gzwrite(file, raw.data(), static_cast<unsigned>(raw.size()));
    gzclose(file);
    MapWriter w;
    w.way({{-600, -600}, {1100, -600}, {1100, 1100}, {-600, 1100}, {-600, -600}}, {{"landuse", "quarry"}});
    w.way({{20, 20}, {490, 20}, {490, 490}, {20, 490}, {20, 20}}, {{"natural", "water"}});
    const auto path = kFolder / "map.osm.pbf";
    w.write(path);
    ImportOptions options;
    options.osm = path;
    const Tile tile = TileMaker(read_map(options), heights, {{0, 0}}).make(0, 0);
    const auto lake = std::ranges::find(tile.areas, AreaKind::lake, &Area::kind);
    CHECK(lake != tile.areas.end() && lake->level < -25 && lake->level >= Land::kPitFloor);
    CHECK(tile.height(40, 256) == lake->level - 2 && tile.height(470, 256) > 25 && tile.height(-40, 256) < 0);
    std::filesystem::remove_all(heights);
}

void coast_that_ends() {
    MapWriter w;
    w.way({{-3000, 200}, {-1000, 200}, {400, 200}}, {{"natural", "coastline"}});
    const auto path = kFolder / "map.osm.pbf";
    w.write(path);
    ImportOptions options;
    options.osm = path;
    std::vector<std::array<int, 2>> regions;
    for (int z = -3; z <= 3; ++z) {
        for (int x = -3; x <= 3; ++x) {
            regions.push_back({x, z});
        }
    }
    const TileMaker maker(read_map(options), kFolder, regions);
    for (const auto& [x, z] : regions) {
        const bool sea = maker.make(x, z).height(x * 512 + 256, z * 512 + 256) < 0;
        if (x < 0) {
            CHECK(sea == (z * 512 + 256 > 200));
        } else if (x > 1) {
            CHECK(sea);  // only the height files can tell here, and without any there is deep sea
        }
    }
}

// ---- the city's files over the map ----

std::string feature(const std::string& geometry, const std::string& properties) { return R"({"type":"Feature","geometry":)" + geometry + R"(,"properties":{)" + properties + "}}"; }
std::string degrees(Metres p) {
    const Degrees d = Projection::to_degrees(p);
    return std::format("[{:.12f},{:.12f}]", d.lon, d.lat);
}
std::string point(Metres p) { return R"({"type":"Point","coordinates":)" + degrees(p) + "}"; }
std::string polygon(const Line& ring) {
    std::string text;
    for (const Metres p : ring) {
        text += (text.empty() ? "" : ",") + degrees(p);
    }
    return R"({"type":"Polygon","coordinates":[[)" + text + "]]}";
}
void collection(const std::string& name, const std::vector<std::string>& features) {
    std::ofstream file(kFolder / "city" / (name + ".geojson"));
    file << R"({"type":"FeatureCollection","features":[)";
    for (std::size_t i = 0; i < features.size(); ++i) {
        file << (i ? "," : "") << features[i];
    }
    file << "]}";
}
std::string row(int object, const std::string& structure, double low, double high, const std::string& type = "Structure") {
    return std::format(R"("objectid":"{}","structure_id":"{}","footprint_type":"{}","roof_type":"Flat","footprint_min_elevation":{},"footprint_max_elevation":{},"structure_min_elevation":2.0)", object, structure, type, low, high);
}

void city_over_map() {
    std::filesystem::create_directories(kFolder / "city");
    const Line tower = square(5, 5, 20);
    collection("2023-building-footprints", {feature(polygon(square(0, 0, 30)), row(1, "9", 2, 22)), feature(polygon(tower), row(2, "9", 22, 299.5)), feature(polygon(tower), row(5, "9", 22, 299)), feature(polygon(square(100, 0, 20)), row(3, "10", 2, 8)),
                                            feature(polygon(square(200, 0, 20)), row(4, "11", 2, 8, "Bridge"))});
    collection("trees-with-species-and-dimensions-urban-forest", {feature("null", R"("com_id":"5","scientific_name":"Ulmus procera","diameter_breast_height":50,"geolocation":{"lon":)" + std::format("{:.9f}", Projection::to_degrees({50, 50}).lon) +
                                                                     R"(,"lat":)" + std::format("{:.9f}", Projection::to_degrees({50, 50}).lat) + "}")});
    collection("street-furniture-including-bollards-bicycle-rails-bins-drinking-fountains-horse-", {feature(point({60, 50}), R"("assetid":"7","type":"Seat")"), feature(point({61.5, 50}), R"("assetid":"8","type":"Seat")")});
    collection("outdoor-artworks", {feature(point({70, 50}), R"("asset_id":1,"title":"John Batman","object_type":"Statue","description":"a \"quote\" and } a brace")")});
    collection("public-artworks-fountains-and-monuments", {feature(point({76, 50}), R"("asset_type":"Monument","name":"Statue of John Batman","structure":"Bronze")")});
    collection("public-memorials-and-sculptures", {feature(point({170, 50}), R"("title":"The Pathfinder","description":"Arts & Heritage  - Sculpture - Sculpture")")});
    collection("street-names", {feature(R"({"type":"LineString","coordinates":[)" + degrees({0, 80}) + "," + degrees({90, 80}) + "]}", R"("mccid_str":"Street_Label_1000","name":"HOSIER  LA")")});

    MapWriter w;
    w.way(square(1, 1, 29), {{"building", "apartments"}, {"name", "Eureka Tower"}, {"height", "300"}, {"building:levels", "91"}});
    w.way(square(101, 1, 19), {{"building", "apartments"}, {"building:levels", "40"}, {"name", "New Tower"}});
    w.way(square(300, 0, 20), {{"building", "church"}});
    w.node({51, 51}, {{"natural", "tree"}});
    w.node({59, 60}, {{"natural", "tree"}});
    w.node({60.5, 51}, {{"amenity", "bench"}});
    w.node({72, 60}, {{"historic", "memorial"}, {"memorial", "statue"}, {"name", "John Batman"}});
    w.node({71, 200}, {{"tourism", "artwork"}, {"name", "Vault"}});
    w.way({{0, 79}, {90, 79}}, {{"highway", "service"}, {"service", "alley"}});
    MapData map = read_back(w, false);
    add_city(map, kFolder / "city");
    tidy(map);
    std::map<std::string, std::vector<Building>> by;
    for (const Building& b : map.buildings) {
        by[b.name].push_back(b);
    }
    // The tower comes as the city's two parts under the map's name; the one built since the survey is the map's; the bridge stays out.
    CHECK(map.buildings.size() == 4 && by["Eureka Tower"].size() == 2 && by["New Tower"].size() == 1 && by[""].size() == 1);
    CHECK(by["Eureka Tower"][1].from == 20 && by["Eureka Tower"][1].height == 297.5f && by["Eureka Tower"][1].part && by["Eureka Tower"][1].sort == "apartments");
    CHECK(by["New Tower"][0].height > 100);
    std::map<SpotKind, int> count;
    for (const Spot& s : map.spots) {
        ++count[s.kind];
    }
    CHECK(count[SpotKind::tree] == 2 && count[SpotKind::bench] == 2 && count[SpotKind::statue] == 1 && count[SpotKind::artwork] == 2 && count[SpotKind::memorial] == 0);
    CHECK(map.ways[0].name == "Hosier Lane");
}

// ---- the real map ----

struct Real {
    std::map<std::array<int, 2>, Tile> tiles;
    const Tile& at(Metres p) const { return tiles.at({static_cast<int>(std::floor(p.x / region_size)), static_cast<int>(std::floor(p.z / region_size))}); }
    const Building* tallest_at(Degrees place) const {
        const Metres p = Projection::to_blocks(place);
        const Building* best = nullptr;
        for (const Building& b : at(p).buildings) {
            if (inside(b.outline, p) && (!best || b.height > best->height)) {
                best = &b;
            }
        }
        return best;
    }
};

template <typename T>
void same_things(const std::vector<T>& a, const std::vector<T>& b, const std::function<bool(const T&)>& on_border, const std::function<bool(const T&, const T&)>& equal) {
    std::map<std::int64_t, std::vector<const T*>> other;
    for (const T& t : b) {
        other[t.id].push_back(&t);
    }
    for (const T& t : a) {
        if (on_border(t)) {
            const auto found = other.find(t.id);
            CHECK(found != other.end() && std::ranges::any_of(found->second, [&](const T* o) { return equal(t, *o); }));
        }
    }
}

void real_map() {
    const std::filesystem::path data = std::filesystem::path(PROJECT_DIR) / "data";
    if (!std::filesystem::exists(data / "osm/melbourne.osm.pbf")) {
        std::println("the real map is not here: not checked");
        return;
    }
    ImportOptions options;
    options.osm = data / "osm/melbourne.osm.pbf", options.heights = data / "height", options.city = data / "city", options.tiles = kFolder / "tiles";
    options.regions = {-2, -2, 3, 3}, options.threads = 4;
    std::ostringstream log;
    const MapData report = import_map(options, log);
    Real real;
    std::set<std::string> streets, places;
    for (int z = -2; z <= 3; ++z) {
        for (int x = -2; x <= 3; ++x) {
            Tile tile = load_tile(options.tiles, x, z);
            for (const Way& way : tile.ways) {
                CHECK(way.points.size() == way.nodes.size() && way.points.size() == way.ground.size() && way.points.size() >= 2);
                CHECK(way.width > 0 && way.width <= 80);
                streets.insert(way.name);
            }
            for (const Building& b : tile.buildings) {
                CHECK(b.height > b.from && b.from >= 0 && b.height < 330 && b.outline.outer.size() >= 3);
                CHECK(!b.name.contains("\u00a0"));
                places.insert(b.name);
            }
            for (const float h : tile.land) {
                CHECK(h > -30 && h < 80);
            }
            for (const Spot& s : tile.spots) {
                CHECK(!s.name.contains("\u00a0"));
                places.insert(s.name);
            }
            real.tiles.emplace(std::array{x, z}, std::move(tile));
        }
    }
    for (const char* name : {"Swanston Street", "Bourke Street", "Flinders Street", "Collins Street", "Hosier Lane", "Degraves Street", "St Kilda Road"}) {
        CHECK(streets.contains(name));
    }
    for (const char* name : {"Eureka Tower", "Rialto Towers", "Burke and Wills Monument", "Larry La Trobe"}) {
        CHECK(places.contains(name));
    }

    // Heights as they are published, and places where they belong.
    const Building* eureka = real.tallest_at({-37.8215, 144.9645});
    CHECK(eureka && eureka->name == "Eureka Tower" && near(eureka->height, 297.3, 3));
    CHECK(real.tallest_at({-37.8183, 144.9671}));                                   // Flinders Street Station
    CHECK(real.tallest_at({-37.8111, 144.9738}));                                   // Parliament House
    const Building* shrine = real.tallest_at({-37.8305, 144.97335});
    CHECK(shrine && near(shrine->height, 37.5, 4));
    const Building* stand = real.tallest_at({-37.8207, 144.9845});                  // the MCG
    CHECK(stand && stand->height > 25);
    const Metres oval = Projection::to_blocks({-37.81995, 144.98340});
    CHECK(std::ranges::any_of(real.at(oval).areas, [&](const Area& a) { return a.kind == AreaKind::pitch && inside(a.outline, oval); }));
    // From the station's corner to the Shrine's middle it is 1.5 km, and to the MCG's 1.4 km.
    CHECK(near(distance({0, 0}, Projection::to_blocks({-37.8305, 144.97335})), 1506, 15));
    CHECK(near(distance({0, 0}, oval), 1450, 20));

    // The crossings of Swanston Street with Flinders Street and with Bourke Street.
    const auto nearest = [&](Metres p, const std::string& name) {
        double best = 1e9;
        for (const Way& way : real.at(p).ways) {
            best = way.name == name ? std::min(best, distance_to_line(p, way.points)) : best;
        }
        return best;
    };
    // 0, 0 is not the middle of the crossing but the station's corner on it: the city's own building file, which knows nothing
    // of the map's streets, has it 6 m inside the station's walls. The middle of the crossing lies 50 m north-east of it.
    const Metres crossing = Projection::to_blocks({-37.81747, 144.96746});
    CHECK(near(distance({0, 0}, crossing), 50, 3) && nearest(crossing, "Flinders Street") < 8 && nearest(crossing, "Swanston Street") < 8);
    const Building* station = real.tallest_at({-37.81785, 144.96715});
    CHECK(station && station->id > kFromCity && station->name.contains("Flinders Street"));
    // The surveyor Hoddle laid the main streets ten chains apart, each one and a half chains wide: 231.3 m from middle to middle.
    const auto meeting = [&](const std::string& one, const std::string& other) {
        Box box;
        for (const auto& [place, tile] : real.tiles) {
            for (const Way& way : tile.ways) {
                for (std::size_t i = 0; way.name == one && way.kind < WayKind::footway && i < way.points.size(); ++i) {
                    for (const Way& across : tile.ways) {
                        if (across.name == other && across.kind < WayKind::footway && std::ranges::contains(across.nodes, way.nodes[i])) {
                            box.take(way.points[i]);
                        }
                    }
                }
            }
        }
        return Metres{(box.x0 + box.x1) / 2, (box.z0 + box.z1) / 2};
    };
    const Metres flinders = meeting("Flinders Street", "Swanston Street"), collins = meeting("Collins Street", "Swanston Street"), bourke = meeting("Bourke Street", "Swanston Street");
    std::println("Swanston Street: Flinders to Collins Street {:.1f} m, Collins to Bourke Street {:.1f} m", distance(flinders, collins), distance(collins, bourke));
    CHECK(distance(flinders, crossing) < 12 && near(distance(flinders, collins), 231.3, 6) && near(distance(collins, bourke), 231.3, 6));

    // Ground that is known: the station's corner, the top of Bourke Street, the Shrine's hill; and the river lies at the sea's level.
    const auto ground = [&](double lat, double lon) {
        const Metres p = Projection::to_blocks({lat, lon});
        return real.at(p).height(static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.z)));
    };
    CHECK(near(ground(-37.81785, 144.96715), 6, 3) && near(ground(-37.8111, 144.9731), 35, 4) && near(ground(-37.8302, 144.9726), 22, 5));
    const Metres river = Projection::to_blocks({-37.8192, 144.9662});
    CHECK(std::ranges::any_of(real.at(river).areas, [&](const Area& a) { return a.kind == AreaKind::river && a.level == 0 && inside(a.outline, river); }));
    CHECK(ground(-37.8192, 144.9662) < 0);
    // Nothing underground lies across Swanston Street.
    CHECK(!real.tallest_at({-37.81747, 144.96746}));

    // Neighbours agree on everything within both.
    for (const auto& [place, a] : real.tiles) {
        for (const auto& [dx, dz] : {std::array{1, 0}, std::array{0, 1}, std::array{1, 1}}) {
            const auto next = real.tiles.find({place[0] + dx, place[1] + dz});
            if (next == real.tiles.end()) {
                continue;
            }
            const Tile& b = next->second;
            const Box one = tile_box(a.region_x, a.region_z), two = tile_box(b.region_x, b.region_z);
            const Box both{std::max(one.x0, two.x0), std::max(one.z0, two.z0), std::min(one.x1, two.x1), std::min(one.z1, two.z1)};
            for (int z = static_cast<int>(both.z0); z < static_cast<int>(both.z1); ++z) {
                for (int x = static_cast<int>(both.x0); x < static_cast<int>(both.x1); ++x) {
                    CHECK(a.height(x, z) == b.height(x, z));
                }
            }
            for (const auto& [p, q] : {std::pair{&a, &b}, std::pair{&b, &a}}) {
                same_things<Way>(p->ways, q->ways, [&](const Way& w) { return line_meets(w.points, both); }, [](const Way& w, const Way& v) {
                    return w.name == v.name && w.width == v.width && w.ground == v.ground && w.nodes == v.nodes && w.footpath_left == v.footpath_left && w.tram_inside == v.tram_inside;
                });
                same_things<Building>(p->buildings, q->buildings, [&](const Building& w) { return outline_meets(w.outline, both); }, [](const Building& w, const Building& v) {
                    return w.height == v.height && w.from == v.from && w.sort == v.sort && w.name == v.name && w.outline.outer.size() == v.outline.outer.size();
                });
                same_things<Spot>(p->spots, q->spots, [&](const Spot& s) { return both.holds(s.at); }, [](const Spot& s, const Spot& t) { return s.name == t.name && s.kind == t.kind; });
                same_things<Area>(p->areas, q->areas, [&](const Area& s) { return s.kind != AreaKind::sea && outline_meets(s.outline, both); }, [](const Area& s, const Area& t) {
                    return s.kind == t.kind && (s.level == t.level || (std::isnan(s.level) && std::isnan(t.level)));
                });
            }
        }
    }
    // Nothing stands twice: no two buildings on the same ground at the same height. Parts of one building may reach into
    // each other, a tower down through its podium, but none has the same outline as another.
    long doubled = 0, twins = 0, all = 0;
    for (const auto& [place, tile] : real.tiles) {
        Finder finder;
        for (std::uint32_t i = 0; i < tile.buildings.size(); ++i) {
            finder.add(box_of(tile.buildings[i].outline.outer), i);
        }
        finder.finish();
        for (std::uint32_t i = 0; i < tile.buildings.size(); ++i) {
            const Building& b = tile.buildings[i];
            const auto points = samples(b.outline, 25);
            ++all;
            for (const std::uint32_t k : finder.near(box_of(b.outline.outer))) {
                const Building& o = tile.buildings[k];
                const bool parts = b.part && o.part;
                if (parts && k > i && distance(centre_of(b.outline.outer), centre_of(o.outline.outer)) < 0.2 && near(area_of(b.outline), area_of(o.outline), 0.005 * area_of(o.outline)) &&
                    std::min(b.height, o.height) - std::max(b.from, o.from) > 1.5f) {
                    ++twins;
                }
                if (!parts && k > i && std::min(b.height, o.height) - std::max(b.from, o.from) > 1.5f) {
                    const auto shared = std::ranges::count_if(points, [&](Metres p) { return inside(o.outline, p); });
                    doubled += shared * 2 > static_cast<long>(points.size());
                }
            }
        }
    }
    std::println("real map: {} buildings in 36 tiles, {} of them on the ground of another, {} parts twice", all, doubled, twins);
    CHECK(doubled * 500 < all && twins * 500 < all);
    CHECK(report.count.at("tiles") == 36);
}

}  // namespace

int main() {
    std::filesystem::remove_all(kFolder);
    std::filesystem::create_directories(kFolder);
    there_and_back();
    files_of_tiles();
    houses();
    roads();
    outlines();
    parks();
    lines();
    buildings();
    coasts();
    known_places();
    nature();
    coast_beside_a_region();
    lake_in_a_pit();
    coast_that_ends();
    damaged_maps();
    city_over_map();
    real_map();
    std::filesystem::remove_all(kFolder);
    std::println("import_test: all passed");
}
