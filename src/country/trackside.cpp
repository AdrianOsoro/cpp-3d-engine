#include "country/trackside.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <vector>

#include "country/terminus.hpp"
#include "country/train.hpp"

namespace {

constexpr int kMastEvery = 26;
constexpr double kMast = 7.5;            // from the middle of the railway to its masts
constexpr int kSignalEvery = 156;        // a whole number of masts, so signals hang on them
constexpr int kMileEvery = 100;
constexpr int kHutEvery = 230;
constexpr double kStop = 11;             // from the rails to where cars wait
constexpr double kPost = 5.6;            // from the middle of a road to its crossing posts
constexpr int kBarHeight = 2;            // above the road
constexpr double kDeckHalf = 7;          // of a level crossing, along the road

class Trackside {
public:
    Trackside(World& world, const Atlas& atlas, const Map<float>& height, const RoadLayers& layers) : w_(world), atlas_(atlas), height_(height), layers_(layers) {
        brick_ = w_.mix({{"bricks", 5}, {"granite", 1}});
    }

    void run() {
        tracks();
        for (const auto& road : layers_.roads) {
            if (road->kind != RoadKind::rail) {
                continue;
            }
            overhead_line(*road);
            beside_the_line(*road);
            trusses(*road);
            for (const auto& other : layers_.roads) {
                if (other->kind == RoadKind::paved) {
                    for (const LevelCrossing& crossing : level_crossings(*road, *other)) {
                        crossing_posts(crossing, *other);
                    }
                }
            }
        }
    }

private:
    struct Place {
        int x, y, z;
    };
    static Place place(const RoadPoint& p, double side, double up) {
        return {static_cast<int>(std::floor(p.x - p.along_z * side)), static_cast<int>(std::floor(p.height)) + static_cast<int>(up), static_cast<int>(std::floor(p.z + p.along_x * side))};
    }
    void set(const Place& at, std::string_view state) { w_.set(at.x, at.y, at.z, w_.id(state)); }
    bool inside(const Place& at) const { return Map<int>::inside(at.x - w_.x0(), at.z - w_.z0()); }
    int land(const Place& at) const { return inside(at) ? static_cast<int>(height_(at.x - w_.x0(), at.z - w_.z0())) : bottom_y; }
    // No road within this many blocks.
    bool clear(const Place& at, float margin) const {
        if (!inside(at)) {
            return true;  // another region decides, and nothing is written here
        }
        const int x = at.x - w_.x0(), z = at.z - w_.z0();
        return (layers_.minor(x, z).point == nullptr || layers_.minor(x, z).out > margin) && (layers_.freeway(x, z).point == nullptr || layers_.freeway(x, z).out > margin);
    }

    // Column by column, so the rails stay unbroken in curves: each running rail takes one column for every block along
    // the line's main direction.
    void tracks() {
        const BlockId sleeper = w_.id("spruce_planks"), rail = w_.id("polished_deepslate_slab[type=bottom]"), raised = w_.id("polished_deepslate"), lift = w_.id("andesite_slab[type=bottom]"),
                      deck = w_.id("spruce_slab[type=bottom]"), deck_raised = w_.id("spruce_planks");
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const RoadCell& cell = layers_.rail(x, z);
                if (cell.point == nullptr || cell.out > -1 || in_terminus(*cell.road, cell.point->travelled)) {
                    continue;
                }
                const RoadPoint& p = *cell.point;
                const RoadCell& road = layers_.minor(x, z);
                const bool shared = road.point != nullptr && road.out <= 0 && std::abs(road.point->height - p.height) < 3;
                const int gx = w_.x0() + x, gz = w_.z0() + z, y = static_cast<int>(std::floor(p.height));
                const double a = std::abs(cell.side), off = a - kMainTrack, reach = 0.5 * std::max(std::abs(p.along_x), std::abs(p.along_z));
                const bool half = p.height - y >= 0.5;
                const double from_rail = std::abs(off) - 1;
                const bool on_rail = from_rail >= -reach && from_rail < reach;
                if (shared) {
                    if (a > kDeckHalf) {
                        continue;
                    }
                    w_.set(gx, y, gz, raised);
                    w_.set(gx, y + 1, gz, half ? (on_rail ? raised : deck_raised) : on_rail ? rail : deck);
                    w_.set(gx, y + 2, gz, air);
                    continue;
                }
                if (static_cast<int>(std::floor(p.travelled)) % 2 == 0 && std::abs(off) < 2.6) {
                    w_.set(gx, y, gz, sleeper);
                }
                if (on_rail) {
                    w_.set(gx, y + 1, gz, half ? raised : rail);
                } else if (half) {
                    w_.set(gx, y + 1, gz, lift);
                }
            }
        }
    }

    // Masts on both sides carry a wire over each track. In tunnels it hangs from the roof.
    void overhead_line(const Highway& road) {
        for (std::size_t i = 0; i < road.points.size(); ++i) {
            const RoadPoint& p = road.points[i];
            if (in_terminus(road, p.travelled)) {
                continue;
            }
            const std::string wire = std::abs(p.along_x) > std::abs(p.along_z) ? "iron_chain[axis=x]" : "iron_chain[axis=z]";
            for (const double track : {-kMainTrack, kMainTrack}) {
                set(place(p, track, kContactWire), wire);
            }
            const auto n = static_cast<int>(i);
            if (n % kMastEvery != kMastEvery / 2) {
                continue;
            }
            if (p.carried == Carried::tunnel) {
                for (const double track : {-kMainTrack, kMainTrack}) {
                    set(place(p, track, kContactWire + 1), "iron_bars");
                }
                continue;
            }
            const bool signal = n % kSignalEvery == kMastEvery / 2;
            for (const double side : {-kMast, kMast}) {
                Place at = place(p, side, 1);
                if (!clear(at, 1)) {
                    continue;
                }
                const int top = at.y + kContactWire;
                for (; at.y <= top; ++at.y) {
                    set(at, at.y < top - kContactWire + 2 ? "smooth_stone" : "light_gray_concrete");
                }
                // An arm out to the wire, with a strut below it.
                for (double in = kMast - 0.5; in >= kMainTrack - 0.5; in -= 0.5) {
                    set(place(p, std::copysign(in, side), kContactWire + 1), "smooth_stone_slab[type=bottom]");
                }
                set(place(p, std::copysign(kMast - 1, side), kContactWire), "iron_bars");
                if (signal) {
                    signal_head(p, side);
                }
            }
        }
    }

    // Trains keep to the left, like all traffic here, so each signal faces the ones that come towards it on its own side.
    void signal_head(const RoadPoint& p, double side) {
        RoadPoint front = p;
        const double way = side > 0 ? 1 : -1;
        front.x += p.along_x * way;
        front.z += p.along_z * way;
        const bool clear_ahead = hash_at(atlas_.seed(), static_cast<int>(p.x), 3, static_cast<int>(p.z)) % 3 != 0;
        set(place(front, side, 6), "black_concrete");
        set(place(front, side, 5), clear_ahead ? "lime_concrete" : "black_concrete");
        set(place(front, side, 4), clear_ahead ? "black_concrete" : "red_concrete");
        set(place(front, side, 3), "black_concrete");
    }

    void beside_the_line(const Highway& road) {
        for (std::size_t i = 0; i < road.points.size(); ++i) {
            const RoadPoint& p = road.points[i];
            const auto n = static_cast<int>(i);
            if (p.carried != Carried::ground || in_terminus(road, p.travelled)) {
                continue;
            }
            if (n % kMileEvery == 50) {
                const Place at = place(p, 8.5, 1);
                if (clear(at, 1)) {
                    set(at, "smooth_quartz");
                    set({at.x, at.y + 1, at.z}, "black_concrete");
                    set({at.x, at.y + 2, at.z}, "smooth_quartz_slab[type=bottom]");
                }
            }
            if (n % kHutEvery == 120) {
                hut(p, hash_at(atlas_.seed(), n, 4, static_cast<int>(p.x + p.z)) % 2 == 0 ? 13 : -13);
            }
        }
    }

    // A platelayers' hut: brick, with a slate roof, a chimney and tools by the door.
    void hut(const RoadPoint& p, double side) {
        const Place middle = place(p, side, 0);
        for (int x = -3; x <= 3; ++x) {
            for (int z = -3; z <= 3; ++z) {
                const Place at{middle.x + x, middle.y, middle.z + z};
                if (!inside(at) || !clear(at, 2) || std::abs(land(at) - middle.y) > 2) {
                    return;  // it stays clear of borders, since both regions would have to agree
                }
            }
        }
        const Dir to_track = [&] {
            const double tx = p.along_z * side, tz = -p.along_x * side;
            return std::abs(tx) > std::abs(tz) ? (tx > 0 ? Dir::east : Dir::west) : (tz > 0 ? Dir::south : Dir::north);
        }();
        const Plot hut(w_, middle.x, middle.y, middle.z, to_track);
        for (int u = -3; u <= 3; ++u) {
            for (int v = -3; v <= 3; ++v) {
                const bool roofed = std::abs(u) <= 2;
                for (int h = -3; h <= 0; ++h) {
                    hut.put(u, h, v, h == 0 && !roofed ? "coarse_dirt" : "cobblestone");
                }
                hut.box(u, 1, v, u, 7, v, air);
                if (roofed && std::abs(v) <= 2) {
                    const bool wall = std::abs(u) == 2 || std::abs(v) == 2;
                    for (int h = 1; h <= 3; ++h) {
                        if (wall) {
                            hut.put(u, h, v, u == 0 && std::abs(v) == 2 && h == 2 ? Mix(w_.id("glass")) : std::abs(u) == 2 && std::abs(v) == 2 ? Mix(w_.id("stone_bricks")) : brick_);
                        }
                    }
                    if (wall && std::abs(v) == 2) {
                        hut.put(u, 4, v, brick_);
                    }
                }
            }
        }
        for (int v = -3; v <= 3; ++v) {
            for (int k = 0; k < 3; ++k) {
                hut.put(3 - k, 4 + k, v, hut.facing("deepslate_tile_stairs", Way::back, "half=bottom"));
                hut.put(-3 + k, 4 + k, v, hut.facing("deepslate_tile_stairs", Way::ahead, "half=bottom"));
            }
            hut.put(0, 6, v, "deepslate_tiles");
            if (std::abs(v) == 2) {
                hut.box(-1, 5, v, 1, 5, v, brick_);
            }
        }
        hut.put(2, 1, 0, hut.facing("spruce_door", Way::back, "half=lower,hinge=left,open=false,powered=false"));
        hut.put(2, 2, 0, hut.facing("spruce_door", Way::back, "half=upper,hinge=left,open=false,powered=false"));
        hut.box(-1, 5, -1, -1, 8, -1, "bricks");
        hut.put(-1, 1, -1, "furnace[facing=north,lit=false]");
        hut.put(-1, 1, 1, "crafting_table");
        hut.put(0, 3, 0, "lantern[hanging=true]");
        hut.put(3, 1, 2, "barrel[facing=up,open=false]");
    }

    // Long bridges over water: steel girders on both sides, tied together over the wires.
    void trusses(const Highway& road) {
        constexpr int kPanel = 8, kChord = 7, kPortal = 11;
        constexpr std::size_t kShortest = 24;
        const std::size_t n = road.points.size();
        std::vector<int> panel(n, -1);  // blocks from the start of its span
        for (std::size_t i = 0; i < n;) {
            std::size_t end = i;
            while (end < n && road.points[end].carried == Carried::bridge && atlas_.ground(road.points[end].x, road.points[end].z) < sea_level) {
                ++end;
            }
            if (end - i >= kShortest) {
                for (std::size_t k = i; k < end; ++k) {
                    panel[k] = static_cast<int>(road.points[k].travelled - road.points[i].travelled);
                }
            }
            i = std::max(end, i + 1);
        }
        const BlockId steel = w_.id("red_terracotta"), brace = w_.id("polished_granite_slab[type=bottom]");
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                const RoadCell& cell = layers_.rail(x, z);
                if (cell.road != &road || cell.out > 0) {
                    continue;
                }
                const int u = panel[static_cast<std::size_t>(cell.point - road.points.data())];
                if (u < 0) {
                    continue;
                }
                const int y = static_cast<int>(std::floor(cell.point->height)), gx = w_.x0() + x, gz = w_.z0() + z, in = u % (2 * kPanel);
                const double a = std::abs(cell.side);
                if (a > half_width_of(RoadKind::rail) - 1) {
                    const int diagonal = 1 + (in < kPanel ? in : 2 * kPanel - 1 - in) * (kChord - 1) / (kPanel - 1);
                    for (int h = 1; h <= (u % kPanel == 0 ? kPortal : kChord); ++h) {
                        if (h == 1 || h == kChord || h == diagonal || u % kPanel == 0) {
                            w_.set(gx, y + h, gz, steel);
                        } else {
                            w_.set(gx, y + h, gz, air);
                        }
                    }
                } else if (u % kPanel == 0) {
                    w_.set(gx, y + kPortal, gz, steel);
                } else if (std::abs(std::abs(a - 4) - std::abs(in % kPanel - kPanel / 2)) < 0.7) {
                    w_.set(gx, y + kPortal, gz, brace);
                }
            }
        }
    }

    // Two posts with lights and a white cross, on each side of the rails, and a line to stop at.
    void crossing_posts(const LevelCrossing& crossing, const Highway& road) {
        for (const int way : {-1, 1}) {
            // The point where cars wait that go `way` along the road.
            const RoadPoint* stop = nullptr;
            for (const RoadPoint& p : road.points) {
                const double before = ((crossing.x - p.x) * p.along_x + (crossing.z - p.z) * p.along_z) * way;
                if (std::hypot(p.x - crossing.x, p.z - crossing.z) < kStop * 2 && std::abs(before - kStop) < 0.7) {
                    stop = &p;
                    break;
                }
            }
            if (stop == nullptr) {
                continue;
            }
            for (const double side : {-kPost, kPost}) {
                Place at = place(*stop, side, 1);
                const int top = at.y + 2;
                for (at.y = std::min(at.y, land(at) + 1); at.y < top; ++at.y) {
                    set(at, "smooth_stone");
                }
                const bool arriving = side * way * kDrivingSide > 0;
                set(at, arriving ? "red_concrete" : "light_gray_concrete");
                set({at.x, top + 1, at.z}, "white_concrete");
                set({at.x, top + 2, at.z}, "redstone_lamp[lit=false]");
            }
            for (double side = 0.5; side <= 3.6; side += 0.5) {
                set(place(*stop, kDrivingSide * way * side, 0), "white_concrete");
            }
        }
    }

    World& w_;
    const Atlas& atlas_;
    const Map<float>& height_;
    const RoadLayers& layers_;
    Mix brick_;
};

}  // namespace

std::vector<LevelCrossing> level_crossings(const Highway& rails, const Highway& road) {
    std::vector<LevelCrossing> found;
    if (rails.x1 < road.x0 || road.x1 < rails.x0 || rails.z1 < road.z0 || road.z1 < rails.z0) {
        return found;
    }
    for (std::size_t i = 1; i + 1 < road.points.size(); ++i) {
        const RoadPoint& p = road.points[i];
        std::size_t best = 0;
        double least = 1.5;
        for (std::size_t k = 0; k < rails.points.size(); ++k) {
            if (const double away = std::hypot(rails.points[k].x - p.x, rails.points[k].z - p.z); away < least) {
                least = away;
                best = k;
            }
        }
        const RoadPoint& r = rails.points[best];
        if (least >= 1.5 || r.carried != Carried::ground || p.carried != Carried::ground || std::abs(r.height - p.height) > 2) {
            continue;
        }
        if (!found.empty() && std::hypot(found.back().x - r.x, found.back().z - r.z) < 12) {
            continue;  // the next point of the same crossing
        }
        LevelCrossing crossing{r.x, r.z, static_cast<int>(std::floor(r.height)), best, i, {}};
        for (const int way : {-1, 1}) {
            // Towards the side on which the arriving cars drive.
            const double sx = -p.along_z * way * kDrivingSide, sz = p.along_x * way * kDrivingSide;
            crossing.bars[way > 0 ? 1 : 0] = {static_cast<int>(std::floor(r.x - p.along_x * way * kStop + sx * kPost)), crossing.height + 1 + kBarHeight,
                                              static_cast<int>(std::floor(r.z - p.along_z * way * kStop + sz * kPost)), -sx, -sz, static_cast<int>(kPost)};
        }
        found.push_back(crossing);
    }
    return found;
}

void build_trackside(World& world, const Atlas& atlas, const Map<float>& height, const RoadLayers& layers) { Trackside(world, atlas, height, layers).run(); }
