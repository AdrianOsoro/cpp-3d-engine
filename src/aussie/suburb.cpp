#include "aussie/suburb.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>

#include "aussie/area.hpp"
#include "aussie/homes.hpp"
#include "aussie/kit.hpp"
#include "country/props.hpp"

namespace aussie {

namespace {

// Across the site, counted from its front. The outer side of the first street has no houses.
constexpr int kVerge = 2, kRoad = 8, kStrip = 3, kPath = 2;
constexpr int kStreetMiddle = kVerge + kRoad / 2;
constexpr int kFirstLots = kVerge + kRoad + kStrip + kPath;  // 15
constexpr int kSecondLots = kFirstLots + kLotDepth;          // 49
constexpr int kSecondPath = kSecondLots + kLotDepth;         // 83
constexpr int kSecondRoad = kSecondPath + kPath + kStrip;    // 88
constexpr int kPark = kSecondRoad + kRoad + kStrip + kPath;  // 101
constexpr int kSideLots = kVerge + kRoad + kStrip + 1;       // from either end of the site: 14
constexpr int kSuburbs = 2 * region_size + region_size / 3;  // how far from the middle of Melbourne they reach

// The front of the plan is a long side. If the road passes a short side, a cross street is nearest to it.
struct Frame {
    Plot plot;
    int length, width;
};
Dir front_of(const Site& site) {
    const bool along_x = site.width() >= site.depth();
    const bool front_is_long = along_x == (dz(site.front) != 0);
    return front_is_long ? site.front : turn(site.front, 1);
}
Frame frame_of(World& world, const Site& site) {
    const Dir front = front_of(site), ahead = turn(front, 1);
    const int x = front == Dir::north || front == Dir::west ? site.x0 : site.x1;
    const int z = front == Dir::north || front == Dir::east ? site.z0 : site.z1;
    return {Plot(world, x, site.ground, z, ahead), std::max(site.width(), site.depth()), std::min(site.width(), site.depth())};
}

class Suburb {
public:
    Suburb(World& world, const Atlas& atlas, const Site& site) : w_(world), atlas_(atlas), site_(site), f_(frame_of(world, site)), p_(f_.plot), rng_(site.seed) {
        count_ = (f_.length - 2 * kSideLots) / kFrontage;
        end_ = kSideLots + count_ * kFrontage;
    }

    void build() {
        w_.biomes.fill(site_.x0 - w_.x0(), site_.z0 - w_.z0(), site_.x1 - w_.x0(), site_.z1 - w_.z0(), biome::Kind::suburb);
        p_.box(0, 0, 0, f_.length - 1, 0, f_.width - 1, "grass_block[snowy=false]");
        streets();
        for (int i = 0; i < count_; ++i) {
            home(i, true);
            home(i, false);
        }
        reserve();
        poles(kFirstLots - kPath - 1, Way::left);
        poles(kSecondRoad + kRoad, Way::left);
        street_trees();
        park();
        for (const Drive& drive : drives_of(atlas_, site_)) {
            pave(drive);
        }
    }

private:
    bool on_ring(int u, int v) const {
        const int last = f_.length - 1, far = kSecondRoad + kRoad - 1;
        const bool within = u >= kVerge && u <= last - kVerge && v >= kVerge && v <= far;
        return within && (v < kVerge + kRoad || v >= kSecondRoad || u < kVerge + kRoad || u > last - kVerge - kRoad);
    }

    void streets() {
        const Mix asphalt = w_.mix({{"gray_concrete", 7}, {"cyan_terracotta", 1}});
        const Mix walk = w_.mix({{"smooth_stone", 6}, {"light_gray_concrete", 1}});
        const int last = f_.length - 1;
        for (int v = 0; v < kPark; ++v) {
            for (int u = 0; u <= last; ++u) {
                const bool path_v = v == kFirstLots - 1 || v == kFirstLots - 2 || v == kSecondPath || v == kSecondPath + 1;
                const bool path_u = u == kSideLots - 1 || u == end_ || u == end_ + 1 || u == kSideLots - 2;
                if (on_ring(u, v)) {
                    p_.put(u, 0, v, asphalt);
                    const bool kerb = !on_ring(u - 1, v) || !on_ring(u + 1, v) || !on_ring(u, v - 1) || !on_ring(u, v + 1);
                    if (kerb) {
                        p_.put(u, 0, v, "light_gray_concrete");
                    }
                } else if ((path_v && u >= kSideLots - 2 && u <= end_ + 1) || (path_u && v >= kFirstLots - 2 && v <= kSecondPath + 1)) {
                    p_.put(u, 0, v, walk);
                }
            }
        }
        for (int u = kSideLots - 2; u <= end_ + 1; ++u) {
            p_.box(u, 0, kPark - kPath, u, 0, kPark - 1, walk);
        }
        // A low hedge keeps the first street apart from the paddocks, and leaves the drives their gaps.
        for (int u = 0; u <= last; ++u) {
            if (unit_at(0xc1, p_.x(u, 0), 0, p_.z(u, 0)) < 0.8) {
                p_.put(u, 1, 0, "azalea_leaves[persistent=true]");
            }
        }
    }

    Plot lot(int i, bool first) const {
        const int u0 = kSideLots + i * kFrontage;
        return first ? p_.at(u0 + kFrontage - 1, 0, kFirstLots, Way::right) : p_.at(u0, 0, kSecondPath - 1, Way::left);
    }
    // Neighbours put their driveways together now and then, so the pattern does not tick like a clock.
    bool flipped(int i, bool first) const { return unit_at(site_.seed, i, first ? 1 : 2, 7) < 0.5; }

    void home(int i, bool first) {
        static constexpr std::array kStyles{Style::veneer, Style::weatherboard, Style::veneer, Style::bungalow, Style::veneer, Style::federation, Style::townhouse};
        const Plot plot = lot(i, first);
        const auto turn = static_cast<std::size_t>(i * (first ? 3 : 5)) + site_.seed % kStyles.size() + (first ? 0 : 2);
        Yard yard;
        yard.fence_right = i == (first ? 0 : count_ - 1);
        yard.fence_back = first;
        yard.pool = rng_.chance(0.3);
        const bool other = flipped(i, first);
        build_home(plot, kStyles[turn % kStyles.size()], other, yard, Rng(rng_.bits()));
        // The driveway goes on over the footpath and the nature strip.
        const Side s(plot, kFrontage, other);
        for (int u = -(kPath + kStrip); u < 0; ++u) {
            s.box(u, 0, kDriveFrom, u, 0, kDriveTo, "light_gray_concrete");
        }
    }

    // Land left over at the far end: a pocket of lawn with a gum tree older than the street.
    void reserve() {
        const int from = end_ + kPath, to = f_.length - 1 - kVerge - kRoad - 1;
        if (to - from >= 5) {
            for (const int v : {kFirstLots + 12, kSecondLots + 14}) {
                grow(w_, p_.x((from + to) / 2, v), p_.y() + 1, p_.z((from + to) / 2, v), Plant::blue_gum, Rng(rng_.bits()));
            }
            bench(p_.at(from + 1, 0, kFirstLots + 24, Way::ahead));
        }
        for (int v = kFirstLots; v < kSecondPath; ++v) {
            for (int u = from; u <= to; ++u) {
                if (p_.get(u, 1, v) == air && rng_.chance(0.15)) {
                    p_.put(u, 1, v, "short_grass");
                }
            }
        }
    }

    // Timber poles carry the wires, and every second one a street light over the road.
    void poles(int v, Way to_road) {
        constexpr int kHigh = 9;
        const int across = to_road == Way::left ? -1 : 1;
        const std::string wire = p_.axis("iron_chain", Way::ahead);
        for (int i = 0; i <= count_; ++i) {
            const int u = kSideLots + i * kFrontage - (i == count_ ? 1 : 0);
            p_.box(u, 1, v, u, kHigh, v, "stripped_dark_oak_log[axis=y]");
            for (int side = -1; side <= 1; side += 2) {
                p_.put(u, kHigh, v + side, slab("dark_oak", true));
            }
            if (i % 2 == 0) {
                p_.put(u, 6, v + across, slab("smooth_stone", true));
                p_.put(u, 6, v + 2 * across, slab("smooth_stone", true));
                p_.put(u, 5, v + 2 * across, "pearlescent_froglight[axis=y]");
            }
            if (i % 4 == 1) {
                p_.box(u, 7, v - across, u, 8, v - across, "light_gray_concrete");  // a transformer
            }
        }
        for (int u = kSideLots; u < end_; ++u) {
            for (const int side : {-1, 1}) {
                if (p_.get(u, kHigh + 1, v + side) == air) {
                    p_.put(u, kHigh + 1, v + side, wire);
                }
            }
        }
    }

    void street_trees() {
        static constexpr std::array kTrees{Plant::street_tree, Plant::bottlebrush, Plant::street_tree, Plant::bottlebrush, Plant::wattle};
        for (const bool first : {true, false}) {
            const int v = first ? kFirstLots - kPath - 2 : kSecondPath + kPath + 1;
            const Plant kind = kTrees[hash_at(site_.seed, first ? 1 : 0, 5, 5) % kTrees.size()];
            for (int i = 0; i < count_; ++i) {
                // In the middle of the frontage, away from every driveway.
                const int u = kSideLots + i * kFrontage + kFrontage / 2;
                if (rng_.chance(0.8)) {
                    grow(w_, p_.x(u, v), p_.y() + 1, p_.z(u, v), kind, Rng(rng_.bits()));
                }
            }
        }
    }

    void park() {
        const int deep = f_.width - kPark;
        if (deep < 17) {
            return;
        }
        int u = kSideLots;
        playground(u);
        u += 24;
        if (end_ - u >= 34) {
            netball(u);
            u += 36;
        }
        if (end_ - u >= 18) {
            cricket_nets(u);
            u += 20;
        }
        for (; u + 6 < end_; u += 11) {
            const Plant kind = rng_.chance(0.5) ? Plant::blue_gum : rng_.chance(0.5) ? Plant::ghost_gum : Plant::wattle;
            const int v = kPark + rng_.pick(5, deep - 7);
            grow(w_, p_.x(u + 3, v), p_.y() + 1, p_.z(u + 3, v), kind, Rng(rng_.bits()));
        }
    }

    // Tanbark, a slide on a tower, swings, and a shelter with a barbecue.
    void playground(int u0) {
        const Plot g = p_.at(u0, 0, kPark + 2);
        const Mix bark = w_.mix({{"podzol[snowy=false]", 3}, {"coarse_dirt", 2}, {"rooted_dirt", 1}});
        g.box(0, 0, 0, 12, 0, 12, "spruce_planks");
        g.box(1, 0, 1, 11, 0, 11, bark);
        for (const auto& [u, v] : {std::pair{2, 2}, {4, 2}, {2, 4}, {4, 4}}) {
            g.box(u, 1, v, u, 6, v, "red_concrete");
        }
        g.box(2, 3, 2, 4, 3, 4, "yellow_concrete");
        g.box(2, 7, 2, 4, 7, 4, "blue_concrete");
        g.put(3, 8, 3, "blue_concrete");
        for (int h = 1; h <= 3; ++h) {
            g.put(3, h, 1, g.facing("ladder", Way::left, "waterlogged=false"));
        }
        g.put(3, 4, 4, "air");
        for (int k = 0; k < 3; ++k) {  // the slide
            g.put(3, 3 - k, 5 + k, g.facing("quartz_stairs", Way::left, "half=bottom,shape=straight,waterlogged=false"));
        }
        // Swings.
        for (const int v : {2, 10}) {
            g.box(9, 1, v, 9, 4, v, "blue_concrete");
        }
        g.box(9, 5, 2, 9, 5, 10, "blue_concrete");
        for (const int v : {4, 6, 8}) {
            for (int h = 2; h <= 4; ++h) {
                g.put(9, h, v, "iron_chain[axis=y,waterlogged=false]");
            }
            g.put(9, 1, v, slab("dark_oak", true));
        }
        const Plot s = g.at(15, 0, 2);
        s.box(0, 0, 0, 5, 0, 5, "smooth_stone");
        for (const auto& [u, v] : {std::pair{0, 0}, {5, 0}, {0, 5}, {5, 5}}) {
            s.box(u, 1, v, u, 3, v, "stripped_spruce_log[axis=y]");
        }
        s.box(0, 4, 0, 5, 4, 5, slab("waxed_oxidized_cut_copper"));
        s.put(2, 4, 2, "pearlescent_froglight[axis=y]");
        picnic_table(s.at(1, 0, 1));
        s.put(4, 1, 4, "bricks");
        s.put(4, 2, 4, "smooth_stone_slab[type=bottom,waterlogged=false]");
        litter_bin(s.at(0, 0, 3));
    }

    // 30 long; the ring stands on a pole without a board.
    void netball(int u0) {
        const Plot g = p_.at(u0, 0, kPark + 1);
        g.box(0, 0, 0, 31, 0, 16, "green_concrete");
        for (int u = 1; u <= 30; ++u) {
            for (int v = 1; v <= 15; ++v) {
                const bool edge = u == 1 || u == 30 || v == 1 || v == 15, third = u == 11 || u == 20;
                const double to_goal = std::min(std::hypot(u - 1, v - 8), std::hypot(u - 30, v - 8));
                const bool circle = std::abs(to_goal - 5) < 0.5, centre = std::abs(std::hypot(u - 15.5, v - 8) - 1) < 0.6;
                g.put(u, 0, v, edge || third || circle || centre ? "white_concrete" : "blue_concrete");
            }
        }
        for (const int u : {1, 30}) {
            const int in = u == 1 ? 1 : -1;
            g.box(u, 1, 8, u, 4, 8, "iron_bars");
            g.put(u + in, 4, 8, g.facing("iron_trapdoor", Way::ahead, "half=top,open=false,powered=false,waterlogged=false"));
        }
        for (const int u : {0, 31}) {
            g.box(u, 1, 0, u, 8, 0, "iron_bars");
            g.put(u, 9, 0, "pearlescent_froglight[axis=y]");
        }
        bench(g.at(12, 0, 17, Way::left));
    }

    void cricket_nets(int u0) {
        const Plot g = p_.at(u0, 0, kPark + 2);
        for (int lane = 0; lane < 3; ++lane) {
            const int v = lane * 4;
            g.box(0, 0, v + 1, 15, 0, v + 3, "green_terracotta");
            for (int u = 0; u <= 9; ++u) {
                g.box(u, 1, v, u, 3, v, "iron_bars");
            }
            for (int k = 1; k <= 3; ++k) {
                g.box(0, 1, v + k, 0, 3, v + k, "iron_bars");
            }
            g.put(2, 1, v + 2, "pale_oak_fence");  // the stumps
            g.box(3, 0, v + 1, 3, 0, v + 3, "white_concrete");
        }
        for (int u = 0; u <= 9; ++u) {
            g.box(u, 1, 12, u, 3, 12, "iron_bars");
        }
    }

    void pave(const Drive& drive) {
        const Mix asphalt = w_.mix({{"gray_concrete", 7}, {"cyan_terracotta", 1}});
        const BlockId dirt = w_.id("dirt"), kerb = w_.id("light_gray_concrete"), white = w_.id("white_concrete"), half = w_.id("polished_deepslate_slab[type=bottom,waterlogged=false]");
        const double length = drive.length(), tx = (drive.bx - drive.ax) / length, tz = (drive.bz - drive.az) / length;
        const double reach = kDriveHalf + 1;
        // Only the last stretch can meet the public road.
        std::vector<RoadPoint> mouth;
        for (const RoadPoint& p : drive.road->points) {
            if (std::hypot(p.x - drive.bx, p.z - drive.bz) < 24) {
                mouth.push_back(p);
            }
        }
        const double road_half = half_width_of(drive.road->kind);
        for (int z = static_cast<int>(std::min(drive.az, drive.bz) - reach) - 1; z <= static_cast<int>(std::max(drive.az, drive.bz) + reach) + 1; ++z) {
            for (int x = static_cast<int>(std::min(drive.ax, drive.bx) - reach) - 1; x <= static_cast<int>(std::max(drive.ax, drive.bx) + reach) + 1; ++x) {
                const double px = x + 0.5 - drive.ax, pz = z + 0.5 - drive.az, along = px * tx + pz * tz, right = px * -tz + pz * tx, off = std::abs(right);
                if (along < kRoad / 2.0 - 1 || along > length || off > kDriveHalf || !Map<int>::inside(x - w_.x0(), z - w_.z0())) {
                    continue;
                }
                double to_road = std::numeric_limits<double>::max();
                for (const RoadPoint& p : mouth) {
                    to_road = std::min(to_road, std::hypot(p.x - x - 0.5, p.z - z - 0.5));
                }
                if (to_road < road_half - 0.5) {
                    continue;
                }
                const double level = drive.level(along);
                const int y = static_cast<int>(std::floor(level + 1e-6));
                // The give-way line lies across the lane that leaves; traffic keeps left.
                const bool give_way = to_road < road_half + 1.5 && to_road >= road_half + 0.5 && right < 0 && (x + z) % 2 == 0;
                w_.box(x, y - 3, z, x, y - 1, z, dirt);
                w_.set(x, y, z, give_way ? white : off > kDriveHalf - 1 && along > kRoad / 2.0 && to_road > road_half + 2 ? kerb : asphalt.at(x, y, z));
                w_.box(x, y + 1, z, x, y + 6, z, air);
                if (level - y >= 0.5) {
                    w_.set(x, y + 1, z, half);
                }
            }
        }
    }

    World& w_;
    const Atlas& atlas_;
    Site site_;
    Frame f_;
    Plot p_;
    Rng rng_;
    int count_ = 0, end_ = 0;
};

}  // namespace

double Drive::length() const { return std::hypot(bx - ax, bz - az); }
double Drive::level(double along) const { return lerp(from, to, smoothstep(10, length() - 6, along)); }

bool wants_suburb(const Site& site) {
    const double x = (site.x0 + site.x1) / 2.0, z = (site.z0 + site.z1) / 2.0;
    return !site.by_sea && std::min(site.width(), site.depth()) >= kPark && here(x, z) && from_melbourne(x, z) < kSuburbs;
}

std::vector<Drive> drives_of(const Atlas& atlas, const Site& site) {
    const int rx = static_cast<int>(std::floor(static_cast<double>(site.x0) / region_size)), rz = static_cast<int>(std::floor(static_cast<double>(site.z0) / region_size));
    const auto roads = atlas.roads(rx, rz);
    const auto built = atlas.built_up(rx, rz);
    const Dir back = opposite(front_of(site));
    constexpr double kLongest = 170, kSteepest = 0.24, kClear = 9, kCorner = 16, kEdge = 14, kApart = 60;
    struct Candidate {
        Drive drive;
        double cost;
    };
    std::vector<Candidate> found;
    const auto crosses = [&](const Drive& d) {
        const double length = d.length();
        const auto near_line = [&](double x, double z, double margin) {
            const double along = ((x - d.ax) * (d.bx - d.ax) + (z - d.az) * (d.bz - d.az)) / length;
            const double off = std::abs((x - d.ax) * (d.bz - d.az) - (z - d.az) * (d.bx - d.ax)) / length;
            return along > 0 && along < length - 1 && off < margin;
        };
        for (const auto& road : roads) {
            const double margin = kDriveHalf + half_width_of(road->kind) + 2;
            for (std::size_t i = 0; i < road->points.size(); i += 2) {
                const RoadPoint& p = road->points[i];
                if ((road != d.road || std::hypot(p.x - d.bx, p.z - d.bz) > 22) && near_line(p.x, p.z, margin)) {
                    return true;
                }
            }
        }
        for (double t = 8; t < length; t += 4) {
            const double x = lerp(d.ax, d.bx, t / length), z = lerp(d.az, d.bz, t / length);
            for (const Footprint& f : built) {
                if (x > f.x0 - kClear && x < f.x1 + kClear && z > f.z0 - kClear && z < f.z1 + kClear) {
                    return true;
                }
            }
        }
        return false;
    };
    for (const Dir side : all_dirs) {
        if (side == back) {
            continue;  // the park lies there
        }
        for (const auto& road : roads) {
            if (road->kind != RoadKind::paved && road->kind != RoadKind::dirt) {
                continue;
            }
            for (std::size_t i = 4; i + 4 < road->points.size(); i += 4) {
                const RoadPoint& p = road->points[i];
                if (p.carried != Carried::ground || p.x < rx * region_size + kEdge || p.x > (rx + 1) * region_size - kEdge || p.z < rz * region_size + kEdge || p.z > (rz + 1) * region_size - kEdge) {
                    continue;
                }
                Drive d{0, 0, p.x, p.z, static_cast<double>(site.ground), p.height, road};
                double skew = 0;
                if (dx(side) != 0) {
                    d.ax = dx(side) > 0 ? site.x1 + 1 - kStreetMiddle : site.x0 + kStreetMiddle;
                    d.az = std::clamp(p.z, site.z0 + kCorner, site.z1 - kCorner);
                    skew = std::abs(d.az - p.z);
                } else {
                    d.az = dz(side) > 0 ? site.z1 + 1 - kStreetMiddle : site.z0 + kStreetMiddle;
                    d.ax = std::clamp(p.x, site.x0 + kCorner, site.x1 - kCorner);
                    skew = std::abs(d.ax - p.x);
                }
                const double out = dx(side) != 0 ? (p.x - d.ax) * dx(side) : (p.z - d.az) * dz(side), length = d.length();
                // On a short side the ring ends where the park begins.
                if (dx(side) != 0 || dz(side) != 0) {
                    const Dir front = opposite(back);
                    const double deep = dx(front) != 0 ? (dx(front) > 0 ? site.x1 - d.ax : d.ax - site.x0) : (dz(front) > 0 ? site.z1 - d.az : d.az - site.z0);
                    if (side != front && deep > kSecondRoad - 6) {
                        continue;
                    }
                }
                if (out < 12 || length > kLongest || skew > out * 0.6 || std::abs(d.to - d.from) > kSteepest * (length - 16)) {
                    continue;
                }
                // Meeting the road squarely is worth a detour.
                const double square = std::abs(p.along_x * (d.bx - d.ax) + p.along_z * (d.bz - d.az)) / length;
                if (square > 0.75) {
                    continue;
                }
                found.push_back({d, length + 2 * skew + 60 * square + (road->kind == RoadKind::dirt ? 60 : 0)});
            }
        }
    }
    std::ranges::stable_sort(found, {}, &Candidate::cost);
    std::vector<Drive> chosen;
    for (const Candidate& c : found) {
        const bool apart = std::ranges::none_of(chosen, [&](const Drive& o) {
            return std::hypot(o.ax - c.drive.ax, o.az - c.drive.az) < kApart || std::hypot(o.bx - c.drive.bx, o.bz - c.drive.bz) < kApart;
        });
        if (apart && !crosses(c.drive)) {
            chosen.push_back(c.drive);
            if (chosen.size() == 2) {
                break;
            }
        }
    }
    return chosen;
}

void shape_drives(const World& w, const Atlas& atlas, const Site& site, Map<float>& height, Map<unsigned char>& used, const std::function<bool(int, int)>& near_road) {
    constexpr double kBank = 13;
    for (const Drive& d : drives_of(atlas, site)) {
        const double length = d.length(), tx = (d.bx - d.ax) / length, tz = (d.bz - d.az) / length, reach = kDriveHalf + kBank;
        const int x0 = static_cast<int>(std::min(d.ax, d.bx) - reach) - w.x0(), x1 = static_cast<int>(std::max(d.ax, d.bx) + reach) - w.x0();
        const int z0 = static_cast<int>(std::min(d.az, d.bz) - reach) - w.z0(), z1 = static_cast<int>(std::max(d.az, d.bz) + reach) - w.z0();
        for (int z = std::max(0, z0); z <= std::min(region_size - 1, z1); ++z) {
            for (int x = std::max(0, x0); x <= std::min(region_size - 1, x1); ++x) {
                const double px = w.x0() + x + 0.5 - d.ax, pz = w.z0() + z + 0.5 - d.az, along = px * tx + pz * tz, off = std::abs(px * -tz + pz * tx);
                const bool on_site = w.x0() + x >= site.x0 && w.x0() + x <= site.x1 && w.z0() + z >= site.z0 && w.z0() + z <= site.z1;
                if (on_site || along < 0 || along > length || off > reach || near_road(x, z)) {
                    continue;
                }
                // The slope runs out before the edge of the region, where the neighbour knows nothing of it.
                const double inner = std::min({x, z, region_size - 1 - x, region_size - 1 - z}) / 8.0;
                const double share = smoothstep(kBank, 1, off - kDriveHalf) * std::min(1.0, inner);
                height(x, z) = static_cast<float>(lerp(height(x, z), std::floor(d.level(along) + 1e-6), share));
                if (off <= kDriveHalf + 1.5) {
                    used(x, z) = 1;
                }
            }
        }
    }
}

void build_suburb(World& world, const Atlas& atlas, const Site& site) { Suburb(world, atlas, site).build(); }

}  // namespace aussie
