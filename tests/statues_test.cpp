// Every statue, fountain, memorial and work of art that the map names stands in the finished world: within three blocks of
// its true place, whole, on the ground, with its name on a plaque, and with room to walk past it. Needs the true tiles.
//   statues_test                 the regions round Flinders Street
//   statues_test X,Z...          these regions
//   statues_test table FROM TO   writes config/statues.csv for all regions from FROM to TO, both ways
#include "real/landmarks/statues.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <print>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "core/connect.hpp"
#include "real/house_field.hpp"
#include "real/region.hpp"
#include "real/span.hpp"

using namespace real;
using statues::Statue;

namespace {

int failures = 0;
// Goes on after a failure, so that one run names every work that is wrong.
void expect(bool good, const std::string& what) {
    if (!good) {
        ++failures;
        std::println(stderr, "failed: {}", what);
    }
}

const std::filesystem::path kTiles = std::filesystem::path(PROJECT_DIR) / "data" / "tiles";
const std::filesystem::path kTable = std::filesystem::path(PROJECT_DIR) / "config" / "statues.csv";
constexpr double kNear = 3, kAstray = 16;

bool lies_in(const Tile& tile, Metres p) {
    return std::floor(p.x / region_size) == tile.region_x && std::floor(p.z / region_size) == tile.region_z;
}
bool is_named_work(const Spot& s) {
    return (s.kind == SpotKind::statue || s.kind == SpotKind::fountain || s.kind == SpotKind::memorial || s.kind == SpotKind::artwork) && !statues::plain_name(s.name).empty();
}
bool is_second(const Spot& s) {
    return std::ranges::any_of(statues::second_entries(), [&](const statues::SecondEntry& e) { return e.id == s.id; });
}
std::string bare(std::string_view state) {
    const auto colon = state.find(':');
    state.remove_prefix(colon == state.npos ? 0 : colon + 1);
    return std::string(state.substr(0, state.find('[')));
}
std::string without_spaces(std::string text) {
    std::erase(text, ' ');
    return text;
}
std::string quoted(std::string text) {
    for (std::size_t at = 0; (at = text.find('"', at)) != text.npos; at += 2) {
        text.insert(at, 1, '"');
    }
    return '"' + text + '"';
}

// What all the signs near a statue say, those higher and further to the reader's left first.
std::string words_near(const World& world, Metres at, double reach) {
    std::vector<std::pair<std::array<int, 3>, std::string>> signs;
    for (const auto& [place, what] : world.written()) {
        const auto* text = std::get_if<::SignText>(&what);
        if (text != nullptr && std::hypot(place.x + 0.5 - at.x, place.z + 0.5 - at.z) <= reach) {
            std::string all;
            for (const std::string& line : text->front.lines) {
                all += line;
            }
            signs.push_back({{-place.y, place.x, place.z}, all});
        }
    }
    std::ranges::sort(signs);
    std::string all;
    for (const auto& [place, words] : signs) {
        all += words + "\n";
    }
    std::string back;
    for (auto it = signs.rbegin(); it != signs.rend(); ++it) {
        back += it->second;
    }
    return without_spaces(all) + "|" + without_spaces(back);
}

// Where the table says that each work was built, by its name and true place.
const std::map<std::tuple<std::string, int, int>, std::string>& table_places() {
    static const auto kPlaces = [] {
        std::map<std::tuple<std::string, int, int>, std::string> places;
        std::ifstream in(kTable);
        for (std::string line; std::getline(in, line);) {
            std::vector<std::string> cells(1);
            bool inside = false;
            for (std::size_t i = 0; i < line.size(); ++i) {
                if (line[i] == '"' && inside && i + 1 < line.size() && line[i + 1] == '"') {
                    cells.back() += line[++i];
                } else if (line[i] == '"') {
                    inside = !inside;
                } else if (line[i] == ',' && !inside) {
                    cells.emplace_back();
                } else {
                    cells.back() += line[i];
                }
            }
            if (cells.size() == 14 && cells[0] != "name" && !cells[10].empty()) {
                places[{cells[0], column(std::atof(cells[1].c_str())), column(std::atof(cells[2].c_str()))}] = cells[10] + "," + cells[11] + "," + cells[12] + "," + cells[13];
            }
        }
        return places;
    }();
    return kPlaces;
}

void look_at(int region_x, int region_z) {
    const Tile tile = load_tile(kTiles, region_x, region_z);
    const Span span = span_of(tile);
    World world(region_x, region_z, span.bottom, span.top);
    build_real_region(world, tile, load_lines(kTiles, region_x, region_z));
    const Survey s = survey(tile);
    const Ground ground = shape_ground(s);
    const Field<std::uint8_t> houses = houses_of(s);
    std::map<std::int64_t, Statue> placed;
    for (const Statue& st : statues::place_statues(ground)) {
        placed.emplace(st.id, st);
    }
    int named = 0, on_roofs = 0, whole = 0;
    for (const Spot& spot : tile.spots) {
        if (!is_named_work(spot) || !lies_in(tile, spot.at)) {
            continue;
        }
        if (is_second(spot)) {
            expect(!placed.contains(spot.id), spot.name + " is built, but must not be");
            continue;
        }
        ++named;
        const std::string name = statues::plain_name(spot.name), where = std::format("{} ({:.0f}, {:.0f})", name, spot.at.x, spot.at.z);
        const auto found = placed.find(spot.id);
        expect(found != placed.end(), where + " was not placed");
        if (found == placed.end()) {
            continue;
        }
        const Statue& st = found->second;
        // The living world puts the figures where the table says.
        if (const auto row = table_places().find({name, column(spot.at.x), column(spot.at.z)}); row != table_places().end() && st.y != statues::kNoRoom) {
            expect(row->second == std::format("{},{},{},{}", st.x, st.y, st.z, name_of(st.out)), where + " stands elsewhere than config/statues.csv says; write the table again");
        }
        // The plaque. One over a border hangs in the neighbour region.
        constexpr int kEdge = 10;
        const bool inner = st.x - world.x0() > kEdge && st.z - world.z0() > kEdge && world.x0() + region_size - st.x > kEdge && world.z0() + region_size - st.z > kEdge;
        std::string words = words_near(world, spot.at, kAstray + st.reach + 2), wanted = without_spaces(name);
        std::erase(words, '\n');
        // A long name goes over two signs, which may be listed in either order.
        const std::string half = wanted.substr(0, std::min<std::size_t>(wanted.size(), 12)), end = wanted.substr(wanted.size() - std::min<std::size_t>(wanted.size(), 6));
        expect(!inner || (words.contains(half) && words.contains(end)), where + " has no plaque");
        if (st.y == statues::kNoRoom) {
            ++on_roofs;
            continue;
        }
        // The city's list puts a few into a house or on a carriageway, where nothing may stand.
        const Cover there = ground.cover.at(column(spot.at.x), column(spot.at.z));
        const bool astray = houses.at(column(spot.at.x), column(spot.at.z)) != 0 || there == Cover::road || there == Cover::lane || there == Cover::tram || there == Cover::train || there == Cover::building;
        const double moved = std::hypot(st.x + 0.5 - spot.at.x, st.z + 0.5 - spot.at.z);
        expect(moved <= (astray ? kAstray : kNear), where + " stands too far away");
        if (moved > kNear) {
            std::println("  {} moved {:.1f} blocks: its place in the data is a house or a carriageway", where, moved);
        }
        bool complete = true;
        int lowest = 1 << 20;
        for (const auto& [at, block] : statues::blocks_of(st)) {
            lowest = std::min(lowest, at.y);
            if (world.inside(at.x, at.y, at.z) && bare(world.state(world.get(at.x, at.y, at.z))) != bare(block)) {
                if (complete) {
                    std::println("  at {} {} {}: {} in place of {}", at.x, at.y, at.z, world.state(world.get(at.x, at.y, at.z)), block);
                }
                complete = false;
            }
        }
        expect(complete, where + " is not whole");
        expect(lowest <= st.y, where + " hangs in the air");
        for (const auto& [at, block] : statues::blocks_of(st)) {
            if (at.y == st.y && world.inside(at.x, at.y - 1, at.z) && !block.contains("sign")) {
                expect(world.get(at.x, at.y - 1, at.z) != air, where + " has nothing under it");
            }
        }
        whole += complete ? 1 : 0;
        // Someone can go round it, unless it stands in water or against a wall.
        int free_sides = 0;
        for (const Dir d : all_dirs) {
            const int x = st.x + (st.reach + 1) * dx(d), z = st.z + (st.reach + 1) * dz(d);
            bool open = false;
            for (int y = st.y - 2; y <= st.y + 1 && world.inside(x, y, z); ++y) {
                const auto passes = [&](int at) { const std::string b = bare(world.state(world.get(x, at, z))); return b == "air" || b.ends_with("sign") || b.ends_with("grass") || b.ends_with("fern"); };
                open |= passes(y) && passes(y + 1) && !passes(y - 1);
            }
            free_sides += open || !world.inside(x, st.y, z) ? 1 : 0;
        }
        expect(free_sides >= 1 || st.footing == statues::Footing::water, where + " cannot be reached");
    }
    std::println("region {},{}: {} named works, {} whole on ground, water or bridges, {} on roofs", region_x, region_z, named, whole, on_roofs);
}

int write_table(int from, int to) {
    std::ofstream out(kTable);
    out << "name,x,z,region_x,region_z,sort,stands_on,made_as,what_was_built,moved_blocks,built_x,built_y,built_z,looks\n";
    int rows = 0;
    for (int rz = from; rz <= to; ++rz) {
        for (int rx = from; rx <= to; ++rx) {
            if (!has_tile(kTiles, rx, rz)) {
                continue;
            }
            const Tile tile = load_tile(kTiles, rx, rz);
            if (std::ranges::none_of(tile.spots, [&](const Spot& s) { return is_named_work(s) && lies_in(tile, s.at); })) {
                continue;
            }
            for (const Spot& spot : tile.spots) {
                for (const statues::SecondEntry& e : statues::second_entries()) {
                    if (e.id == spot.id && lies_in(tile, spot.at)) {
                        out << std::format("{},{:.1f},{:.1f},{},{},{},not built,{},{},,,,,\n", quoted(statues::plain_name(spot.name)), spot.at.x, spot.at.z, rx, rz, quoted(spot.detail),
                                           quoted(e.built_as.empty() ? std::string("left out") : std::format("second entry of {}", e.built_as)), quoted(std::string(e.why)));
                    }
                }
            }
            const Survey s = survey(tile);
            const Ground ground = shape_ground(s);
            for (const Statue& st : statues::place_statues(ground)) {
                if (st.name.empty() || !lies_in(tile, st.true_place)) {
                    continue;
                }
                const bool roof = st.y == statues::kNoRoom;
                out << std::format("{},{:.1f},{:.1f},{},{},{},{},{},{},{},{},{},{},{}\n", quoted(st.name), st.true_place.x, st.true_place.z, rx, rz, quoted(st.sort),
                                   roof ? "building" : st.footing == statues::Footing::water ? "water" : st.footing == statues::Footing::bridge ? "bridge" : "ground", quoted(std::string(statues::word_for(st.origin))), quoted(st.figure),
                                   roof ? std::string("up") : std::format("{:.1f}", std::hypot(st.x + 0.5 - st.true_place.x, st.z + 0.5 - st.true_place.z)),
                                   st.x, roof ? std::string("roof") : std::to_string(st.y), st.z, name_of(st.out));
                ++rows;
            }
        }
    }
    std::println("{} works in {}", rows, kTable.string());
    return out.good() ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + 1, argv + argc);
    if (!has_tile(kTiles, 0, 0)) {
        std::println("no true tiles here");
        return 77;
    }
    if (args.size() == 3 && args[0] == "table") {
        return write_table(std::atoi(args[1].c_str()), std::atoi(args[2].c_str()));
    }
    if (args.empty()) {
        for (const auto& [x, z] : {std::pair{0, -1}, {0, 0}, {-1, -1}, {-1, 0}}) {
            look_at(x, z);
        }
    }
    for (const std::string& a : args) {
        look_at(std::atoi(a.c_str()), std::atoi(a.substr(a.find(',') + 1).c_str()));
    }
    std::println("{} failures", failures);
    return failures == 0 ? 0 : 1;
}
