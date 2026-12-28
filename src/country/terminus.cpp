#include "country/terminus.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "country/groundwork.hpp"
#include "country/halt.hpp"
#include "country/train.hpp"
#include "detail/nature.hpp"

namespace {

constexpr int kOuterTrack = 16;
constexpr int kForecourt = 8;                          // the hall begins here
constexpr int kHallEnd = 27;                           // its back wall
constexpr int kConcourseEnd = kBuffers - 2;
constexpr int kHallHalf = 26;
constexpr int kShedEnd = 104;
constexpr int kWall = 23;                              // the side walls of the train shed
constexpr int kSpring = 9;                             // from the rails to where its roof begins to curve
constexpr int kRise = 13;                              // and from there to the crown
constexpr int kRib = 8;
constexpr int kBridgeAt = 74, kBridgeDeck = 9;         // the footbridge; its deck lies just above the wires
constexpr int kStairHalf = 6;                          // the flight between hall and concourse
constexpr int kPlaza = 14;                             // before the capital's station
constexpr int kDeepest = 44;                           // foundations go down until they meet ground, at most this far

struct Look {
    Mix wall;
    std::string trim, base, stairs, roof, roof_stairs, glass, iron;
};

Look look_of(World& w, Character character) {
    switch (character) {
        case Character::brick:
            return {w.mix({{"bricks", 7}, {"granite", 1}}), "smooth_sandstone", "polished_andesite", "smooth_sandstone_stairs", "deepslate_tiles", "deepslate_tile_stairs", "light_gray_stained_glass", "gray_concrete"};
        case Character::sandstone:
            return {w.mix({{"smooth_sandstone", 5}, {"cut_sandstone", 2}}), "smooth_quartz", "polished_granite", "smooth_quartz_stairs", "mud_bricks", "mud_brick_stairs", "light_blue_stained_glass", "white_concrete"};
        case Character::garden:
            return {w.mix({{"calcite", 4}, {"white_concrete", 2}}), "stripped_oak_wood", "polished_tuff", "oak_stairs", "dark_prismarine", "dark_prismarine_stairs", "lime_stained_glass", "green_terracotta"};
        case Character::old_town:
            return {w.mix({{"stone_bricks", 6}, {"andesite", 1}, {"cracked_stone_bricks", 1}}), "polished_andesite", "deepslate_bricks", "stone_brick_stairs", "deepslate_tiles", "deepslate_tile_stairs", "white_stained_glass", "polished_deepslate"};
        case Character::glass: break;
    }
    return {w.mix({{"smooth_quartz", 6}, {"white_concrete", 2}}), "light_gray_concrete", "polished_andesite", "smooth_quartz_stairs", "gray_concrete", "polished_deepslate_stairs", "light_blue_stained_glass", "white_concrete"};
}

// Tiles and bricks lose their plural in the names of their slabs.
std::string slab_of(std::string name) {
    if (name.ends_with("tiles") || name.ends_with("bricks")) {
        name.pop_back();
    }
    return name + "_slab[type=bottom]";
}

class Builder {
public:
    Builder(World& world, const Terminus& terminus)
        : w_(world), t_(terminus), p_(world, terminus.x, terminus.street, terminus.z, terminus.ahead), look_(look_of(world, terminus.look)), d_(terminus.depth()), covered_(terminus.covered_from()), rng_(terminus.seed) {
        ballast_ = w_.mix({{"andesite", 3}, {"gravel", 3}, {"tuff", 1}});
        paving_ = w_.mix({{"smooth_stone", 4}, {"light_gray_concrete", 2}, {"andesite", 1}});
        floor_ = w_.mix({{"polished_diorite", 3}, {"polished_andesite", 2}});
        masonry_ = w_.mix({{"stone_bricks", 6}, {"andesite", 2}, {"cobblestone", 1}});
        hall_high_ = std::max(17, d_ + 10);
    }

    void run() {
        clear();
        bed();
        tracks();
        platforms();
        concourse();
        shed();
        hall();
        clock_tower();
        footbridge();
        platform_furniture();
        overhead();
        forecourt();
        trains();
    }

private:
    int bed_at(int u) const { return t_.track(u) - t_.street; }
    // Half the width of the ground that belongs to the railway.
    static int half_at(int u) { return u <= kPlatformEnd + 6 ? kWall : std::max(11, static_cast<int>(std::lround(outer_track(u))) + 6); }
    std::string glass() const { return look_.glass; }

    void clear() {
        for (int u = 0; u < kThroatEnd; ++u) {
            const int half = u <= kStationInCity ? kStationHalf : half_at(u) + 1;
            if (u >= covered_) {
                p_.box(u, bed_at(u) + 1, -half + 2, u, bed_at(u) + kTunnelRoof - 1, half - 2, air);
                continue;
            }
            p_.box(u, 1, -half, u, 46, half, air);
            if (u < kStationInCity) {
                for (int v = -half; v <= half; ++v) {
                    p_.put(u, 0, v, w_.id("grass_block[snowy=false]"));
                }
            }
        }
    }

    // Solid from this height down to whatever ground there is.
    void found(int u, int v, int top, const Mix& mix) const {
        for (int h = top; h > top - kDeepest; --h) {
            const BlockId there = p_.get(u, h, v);
            if (h < std::min(top, 0) && there != air && !w_.state(there).contains("water")) {
                break;
            }
            p_.put(u, h, v, mix);
        }
    }

    // The ground under the rails: a walled cutting where they lie below the street, a walled terrace where they lie above.
    void bed() {
        for (int u = kHallEnd + 1; u < kThroatEnd; ++u) {
            const int bed = bed_at(u), half = half_at(u);
            if (u >= covered_) {
                bore(u, bed, half);
                continue;
            }
            for (int v = -half; v <= half; ++v) {
                const bool wall = std::abs(v) == half;
                if (!wall) {
                    for (int h = bed + 1; h <= 0; ++h) {
                        p_.put(u, h, v, air);
                    }
                }
                p_.put(u, bed - 1, v, "stone");
                found(u, v, bed - 2, wall ? masonry_ : Mix(w_.id("stone")));
                p_.put(u, bed, v, ballast_);
                if (wall) {
                    // Piers, and arches between them where the wall is high enough to show.
                    const int top = std::max(bed, 0), low = std::min(bed, 0);
                    for (int h = low - 1; h <= top; ++h) {
                        p_.put(u, h, v, u % 8 == 0 || h == top ? Mix(w_.id("polished_andesite")) : masonry_);
                    }
                    if (u > kShedEnd) {
                        p_.put(u, top + 1, v, u % 8 == 0 ? "stone_bricks" : "stone_brick_wall");
                        if (u % 8 == 0) {
                            p_.put(u, top + 2, v, "stone_brick_slab[type=bottom]");
                        }
                    }
                }
            }
        }
        // The cutting or terrace narrows step by step, so its corners are closed off too.
        for (int u = kPlatformEnd + 7; u < std::min(covered_, kThroatEnd); ++u) {
            for (int v = half_at(u) + 1; v <= half_at(u - 1); ++v) {
                for (const int side : {-1, 1}) {
                    const int bed = bed_at(u);
                    for (int h = std::min(bed, 0) - 1; h <= std::max(bed, 0); ++h) {
                        p_.put(u, h, side * v, masonry_);
                    }
                    p_.put(u, std::max(bed, 0) + 1, side * v, "stone_brick_wall");
                }
            }
        }
    }

    // The wide mouth of a tunnel that narrows to two tracks, with a stone front.
    void bore(int u, int bed, int half) {
        const bool front = u == covered_;
        for (int v = -half - (front ? 5 : 0); v <= half + (front ? 5 : 0); ++v) {
            const int a = std::abs(v);
            p_.put(u, bed, v, ballast_);
            p_.put(u, bed - 1, v, "stone");
            for (int h = bed + 1; h <= bed + kTunnelRoof + (front ? 5 : 1); ++h) {
                const bool open = a < half && h < bed + kTunnelRoof - (a > half - 3 ? 1 : 0);
                if (!open) {
                    p_.put(u, h, v, front && (h == bed + kTunnelRoof + 5 || a == half) ? Mix(w_.id("polished_andesite")) : masonry_);
                }
            }
        }
        if (u % 8 == 0 && !front) {
            for (const int side : {-1, 1}) {
                p_.put(u, bed + 5, side * half, "sea_lantern");
            }
        }
    }

    void tracks() {
        const BlockId sleeper = w_.id("spruce_planks"), rail = w_.id("polished_deepslate_slab[type=bottom]"), raised = w_.id("polished_deepslate"), lift = w_.id("andesite_slab[type=bottom]");
        for (int u = kBuffers; u < kThroatEnd; ++u) {
            const int bed = bed_at(u);
            const bool half = t_.point(u).height - std::floor(t_.point(u).height) >= 0.5;
            const double outer = outer_track(u), turn = std::abs(outer_track(u + 1) - outer);
            const int half_width = half_at(u) - 1;
            if (half) {
                for (int v = -half_width; v <= half_width; ++v) {
                    p_.put(u, bed + 1, v, lift);
                }
            }
            for (const int side : {-1, 1}) {
                for (const double middle : {kMainTrack, outer}) {
                    for (int k = -3; k <= 3; ++k) {
                        const int v = static_cast<int>(std::lround(side * middle)) + k;
                        if (u % 2 == 0 && std::abs(v - side * middle) < 2.6) {
                            p_.put(u, bed, v, sleeper);
                        }
                    }
                }
            }
            for (const int side : {-1, 1}) {
                for (const double middle : {kMainTrack, outer}) {
                    for (const int k : {-1, 1}) {
                        const int v = static_cast<int>(std::lround(side * middle + k));
                        p_.put(u, bed + 1, v, half ? raised : rail);
                    }
                }
            }
            // A lever beside each set of points.
            if (turn > 0 && u == kPlatformEnd + 14) {
                for (const int side : {-1, 1}) {
                    p_.put(u, bed + 1, side * 10, "red_concrete");
                    p_.put(u, bed + 2, side * 10, "polished_deepslate_wall");
                }
            }
        }
        for (const int v : {-kOuterTrack, -4, 4, kOuterTrack}) {
            buffer_stop(p_.at(0, d_, 0), kBuffers + 1, v);
        }
    }

    static bool is_platform(int v) {
        const int a = std::abs(v);
        return (a >= 7 && a <= 13) || (a >= 19 && a < kWall);
    }

    void platforms() {
        const int top = d_ + kTrainFloor;
        for (int u = kConcourseEnd; u <= kPlatformEnd; ++u) {
            for (int v = -kWall + 1; v < kWall; ++v) {
                if (!is_platform(v)) {
                    continue;
                }
                const int a = std::abs(v);
                const bool edge = a == 7 || a == 13 || a == 19, warning = a == 8 || a == 12 || a == 20;
                p_.put(u, d_, v, "stone");
                p_.put(u, d_ + 1, v, edge ? "bricks" : "stone");
                p_.put(u, top, v, edge ? Mix(w_.id("smooth_quartz")) : warning ? Mix(w_.id("yellow_concrete")) : paving_);
            }
        }
        // Each platform ends in a slope that staff walk down.
        for (int v = -kWall + 1; v < kWall; ++v) {
            if (is_platform(v)) {
                p_.put(kPlatformEnd + 1, d_ + 1, v, "stone_bricks");
                p_.put(kPlatformEnd + 1, d_ + 2, v, p_.facing("stone_brick_stairs", Way::back, "half=bottom"));
                p_.put(kPlatformEnd + 2, d_ + 1, v, p_.facing("stone_brick_stairs", Way::back, "half=bottom"));
            }
        }
    }

    void concourse() {
        const int top = d_ + kTrainFloor;
        for (int u = kHallEnd; u <= kConcourseEnd; ++u) {
            for (int v = -kWall + 1; v < kWall; ++v) {
                p_.box(u, d_, v, u, top - 1, v, "stone");
                p_.put(u, top, v, u == kConcourseEnd && !is_platform(v) ? Mix(w_.id("yellow_concrete")) : floor_);
            }
        }
        // Ticket gates at the head of the platforms, a row of posts with gaps between them.
        for (int v = -kWall + 1; v < kWall; ++v) {
            if (is_platform(v)) {
                p_.put(kConcourseEnd - 1, top + 1, v, std::abs(v) % 2 == 1 ? "iron_block" : "air");
            } else {
                p_.put(kConcourseEnd, top + 1, v, "iron_bars");
            }
        }
        // Two shops on each side of the way in, and the board that says when trains leave.
        for (const int side : {-1, 1}) {
            kiosk(p_.at(kHallEnd + 1, top, side > 0 ? 10 : -10, Way::ahead), side, side > 0 ? "orange" : "cyan");
        }
        for (int v = -8; v <= 8; ++v) {
            for (int h = 5; h <= 8; ++h) {
                const bool rim = h == 5 || h == 8 || std::abs(v) == 8;
                const bool lit = !rim && hash_at(t_.seed, v, h, 1) % 3 != 0;
                p_.put(kHallEnd + 3, top + h, v, rim ? "gray_concrete" : lit ? (std::abs(v) > 5 ? "white_concrete" : "ochre_froglight[axis=y]") : "black_concrete");
            }
            if (std::abs(v) == 7) {
                p_.box(kHallEnd + 3, top + 9, v, kHallEnd + 3, d_ + kSpring + 8, v, "iron_chain[axis=y]");
            }
        }
    }

    // Counter towards the concourse, goods behind it.
    void kiosk(const Plot& k, int side, const std::string& colour) const {
        for (int u = 0; u <= 5; ++u) {
            for (int n = 0; n <= 9; ++n) {
                const int v = side * n;
                const bool back = u == 0, end = n == 0 || n == 9, front = u == 5;
                for (int h = 1; h <= 3; ++h) {
                    k.put(u, h, v, back || end ? (h == 2 && end && u % 2 == 0 && u > 0 ? "glass" : look_.trim) : front && h == 1 && n != 5 ? "stripped_spruce_wood" : "air");
                }
                k.put(u, 4, v, front ? colour + "_concrete" : (u + n) % 3 == 0 ? "sea_lantern" : look_.trim);
                if (front) {
                    k.put(u + 1, 4, v, colour + (n % 2 == 0 ? "_wool_slab[type=bottom]" : "_wool_slab[type=bottom]"));
                }
            }
        }
        static constexpr std::array kGoods{"bookshelf", "barrel[facing=up,open=false]", "chiseled_bookshelf[facing=north,slot_0_occupied=true,slot_1_occupied=true,slot_2_occupied=false,slot_3_occupied=true,slot_4_occupied=true,slot_5_occupied=true]", "melon", "pumpkin", "smoker[facing=north,lit=false]"};
        for (int n = 1; n <= 8; ++n) {
            k.put(1, 1, side * n, kGoods[static_cast<std::size_t>(hash_at(t_.seed, n, side, 4) % kGoods.size())]);
            if (n % 3 != 0) {
                k.put(1, 2, side * n, n % 2 == 0 ? "potted_red_tulip" : "lantern[hanging=false]");
            }
        }
    }

    // The height of the roof's skin over v.
    static double arch(double v) { return kRise * std::sqrt(std::max(0.0, 1 - v * v / ((kWall + 0.5) * (kWall + 0.5)))); }

    void shed() {
        const Mix iron(w_.id(look_.iron)), roof(w_.id(look_.roof)), pane(w_.id(glass())), clear_pane(w_.id("glass"));
        for (int u = kHallEnd + 1; u <= kShedEnd; ++u) {
            const bool rib = u % kRib == 0 || u == kShedEnd;
            for (const int side : {-1, 1}) {
                // Side walls with tall round-headed windows between piers.
                const int v = side * kWall, from = std::min(bed_at(u), 0);
                for (int h = from; h <= d_ + kSpring; ++h) {
                    const int over = h - std::max(d_ + kTrainFloor, 0), across = std::abs(u % kRib - kRib / 2);
                    const bool window = over >= 2 && h < d_ + kSpring - 1 && across <= 2 && !(across == 2 && h == d_ + kSpring - 2);
                    p_.put(u, h, v, across == 4 ? Mix(w_.id(look_.trim)) : window ? pane : h <= 1 ? Mix(w_.id(look_.base)) : look_.wall);
                }
                if (u % kRib == 0) {
                    // Buttresses outside, and iron columns that carry the ribs inside.
                    for (int h = std::min(0, d_); h <= d_ + kSpring; ++h) {
                        if (h > 0) {
                            p_.put(u, h, side * (kWall + 1), h == d_ + kSpring ? Mix(w_.id(p_.facing(look_.stairs, side > 0 ? Way::left : Way::right, "half=bottom"))) : look_.wall);
                        }
                    }
                    p_.box(u, d_ + kTrainFloor + 1, side * (kWall - 1), u, d_ + kSpring, side * (kWall - 1), iron);
                }
                p_.put(u, d_ + kSpring, v, look_.trim);
            }
            for (int v = -kWall; v <= kWall; ++v) {
                const int top = d_ + kSpring + static_cast<int>(arch(v)), next = d_ + kSpring + static_cast<int>(arch(std::min<double>(std::abs(v) + 1, kWall)));
                for (int h = std::min(next + 1, top); h <= top; ++h) {
                    const int a = std::abs(v);
                    const bool purlin = a == 7 || a == 15 || a == kWall;
                    // Slate low down and along the crown, glass between.
                    p_.put(u, h, v, rib || purlin ? iron : a > 18 ? roof : a <= 2 ? roof : u % 2 == 0 ? pane : clear_pane);
                }
                if (rib && std::abs(v) < kWall) {
                    p_.put(u, std::min(next + 1, top) - 1, v, iron);
                }
            }
            // The vent along the ridge.
            const int crown = d_ + kSpring + kRise;
            for (const int v : {-2, 2}) {
                p_.put(u, crown + 1, v, u % 4 == 0 ? look_.iron : "iron_bars");
            }
            for (int v = -3; v <= 3; ++v) {
                p_.put(u, crown + 2, v, std::abs(v) == 3 ? slab_of(look_.roof) : look_.roof);
            }
        }
        // A fan of glass closes the end above the trains, and another the end above the hall.
        for (const int u : {kHallEnd + 1, kShedEnd}) {
            for (int v = -kWall + 1; v < kWall; ++v) {
                const int top = d_ + kSpring + static_cast<int>(arch(v));
                for (int h = d_ + kSpring + 2; h < top; ++h) {
                    const double angle = std::atan2(h - d_ - kSpring - 2, v + 0.001) * 180 / 3.14159265;
                    const double from_middle = std::hypot(h - d_ - kSpring - 2, v);
                    const bool spoke = std::fmod(angle + 9, 18) < 100 / std::max(4.0, from_middle) / 1.6, ring = std::abs(from_middle - 8) < 0.6;
                    p_.put(u, h, v, h == d_ + kSpring + 2 || spoke || ring ? iron : pane);
                }
            }
        }
        // Lights hang over the platforms.
        for (int u = 48; u < kShedEnd; u += 12) {
            for (const int v : {-20, -10, 10, 20}) {
                const int top = d_ + kSpring + static_cast<int>(arch(v)) - 1;
                if (u < kBridgeAt - 10 || u > kBridgeAt + 5) {
                    p_.box(u, d_ + 9, v, u, top, v, "iron_chain[axis=y]");
                    p_.put(u, d_ + 8, v, "sea_lantern");
                }
            }
        }
    }

    void hall() {
        const int high = hall_high_, rise = d_ + kTrainFloor;  // from the hall's floor to the concourse's
        const Mix trim(w_.id(look_.trim)), base(w_.id(look_.base)), pane(w_.id(glass()));
        for (int u = kForecourt; u <= kHallEnd; ++u) {
            for (int v = -kHallHalf; v <= kHallHalf; ++v) {
                const bool front = u == kForecourt, back = u == kHallEnd, end = std::abs(v) == kHallHalf;
                p_.put(u, 0, v, (u / 2 + (v + 60) / 2) % 2 == 0 ? floor_ : Mix(w_.id("polished_granite")));
                found(u, v, -1, Mix(w_.id("stone")));
                for (int h = 1; h <= high; ++h) {
                    if (!front && !back && !end) {
                        p_.put(u, h, v, air);
                        continue;
                    }
                    const int along = end ? u - kForecourt : v + kHallHalf;
                    const bool pier = along % 6 <= (end ? 0 : 0) || (end && (front || back));
                    const int across = std::abs(along % 6 - 3);
                    const bool window = !back && !pier && h >= 4 && h <= high - 4 && across <= 2 && !(across == 2 && h >= high - 5);
                    p_.put(u, h, v, h == 1 ? base : pier || h == high || h == high - 2 ? trim : window ? (h % 5 == 3 ? trim : pane) : look_.wall);
                }
            }
        }
        // Piers stand proud of the front, under a deep cornice.
        for (int v = -kHallHalf; v <= kHallHalf; v += 6) {
            p_.box(kForecourt - 1, 1, v, kForecourt - 1, high - 1, v, trim);
            p_.put(kForecourt - 1, 1, v, look_.base);
        }
        for (int v = -kHallHalf - 1; v <= kHallHalf + 1; ++v) {
            p_.put(kForecourt - 1, high, v, p_.facing(look_.stairs, Way::ahead, "half=top"));
            p_.put(kForecourt - 1, high + 1, v, look_.trim);
        }
        // The way in: three tall arches with doors, under a glass canopy.
        for (const int middle : {-9, 0, 9}) {
            for (int v = middle - 2; v <= middle + 2; ++v) {
                for (int h = 1; h <= 9; ++h) {
                    const bool open = h < 9 && (std::abs(v - middle) < 2 || h < 8);
                    if (open) {
                        p_.put(kForecourt, h, v, h <= 3 ? Mix(air) : h == 4 ? trim : pane);
                    } else {
                        p_.put(kForecourt, h, v, trim);
                    }
                    p_.put(kForecourt - 1, h, v, air);
                }
            }
        }
        for (int v = -14; v <= 14; ++v) {
            for (int u = kForecourt - 4; u < kForecourt; ++u) {
                p_.put(u, 5, v, u == kForecourt - 4 || std::abs(v) == 14 ? look_.iron : "glass");
            }
            if (std::abs(v) == 14 || std::abs(v) == 5) {
                p_.box(kForecourt - 4, 1, v, kForecourt - 4, 4, v, "polished_deepslate_wall");
            }
        }
        // The flight between street and platforms, whichever way it goes, with a tall arch at its inner end.
        const int steps = std::abs(rise), first = kHallEnd - steps;
        for (int i = 0; i < steps; ++i) {
            const int u = first + i;
            for (int v = -kStairHalf - 1; v <= kStairHalf + 1; ++v) {
                const bool wall = std::abs(v) > kStairHalf;
                if (rise > 0) {
                    const int step = i + 1;
                    p_.box(u, 1, v, u, step, v, wall ? base : masonry_);
                    p_.put(u, step, v, wall ? look_.trim : p_.facing("polished_andesite_stairs", Way::ahead, "half=bottom"));
                    if (wall) {
                        p_.put(u, step + 1, v, "iron_bars");
                    }
                } else {
                    const int step = -i;
                    for (int h = step; h <= 0; ++h) {
                        p_.put(u, h, v, wall ? base : Mix(air));
                    }
                    p_.put(u, step - 1, v, "stone");
                    p_.put(u, step, v, wall ? look_.base : p_.facing("polished_andesite_stairs", Way::back, "half=bottom"));
                    if (wall) {
                        p_.put(u, 0, v, look_.trim);
                        p_.put(u, 1, v, "iron_bars");
                    }
                }
            }
        }
        for (int v = -kStairHalf - 1; v <= kStairHalf + 1; ++v) {
            const int top = std::max(rise, 0) + 7 - (std::abs(v) > 4 ? std::abs(v) - 4 : 0);
            for (int h = rise + 1; h <= std::max(rise, 0) + 8; ++h) {
                p_.put(kHallEnd, h, v, std::abs(v) > kStairHalf || h > top ? trim : Mix(air));
            }
        }
        // Ticket office on one side, a waiting room with a cafe on the other.
        for (int v = -21; v <= -11; ++v) {
            for (int h = 1; h <= 4; ++h) {
                p_.put(20, h, v, h == 1 || h == 4 ? "stripped_dark_oak_wood" : v % 3 == 0 ? "dark_oak_planks" : h == 2 ? "iron_bars" : "glass");
            }
            p_.put(19, 1, v, "dark_oak_slab[type=top]");
        }
        p_.box(20, 1, -22, 20, 2, -22, air);
        for (int v = -20; v <= -12; v += 4) {
            p_.put(22, 1, v, p_.facing("dark_oak_stairs", Way::ahead, "half=bottom"));
            p_.put(24, 1, v, "bookshelf");
        }
        for (int v = 11; v <= 22; ++v) {
            p_.put(23, 1, v, v == 11 ? "air" : "polished_blackstone");
            p_.put(25, 1, v, v % 3 == 0 ? "smoker[facing=north,lit=false]" : v % 3 == 1 ? "barrel[facing=up,open=false]" : "bookshelf");
        }
        for (const int u : {13, 17}) {
            for (const int v : {13, 18}) {
                p_.put(u, 1, v, "polished_andesite_slab[type=top]");
                p_.put(u - 1, 1, v, p_.facing("spruce_stairs", Way::back, "half=bottom"));
                p_.put(u + 1, 1, v, p_.facing("spruce_stairs", Way::ahead, "half=bottom"));
            }
        }
        // Tall lamps, and a ceiling with ribs and a row of chandeliers.
        for (int u = kForecourt; u <= kHallEnd; ++u) {
            for (int v = -kHallHalf; v <= kHallHalf; ++v) {
                const int along = (v + kHallHalf) % 6;
                p_.put(u, high + 1, v, along == 0 ? look_.trim : u % 5 == 2 && along == 3 ? "sea_lantern" : look_.roof);
                if (along == 0 && u > kForecourt && u < kHallEnd) {
                    p_.put(u, high, v, look_.trim);
                }
            }
        }
        for (const int v : {-18, -9, 9, 18}) {
            const int from = std::max(9, std::max(rise, 0) + 5);
            if (from + 2 < high) {
                p_.box(16, from + 1, v, 16, high, v, "iron_chain[axis=y]");
                p_.put(16, from, v, "glowstone");
                for (const auto& [a, b] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                    p_.put(16 + a, from, v + b, look_.trim);
                    p_.put(16 + a, from + 1, v + b, "lantern[hanging=false]");
                }
            }
        }
        // A hipped roof behind the cornice, and a gable with the great clock over the middle doors.
        for (int i = 0; i <= 8; ++i) {
            for (int v = -kHallHalf - 1 + i; v <= kHallHalf + 1 - i; ++v) {
                for (const int u : {kForecourt + i, kHallEnd - i}) {
                    const Way up = u == kForecourt + i ? Way::ahead : Way::back;
                    p_.put(u, high + 2 + i, v, p_.facing(look_.roof_stairs, up, "half=bottom"));
                }
            }
            for (int u = kForecourt + i; u <= kHallEnd - i; ++u) {
                p_.put(u, high + 2 + i, -kHallHalf - 1 + i, p_.facing(look_.roof_stairs, Way::right, "half=bottom"));
                p_.put(u, high + 2 + i, kHallHalf + 1 - i, p_.facing(look_.roof_stairs, Way::left, "half=bottom"));
            }
        }
        for (int u = kForecourt + 9; u <= kHallEnd - 9; ++u) {
            p_.box(u, high + 10, -kHallHalf + 7, u, high + 10, kHallHalf - 7, look_.roof);
            for (int v = -kHallHalf + 7; v <= kHallHalf - 7; v += 3) {
                p_.put(u, high + 11, v, "iron_bars");
            }
        }
        for (int v = -9; v <= 9; ++v) {
            const int top = 10 - std::max(0, std::abs(v) - 3);
            for (int h = 1; h <= top; ++h) {
                for (int u = kForecourt - 1; u <= kForecourt + 1; ++u) {
                    p_.put(u, high + 1 + h, v, h == top || std::abs(v) == 9 ? trim : look_.wall);
                }
            }
            p_.put(kForecourt - 1, high + 2 + top, v, v == 0 ? look_.trim : p_.facing(look_.stairs, v < 0 ? Way::right : Way::left, "half=bottom"));
        }
        clock(p_.at(kForecourt - 2, high + 6, 0, Way::back), 3);
    }

    // A dial seen by someone who looks the opposite way to the plot. Its hands say three o'clock: at this size any other time looks like a face.
    void clock(const Plot& c, int radius) const {
        for (int v = -radius; v <= radius; ++v) {
            for (int h = -radius; h <= radius; ++h) {
                const double r = std::hypot(v, h);
                if (r < radius + 0.4) {
                    const bool rim = r > radius - 0.7, mark = !rim && r > radius - 1.6 && (v == 0 || h == 0);
                    const bool hand = (v == 0 && h >= 0 && h < radius) || (h == 0 && v <= 0 && v > 1 - radius);
                    c.put(0, h, v, rim ? "polished_blackstone" : hand || (mark && radius > 3) ? "black_concrete" : "ochre_froglight[axis=y]");
                    if (!rim) {
                        c.put(0, h, v, hand ? "black_concrete" : "smooth_quartz");
                    }
                }
            }
        }
    }

    void clock_tower() {
        constexpr int kSide = 4;  // half of its width
        const int top = hall_high_ + 20, u0 = kForecourt + 3, v0 = t_.seed % 2 == 0 ? kHallHalf - 3 : -kHallHalf + 3;
        const Mix trim(w_.id(look_.trim));
        for (int h = hall_high_ - 3; h <= top; ++h) {
            for (int u = -kSide; u <= kSide; ++u) {
                for (int v = -kSide; v <= kSide; ++v) {
                    const int out = std::max(std::abs(u), std::abs(v)), in = std::min(std::abs(u), std::abs(v));
                    const bool corner = in >= kSide - 1, belfry = h > top - 6 && h < top;
                    if (out < kSide) {
                        if (h == top || h == hall_high_ + 2) {
                            p_.put(u0 + u, h, v0 + v, look_.trim);
                        } else if (h > hall_high_ + 2) {
                            p_.put(u0 + u, h, v0 + v, air);
                        }
                        continue;
                    }
                    if (h < hall_high_ + 2 && p_.get(u0 + u, h, v0 + v) == air && u0 + u > kForecourt) {
                        continue;  // the hall stays open below
                    }
                    const bool slit = in == 0 && h < top - 14 && h % 4 < 2 && h > hall_high_ + 3;
                    p_.put(u0 + u, h, v0 + v, belfry && in < 3 ? (h == top - 1 ? trim : Mix(air)) : corner || h == top || h == top - 6 || h == top - 15 ? trim : slit ? Mix(w_.id(glass())) : look_.wall);
                }
            }
        }
        for (const Way way : {Way::ahead, Way::right, Way::back, Way::left}) {
            const Plot side = p_.at(u0, top - 10, v0, way);
            clock(side.at(kSide + 1, 0, 0), 3);
        }
        p_.put(u0, top - 1, v0, "bell[attachment=ceiling,facing=north,powered=false]");
        for (int i = 0; i <= kSide * 3; ++i) {
            const int half = kSide + 1 - (i + 1) / 2;
            for (int u = -half; u <= half; ++u) {
                for (int v = -half; v <= half; ++v) {
                    if (half >= 0 && (std::max(std::abs(u), std::abs(v)) == half || i == 0)) {
                        p_.put(u0 + u, top + 1 + i, v0 + v, look_.roof);
                    }
                }
            }
        }
        p_.put(u0, top + 11, v0, look_.roof);
        p_.put(u0, top + 12, v0, "lightning_rod[facing=up,powered=false,waterlogged=false]");
        p_.put(u0, top + 12, v0, "end_rod[facing=up]");
    }

    void footbridge() {
        const int deck = d_ + kBridgeDeck, platform = d_ + kTrainFloor, steps = deck - platform;
        for (int v = -kWall + 1; v < kWall; ++v) {
            for (int u = kBridgeAt; u <= kBridgeAt + 3; ++u) {
                p_.put(u, deck, v, u == kBridgeAt || u == kBridgeAt + 3 ? look_.trim : "spruce_planks");
                const bool gap = u == kBridgeAt && (std::abs(std::abs(v) - 10) <= 1 || std::abs(v) == 21 || std::abs(v) == 22);
                const bool rail = u == kBridgeAt || u == kBridgeAt + 3;
                p_.put(u, deck + 1, v, gap || !rail ? "air" : "iron_bars");
                p_.put(u, deck + 2, v, air);
                p_.put(u, deck + 3, v, air);
            }
        }
        for (const int middle : {-21, -10, 10, 21}) {
            for (int i = 0; i < steps; ++i) {
                const int u = kBridgeAt - steps + i;
                for (int k = -1; k <= 1; ++k) {
                    const int v = middle + k;
                    if (std::abs(v) >= kWall) {
                        continue;
                    }
                    for (int h = std::max(1, i - 1); h <= i; ++h) {
                        p_.put(u, platform + h, v, "polished_deepslate");
                    }
                    p_.put(u, platform + i + 1, v, p_.facing("polished_andesite_stairs", Way::ahead, "half=bottom"));
                    for (int h = 2; h <= 5; ++h) {
                        p_.put(u, platform + i + h, v, air);
                    }
                }
            }
            for (int h = 1; h < steps; ++h) {
                p_.put(kBridgeAt + 1, platform + h, middle, look_.iron);
            }
        }
    }

    void platform_furniture() {
        const int top = d_ + kTrainFloor;
        for (int u = 46; u < kPlatformEnd - 2; u += 10) {
            const bool by_stairs = u > kBridgeAt - 12 && u < kBridgeAt + 5;
            for (const int side : {-1, 1}) {
                if (by_stairs) {
                    continue;
                }
                bench(p_.at(u - 1, top, side * 22, side > 0 ? Way::left : Way::right));
                if (u % 20 == 6) {
                    bench(p_.at(u + 3, top, side * 10, side > 0 ? Way::left : Way::right));
                } else {
                    // Luggage, or a drinks machine with a bin.
                    p_.put(u, top + 1, side * 10, hash_at(t_.seed, u, side, 2) % 2 == 0 ? "barrel[facing=up,open=false]" : "red_concrete");
                    p_.put(u, top + 2, side * 10, hash_at(t_.seed, u, side, 2) % 2 == 0 ? "brown_carpet" : "red_stained_glass");
                    p_.put(u + 1, top + 1, side * 10, "cauldron");
                }
            }
        }
        // Beyond the shed there are lamps instead of a roof, and a railing.
        for (int u = kShedEnd + 3; u < kPlatformEnd; u += 6) {
            for (const int side : {-1, 1}) {
                p_.box(u, top + 1, side * 10, u, top + 4, side * 10, "polished_deepslate_wall");
                p_.put(u, top + 5, side * 10, "sea_lantern");
                p_.put(u, top + 6, side * 10, "smooth_stone_slab[type=bottom]");
            }
        }
        for (int u = kShedEnd + 1; u <= kPlatformEnd; ++u) {
            for (const int side : {-1, 1}) {
                for (int h = std::max(0, d_) + 1; h <= top + 1; ++h) {
                    p_.put(u, h, side * kWall, h == top + 1 ? "iron_bars" : "stone_bricks");
                }
            }
        }
    }

    // Wires over all four tracks. In the shed they hang from cross-wires, outside from portals.
    void overhead() {
        const std::string wire = p_.axis("iron_chain", Way::ahead), cross = p_.axis("iron_chain", Way::right);
        for (int u = kBuffers + 4; u < kThroatEnd; ++u) {
            const int at = bed_at(u) + kContactWire;
            for (const int side : {-1, 1}) {
                for (const double middle : {kMainTrack, outer_track(u)}) {
                    p_.put(u, at, static_cast<int>(std::lround(side * middle)), wire);
                }
            }
            if (u <= kShedEnd && u % kRib == 0 && (u < kBridgeAt || u > kBridgeAt + 3)) {
                for (int v = -kWall + 2; v <= kWall - 2; ++v) {
                    if (p_.get(u, at + 1, v) == air) {
                        p_.put(u, at + 1, v, cross);
                    }
                }
            }
            if (u > kShedEnd + 4 && (u - kShedEnd) % 22 == 8 && u < covered_ - 3) {
                const int half = half_at(u);
                for (const int side : {-1, 1}) {
                    p_.box(u, std::min(bed_at(u), 0) + 1, side * half, u, at + 2, side * half, "light_gray_concrete");
                }
                for (int v = -half; v <= half; ++v) {
                    p_.put(u, at + 3, v, v % 4 == 0 ? "light_gray_concrete" : "iron_bars");
                }
                p_.box(u, at + 4, -half, u, at + 4, half, "smooth_stone_slab[type=bottom]");
                for (const int side : {-1, 1}) {
                    for (const double middle : {kMainTrack, outer_track(u)}) {
                        const int v = static_cast<int>(std::lround(side * middle));
                        p_.box(u, at + 1, v, u, at + 2, v, "iron_bars");
                        // Signals that face the platforms; trains leave on the left.
                        p_.put(u - 1, at + 4, v, "black_concrete");
                        p_.put(u - 1, at + 3, v, v < 0 ? "lime_concrete" : "red_concrete");
                    }
                }
            }
        }
    }

    void forecourt() {
        const bool capital = t_.look == Character::old_town;
        const int from = capital ? -kPlaza : 0;
        const Mix asphalt = w_.mix({{"gray_concrete", 8}, {"cyan_terracotta", 1}});
        for (int u = from; u < kForecourt; ++u) {
            for (int v = -kStationHalf; v <= kStationHalf; ++v) {
                p_.put(u, 0, v, paving_);
                p_.box(u, 1, v, u, 1, v, u >= kForecourt - 1 ? Mix(p_.get(u, 1, v)) : Mix(air));
            }
        }
        // Beside the hall and the shed: grass with trees, as far as the city's own region goes.
        for (int u = kForecourt; u < kStationInCity; ++u) {
            for (const int side : {-1, 1}) {
                for (int v = kHallHalf + 2; v <= kStationHalf; ++v) {
                    if (!capital) {
                        p_.put(u, 0, side * v, "grass_block[snowy=false]");
                    }
                }
                if (u % 9 == 4 && u > kHallEnd + 3) {
                    p_.put(u, 1, side * (kStationHalf - 3), "azalea_leaves[persistent=true]");
                }
            }
        }
        if (!capital) {
            // Taxis wait along the pavement.
            for (int v = -26; v <= 26; ++v) {
                p_.put(1, 0, v, asphalt);
                p_.put(2, 0, v, asphalt);
                p_.put(3, 0, v, asphalt);
            }
            for (const int v : {-24, -17, 13, 20}) {
                if (hash_at(t_.seed, v, 5, 0) % 4 != 0) {
                    parked_car(p_.at(3, 0, v, Way::right), "yellow");
                }
            }
            for (const int v : {-28, 28}) {
                planter(6, v);
            }
        } else {
            for (const int v : {-24, -12, 12, 24}) {
                planter(-6, v);
                lamp_post(p_.at(-10, 0, v), 6, Way::ahead);
                bench(p_.at(-3, 0, v, Way::back));
            }
            steps_to_parking();
        }
    }

    void planter(int u, int v) const {
        p_.put(u, 0, v, "grass_block[snowy=false]");
        grow_tree(w_, p_.x(u, v), p_.y() + 1, p_.z(u, v), Tree::birch, Rng(hash_at(t_.seed, u, 9, v)));
    }

    // The car park by the capital's gate lies higher, so a wide stone stair climbs along its wall.
    void steps_to_parking() const {
        const int side = t_.ahead == Dir::east ? -1 : 1;  // the parking lies to the north
        constexpr int kSteps = 14, kFrom = 31, kTo = 39;
        for (int u = -4; u <= kSteps + 4; ++u) {
            for (int n = kFrom; n <= kTo; ++n) {
                const int v = side * n, step = std::clamp(u, 0, kSteps);
                const bool edge = n == kFrom || (n == kTo && step < kSteps);
                p_.box(u, step + 1, v, u, step + 6, v, air);
                p_.box(u, std::min(0, step), v, u, step, v, masonry_);
                if (u >= 1 && u <= kSteps && !edge) {
                    p_.put(u, step, v, p_.facing("stone_brick_stairs", Way::ahead, "half=bottom"));
                }
                if ((edge && u > 0) || (u == kSteps + 4 && n < kTo)) {
                    p_.put(u, step + 1, v, "stone_brick_wall");
                    if (u % 5 == 0 && n == kFrom) {
                        p_.put(u, step + 1, v, "stone_bricks");
                        p_.put(u, step + 2, v, "lantern[hanging=false]");
                    }
                }
            }
            // Through the car park's fence.
            if (u > kSteps && u < kSteps + 4) {
                for (int n = kTo + 1; n <= kTo + 3; ++n) {
                    p_.box(u, kSteps + 1, side * n, u, kSteps + 4, side * n, air);
                }
            }
        }
    }

    void trains() {
        for (const StationTrack& track : t_.tracks()) {
            if (track.stands) {
                const int v = static_cast<int>(track.beside);
                standing_train(p_.at(kBuffers + 2, d_, v), *track.stands, *track.stands == TrainKind::local ? 3 : 2, hash_at(t_.seed, v, 7, 7));
            }
        }
    }

    World& w_;
    const Terminus& t_;
    Plot p_;
    Look look_;
    int d_, covered_;
    int hall_high_ = 17;
    Rng rng_;
    Mix ballast_, paving_, floor_, masonry_;
};

}  // namespace

const RoadPoint& Terminus::point(int u) const {
    const auto last = static_cast<int>(rails->points.size()) - 1;
    const int i = std::clamp(u - kBuffers, 0, last);
    return rails->points[static_cast<std::size_t>(at_end ? last - i : i)];
}

int Terminus::covered_from() const {
    int u = kPlatformEnd;
    while (u < kThroatEnd && point(u).carried != Carried::tunnel) {
        ++u;
    }
    return u;
}

int Terminus::track(int u) const { return static_cast<int>(std::floor(point(u).height)); }

double StationTrack::at(int u) const { return std::abs(beside) > kMainTrack ? std::copysign(outer_track(u), beside) : beside; }

std::array<StationTrack, 4> Terminus::tracks() const {
    std::array<StationTrack, 4> found{{{-kOuterTrack, {}}, {-kMainTrack, {}}, {kMainTrack, {}}, {kOuterTrack, {}}}};
    Rng rng(hash_at(seed, 7, 7, 7));
    constexpr std::array kKinds{TrainKind::steam, TrainKind::express, TrainKind::local};
    const int first = rng.pick(0, 2), left = rng.pick(0, 1), right = rng.pick(2, 3);
    found[static_cast<std::size_t>(left)].stands = kKinds[static_cast<std::size_t>(first)];
    found[static_cast<std::size_t>(right)].stands = kKinds[static_cast<std::size_t>(first + 1) % kKinds.size()];
    return found;
}

bool in_terminus(const Highway& rails, double travelled) {
    return std::min(travelled, rails.points.back().travelled - travelled) < kThroatEnd - kBuffers;
}

double outer_track(int u) { return lerp(kOuterTrack, kMainTrack, smoothstep(kPlatformEnd + 6, kThroatEnd - 4, u)); }

std::vector<Terminus> termini_near(const Atlas& atlas, int region_x, int region_z) {
    std::vector<Terminus> found;
    const std::uint64_t seed = stream_seed(atlas.seed(), "termini");
    for (const auto& road : atlas.roads(region_x, region_z)) {
        if (road->kind != RoadKind::rail) {
            continue;
        }
        for (const bool at_end : {false, true}) {
            const RoadPoint& end = at_end ? road->points.back() : road->points.front();
            const double way = at_end ? -1 : 1, ax = std::round(end.along_x * way), az = std::round(end.along_z * way);
            Terminus t{road, at_end, 0, 0, ax > 0 ? Dir::east : ax < 0 ? Dir::west : az > 0 ? Dir::south : Dir::north, 0, Character::old_town, 0};
            t.x = static_cast<int>(std::floor(end.x)) - dx(t.ahead) * kBuffers;
            t.z = static_cast<int>(std::floor(end.z)) - dz(t.ahead) * kBuffers;
            const int home_x = static_cast<int>(std::floor(static_cast<double>(t.x) / region_size)), home_z = static_cast<int>(std::floor(static_cast<double>(t.z) / region_size));
            const auto home = atlas.city(home_x, home_z);
            if (home) {
                t.street = home->ground;
                t.look = home->character;
            } else {
                t.street = static_cast<int>(atlas.capital_station_height(t.ahead == Dir::east));
            }
            t.seed = hash_at(seed, t.x, 0, t.z);
            const int far_x = t.x + dx(t.ahead) * kThroatEnd, far_z = t.z + dz(t.ahead) * kThroatEnd;
            const int x0 = region_x * region_size, z0 = region_z * region_size;
            if (std::max(t.x, far_x) + kStationHalf >= x0 && std::min(t.x, far_x) - kStationHalf < x0 + region_size && std::max(t.z, far_z) + kStationHalf >= z0 &&
                std::min(t.z, far_z) - kStationHalf < z0 + region_size) {
                found.push_back(std::move(t));
            }
        }
    }
    return found;
}

void build_terminus(World& world, const Terminus& terminus) { Builder(world, terminus).run(); }

void build_termini(World& world, const Atlas& atlas) {
    for (const Terminus& t : termini_near(atlas, world.x0() / region_size, world.z0() / region_size)) {
        build_terminus(world, t);
    }
}

void plan_stations(Groundwork& works) {
    for (const Terminus& t : termini_near(works.atlas, works.region_x(), works.region_z())) {
        const bool capital = t.look == Character::old_town;
        const Plot plot(works.world, t.x, t.street, t.z, t.ahead);
        works.level(plot, capital ? -kPlaza : 0, -kStationHalf, kPlatformEnd + 6, kStationHalf);
        works.level(plot, kPlatformEnd + 6, -kStationHalf + 8, std::min(kThroatEnd, t.covered_from() - 1), kStationHalf - 8);
        if (capital) {
            const int side = t.ahead == Dir::east ? -1 : 1;
            works.level(plot, -4, side > 0 ? 31 : -39, 18, side > 0 ? 39 : -31);
        }
        works.later.push_back([&works, t] { build_terminus(works.world, t); });
    }
    plan_halt(works);
}
