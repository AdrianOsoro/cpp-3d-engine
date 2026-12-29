// Works out the heights of all railways along whole lines and puts them beside the tiles:
//   make_rails TILES [--write | --to=FOLDER] [X0 Z0 X1 Z1]
// With --to they go into a folder of their own. Without either it only says what would come out. A window of regions is for trials: heights near its edge are then wrong.
#include <atomic>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <print>
#include <ranges>
#include <set>
#include <string_view>
#include <thread>

#include "real/rail_levels.hpp"
#include "real/survey.hpp"

namespace {

using Region = std::pair<int, int>;

std::optional<Region> region_of(const std::filesystem::path& file) {
    int x = 0, z = 0;
    char more = 0;
    return file.extension() == ".bin" && std::sscanf(file.stem().c_str(), "%d_%d%c", &x, &z, &more) == 2 ? std::optional(Region{x, z}) : std::nullopt;
}

struct Box {
    double x0 = 1e12, z0 = 1e12, x1 = -1e12, z1 = -1e12;
    explicit Box(const real::Line& line) {
        for (const real::Metres& p : line) {
            x0 = std::min(x0, p.x), z0 = std::min(z0, p.z), x1 = std::max(x1, p.x), z1 = std::max(z1, p.z);
        }
    }
    bool meets(const Box& other, double room) const { return x0 < other.x1 + room && other.x0 < x1 + room && z0 < other.z1 + room && other.z0 < z1 + room; }
};

}  // namespace

int main(int count, char** words) {
    std::vector<std::string_view> given(words + 1, words + count);
    bool write = std::erase(given, "--write") > 0;
    std::optional<std::filesystem::path> folder;
    std::erase_if(given, [&](std::string_view word) {
        constexpr std::string_view kTo = "--to=";
        if (!word.starts_with(kTo)) {
            return false;
        }
        folder = word.substr(kTo.size());
        write = true;
        return true;
    });
    if (given.size() != 1 && given.size() != 5) {
        std::println(stderr, "make_rails TILES [--write | --to=FOLDER] [X0 Z0 X1 Z1]");
        return 2;
    }
    const std::filesystem::path tiles(given[0]);
    std::array<int, 4> window{-1000000, -1000000, 1000000, 1000000};
    for (std::size_t i = 1; i < given.size(); ++i) {
        std::from_chars(given[i].data(), given[i].data() + given[i].size(), window[i - 1]);
    }
    std::vector<Region> regions;
    for (const auto& entry : std::filesystem::directory_iterator(tiles)) {
        if (const auto r = region_of(entry.path()); r && r->first >= window[0] && r->second >= window[1] && r->first <= window[2] && r->second <= window[3]) {
            regions.push_back(*r);
        }
    }
    std::ranges::sort(regions);
    std::println("{} tiles", regions.size());

    real::RailInput input;
    std::map<std::int64_t, real::Outline> platforms;  // in one order, whichever thread finds them first
    std::map<Region, std::pair<std::int64_t, std::vector<std::int64_t>>> tracks;  // of each tile: its number and its ways
    std::mutex one_at_a_time;
    std::atomic<std::size_t> next = 0;
    std::atomic<int> damaged = 0;
    {
        std::vector<std::jthread> readers;
        constexpr unsigned kReaders = 8;
        for (unsigned n = 0; n < kReaders; ++n) {
            readers.emplace_back([&] {
                for (std::size_t i = next++; i < regions.size(); i = next++) {
                    try {
                        const real::Tile tile = real::load_tile(tiles, regions[i].first, regions[i].second);
                        std::vector<std::int64_t> ids;
                        std::vector<Box> spans;  // bridges and tunnels
                        std::set<std::int64_t> nodes;
                        for (const real::Way& way : tile.ways) {
                            if (way.kind == real::WayKind::train && way.points.size() >= 2 && way.ground.size() == way.points.size() && way.nodes.size() == way.points.size()) {
                                ids.push_back(way.id);
                                nodes.insert(way.nodes.begin(), way.nodes.end());
                                if (way.bridge || way.tunnel) {
                                    spans.emplace_back(way.points);
                                }
                            }
                        }
                        if (ids.empty()) {
                            continue;
                        }
                        const std::int64_t number = real::tracks_of(tile);
                        const std::scoped_lock lock(one_at_a_time);
                        tracks[regions[i]] = {number, ids};
                        for (const real::Way& way : tile.ways) {
                            if (way.points.size() < 2 || way.ground.size() != way.points.size() || way.nodes.size() != way.points.size() || way.kind == real::WayKind::pier || way.kind == real::WayKind::disused_rail) {
                                continue;
                            }
                            if (way.kind == real::WayKind::train) {
                                input.rails.emplace(way.id, way);
                                continue;
                            }
                            // Only what the railways cross matters.
                            constexpr double kRoom = 10;
                            const Box box(way.points);
                            if (std::ranges::any_of(spans, [&](const Box& b) { return b.meets(box, kRoom); }) || std::ranges::any_of(way.nodes, [&](std::int64_t node) { return node != 0 && nodes.contains(node); })) {
                                input.crossed.emplace(way.id, way);
                            }
                        }
                        for (const real::Building& b : tile.buildings) {
                            // A station's own outline counts too where the map draws no platforms, as in Flinders Street.
                            constexpr float kUpstairs = 3;
                            if ((b.sort == "platform" || (b.sort == "train_station" && b.from < kUpstairs))) {
                                platforms.try_emplace(b.id, b.outline);
                            }
                        }
                    } catch (const std::exception& problem) {
                        ++damaged;
                        std::println(stderr, "{}", problem.what());
                    }
                }
            });
        }
    }
    for (auto& [id, outline] : platforms) {
        input.platforms.push_back(std::move(outline));
    }
    std::println("{} railway ways in {} tiles, {} ways they cross, {} platforms; {} tiles could not be read", input.rails.size(), tracks.size(), input.crossed.size(), input.platforms.size(), damaged.load());
    const real::RailLevels levels = real::rail_levels(input);
    std::array<int, 4> of_kind{};
    constexpr std::array kNames{"steeper than 1 in 30: grade", "too little room below a bridge: blocks", "too little cover over a tunnel: blocks", "rails away from the street at a crossing: blocks"};
    for (const real::RailProblem& p : real::rail_problems(input, levels)) {
        const auto kind = static_cast<std::size_t>(p.kind);
        ++of_kind[kind];
        std::println("problem: {} {:.2f} at {:.0f} {:.0f} way {}", kNames[kind], p.amount, p.at.x, p.at.z, p.way);
    }
    for (std::size_t i = 0; i < of_kind.size(); ++i) {
        std::println("{}: {} places", kNames[i], of_kind[i]);
    }
    if (!write) {
        return 0;
    }
    if (damaged > 0) {
        std::println(stderr, "nothing written: heights along whole lines need every tile");
        return 1;
    }
    if (folder) {
        std::filesystem::create_directories(*folder);
    }
    for (const auto& [region, known] : tracks) {
        real::TileRails rails{region.first, region.second, known.first, {}};
        for (const std::int64_t id : known.second) {
            rails.ways.push_back({id, levels.at(id)});
        }
        real::save_rails(folder.value_or(tiles), rails);
    }
    std::println("{} files written", tracks.size());
}
