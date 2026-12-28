// The heights of the railways: gentle, level with the track beside, high enough over a street, deep enough under one; and the file
// that carries them, which must belong to its tile.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <print>

#include "check.hpp"
#include "real/rail_levels.hpp"
#include "real/survey.hpp"

using namespace real;

namespace {

float land(Metres p) { return static_cast<float>(20 + 6 * std::sin(p.x / 60)); }  // much steeper than a train climbs

Way way(std::int64_t id, WayKind kind, Line points, std::vector<std::int64_t> nodes) {
    Way w;
    w.id = id;
    w.kind = kind;
    for (const Metres p : points) {
        w.ground.push_back(land(p));
    }
    w.points = std::move(points);
    w.nodes = std::move(nodes);
    w.width = kind == WayKind::train ? 3 : 8;
    return w;
}

// Along z = 100: open track, a bridge over a street at x 0, open track, a tunnel, open track; and a second track beside the first.
RailInput line() {
    RailInput in;
    const auto track = [&](std::int64_t id, double z, double from, double to, std::int64_t first, std::int64_t last) -> Way& {
        Line points;
        std::vector<std::int64_t> nodes;
        for (double x = from; x <= to; x += 20) {
            points.push_back({x, z});
            nodes.push_back(x == from ? first : x == to ? last : id * 1000 + static_cast<std::int64_t>(x - from));
        }
        return in.rails[id] = way(id, WayKind::train, points, nodes);
    };
    track(1, 100, -900, -40, 11, 12);
    Way& bridge = track(2, 100, -40, 40, 12, 13);
    bridge.bridge = true;
    bridge.layer = 1;
    track(3, 100, 40, 600, 13, 14);
    Way& tunnel = track(4, 100, 600, 1400, 14, 15);
    tunnel.tunnel = true;
    tunnel.layer = -1;
    track(5, 100, 1400, 1800, 15, 16);
    track(6, 104, -900, -300, 17, 18);
    in.crossed[7] = way(7, WayKind::residential, {{0, 0}, {0, 200}}, {71, 72});
    return in;
}

void heights() {
    const RailInput in = line();
    const RailLevels levels = rail_levels(in);
    CHECK(levels == rail_levels(in));
    double steepest = 0;
    for (const auto& [id, h] : levels) {
        const Way& w = in.rails.at(id);
        CHECK(h.size() == w.points.size());
        for (std::size_t i = 0; i + 1 < h.size(); ++i) {
            steepest = std::max(steepest, std::abs(h[i + 1] - h[i]) / distance(w.points[i], w.points[i + 1]));
        }
    }
    std::println("  steepest 1 in {:.1f}", 1 / steepest);
    CHECK(steepest <= kSteepest + 1e-4);
    CHECK(levels.at(1).back() == levels.at(2).front() && levels.at(2).back() == levels.at(3).front());
    for (const float h : levels.at(2)) {
        CHECK(h - land({0, 100}) >= kClearBelow);
    }
    for (std::size_t i = 0; i < 20; ++i) {  // far from the ramp to the bridge the two tracks lie level
        CHECK(std::abs(levels.at(1)[i] - levels.at(6)[i]) < 0.1f);
    }
    // The tunnel ends where the open track is, and lies deep in its middle.
    CHECK(levels.at(4).front() == levels.at(3).back());
    const std::size_t middle = levels.at(4).size() / 2;
    CHECK(in.rails.at(4).ground[middle] - levels.at(4)[middle] >= kTunnelRoom);
    // What cannot be kept is told: here the tunnel's mouths, where the rails have only begun to go down.
    const std::vector<RailProblem> problems = rail_problems(in, levels);
    CHECK(std::ranges::count(problems, RailProblem::Kind::steep, &RailProblem::kind) == 0);
    CHECK(std::ranges::count(problems, RailProblem::Kind::low_bridge, &RailProblem::kind) == 0);
    CHECK(std::ranges::count(problems, RailProblem::Kind::shallow_tunnel, &RailProblem::kind) == 1);
    // A height that breaks a rule is found.
    RailLevels wrong = levels;
    for (float& h : wrong.at(2)) {
        h -= 4;
    }
    const std::vector<RailProblem> found = rail_problems(in, wrong);
    CHECK(std::ranges::count(found, RailProblem::Kind::low_bridge, &RailProblem::kind) == 1);
    CHECK(std::ranges::count(found, RailProblem::Kind::steep, &RailProblem::kind) >= 1);
}

Tile tile() {
    Tile t;
    for (int z = -kMargin; z < kTileSide - kMargin; ++z) {
        for (int x = -kMargin; x < kTileSide - kMargin; ++x) {
            t.land.push_back(land({static_cast<double>(x), static_cast<double>(z)}));
        }
    }
    for (const auto& [id, w] : line().rails) {
        t.ways.push_back(w);
    }
    t.ways.push_back(line().crossed.at(7));
    return t;
}

void file() {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "mc-world-rails-test";
    std::filesystem::remove_all(folder);
    const Tile made = tile();
    save_tile(folder, made);
    const auto has_heights = [&] {
        const Tile t = load_tile(folder, 0, 0);
        return std::ranges::count_if(t.ways, [](const Way& w) { return !w.rail_height.empty(); });
    };
    CHECK(has_heights() == 0);
    TileRails rails{0, 0, tracks_of(load_tile(folder, 0, 0)), {}};
    const RailLevels levels = rail_levels(line());
    for (const auto& [id, h] : levels) {
        rails.ways.push_back({id, h});
    }
    save_rails(folder, rails);
    CHECK(has_heights() == 6);

    // The survey drives on exactly these heights, on the ground, on the bridge and in the tunnel.
    const Tile loaded = load_tile(folder, 0, 0);
    const Survey s = survey(loaded);
    int compared = 0;
    for (const Course& c : s.courses) {
        if (c.way->kind != WayKind::train) {
            continue;
        }
        for (std::size_t i = 0; i < c.way->points.size(); ++i) {
            const Metres p = c.way->points[i];
            if (p.x < 0 || p.x >= region_size) {
                continue;
            }
            const auto at = std::ranges::find_if(c.samples, [&](const Sample& q) { return distance(q.at, p) < 1e-6; });
            const float level = c.storey == 0 ? s.land.near(column(p.x), column(p.z)) : at->base;
            ++compared;
            CHECK(std::abs(level + at->raise - c.way->rail_height[i]) < 0.05f);
        }
    }
    CHECK(compared > 20);

    // A tile saved again after loading is the same tile: the heights stay in their own file.
    save_tile(folder, loaded);
    CHECK(tracks_of(load_tile(folder, 0, 0)) == rails.tracks);

    // Made for other tracks: refused, and the tile is used without.
    TileRails other = rails;
    other.tracks += 1;
    save_rails(folder, other);
    CHECK(has_heights() == 0);
    Tile moved = made;
    moved.ways[0].points[3].z += 0.5;
    save_rails(folder, rails);
    save_tile(folder, moved);
    CHECK(has_heights() == 0);
    save_tile(folder, made);
    CHECK(has_heights() == 6);

    // Damaged at any place, or cut short.
    const auto path = rails_file(folder, 0, 0);
    std::ifstream in(path, std::ios::binary);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(in), {}};
    for (std::size_t i = 0; i < bytes.size(); i += 7) {
        std::vector<char> bad = bytes;
        bad[i] = static_cast<char>(bad[i] ^ 0x55);
        std::ofstream(path, std::ios::binary).write(bad.data(), static_cast<std::streamsize>(bad.size()));
        CHECK(has_heights() == 0);
    }
    std::ofstream(path, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size() / 2));
    CHECK(has_heights() == 0);
    rails.ways.clear();
    save_rails(folder, rails);
    CHECK(!std::filesystem::exists(path));
    std::filesystem::remove_all(folder);
}

}  // namespace

int main() {
    heights();
    file();
    std::println("rails_test passed");
}
