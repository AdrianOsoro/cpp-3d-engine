// The heights of the railways: gentle, level with the track beside, high enough over a street, deep enough under one; and the file
// that carries them, which must belong to its tile.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <print>
#include <string>
#include <string_view>
#include <vector>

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
            nodes.push_back(x == from ? first : x == to ? last : id * 100000 + static_cast<std::int64_t>(x - from));
        }
        return in.rails[id] = way(id, WayKind::train, points, nodes);
    };
    track(1, 100, -900, -40, 11, 12);
    Way& bridge = track(2, 100, -40, 40, 12, 13);
    bridge.bridge = true;
    bridge.layer = 1;
    track(3, 100, 40, 600, 13, 14);
    Way& tunnel = track(4, 100, 600, 2200, 14, 15);
    tunnel.tunnel = true;
    tunnel.layer = -1;
    track(5, 100, 2200, 2600, 15, 16);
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
    const std::vector<RailProblem> problems = rail_problems(in, levels);
    CHECK(std::ranges::count(problems, RailProblem::Kind::steep, &RailProblem::kind) == 0);
    CHECK(std::ranges::count(problems, RailProblem::Kind::low_bridge, &RailProblem::kind) == 0);
    // Told and not hidden: where a valley lies over a tunnel that has not come down far enough yet. The land
    // here lies up to 6 below the open track; with the room above the rails that takes 11 * 40 blocks.
    for (const RailProblem& p : problems) {
        CHECK(p.kind == RailProblem::Kind::shallow_tunnel && std::min(p.at.x - 600, 2200 - p.at.x) < 11 * 40);
    }
    // Heights that break a rule are found.
    RailLevels wrong = levels;
    for (float& h : wrong.at(2)) {
        h -= 4;
    }
    const std::vector<RailProblem> found = rail_problems(in, wrong);
    CHECK(std::ranges::count(found, RailProblem::Kind::low_bridge, &RailProblem::kind) == 1);
    CHECK(std::ranges::count(found, RailProblem::Kind::steep, &RailProblem::kind) == 2);  // a step at both ends
    wrong = levels;
    for (float& h : wrong.at(4)) {
        h += 6;
    }
    CHECK(std::ranges::count(rail_problems(in, wrong), RailProblem::Kind::shallow_tunnel, &RailProblem::kind) == 1);
}

// A station whose platform ends where the tunnel begins lies as deep as the tunnel: a train must fit under what stands over it.
void station() {
    RailInput in = line();
    Outline platform;
    platform.outer = {{2210, 102}, {2340, 102}, {2340, 106}, {2210, 106}};
    in.platforms.push_back(platform);
    const RailLevels levels = rail_levels(in), without = rail_levels(line());
    const Way &open = in.rails.at(5), &tunnel = in.rails.at(4);
    float street = -1e6f;
    for (std::size_t i = 0; i < tunnel.points.size(); ++i) {
        street = tunnel.points[i].x >= 2140 ? std::max(street, tunnel.ground[i]) : street;
    }
    float lowest = 1e6f, highest = -1e6f;
    for (std::size_t i = 0; i < open.points.size(); ++i) {
        if (open.points[i].x >= 2210 && open.points[i].x <= 2340) {
            lowest = std::min(lowest, levels.at(5)[i]);
            highest = std::max(highest, levels.at(5)[i]);
        }
    }
    std::println("  street {:.1f}, rails at the platform {:.1f} to {:.1f}, without it {:.1f}", street, lowest, highest, without.at(5).front());
    CHECK(highest <= street - kTunnelRoom && highest - lowest < 0.01f);
    CHECK(highest < without.at(5).front());
    // The tracks on both sides come down to it no steeper than anywhere, and the bridge keeps its height over the street.
    const std::vector<RailProblem> problems = rail_problems(in, levels);
    CHECK(std::ranges::count(problems, RailProblem::Kind::steep, &RailProblem::kind) == 0);
    CHECK(std::ranges::count(problems, RailProblem::Kind::low_bridge, &RailProblem::kind) == 0);
    // Far away the line lies as before.
    CHECK(std::abs(levels.at(1).front() - without.at(1).front()) < 0.01f);
}

// At a level crossing the rails lie as high as the street, though the land there rises far above the line's bed.
void crossing() {
    RailInput in = line();
    constexpr std::size_t kAt = 12;  // of the second track's points: x = -660, on the top of a rise
    const Metres at = in.rails.at(6).points[kAt];
    in.crossed[8] = way(8, WayKind::residential, {{at.x, 40}, at, {at.x, 160}}, {81, in.rails.at(6).nodes[kAt], 83});
    const RailLevels levels = rail_levels(in), without = rail_levels(line());
    const float street = land(at);
    std::println("  street {:.1f}, rails {:.1f}, without the crossing {:.1f}", street, levels.at(6)[kAt], without.at(6)[kAt]);
    CHECK(std::abs(without.at(6)[kAt] - street) > 2);
    CHECK(std::abs(levels.at(6)[kAt] - street) < 0.1f);
    CHECK(std::abs(levels.at(1)[kAt] - street) < 0.6f);  // the track beside it goes along
    const std::vector<RailProblem> problems = rail_problems(in, levels);
    CHECK(std::ranges::count(problems, RailProblem::Kind::steep, &RailProblem::kind) == 0);
    CHECK(std::ranges::count(problems, RailProblem::Kind::crossing, &RailProblem::kind) == 0);
}

// What is left of a closed line is often only its bridge. It runs straight from one bank to the other, not down through the valley.
void lone_bridge() {
    RailInput in = line();
    Way& bridge = in.rails[9] = way(9, WayKind::train, {{-160, 400}, {-120, 400}, {-94, 400}, {-60, 400}, {-20, 400}}, {91, 92, 93, 94, 95});
    bridge.bridge = true;
    bridge.layer = 1;
    const RailLevels levels = rail_levels(in);
    const std::vector<float>& deck = levels.at(9);
    std::println("  banks {:.1f} and {:.1f}, valley {:.1f}, deck over it {:.1f}", bridge.ground.front(), bridge.ground.back(), bridge.ground[2], deck[2]);
    for (std::size_t i = 0; i < deck.size(); ++i) {
        const auto along = static_cast<float>((bridge.points[i].x + 160) / 140);
        CHECK(std::abs(deck[i] - std::lerp(bridge.ground.front(), bridge.ground.back(), along)) < 0.05f);
    }
    // All other lines lie as without it.
    for (const auto& [id, h] : rail_levels(line())) {
        CHECK(levels.at(id) == h);
    }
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

// A street that crosses a tunnel close to its mouth lies on the land: there the rails are already deep enough for a train below it,
// and the open track comes down to the mouth.
void street_near_mouth() {
    RailInput in = line();
    constexpr std::size_t kAt = 2;  // of the tunnel's points: x = 640, 40 behind the mouth
    const Metres at = in.rails.at(4).points[kAt];
    in.crossed[10] = way(10, WayKind::residential, {{at.x, 40}, {at.x, 160}}, {101, 102});
    const RailLevels levels = rail_levels(in), without = rail_levels(line());
    std::println("  street {:.1f}, rails below it {:.1f}, without the street {:.1f}", land(at), levels.at(4)[kAt], without.at(4)[kAt]);
    CHECK(land(at) - without.at(4)[kAt] < kTunnelRoom);
    CHECK(land(at) - levels.at(4)[kAt] >= kTunnelRoom);
    CHECK(levels.at(4).front() == levels.at(3).back());
    const std::vector<RailProblem> problems = rail_problems(in, levels);
    CHECK(std::ranges::count(problems, RailProblem::Kind::steep, &RailProblem::kind) == 0);
    CHECK(std::ranges::count(problems, RailProblem::Kind::low_bridge, &RailProblem::kind) == 0);
    const auto shallow_here = [&](const RailLevels& l) {
        return std::ranges::count_if(rail_problems(in, l), [&](const RailProblem& p) { return p.kind == RailProblem::Kind::shallow_tunnel && distance(p.at, at) < 1; });
    };
    CHECK(shallow_here(levels) == 0);
    CHECK(shallow_here(without) == 1);
}

// Where the map puts tracks under a street that lies hardly higher than they do, the street climbs until a train and its roof fit
// below it. Over tracks that lie deep it stays on the land.
void street_over_tunnel() {
    for (const float depth : {1.f, 12.f}) {
        Tile t;
        t.land.assign(static_cast<std::size_t>(kTileSide) * kTileSide, 20.f);
        Way track = way(1, WayKind::train, {{100, 250}, {250, 250}, {400, 250}}, {11, 12, 13});
        track.tunnel = true;
        track.layer = -1;
        track.ground.assign(3, 20.f);
        track.rail_height.assign(3, 20 - depth);
        Way street = way(2, WayKind::residential, {{250, 100}, {250, 400}}, {21, 22});
        street.ground.assign(2, 20.f);
        t.ways = {track, street};
        const Survey s = survey(t);
        const auto course = std::ranges::find_if(s.courses, [](const Course& c) { return c.way->id == 2; });
        float over = -1e6f, far = -1e6f;
        for (const Sample& p : course->samples) {
            const float level = s.land.near(column(p.at.x), column(p.at.z)) + p.raise;
            over = std::abs(p.at.z - 250) < 2 ? std::max(over, level) : over;
            far = std::abs(p.at.z - 250) > 60 ? std::max(far, level) : far;
        }
        constexpr float kTrain = 6;  // with the roof over it
        std::println("  rails {:.1f}, street over them {:.1f}, far away {:.1f}", 20 - depth, over, far);
        CHECK(over >= 20 - depth + kTrain - 0.05f);
        CHECK(far < 20.05f && (depth < kTrain || over < 20.05f));
    }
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

// On real tiles, where the heights have been made: a train can climb everything it meets, and neighbours agree.
void real_tracks(const std::filesystem::path& tiles, const std::vector<std::string_view>& regions) {
    std::map<std::pair<std::int64_t, int>, float> at_border;
    int places = 0, steep = 0, compared = 0, apart = 0, without = 0;
    for (const std::string_view region : regions) {
        int x = 0, z = 0;
        CHECK(std::sscanf(std::string(region).c_str(), "%d,%d", &x, &z) == 2);
        const Tile t = load_tile(tiles, x, z);
        const Survey s = survey(t);
        for (const Course& c : s.courses) {
            if (c.way->kind != WayKind::train) {
                continue;
            }
            without += c.way->rail_height.empty() ? 1 : 0;
            const auto height = [&](const Sample& p) { return (c.storey == 0 ? s.land.near(column(p.at.x), column(p.at.z)) : p.base) + p.raise; };
            const auto off = [&](const Sample& p) { return std::max(std::abs(p.at.x - (x + 0.5) * region_size), std::abs(p.at.z - (z + 0.5) * region_size)) - region_size / 2.0; };
            for (std::size_t i = 0; i < c.samples.size(); ++i) {
                const Sample& a = c.samples[i];
                if (off(a) > 24) {
                    continue;  // here only the neighbour builds
                }
                if (i + 1 < c.samples.size()) {
                    const float run = c.samples[i + 1].s - a.s;
                    ++places;
                    if (std::abs(height(c.samples[i + 1]) - height(a)) > run * kSteepest + 0.05f && ++steep <= 5) {
                        std::println("  too steep at {:.0f} {:.0f} on way {}", a.at.x, a.at.z, c.way->id);
                    }
                }
                if (std::abs(off(a)) < 24) {
                    const auto [there, fresh] = at_border.try_emplace({c.way->id, static_cast<int>(a.s * 4)}, height(a));
                    if (!fresh) {
                        ++compared;
                        apart += std::abs(there->second - height(a)) > 0.05f ? 1 : 0;
                    }
                }
            }
        }
    }
    std::println("  {} places on real tracks, {} too steep; {} compared at borders, {} apart; {} ways without a height", places, steep, compared, apart, without);
    CHECK(steep == 0);
    CHECK(apart == 0);
    CHECK(without == 0);
}

}  // namespace

// rails_test [TILES X,Z...]
int main(int count, char** words) {
    heights();
    station();
    crossing();
    lone_bridge();
    street_near_mouth();
    street_over_tunnel();
    file();
    if (count > 2) {
        real_tracks(words[1], {words + 2, words + count});
    }
    std::println("rails_test passed");
}
