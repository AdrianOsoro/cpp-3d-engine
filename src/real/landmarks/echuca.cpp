// The port of Echuca: a wharf of red gum in three storeys along the bank of the Murray, where the Wharf Spur of the railway ends,
// and paddle steamers beside it. The bank and the rails are the map's. It does not draw the wharf: its length of some 75 m is
// that of the part still standing, its depth and the places of the steamers are judged by eye.
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

#include "real/landmarks/by_hand.hpp"

namespace real {

namespace {

constexpr Metres kFrom{-45843, -183640}, kTo{-45882, -183790};  // the bank, downstream to upstream; all in one region
constexpr double kWharf = 75, kLand = 9, kOver = 8;             // its length, and how far it reaches over land and water

struct Steamer {
    std::string_view name;
    double at, off;       // of its middle: along the bank and from it
    double length, beam;
    bool two_decks;
};
constexpr std::array kSteamers{Steamer{"P.S. Pevensey", 19, 15, 34, 7, false}, Steamer{"P.S. Adelaide", 57, 14.5, 23, 5.5, false}, Steamer{"P.S. Alexander Arbuthnot", 96, 9, 23, 5.5, true}};

class Port {
public:
    Port(World& world, const Ground& ground) : w_(world), g_(ground), long_(distance(kFrom, kTo)), ax_((kTo.x - kFrom.x) / long_), az_((kTo.z - kFrom.z) / long_) {
        const auto column_of = [](double v) { return static_cast<int>(std::floor(v)); };
        const Metres behind = at(kWharf / 2, -kLand - 2), river = at(kWharf / 2, 25);
        deck_ = kSea + static_cast<int>(std::floor(g_.survey->land.near(column_of(behind.x), column_of(behind.z)) + 0.5F));
        const float level = g_.survey->water.near(column_of(river.x), column_of(river.z));
        water_ = std::isnan(level) ? deck_ - 8 : kSea + static_cast<int>(std::floor(level));
        // A river's surface lies in its top block, wherever the survey rounds it to.
        for (int y = water_ + 2; y > water_ - 4; --y) {
            if (w_.state(w_.get(column_of(river.x), y, column_of(river.z))).contains("water")) {
                water_ = y;
                break;
            }
        }
    }

    void build() const {
        for (int z = w_.z0(); z < w_.z0() + region_size; ++z) {
            for (int x = w_.x0(); x < w_.x0() + region_size; ++x) {
                const double a = (x + 0.5 - kFrom.x) * ax_ + (z + 0.5 - kFrom.z) * az_, b = (x + 0.5 - kFrom.x) * az_ - (z + 0.5 - kFrom.z) * ax_;
                if (a < -20 || a > long_ || b < -kLand - 1 || b > 30) {
                    continue;
                }
                if (a >= 0 && a <= kWharf && b >= -kLand && b <= kOver) {
                    wharf(x, z, a, b);
                }
                for (const Steamer& s : kSteamers) {
                    steamer(x, z, a - s.at, b - s.off, s);
                }
            }
        }
        for (const Steamer& s : kSteamers) {
            name(s);
        }
    }

private:
    // Along the bank and out over the water.
    Metres at(double a, double b) const { return {kFrom.x + a * ax_ + b * az_, kFrom.z + a * az_ - b * ax_}; }

    void wharf(int x, int z, double a, double b) const {
        const BlockId post = w_.id("spruce_log[axis=y]"), plank = w_.id("spruce_planks"), beam = w_.id("dark_oak_planks"), rail = w_.id("spruce_fence"), lamp = w_.id("lantern[hanging=false,waterlogged=false]");
        const BlockId iron = w_.id("light_gray_concrete"), wall = w_.id("stripped_spruce_wood[axis=y]");
        constexpr double kEvery = 5;
        constexpr int kStorey = 4, kBed = 12;
        const auto near = [](double v, double every) { return std::abs(std::remainder(v, every)); };
        const Cover cover = g_.cover.at(x, z);
        if (cover == Cover::building || cover == Cover::road) {
            return;
        }
        const bool posted = near(a - 1, kEvery) < 0.5 && near(b - kOver + 0.6, 4) < 0.5;
        // Down to the bed of the river or the slope of the bank.
        for (int y = deck_ - 1; y > water_ - kBed; --y) {
            const BlockId there = w_.get(x, y, z);
            const std::string_view what = w_.state(there);
            if (there != air && !what.contains("water") && !what.contains("grass[") && !what.contains("fern") && !what.contains("leaves") && !what.contains("seagrass") && !what.contains("kelp")) {
                break;
            }
            const bool level = y > water_ && (deck_ - y) % kStorey == 0, edge = near(a - 1, kEvery) < 0.5 || near(b - kOver + 0.6, 4) < 0.5;
            if (posted) {
                w_.set(x, y, z, post);
            } else if (level && (edge || b > kOver - 4)) {
                w_.set(x, y, z, edge ? beam : plank);  // the landings for low water
            } else if (y > water_) {
                w_.set(x, y, z, air);
            }
        }
        w_.set(x, deck_, z, near(a, 6) < 0.5 ? beam : plank);
        constexpr int kClear = 10;
        for (int h = 1; h <= kClear; ++h) {
            w_.set(x, deck_ + h, z, air);
        }
        if (b > kOver - 1 || a < 1 || a > kWharf - 1) {
            const bool gap = b > kOver - 1 && near(a - 19, 38) < 2;  // the gangways
            if (!gap && b > -kLand + 3) {
                w_.set(x, deck_ + 1, z, rail);
                if (near(a - 1, 15) < 0.5 && b > kOver - 1) {
                    w_.set(x, deck_ + 2, z, rail), w_.set(x, deck_ + 3, z, lamp);
                }
            }
        }
        // The long cargo shed under a roof of iron.
        constexpr double kShedFrom = 22, kShedTo = 52, kBack = -6, kFront = 1;
        if (a >= kShedFrom && a <= kShedTo && b >= kBack && b <= kFront) {
            const double middle = (kBack + kFront) / 2;
            const int slope = static_cast<int>((kFront - middle - std::abs(b - middle)) * 0.5), eaves = 4;
            const bool skin = a < kShedFrom + 1 || a > kShedTo - 1 || b < kBack + 1 || b > kFront - 1, open = b > kFront - 1 && near(a - kShedFrom, 6) > 1;
            for (int h = 1; h < eaves + slope; ++h) {
                if (skin && (!open || h >= eaves)) {
                    w_.set(x, deck_ + h, z, wall);
                }
            }
            w_.set(x, deck_ + eaves + slope, z, iron);
        }
    }

    // `u` from the middle towards the bow, `v` across.
    void steamer(int x, int z, double u, double v, const Steamer& s) const {
        const double half = s.length / 2, side = std::abs(v), wide = s.beam / 2;
        constexpr double kWheel = 3.2, kBox = 2;  // the paddle wheels: radius, and how far their boxes stick out
        if (std::abs(u) > half || side > wide + kBox) {
            return;
        }
        const BlockId white = w_.id("white_concrete"), black = w_.id("black_concrete"), plank = w_.id("spruce_planks"), red = w_.id("red_terracotta"), glass = w_.id("glass"), rail = w_.id("birch_fence"), roof = w_.id("light_gray_concrete"), funnel = w_.id("black_concrete");
        const auto put = [&](int h, BlockId block) { w_.set(x, water_ + h, z, block); };
        const double taper = std::min(1.0, (half - std::abs(u)) / 5 + 0.25);
        if (side <= wide * taper) {
            const bool shell = side > wide * taper - 1.1 || half - std::abs(u) < 1.2;
            put(-1, red), put(0, shell ? red : plank), put(1, shell ? black : plank);
            if (shell) {
                put(2, rail);
            }
        }
        const double wheel_at = u + 2;
        if (side > wide - 0.2 && std::hypot(wheel_at, 0) <= kWheel) {
            for (int h = -1; h <= 5; ++h) {
                const double r = std::hypot(wheel_at, h - 1.2);
                if (r <= kWheel + 0.4) {
                    put(h, h < 1 ? red : r > kWheel - 0.7 ? white : h == 1 ? plank : white);
                }
            }
        }
        // The cabins, one on the other, and the wheelhouse.
        const double lower = half * 0.62;
        constexpr int kDeck = 1, kHigh = 3;
        const auto cabin = [&](double from, double to, double reach, int floor) {
            if (u < from || u > to || side > reach) {
                return;
            }
            const bool skin = u < from + 1 || u > to - 1 || side > reach - 1;
            for (int h = 1; h <= kHigh; ++h) {
                const bool window = h == 2 && static_cast<int>(std::floor(u)) % 3 != 0;
                put(floor + h, !skin ? air : window ? glass : white);
            }
        };
        cabin(-lower, lower * 0.7, wide - 1, kDeck);
        if (u >= -lower - 1 && u <= lower * 0.7 + 2 && side <= wide) {
            put(kDeck + kHigh + 1, s.two_decks ? plank : roof);
            if (side > wide - 1 || u < -lower || u > lower * 0.7 + 1) {
                put(kDeck + kHigh + 2, rail);
            }
        }
        const int upper = kDeck + kHigh + 1;
        if (s.two_decks) {
            cabin(-lower * 0.8, lower * 0.3, wide - 1.4, upper);
            if (u >= -lower * 0.8 - 1 && u <= lower * 0.3 + 1 && side <= wide - 0.5) {
                put(upper + kHigh + 1, roof);
            }
        }
        const double house = lower * 0.45;
        cabin(house, house + 3, 1.6, upper);
        if (u >= house - 0.5 && u <= house + 3.5 && side <= 2) {
            put(upper + kHigh + 1, roof);
        }
        if (std::hypot(u + 0.5, v) < 0.9) {
            for (int h = upper + 1; h <= upper + 8; ++h) {
                put(h, h == upper + 7 ? white : funnel);
            }
        }
    }

    void name(const Steamer& s) const {
        // On the paddle box that looks at the bank.
        const double out = s.beam / 2 + 2.6;
        const Metres p = at(s.at - 2, s.off - out);
        const int x = static_cast<int>(std::floor(p.x)), z = static_cast<int>(std::floor(p.z));
        const std::string_view facing = std::abs(az_) > std::abs(ax_) ? (az_ > 0 ? "west" : "east") : (ax_ > 0 ? "south" : "north");
        for (int step = 0; step < 3; ++step) {
            const int sx = x + (facing == "west" ? step : facing == "east" ? -step : 0), sz = z + (facing == "south" ? -step : facing == "north" ? step : 0);
            const int behind_x = sx + (facing == "west" ? 1 : facing == "east" ? -1 : 0), behind_z = sz + (facing == "south" ? -1 : facing == "north" ? 1 : 0), y = water_ + 2;
            if (w_.inside(sx, y, sz) && w_.inside(behind_x, y, behind_z) && w_.get(sx, y, sz) == air && w_.get(behind_x, y, behind_z) == w_.id("white_concrete")) {
                w_.set(sx, y, sz, w_.id("oak_wall_sign[facing=" + std::string(facing) + ",waterlogged=false]"));
                ::SignText text;
                const std::string_view line = s.name;
                const std::size_t half = line.size() > 14 ? line.rfind(' ') : line.npos;
                text.front.lines[1] = std::string(line.substr(0, half));
                if (half != line.npos) {
                    text.front.lines[2] = std::string(line.substr(half + 1));
                }
                w_.write_on(sx, y, sz, text);
                return;
            }
        }
    }

    World& w_;
    const Ground& g_;
    double long_, ax_, az_;
    int deck_ = 0, water_ = 0;
};

}  // namespace

void build_echuca(World& world, const Ground& ground) {
    const auto within = [&](Metres p) { return p.x >= world.x0() && p.x < world.x0() + region_size && p.z >= world.z0() && p.z < world.z0() + region_size; };
    if (within(kFrom) && within(kTo)) {
        Port(world, ground).build();
    }
}

}  // namespace real
