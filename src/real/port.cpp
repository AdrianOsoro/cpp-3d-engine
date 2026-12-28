// The quays of Swanson Dock lie where the map has the edge of its water. How many cranes stand there, where the ships lie and how
// the containers are stacked is made up; sizes are those of usual ones: a container of forty feet is 12 blocks long.
#include "real/port.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "core/noise.hpp"

namespace real {

namespace {

struct Ship {
    double from, length, beam;  // where along the quay its stern lies
    std::string_view hull;
};
struct Quay {
    Metres from, to;
    double landward;  // 1: the land lies on the right of someone who walks from `from` to `to`, -1: on the left
    double yard;      // how deep the stacks reach
    std::string_view steel;
    std::array<double, 5> cranes;  // along the quay; 0: none
    std::array<Ship, 2> ships;
};
constexpr std::array kQuays{
    Quay{{-4880.5, -182}, {-4791.5, 640}, 1, 330, "blue_concrete", {95, 170, 265, 520, 640}, {Ship{60, 262, 32, "blue_terracotta"}, Ship{470, 230, 30, "red_terracotta"}}},
    Quay{{-4670, -232}, {-4576.8, 638}, -1, 300, "red_concrete", {130, 230, 330, 560, 700}, {Ship{85, 280, 37, "black_concrete"}, Ship{0, 0, 0, ""}}},
};
constexpr int kDeckLevel = 3;       // of the quays, metres above the sea
constexpr double kApron = 42;       // the strip where the cranes stand
constexpr int kLong = 12, kWide = 2, kTall = 3;  // a container

BlockId paint(World& w, std::uint64_t dice) {
    static constexpr std::array<std::string_view, 9> kPaint{"red_terracotta", "blue_concrete", "orange_concrete", "green_concrete", "light_gray_concrete", "brown_concrete", "white_concrete", "cyan_concrete", "red_concrete"};
    return w.id(kPaint[dice % kPaint.size()]);
}
int step_of(double v, double by) { return static_cast<int>(std::floor(v / by)); }

class Dock {
public:
    Dock(World& world, const Ground& ground, const Quay& quay) : w_(world), g_(ground), q_(quay), long_(distance(quay.from, quay.to)), ax_((quay.to.x - quay.from.x) / long_), az_((quay.to.z - quay.from.z) / long_) {}

    // Along the quay, and from its edge over the land.
    double a_of(double x, double z) const { return (x - q_.from.x) * ax_ + (z - q_.from.z) * az_; }
    double b_of(double x, double z) const { return ((x - q_.from.x) * -az_ + (z - q_.from.z) * ax_) * q_.landward; }
    Metres at(double a, double b) const {
        const double side = b * q_.landward;
        return {q_.from.x + a * ax_ - side * az_, q_.from.z + a * az_ + side * ax_};
    }

    void build() {
        constexpr double kOut = 60, kFender = 1.5;
        for (int z = w_.z0(); z < w_.z0() + region_size; ++z) {
            for (int x = w_.x0(); x < w_.x0() + region_size; ++x) {
                const double a = a_of(x + 0.5, z + 0.5), b = b_of(x + 0.5, z + 0.5);
                if (a < -10 || a > long_ + 10 || b < -kOut || b > q_.yard) {
                    continue;
                }
                if (b >= -kFender) {
                    land(x, z, a, b);
                }
                if (b < 0) {
                    for (const Ship& s : q_.ships) {
                        ship(x, z, a - s.from, -b - 1.5, s);
                    }
                }
                for (const double c : q_.cranes) {
                    if (c > 0) {
                        crane(x, z, a - c, b, busy(c));
                    }
                }
            }
        }
    }

private:
    bool busy(double crane) const {
        return std::ranges::any_of(q_.ships, [&](const Ship& s) { return crane > s.from + 25 && crane < s.from + s.length - 15; });
    }
    // Free ground of the port: no road, rail, house or water, as both regions of a border see it.
    bool open(int x, int z) const {
        if (!g_.cover.has(x, z) || g_.cover.at(x, z) != Cover::green) {
            return false;
        }
        const int area = g_.survey->area.has(x, z) ? g_.survey->area.at(x, z) : -1;
        const AreaKind kind = area == -1 ? AreaKind::industrial : g_.survey->tile->areas[static_cast<std::size_t>(area)].kind;
        return kind == AreaKind::industrial || kind == AreaKind::commercial || kind == AreaKind::plaza || kind == AreaKind::parking;
    }

    void land(int x, int z, double a, double b) const {
        if (!open(x, z)) {
            return;
        }
        constexpr double kRail = 3, kGauge = 30;
        // A level apron behind an upright wall of concrete; at the back and at both ends it runs out into the land as it lies.
        constexpr double kRunOut = 12;
        constexpr int kFooting = 9;
        const int lies = Ground::floor_half(g_.top.at(x, z));
        const double natural = std::clamp(std::max((b - kApron + kRunOut) / kRunOut, 1 - std::min(a, long_ - a) / kRunOut), 0.0, 1.0);
        const int y = kSea + static_cast<int>(std::lround(kDeckLevel + (lies - kDeckLevel) * natural));
        for (int fill = b < 1 ? kSea - kFooting : kSea + std::min(lies, y - kSea); fill < y; ++fill) {
            w_.set(x, fill, z, w_.id("smooth_stone"));
        }
        for (int cut = y + 1; cut <= kSea + lies; ++cut) {
            w_.set(x, cut, z, air);
        }
        const bool rail = std::abs(b - kRail) < 0.5 || std::abs(b - kRail - kGauge) < 0.5;
        const BlockId top = b < 1 ? w_.id("smooth_stone") : rail ? w_.id("polished_deepslate") : b < kApron ? w_.id("light_gray_concrete") : w_.id("gray_concrete");
        w_.set(x, y, z, top);
        constexpr int kTree = 24;
        for (int h = 1; h <= kTree; ++h) {
            w_.set(x, y + h, z, air);
        }
        if (b >= kApron) {
            stack(x, z, a, b - kApron, y);
        }
    }

    // Blocks of six rows and five lengths with lanes for the carriers between them.
    void stack(int x, int z, double a, double b, int y) const {
        constexpr double kRows = 6, kLane = 6, kLengths = 5, kCross = 15, kGap = 1;
        const double across = kRows * kWide + kLane, along = kLengths * (kLong + kGap) + kCross;
        const int block_a = step_of(a, along), block_b = step_of(b, across);
        const double in_a = a - block_a * along, in_b = b - block_b * across;
        const int length = step_of(in_a, kLong + kGap), row = step_of(in_b, kWide);
        if (in_b >= kRows * kWide || length >= static_cast<int>(kLengths) || in_a - length * (kLong + kGap) >= kLong) {
            return;
        }
        // The whole container stands on free ground, or it is left out.
        const double a0 = block_a * along + length * (kLong + kGap), b0 = kApron + block_b * across + row * kWide;
        for (const double u : {0.5, 4.0, 8.0, 11.5}) {
            for (const double v : {0.2, 1.8}) {
                const Metres p = at(a0 + u, b0 + v);
                if (!open(column(p.x), column(p.z))) {
                    return;
                }
            }
        }
        const Metres middle = at(a0 + kLong / 2.0, b0 + kWide / 2.0);
        const int floor = kSea + static_cast<int>(std::floor(g_.survey->land.near(column(middle.x), column(middle.z)) + 0.5F));
        const double full = noise3(0x9047, block_a * 1.7 + length * 0.4, block_b * 1.3, 0);
        const int high = std::clamp(static_cast<int>(full * 6.5 - 0.8 + 1.2 * unit_at(0x9048, block_a * 8 + length, row, block_b)), 0, 5);
        for (int y0 = y + 1; y0 <= floor; ++y0) {
            w_.set(x, y0, z, w_.id("gray_concrete"));
        }
        for (int n = 0; n < high; ++n) {
            const std::uint64_t dice = hash_at(0x9049, block_a * 8 + length, block_b * 8 + row, n);
            box(x, z, floor + n * kTall, in_a - length * (kLong + kGap), dice);
        }
    }
    void box(int x, int z, int y, double along, std::uint64_t dice) const {
        const BlockId colour = paint(w_, dice);
        for (int h = 1; h <= kTall; ++h) {
            // Dark corner posts, or stacks of one colour run together.
            w_.set(x, y + h, z, h == kTall && (along < 1 || along >= kLong - 1) ? w_.id("gray_concrete") : colour);
        }
    }

    // `u` from the stern, `v` from the side at the quay.
    void ship(int x, int z, double u, double v, const Ship& s) const {
        if (s.length <= 0 || u < 0 || u > s.length || v < 0 || v > s.beam) {
            return;
        }
        constexpr int kDraught = 7, kFree = 10, kBridge = 30;
        const double half = s.beam / 2, off = std::abs(v - half);
        const double bow = std::clamp((s.length - u) / 38, 0.0, 1.0), stern = std::clamp(u / 12 + 0.55, 0.0, 1.0);
        const BlockId hull = w_.id(s.hull), boot = w_.id("red_terracotta"), white = w_.id("white_concrete"), deck = w_.id("brown_terracotta"), glass = w_.id("black_stained_glass"), rail = w_.id("iron_bars");
        for (int y = -kDraught; y <= kFree; ++y) {
            // The bow flares out above the water.
            const double sharp = std::sqrt(bow) * (y < 2 ? 0.94 : 1), wide = half * std::min(sharp, stern);
            if (off <= wide) {
                const bool shell = off > wide - 1.2 || u < 1.2 || bow < 0.03 || y == -kDraught;
                w_.set(x, kSea + y, z, shell ? (y < 2 ? boot : hull) : y == kFree ? deck : y < kFree - 1 ? hull : air);
                if (y == kFree && shell) {
                    w_.set(x, kSea + y + 1, z, rail);
                }
            }
        }
        const double house_from = s.length * 0.14, house_to = house_from + 13;
        if (u >= house_from && u < house_to && off < half - 0.5) {
            for (int h = 1; h <= kBridge; ++h) {
                const bool skin = u < house_from + 1 || u >= house_to - 1 || off > half - 1.6 || h % 4 == 0;
                const bool wing = h > kBridge - 5;
                if (off > half - 5 && !wing) {
                    continue;
                }
                const bool shell = skin || (off > half - 6 && !wing);
                w_.set(x, kSea + kFree + h, z, !shell ? air : (h % 4 == 2 && column(v) % 3 != 0) || (h > kBridge - 4 && h < kBridge) ? glass : white);
            }
            if (off < 1 && u > house_from + 5 && u < house_from + 7) {
                for (int h = 1; h <= 9; ++h) {
                    w_.set(x, kSea + kFree + kBridge + h, z, white);
                }
            }
            return;
        }
        if (u > 6 && u < house_from - 2 && u > house_from - 10 && off < 4) {
            for (int h = 1; h <= kBridge - 6; ++h) {
                w_.set(x, kSea + kFree + h, z, h > kBridge - 11 ? w_.id(s.hull) : white);  // the funnel
            }
            return;
        }
        // Containers in bays across the deck.
        constexpr double kBay = kLong + 2;
        const double load = u < house_from ? 4 : house_to + 3;
        const int bay = step_of(u - load, kBay), row = step_of(v, kWide);
        const double in = u - load - bay * kBay;
        const double tip = s.length - 34;
        const bool behind = u < house_from - 12;
        if (u < load || in >= kLong || off > half - 2 || (!behind && u < house_to) || load + (bay + 1) * kBay > tip + 8) {
            return;
        }
        const int tiers = std::clamp(2 + static_cast<int>(3.4 * unit_at(0x51a, bay, static_cast<int>(s.length), 3) + 1.4 * unit_at(0x51b, bay, row, 5)), 1, 6);
        for (int n = 0; n < tiers; ++n) {
            box(x, z, kSea + kFree + n * kTall, in, hash_at(0x51c, bay, row, n + static_cast<int>(s.length) * 8));
        }
    }

    // A gantry on four legs with its boom out over the ship, or folded up when there is none.
    void crane(int x, int z, double a, double b, bool working) const {
        constexpr double kHalf = 9, kSea1 = 3, kGauge = 30, kReach = 46, kBack = 14, kLeg = 0.9;
        constexpr int kBoom = 40, kApex = 62, kPortal = 14;
        const double side = std::abs(a);
        if (side > kHalf + 1 || b > kSea1 + kGauge + kBack || b < -kReach) {
            return;
        }
        const BlockId steel = w_.id(q_.steel), white = w_.id("white_concrete"), cable = w_.id("iron_bars"), dark = w_.id("gray_concrete");
        const int floor = kSea + kDeckLevel;
        const auto put = [&](int h, BlockId block) { w_.set(x, floor + h, z, block); };
        const bool front = std::abs(b - kSea1) < kLeg, back = std::abs(b - kSea1 - kGauge) < kLeg, frame = std::abs(side - kHalf) < kLeg;
        if (frame && (front || back)) {
            const Metres foot = at(0, b);
            const int ground = kSea + static_cast<int>(std::floor(g_.survey->land.near(column(foot.x), column(foot.z)) + 0.5F));
            for (int y = std::min(ground, floor) + 1; y <= floor + kBoom; ++y) {
                w_.set(x, y, z, y < floor + 3 ? dark : steel);
            }
        }
        if ((side < kHalf + kLeg && (front || back)) || (frame && b > kSea1 && b < kSea1 + kGauge)) {
            put(kPortal, steel), put(kBoom, steel);
        }
        if (frame && b > kSea1 && b < kSea1 + kGauge) {
            put(kPortal + static_cast<int>((b - kSea1) / kGauge * (kBoom - kPortal)), steel);  // the brace
        }
        const bool beam = std::abs(side - 2.5) < 0.8, tie = side < 2.5 && std::abs(std::remainder(b, 6)) < 0.6;
        if ((beam || tie) && b >= 0) {
            put(kBoom + 1, steel);
            if (beam) {
                put(kBoom + 2, steel);
            }
        }
        // The frame over the front legs and the stays from its top.
        if (beam && front) {
            for (int h = kBoom; h <= kApex; ++h) {
                put(h, steel);
            }
        }
        if (side < 2.6 && front) {
            put(kApex, steel);
        }
        if (beam && b > kSea1 && b < kSea1 + kGauge) {
            put(kApex - static_cast<int>((b - kSea1) / kGauge * (kApex - kBoom)), cable);
        }
        if (working) {
            if ((beam || tie) && b < 0) {
                put(kBoom + 1, steel);
                if (beam) {
                    put(kBoom + 2, steel);
                    put(kApex + static_cast<int>(b / kReach * (kApex - kBoom - 3)), cable);
                }
            }
        } else if ((beam || side < 2.5) && b > -4 && b < 0.8) {
            // Folded: nearly upright, leaning out a little.
            for (int h = kBoom + 2; h < kBoom + 44; ++h) {
                if (std::abs(-b - (h - kBoom) * 0.06) < 0.8 && (beam || h % 6 == 0)) {
                    put(h, steel);
                }
            }
        }
        // The house for the winches, the driver's cabin and what hangs from it.
        if (side < 4 && b > kSea1 + kGauge - 6 && b < kSea1 + kGauge + 8) {
            for (int h = kBoom + 3; h <= kBoom + 7; ++h) {
                put(h, white);
            }
        }
        const double trolley = working ? -16 : 12;
        if (side < 1.6 && std::abs(b - trolley) < 1.6) {
            for (int h = kBoom - 3; h < kBoom; ++h) {
                put(h, h == kBoom - 2 ? w_.id("light_blue_stained_glass") : white);
            }
        } else if (working && side < 0.6 && std::abs(b - trolley - 3) < 0.6) {
            for (int h = kBoom - 10; h < kBoom; ++h) {
                put(h, cable);
            }
        }
    }

    World& w_;
    const Ground& g_;
    const Quay& q_;
    double long_, ax_, az_;
};

}  // namespace

void build_port(World& world, const Ground& ground) {
    constexpr double kFar = 400;
    for (const Quay& q : kQuays) {
        if (std::max(q.from.x, q.to.x) + kFar < world.x0() || std::min(q.from.x, q.to.x) - kFar > world.x0() + region_size || std::max(q.from.z, q.to.z) + kFar < world.z0() || std::min(q.from.z, q.to.z) - kFar > world.z0() + region_size) {
            continue;
        }
        Dock(world, ground, q).build();
    }
}

}  // namespace real
