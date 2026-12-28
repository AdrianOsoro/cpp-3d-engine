// A space centre: a rocket on its pad beside a service tower one can climb to the cabin, the hall where the next one is
// put together, mission control, and a museum under a glass vault. Which kind of rocket flies here depends on the seed.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "country/special.hpp"
#include "country/special_kit.hpp"

namespace special {
namespace {

constexpr int kPadU = 60, kPadV = 134, kPadHalf = 27, kPadTop = 7;
constexpr int kDeck = kPadTop + 4;  // top of the platform the rocket stands on
constexpr Rect2 kAssembly{120, 54, 162, 96};
constexpr int kAssemblyTall = 64;
constexpr Rect2 kMuseum{10, 36, 72, 64};
constexpr Rect2 kControl{106, 12, 140, 36}, kOffices{143, 14, 173, 30};

enum class Craft : std::uint8_t { capsule, plane, steel };

class SpaceCentre {
public:
    SpaceCentre(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "space centre"), rng_(stream_seed(p_.seed(), "rocket")), craft_(static_cast<Craft>(rng_.pick(0, 2))) {
        static constexpr std::array kAccents{"red", "blue", "orange", "cyan", "yellow"};
        accent_ = rng_.of(kAccents);
        boosters_ = craft_ == Craft::capsule ? 2 * rng_.pick(0, 2) : 0;
        white_ = Mix(p_.id("white_concrete"));
        concrete_ = p_.world().mix({{"smooth_stone", 5}, {"light_gray_concrete", 3}, {"andesite", 1}});
        steel_ = Mix(p_.id("light_gray_concrete"));
    }

    void build() {
        ground();
        pad();
        const double top = rocket(kPadU, kPadV, kDeck + 2, true);
        service_tower(static_cast<int>(top));
        masts();
        assembly_hall();
        crawler();
        control();
        museum();
        old_rockets();
        grandstand();
        fuel();
        for (int v = 34; v <= 104; v += 10) {
            tall_lamp(84, v);
            tall_lamp(103, v);
        }
        plant_rest(p_, 0.16, 0.25, 0.08);
        build_drive(p_, 94, 4, asphalt(p_.world()));
    }

private:
    World& w() { return p_.world(); }
    std::string colour(std::string_view what) const { return std::string(accent_) + "_" + std::string(what); }

    void tall_lamp(int u, int v) {
        const int g = p_.top(u, v);
        if (p_.cover(u, v) == Cover::built) {
            return;
        }
        for (int h = 1; h <= 6; ++h) {
            p_.put(u, g + h, v, h == 1 ? "polished_andesite" : "andesite_wall");
        }
        p_.put(u, g + 7, v, "smooth_stone_slab[type=bottom]");
        for (const int side : {-1, 1}) {
            p_.put(u + side, g + 7, v, "smooth_stone_slab[type=bottom]");
            p_.put(u + side, g + 6, v, "sea_lantern");
        }
        p_.mark(u, v, Cover::built);
    }

    void ground() {
        const Paving road = asphalt(w()), stone = stone_path(w());
        pave(p_, {89, 0, 98, 112}, road);
        for (int v = 2; v < 110; v += 6) {
            p_.fill(93, 0, v, 94, 0, v + 2, "white_concrete");
        }
        car_park(p_, {10, 6, 78, 28}, 0.55, rng_);
        pave(p_, {78, 10, 89, 16}, road);
        pave(p_, {74, 44, 89, 56}, stone);
        pave(p_, {98, 22, 105, 28}, stone);
        pave(p_, {98, 66, 119, 84}, road);
        // The way from the hall to the pad, wide and flat, on river stones.
        const Paving crawl{w().mix({{"gravel", 5}, {"andesite", 2}, {"stone", 1}}), Mix(p_.id("polished_andesite")), ""};
        pave_along(p_, curve(std::vector<P2>{{141, 97}, {141, 112}, {136, 126}, {122, 134}, {108, 134.5}, {86, 134.5}}), 9, crawl);
        pave_along(p_, curve(std::vector<P2>{{93.5, 111}, {90, 114}, {82, 114}}), 3, stone);
        flags();
    }

    void flags() {
        static constexpr std::array kColours{"red", "blue", "yellow", "green", "white", "orange", "light_blue"};
        for (int i = 0; i < 7; ++i) {
            const int u = 74 + (i % 2) * 7, v = 40 + (i / 2) * 7;
            if (p_.cover(u, v) == Cover::free) {
                flag(p_, u, v, 9, kColours[static_cast<std::size_t>(i)], kColours[static_cast<std::size_t>((i + 3) % 7)]);
            }
        }
    }

    // ---- The pad ----

    static double octagon(int u, int v) {
        const int a = std::abs(u), b = std::abs(v);
        return std::max({a + 0.0, b + 0.0, (a + b) * 0.76});
    }

    void pad() {
        const std::string stripe[2]{"yellow_concrete", "black_concrete"};
        for (int v = -kPadHalf; v <= kPadHalf; ++v) {
            for (int u = -kPadHalf; u <= kPadHalf; ++u) {
                const double d = octagon(u, v);
                const int pu = kPadU + u, pv = kPadV + v;
                if (d > kPadHalf) {
                    continue;
                }
                p_.mark(pu, pv, Cover::built);
                const bool trench = std::abs(u) <= 4;
                const int slope = static_cast<int>(kPadHalf - d);  // the sides lean in a little
                for (int h = 0; h <= kPadTop; ++h) {
                    if (trench && h > 0 && h < kPadTop) {
                        p_.put(pu, h, pv, air);
                    } else if (h == kPadTop && slope > 0) {
                        p_.put(pu, h, pv, slope == 1 ? Mix(p_.id(stripe[(u + v) & 1 ? 1 : 0])) : trench ? Mix(p_.id("polished_deepslate")) : concrete_);
                    } else if (h <= kPadTop - 2 + slope) {
                        p_.put(pu, h, pv, trench ? Mix(p_.id("polished_blackstone")) : (std::abs(u) == 5 && h > 0) ? Mix(p_.id("polished_deepslate")) : concrete_);
                    }
                }
                if (slope == 1 && !(u > 0 && std::abs(v) <= 9) && !(v < 0 && u >= 12 && u <= 15)) {
                    p_.put(pu, kPadTop + 1, pv, "iron_bars");
                }
            }
        }
        // The flame trench under it: open at both ends, with a wedge that throws the fire outwards, and scorched walls.
        for (int v = -5; v <= 5; ++v) {
            for (int u = -4; u <= 4; ++u) {
                for (int h = 1; h <= 5 - std::abs(v); ++h) {
                    p_.put(kPadU + u, h, kPadV + v, h == 5 - std::abs(v) && v != 0 ? p_.stairs("polished_blackstone_brick", v < 0 ? Side::back : Side::front) : "polished_blackstone_bricks");
                }
                if (std::hypot(u, v) < 4.6) {
                    p_.put(kPadU + u, kPadTop, kPadV + v, air);
                }
            }
        }
        for (int v = -kPadHalf + 3; v < kPadHalf; v += 6) {
            for (const int u : {-4, 4}) {
                p_.put(kPadU + u, 5, kPadV + v, p_.facing("wall_torch", u < 0 ? Side::right : Side::left));
            }
        }
        // The deck the rocket was driven here on, over four strong feet.
        for (int v = -10; v <= 10; ++v) {
            for (int u = -10; u <= 25; ++u) {
                const bool hole = std::hypot(u, v) < 4.6;
                const bool rim = std::abs(v) == 10 || u == -10 || u == 25;
                const bool foot = (std::abs(v) >= 7 && std::abs(v) <= 9) && (std::abs(u) >= 6 && std::abs(u) <= 9);
                const bool foot_right = (std::abs(v) >= 7 && std::abs(v) <= 9) && u >= 18 && u <= 21;
                for (int h = kPadTop + 1; h <= kDeck; ++h) {
                    if (h >= kDeck - 1 ? !hole : foot || foot_right) {
                        p_.put(kPadU + u, h, kPadV + v, rim && h == kDeck ? "gray_concrete" : h == kDeck ? "light_gray_concrete" : "gray_concrete");
                    } else if (h < kDeck - 1 || hole) {
                        p_.put(kPadU + u, h, kPadV + v, air);
                    }
                }
                if (rim && !(v == -10 && u >= 12 && u <= 15)) {
                    p_.put(kPadU + u, kDeck + 1, kPadV + v, "iron_bars");
                } else if (rim) {
                    p_.put(kPadU + u, kDeck + 1, kPadV + v, air);
                }
            }
        }
        // Steps for people: up the pad, and on up to the deck.
        steps_up(p_, kPadU + 12, 0, kPadV - kPadHalf - 5, Side::back, kPadTop, 4, "polished_andesite", concrete_);
        for (int i = 0; i < kDeck - kPadTop; ++i) {
            for (int u = 12; u <= 15; ++u) {
                const int v = kPadV - 10 - (kDeck - kPadTop) + i;
                for (int h = kPadTop + 1; h <= kPadTop + i; ++h) {
                    p_.put(kPadU + u, h, v, "polished_andesite");
                }
                p_.put(kPadU + u, kPadTop + 1 + i, v, p_.stairs("polished_andesite", Side::back));
            }
        }
        // A ramp for the crawler.
        constexpr int kRamp = 26;
        for (int i = 0; i < kRamp; ++i) {
            const double level = kPadTop * (1 - (i + 0.5) / kRamp);
            const int at = static_cast<int>(level);
            for (int v = -9; v <= 9; ++v) {
                const int u = kPadU + kPadHalf - 1 + i;
                for (int h = 1; h <= at; ++h) {
                    p_.put(u, h, kPadV + v, concrete_);
                }
                for (int h = at + 1; h <= kPadTop + 1; ++h) {
                    p_.put(u, h, kPadV + v, air);
                }
                p_.put(u, at, kPadV + v, std::abs(v) == 9 ? Mix(p_.id("polished_andesite")) : w().mix({{"andesite", 3}, {"gravel", 0.001}, {"stone", 2}}));
                if (level - at >= 0.5) {
                    p_.put(u, at + 1, kPadV + v, "andesite_slab[type=bottom]");
                }
                p_.mark(u, kPadV + v, Cover::built);
            }
        }
        // Floodlights on the corners.
        for (const int a : {-1, 1}) {
            for (const int b : {-1, 1}) {
                const int u = kPadU + a * 18, v = kPadV + b * 14;
                if (a > 0 && b == 0) {
                    continue;
                }
                for (int h = kPadTop + 1; h <= kPadTop + 7; ++h) {
                    p_.put(u, h, v, "andesite_wall");
                }
                for (int k = -1; k <= 1; ++k) {
                    p_.put(u, kPadTop + 8, v + k, "sea_lantern");
                    p_.put(u + a, kPadTop + 8, v + k, "gray_concrete");
                    p_.put(u, kPadTop + 9, v + k, "gray_concrete_slab[type=bottom]");
                }
            }
        }
        // A fence keeps the crowd away; the gates stand open.
        for (int i = -34; i <= 34; ++i) {
            for (const auto& [u, v] : {std::pair{kPadU + i, kPadV - 34}, {kPadU + i, kPadV + 34}, {kPadU - 34, kPadV + i}, {kPadU + 34, kPadV + i}}) {
                if (p_.cover(u, v) == Cover::free) {
                    p_.put(u, 1, v, "iron_bars");
                    p_.put(u, 2, v, "iron_bars");
                    p_.mark(u, v, Cover::planted);
                }
            }
        }
        pave_along(p_, curve(std::vector<P2>{{84, 114}, {80, 106}, {75, 102}, {73.5, 101}}), 2.4, stone_path(w()));
    }

    // ---- Rockets ----

    void shell(double u, double v, double r, int h0, int h1, const Mix& mix, bool hollow = true) { ring(p_, u, v, hollow && r > 2.4 ? r - 1.5 : -1, r, h0, h1, mix); }

    void nose(double u, double v, double r, int h, int length, const Mix& mix, double power = 0.6) {
        for (int k = 0; k <= length; ++k) {
            const double here = r * std::pow(1 - static_cast<double>(k) / (length + 0.6), power);
            ring(p_, u, v, here > 2.6 ? here - 1.8 : -1, std::max(0.45, here), h + k, h + k, mix);
        }
    }

    void engine(double u, double v, int h, double r) {
        ring(p_, u, v, r > 1.5 ? r - 1.1 : -1, r + 0.5, h, h, Mix(p_.id("polished_blackstone")));
        ring(p_, u, v, -1, r, h + 1, h + 1, Mix(p_.id("gray_concrete")));
    }

    // Returns the height of the crew's hatch, and leaves it in hatch_*. `flying` rockets are complete and can be entered.
    double rocket(int u, int v, int h, bool flying) {
        const Mix black(p_.id("black_concrete")), accent(p_.id(colour("concrete"))), orange(p_.id("orange_terracotta")), metal = w().mix({{"iron_block", 3}, {"smooth_quartz", 1}});
        hatch_v_ = v;
        hatch_u_ = u + 4;
        switch (craft_) {
            case Craft::capsule: {
                const double r = 4.4;
                for (const auto& [a, b] : {std::pair{-2, -2}, {2, -2}, {-2, 2}, {2, 2}, {0, 0}}) {
                    engine(u + a, v + b, h - 1, 1.0);
                }
                shell(u, v, r, h + 1, h + 30, white_);
                shell(u, v, r, h + 4, h + 5, accent);
                shell(u, v, r, h + 28, h + 30, black);
                // A chequered band, as test engineers like it.
                for (int b = -5; b <= 5; ++b) {
                    for (int a = -5; a <= 5; ++a) {
                        const double d = std::hypot(a, b);
                        for (int k = 14; k <= 19 && d <= r && d > r - 1.5; ++k) {
                            const bool dark = (static_cast<int>(std::floor((std::atan2(b, a) + 3.1416) / 1.5708)) + (k - 14) / 3) % 2 == 0;
                            p_.put(u + a, h + k, v + b, dark ? black : white_);
                        }
                    }
                }
                shell(u, v, r - 0.6, h + 31, h + 46, white_);
                shell(u, v, r - 0.6, h + 33, h + 33, accent);
                shell(u, v, r - 0.6, h + 45, h + 46, accent);
                for (int k = 36; k <= 43; ++k) {  // stripes up the side
                    for (const auto& [a, b] : {std::pair{0, -4}, {0, 4}, {-4, 0}}) {
                        p_.put(u + a, h + k, v + b, accent);
                    }
                }
                shell(u, v, 4.4, h + 47, h + 52, metal);
                shell(u, v, 4.4, h + 53, h + 56, white_);
                nose(u, v, 4.4, h + 57, 7, white_, 0.8);
                for (int k = 65; k <= 73; ++k) {  // the escape tower
                    p_.put(u, h + k, v, k > 70 ? "white_concrete" : "iron_bars");
                }
                p_.put(u, h + 74, v, "end_rod[facing=up]");
                for (int i = 0; i < boosters_; ++i) {
                    const double a = 0.785 + i * 2 * std::numbers::pi / boosters_ + (boosters_ == 2 ? 0.785 : 0);
                    const double bu = u + std::cos(a) * 6.9, bv = v + std::sin(a) * 6.9;
                    engine(bu, bv, h - 1, 1.2);
                    shell(bu, bv, 2.3, h + 1, h + 23, white_);
                    shell(bu, bv, 2.3, h + 20, h + 21, accent);
                    shell(bu, bv, 2.3, h + 2, h + 3, black);
                    nose(bu, bv, 2.3, h + 24, 5, accent, 0.7);
                }
                if (boosters_ == 0) {
                    fins(u, v, h, 4, 6, 9, accent);
                }
                hatch_ = h + 53;
                break;
            }
            case Craft::plane: {
                engine(u - 6, v + 2, h - 1, 1.8);
                engine(u + 6, v + 2, h - 1, 1.8);
                shell(u, v + 2, 4.3, h + 5, h + 44, orange);
                nose(u, v + 2, 4.3, h + 45, 9, orange, 0.6);
                for (const int side : {-1, 1}) {
                    shell(u + side * 6.6, v + 2, 2.4, h + 1, h + 38, white_);
                    shell(u + side * 6.6, v + 2, 2.4, h + 30, h + 31, accent);
                    shell(u + side * 6.6, v + 2, 2.4, h + 8, h + 8, black);
                    nose(u + side * 6.6, v + 2, 2.4, h + 39, 5, white_, 0.7);
                }
                // The plane stands on its tail with its back to the tank... its wings spread to both sides.
                const double pv = v - 5.6;
                for (int k = 1; k <= 38; ++k) {
                    const double r = k > 31 ? 3.3 * std::pow(1 - (k - 31) / 8.5, 0.55) : 3.3;
                    for (int b = -4; b <= 3; ++b) {
                        for (int a = -4; a <= 4; ++a) {
                            const double d = std::hypot(a, b * 1.0);
                            if (d <= r && (d > r - 1.5 || k < 2 || r < 2.6)) {
                                p_.put(u + a, h + k, static_cast<int>(std::lround(pv)) + b, b >= 2 ? black : white_);
                            }
                        }
                    }
                    const int span = k < 3 ? 11 : k <= 20 ? 11 - (k - 3) / 2 : k <= 30 ? 3 : 0;
                    for (int a = 4; a <= span; ++a) {
                        for (const int side : {-1, 1}) {
                            p_.put(u + side * a, h + k, v - 5, a >= span - 0 ? accent : white_);
                            p_.put(u + side * a, h + k, v - 4, black);
                        }
                    }
                    for (int b = 0; b < (k < 12 ? 6 - k / 2 : 0); ++b) {  // the tail fin
                        p_.put(u, h + k, v - 9 - b, b == 5 - k / 2 ? accent : white_);
                    }
                }
                for (const int side : {-2, 0, 2}) {
                    engine(u + side, v - 6, h - 1, 0.8);
                }
                for (int a = -2; a <= 2; ++a) {
                    p_.put(u + a, h + 33, v - 8, "black_stained_glass");
                }
                hatch_ = h + 27;
                hatch_v_ = v - 6;
                hatch_u_ = u + 3;
                break;
            }
            case Craft::steel: {
                const double r = 5.3;
                for (int i = 0; i < 6; ++i) {
                    engine(std::round(u + 3 * std::cos(i * 1.047)), std::round(v + 3 * std::sin(i * 1.047)), h - 1, 0.9);
                }
                shell(u, v, r, h + 1, h + 36, metal);
                for (const int k : {8, 15, 22, 29}) {
                    shell(u, v, r, h + k, h + k, Mix(p_.id("light_gray_concrete")));
                }
                shell(u, v, r, h + 34, h + 36, black);
                shell(u, v, r, h + 37, h + 58, metal);
                for (const int k : {43, 50}) {
                    shell(u, v, r, h + k, h + k, Mix(p_.id("light_gray_concrete")));
                }
                nose(u, v, r, h + 59, 13, metal, 0.55);
                for (int k = 37; k <= 62; ++k) {  // tiles on the side that meets the air
                    for (int a = -5; a <= 5; ++a) {
                        for (int b = 1; b <= 5; ++b) {
                            if (p_.get(u + a, h + k, v + b) != air && b >= 3) {
                                p_.put(u + a, h + k, v + b, black);
                            }
                        }
                    }
                }
                fins(u, v, h, 5, 5, 8, accent);
                for (const int side : {-1, 1}) {  // folded flaps
                    for (int k = 0; k < 9; ++k) {
                        for (int a = 0; a < 4 - k / 3; ++a) {
                            p_.put(u + side * (5 + a), h + 38 + k, v + (side > 0 ? 3 : 0), black);
                            if (k < 6 && a < 3) {
                                p_.put(u + side * (5 + a - (a > 0 ? 1 : 0)), h + 57 + k, v + (side > 0 ? 3 : 0), black);
                            }
                        }
                    }
                }
                hatch_ = h + 51;
                hatch_u_ = u + 5;
                break;
            }
        }
        if (flying) {
            cabin(u, craft_ == Craft::plane ? v - 6 : v);
        }
        return hatch_;
    }

    void fins(int u, int v, int h, int from, int reach, int tall, const Mix& mix) {
        for (int k = 0; k < tall; ++k) {
            for (int a = from; a < from + reach * (tall - k) / tall; ++a) {
                for (const Side side : all_sides) {
                    p_.put(u + du(side) * a, h + k - 1, v + dv(side) * a, a + 1 >= from + reach * (tall - k) / tall ? Mix(p_.id("black_concrete")) : mix);
                }
            }
        }
    }

    // Where the crew sits: lined, lit, with couches, instruments and round windows.
    void cabin(int u, int v) {
        const int f = hatch_ - 1;
        const double r = craft_ == Craft::plane ? 2.3 : craft_ == Craft::steel ? 3.9 : 3.0;
        for (int b = -4; b <= 4; ++b) {
            for (int a = -4; a <= 4; ++a) {
                if (std::hypot(a, b) <= r) {
                    p_.put(u + a, f, v + b, "light_gray_concrete");
                    for (int k = 1; k <= 3; ++k) {
                        p_.put(u + a, f + k, v + b, air);
                    }
                    p_.put(u + a, f + 4, v + b, (a + b) % 3 == 0 ? "sea_lantern" : "light_gray_concrete");
                }
            }
        }
        p_.put(u - 1, f + 1, v - 1, p_.stairs("polished_blackstone", Side::right));
        p_.put(u - 1, f + 1, v + 1, p_.stairs("polished_blackstone", Side::right));
        p_.put(u - 2, f + 1, v, p_.facing("lectern", Side::right, "has_book=false,powered=false"));
        p_.put(u, f + 1, v + 2, "observer[facing=up,powered=false]");
        p_.put(u, f + 1, v - 2, "note_block[instrument=harp,note=0,powered=false]");
        for (const int side : {-1, 1}) {
            for (int b = 2; b <= 6; ++b) {
                const BlockId there = p_.get(u, f + 2, v + side * b);
                if (there != air && std::abs(b) >= static_cast<int>(r)) {
                    p_.put(u, f + 2, v + side * b, "tinted_glass");
                    break;
                }
            }
        }
        // The hatch.
        for (int a = static_cast<int>(r) - 1; a <= 6; ++a) {
            for (int k = 1; k <= 2; ++k) {
                if (p_.get(u + a, f + k, v) != air) {
                    p_.put(u + a, f + k, v, air);
                    if (a > r) {
                        p_.put(u + a, f, v, "light_gray_concrete");
                    }
                }
            }
        }
    }

    // ---- The service tower ----

    void service_tower(int hatch) {
        constexpr int kHalf = 5, kStorey = 6;
        const int cu = kPadU + 17, cv = craft_ == Craft::plane ? kPadV - 4 : kPadV;
        const Rect2 r{cu - kHalf, cv - kHalf, cu + kHalf, cv + kHalf};
        // One floor must be level with the hatch, so the lowest storey takes up what is left over.
        const int walk = hatch - 1;  // the hatch's floor block
        std::vector<int> floors{kDeck};
        for (int h = kDeck + kStorey + (walk - kDeck) % kStorey; h <= walk + kStorey; h += kStorey) {
            floors.push_back(h);
        }
        const int top = floors.back();
        const std::string frame = colour("concrete");
        for (std::size_t i = 0; i + 1 < floors.size(); ++i) {
            const int foot = floors[i], tall = floors[i + 1] - foot;
            for (int h = foot + 1; h <= foot + tall; ++h) {
                const bool floor = h == foot + tall;
                for (int v = r.v0; v <= r.v1; ++v) {
                    for (int u = r.u0; u <= r.u1; ++u) {
                        const bool rim_u = u == r.u0 || u == r.u1, rim_v = v == r.v0 || v == r.v1;
                        if (rim_u && rim_v) {
                            p_.put(u, h, v, frame);
                        } else if (floor) {
                            p_.put(u, h, v, rim_u || rim_v ? frame : "smooth_stone");
                        } else if (rim_u || rim_v) {
                            // Crossed braces, and rails at each floor.
                            const int along = rim_v ? u - r.u0 : v - r.v0, a = (h - foot) * 10 / tall;
                            if (along == a || 10 - along == a) {
                                p_.put(u, h, v, "light_gray_concrete");
                            } else if (h == foot + 1) {
                                p_.put(u, h, v, "iron_bars");
                            }
                        }
                    }
                }
            }
        }
        // A lift shaft in the middle, for show, with lights; the stair winds round it.
        for (int h = kDeck + 1; h < top; ++h) {
            for (int b = -1; b <= 1; ++b) {
                for (int a = -1; a <= 1; ++a) {
                    p_.put(cu + a, h, cv + b, a == 0 && b == 0 ? "iron_chain[axis=y]" : (a == 0 || b == 0) ? ((h - walk) % kStorey == -2 || (h - walk) % kStorey == 4 ? "sea_lantern" : "glass") : "gray_concrete");
                }
            }
        }
        double turned = 0.06;
        for (std::size_t i = 0; i + 1 < floors.size(); ++i) {
            turned = ring_stair(p_, r.inset(2), floors[i], floors[i + 1] - floors[i], turned, "smooth_stone_slab") + 0.08;
        }
        for (int v = cv - 1; v <= cv + 1; ++v) {
            for (int h = kDeck + 1; h <= kDeck + 3; ++h) {
                p_.put(r.u1, h, v, air);
            }
        }
        // The crew's bridge, glazed, with a white room at its end; two more arms carry hoses.
        for (int u = hatch_u_ + 1; u <= r.u0; ++u) {
            for (int b = -2; b <= 2; ++b) {
                p_.put(u, walk, hatch_v_ + b, "light_gray_concrete");
                p_.put(u, walk + 4, hatch_v_ + b, "white_concrete");
                for (int k = 1; k <= 3; ++k) {
                    const bool wall = std::abs(b) == 2, room = u <= hatch_u_ + 4;
                    p_.put(u, walk + k, hatch_v_ + b, !wall ? "air" : room ? "white_concrete" : k == 1 ? "light_gray_concrete" : "light_blue_stained_glass");
                }
            }
        }
        for (int b = -2; b <= 2; ++b) {
            for (int k = 1; k <= 3; ++k) {
                p_.put(hatch_u_ + 1, walk + k, hatch_v_ + b, b == 0 && k < 3 ? "air" : "white_concrete");
            }
        }
        p_.put(hatch_u_ + 3, walk + 4, hatch_v_, "sea_lantern");
        p_.put(hatch_u_ + 8 < r.u0 ? hatch_u_ + 7 : hatch_u_ + 5, walk + 4, hatch_v_, "sea_lantern");
        p_.put(hatch_u_ + 3, walk + 1, hatch_v_ + 1, "barrel[facing=up,open=false]");
        p_.put(hatch_u_ + 3, walk + 2, hatch_v_ + 1, "potted_dandelion");  // someone wished them well
        for (const int down : {14, 28}) {
            const int h = walk - down;
            if (h < kDeck + 8) {
                continue;
            }
            for (int u = r.u0 - 1; u > kPadU && p_.get(u, h, kPadV) == air; --u) {
                p_.put(u, h, kPadV, frame);
                p_.put(u, h - 1, kPadV, (u % 3 == 0) ? "black_concrete" : "iron_bars");
                p_.put(u, h, kPadV + 1, "iron_bars");
            }
        }
        // A crane and a rod on top.
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                if (u == r.u0 || u == r.u1 || v == r.v0 || v == r.v1) {
                    p_.put(u, top + 1, v, "iron_bars");
                }
            }
        }
        for (int h = top + 1; h <= top + 7; ++h) {
            p_.put(cu, h, cv, "yellow_concrete");
        }
        for (int a = -12; a <= 6; ++a) {
            p_.put(cu + a, top + 7, cv, a > 4 ? "gray_concrete" : "yellow_concrete");
        }
        for (int h = top + 3; h < top + 7; ++h) {
            p_.put(cu - 11, h, cv, "iron_chain[axis=y]");
        }
        p_.put(cu, top + 8, cv, "redstone_lamp[lit=false]");
        p_.put(cu, top + 9, cv, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
        p_.put(cu + 3, top + 1, cv + 3, p_.facing("lectern", Side::back, "has_book=false,powered=false"));
    }

    // Three thin masts taller than the rocket catch the lightning.
    void masts() {
        for (const auto& [u, v] : {std::pair{kPadU - 31, kPadV - 20}, {kPadU + 31, kPadV - 26}, {kPadU - 4, kPadV + 38}}) {
            constexpr int kTall = 92;
            p_.mark(Rect2{u - 3, v - 3, u + 3, v + 3}, Cover::built);
            p_.fill(u - 3, 0, v - 3, u + 3, 1, v + 3, concrete_);
            for (int h = 2; h <= kTall; ++h) {
                const int half = h < 34 ? 2 : h < 66 ? 1 : 0;
                const bool band = h / 8 % 2 == 0;
                for (int b = -half; b <= half; ++b) {
                    for (int a = -half; a <= half; ++a) {
                        const bool corner = std::abs(a) == half && std::abs(b) == half;
                        const bool edge = std::abs(a) == half || std::abs(b) == half;
                        if (corner) {
                            p_.put(u + a, h, v + b, band ? "red_concrete" : "white_concrete");
                        } else if (edge && h % 4 == 0) {
                            p_.put(u + a, h, v + b, band ? "red_concrete" : "white_concrete");
                        } else if (edge && h % 4 == 2) {
                            p_.put(u + a, h, v + b, "iron_bars");
                        }
                    }
                }
            }
            p_.put(u, kTall + 1, v, "ochre_froglight[axis=y]");
            p_.put(u, kTall + 2, v, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
        }
    }

    // ---- The hall where rockets are put together ----

    void assembly_hall() {
        const Rect2 r = kAssembly;
        const int H = kAssemblyTall, cu = r.mid_u(), cv = r.mid_v();
        p_.mark(Rect2{r.u0 - 2, r.v0 - 2, r.u1 + 2, r.v1 + 2}, Cover::built);
        const Mix panel = w().mix({{"white_concrete", 5}, {"smooth_quartz", 2}}), rib(p_.id("light_gray_concrete")), dark(p_.id("gray_concrete"));
        for (int h = 0; h <= H; ++h) {
            for (int v = r.v0; v <= r.v1; ++v) {
                for (int u = r.u0; u <= r.u1; ++u) {
                    const bool rim_u = u == r.u0 || u == r.u1, rim_v = v == r.v0 || v == r.v1;
                    if (!rim_u && !rim_v) {
                        p_.put(u, h, v, h == 0 ? Mix(p_.id("smooth_stone")) : h == H ? dark : Mix(air));
                        continue;
                    }
                    const int along = rim_v ? u - r.u0 : v - r.v0;
                    const bool glass = along % 7 == 3 && h % 16 > 3 && h % 16 < 13 && h < H - 4 && !(rim_u && rim_v);
                    p_.put(u, h, v, h < 3 ? dark : glass ? Mix(p_.id("light_blue_stained_glass")) : h % 16 == 0 ? rib : panel);
                }
            }
        }
        // Ribs outside, a cornice, and a base.
        for (int i = -1; i <= r.width(); ++i) {
            const bool post = i % 7 == 0 || i == -1 || i == r.width();
            for (int h = 1; h <= H + 1; ++h) {
                const bool band = h >= H - 2 || h <= 2;
                if (post || band) {
                    const Mix& what = band ? dark : rib;
                    p_.put(r.u0 + i, h, r.v0 - 1, what);
                    p_.put(r.u0 + i, h, r.v1 + 1, what);
                    p_.put(r.u0 - 1, h, r.v0 + i, what);
                    p_.put(r.u1 + 1, h, r.v0 + i, what);
                }
            }
        }
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                if (u == r.u0 || u == r.u1 || v == r.v0 || v == r.v1) {
                    p_.put(u, H + 1, v, dark);
                    p_.put(u, H + 2, v, "iron_bars");
                }
            }
        }
        emblem(r, H);
        // The great door towards the pad stands open; its leaves have slid up under the roof.
        for (int u = cu - 9; u <= cu + 9; ++u) {
            for (int h = 1; h <= H - 6; ++h) {
                const bool frame = std::abs(u - cu) == 9 || h == H - 6;
                p_.put(u, h, r.v1, frame ? Mix(p_.id(h / 2 % 2 == 0 ? "yellow_concrete" : "black_concrete")) : h > H - 16 ? (h % 5 == 0 ? rib : panel) : Mix(air));
                p_.put(u, h, r.v1 + 1, frame ? dark : Mix(air));
            }
        }
        // A door for people, towards the road.
        for (int v = cv - 2; v <= cv + 2; ++v) {
            for (int h = 1; h <= 5; ++h) {
                p_.put(r.u0, h, v, h <= 4 && std::abs(v - cv) < 2 ? "air" : "yellow_concrete");
                p_.put(r.u0 - 1, h, v, air);
            }
        }
        for (int v = cv - 3; v <= cv + 3; ++v) {
            for (int out = 1; out <= 3; ++out) {
                p_.put(r.u0 - out, 6, v, "smooth_quartz_slab[type=bottom]");
            }
        }
        // The next rocket, on its own deck.
        for (int v = cv - 8; v <= cv + 8; ++v) {
            for (int u = cu - 8; u <= cu + 8; ++u) {
                const bool leg = std::abs(u - cu) > 5 && std::abs(v - cv) > 5;
                for (int h = 1; h <= 3; ++h) {
                    if (leg || h == 3) {
                        p_.put(u, h, v, h == 3 ? "gray_concrete" : "light_gray_concrete");
                    }
                }
            }
        }
        unfinished_rocket(cu, cv, 5);
        galleries(r, cu, cv, H);
        for (int v = r.v0 + 3; v <= r.v1 - 3; v += 9) {
            for (int u = r.u0 + 3; u <= r.u1 - 3; u += 9) {
                p_.put(u, H - 1, v, "sea_lantern");
            }
        }
        // Boxes, engines and barrels along the walls.
        for (int i = 0; i < 9; ++i) {
            const int u = i % 2 == 0 ? r.u0 + 3 + i : r.u1 - 12 + i, v = i < 5 ? r.v1 - 3 - i % 3 * 3 : r.v0 + 13 + i;
            if (p_.get(u, 1, v) == air && p_.get(u + 1, 1, v + 1) == air) {
                p_.fill(u, 1, v, u + 1, 1 + i % 2, v + 1, i % 3 == 0 ? "orange_terracotta" : i % 3 == 1 ? "barrel[facing=up,open=false]" : "light_gray_concrete");
            }
        }
    }

    void unfinished_rocket(int cu, int cv, int h) {
        const Mix black(p_.id("black_concrete")), accent(p_.id(colour("concrete"))), primer(p_.id("lime_terracotta"));
        for (const auto& [a, b] : {std::pair{-2, -2}, {2, -2}, {-2, 2}, {2, 2}}) {
            engine(cu + a, cv + b, h - 1, 1.0);
        }
        shell(cu, cv, 4.4, h + 1, h + 20, white_);
        shell(cu, cv, 4.4, h + 4, h + 5, accent);
        shell(cu, cv, 4.4, h + 18, h + 20, black);
        shell(cu, cv, 3.8, h + 21, h + 30, primer);
        // The next stage hangs from the crane, just above its place.
        shell(cu, cv, 3.8, h + 34, h + 43, white_);
        shell(cu, cv, 3.8, h + 34, h + 34, black);
        disc(p_, cu, cv, 3.8, h + 43, steel_);
        for (const auto& [a, b] : {std::pair{-3, 0}, {3, 0}, {0, -3}, {0, 3}}) {
            for (int k = 44; k <= 47; ++k) {
                p_.put(cu + a, h + k, cv + b, "iron_chain[axis=y]");
            }
        }
        for (int a = -kAssembly.width() / 2 + 1; a <= kAssembly.width() / 2 - 1; ++a) {
            for (const int b : {-3, -2, 2, 3}) {
                p_.put(cu + a, h + 48, cv + b, "yellow_concrete");
            }
        }
        p_.fill(cu - 4, h + 48, cv - 4, cu + 4, h + 49, cv + 4, "gray_concrete");
    }

    // Work platforms on three levels, joined by stairs in a corner tower that ends on the roof.
    void galleries(const Rect2& r, int cu, int cv, int H) {
        constexpr int kStorey = 6;
        const Rect2 tower{r.u1 - 8, r.v0 + 1, r.u1 - 1, r.v0 + 8};
        double turned = 0.3;
        for (int f = 0; f + kStorey <= H; f += kStorey) {
            for (int v = tower.v0; v <= tower.v1; ++v) {
                for (int u = tower.u0; u <= tower.u1; ++u) {
                    p_.put(u, f + kStorey, v, "smooth_stone");
                }
            }
            for (int h = f + 1; h <= f + kStorey; ++h) {
                p_.put(tower.u0, h, tower.v1, "yellow_concrete");
            }
            p_.put(tower.u0 + 3, f + kStorey - 1, tower.v0 + 3, "lantern[hanging=true]");
            for (int i = tower.u0 + 1; i <= tower.u1; ++i) {
                p_.put(i, f + kStorey + 1, tower.v1, "iron_bars");
            }
            for (int i = tower.v0; i < tower.v1; ++i) {
                p_.put(tower.u0, f + kStorey + 1, i, "iron_bars");
            }
        }
        for (int f = 0; f + kStorey <= H; f += kStorey) {
            turned = ring_stair(p_, tower.inset(1), f, kStorey, turned, "smooth_stone_slab") + 0.08;
        }
        // H is not a whole number of storeys: a few more steps lead out onto the roof.
        const int last = H / kStorey * kStorey;
        for (int h = last + 1; h <= H + 2; ++h) {
            p_.put(tower.u0 + 2, h, tower.v0 + 1, air);
        }
        for (int h = last + 1; h <= H; ++h) {
            p_.put(tower.u0 + 2, h, tower.v0, "gray_concrete");
            p_.put(tower.u0 + 2, h, tower.v0 + 1, p_.facing("ladder", Side::back));
        }
        p_.put(tower.u0 + 4, H + 1, tower.v0 + 3, p_.facing("lectern", Side::back, "has_book=false,powered=false"));
        for (const int f : {12, 24, 36}) {
            // A walkway from the tower, then a ring round the rocket.
            for (int b = -8; b <= 8; ++b) {
                for (int a = -8; a <= 8; ++a) {
                    const double d = std::hypot(a, b);
                    if (d <= 8.4 && d > 5.2) {
                        p_.put(cu + a, f, cv + b, "yellow_concrete_slab[type=top]");
                        if (d > 7.5) {
                            p_.put(cu + a, f + 1, cv + b, "iron_bars");
                        }
                    }
                }
            }
            for (int v = tower.v1; v <= cv; ++v) {
                for (int k = 0; k <= 3; ++k) {
                    const int u = tower.u0 + 1 + k;
                    const bool rim = k == 0 || k == 3;
                    p_.put(u, f, v, rim ? "yellow_concrete" : "yellow_concrete_slab[type=top]");
                    p_.put(u, f + 1, v, rim ? "iron_bars" : "air");
                }
            }
            for (int u = cu + 6; u <= tower.u0 + 4; ++u) {
                for (int k = -1; k <= 2; ++k) {
                    const bool rim = k == -1 || k == 2;
                    p_.put(u, f, cv + k, rim ? "yellow_concrete" : "yellow_concrete_slab[type=top]");
                    p_.put(u, f + 1, cv + k, rim && !(k == -1 && u > tower.u0 + 1 && u < tower.u0 + 4) ? "iron_bars" : "air");
                }
            }
            p_.put(tower.u0 + 4, f + 1, cv, "iron_bars");
            p_.put(tower.u0 + 4, f + 1, cv + 1, "iron_bars");
            // The posts that carry it.
            for (int h = 1; h < f; ++h) {
                p_.put(tower.u0 + 4, h, cv + 2, "gray_concrete");
            }
        }
    }

    // A ringed star, forty blocks up, on the two sides that people see first.
    void emblem(const Rect2& r, int H) {
        const int cu = r.mid_u(), ch = H - 20;
        for (int h = -12; h <= 12; ++h) {
            for (int a = -12; a <= 12; ++a) {
                const double d = std::hypot(a, h), orbit = std::hypot(a * 0.86 + h * 0.5, (h * 0.86 - a * 0.5) * 2.7);
                std::string what;
                if (d < 7.5) {
                    what = colour("concrete");
                }
                if (std::abs(a) + std::abs(h) < 4 || (a == 0 && std::abs(h) < 6) || (h == 0 && std::abs(a) < 6)) {
                    what = "white_concrete";
                }
                if (std::abs(orbit - 11) < 0.9 && !(d < 7.5 && h * 0.86 - a * 0.5 > 0)) {
                    what = "black_concrete";
                }
                if (what.empty()) {
                    continue;
                }
                p_.put(cu + a, ch + h, r.v0 - 1, what);
                p_.put(cu + a, ch + h, r.v0, "gray_concrete");
                p_.put(r.u0 - 1, ch + h, r.mid_v() + a, what);
                p_.put(r.u0, ch + h, r.mid_v() + a, "gray_concrete");
            }
        }
    }

    // The machine that carries rockets, on its way back.
    void crawler() {
        const int u = 141, v = 110;
        for (int b = -8; b <= 8; ++b) {
            for (int a = -7; a <= 7; ++a) {
                const bool track = std::abs(a) >= 5 && std::abs(b) >= 3;
                if (track) {
                    for (int h = 1; h <= 3; ++h) {
                        const bool end = std::abs(b) == 8 || std::abs(b) == 3;
                        if (!(end && h != 2)) {
                            p_.put(u + a, h, v + b, h == 2 ? "gray_concrete" : "black_concrete");
                        }
                    }
                }
                p_.put(u + a, 4, v + b, std::abs(a) == 7 || std::abs(b) == 8 ? "yellow_concrete" : "light_gray_concrete");
                if (std::abs(a) == 7 || std::abs(b) == 8) {
                    p_.put(u + a, 5, v + b, "iron_bars");
                }
            }
        }
        for (const auto& [a, b] : {std::pair{-5, -7}, {5, 7}}) {
            p_.fill(u + a - 1, 5, v + b - (b > 0 ? 1 : 0), u + a + 1, 6, v + b + (b > 0 ? 0 : 1), "white_concrete");
            p_.fill(u + a - 1, 6, v + b, u + a + 1, 6, v + b, "black_stained_glass");
            p_.fill(u + a - 1, 7, v + b - (b > 0 ? 1 : 0), u + a + 1, 7, v + b + (b > 0 ? 0 : 1), "smooth_quartz_slab[type=bottom]");
        }
        p_.mark(Rect2{u - 8, v - 9, u + 8, v + 9}, Cover::built);
    }

    // ---- Mission control ----

    void control() {
        const Skin skin = make_skin(w(), "modern");
        const Rect2 r = kControl;
        const int H = 11;
        Hall hall;
        hall.walls = r;
        hall.height = H;
        hall.cap = Cap::flat;
        hall.openings = {{Side::left, r.depth() / 2 - 1, 2}, {Side::right, 9, 2}};
        hall.bay = 5;
        hall.windows = false;
        hall.ceiling_lights = false;
        build_hall(p_, hall, skin);
        // Bands of dark glass between the piers.
        for (int i = 3; i < r.width() - 3; ++i) {
            for (int h = 4; h <= 8; ++h) {
                if (i % 5 != 0) {
                    p_.put(r.u0 + i, h, r.v0, "gray_stained_glass_pane");
                }
            }
        }
        // The floor falls in steps towards the screen on the back wall.
        const int back = r.v1 - 1;
        for (int v = r.v0 + 1; v <= back; ++v) {
            const int row = std::clamp((back - 5 - v) / 4, 0, 3);
            for (int u = r.u0 + 1; u < r.u1; ++u) {
                const bool aisle = u <= r.u0 + 2 || u >= r.u1 - 2 || std::abs(u - r.mid_u()) <= 1;
                p_.put(u, 0, v, "gray_concrete");
                if (u > r.u0 + 2 && u < r.u1 - 2) {
                    for (int h = 1; h <= row; ++h) {
                        p_.put(u, h, v, "light_gray_concrete");
                    }
                }
                const int in_row = (back - 5 - v) % 4;
                if (v > back - 5 || v < r.v0 + 4 || aisle) {
                    if (std::abs(u - r.mid_u()) <= 1 && row > 0 && v <= back - 5 && in_row == 0 && row < 4) {
                        p_.put(u, row, v, p_.stairs("smooth_quartz", Side::front));
                    }
                    continue;
                }
                if (in_row == 1) {
                    p_.put(u, row + 1, v, "smooth_quartz_slab[type=top]");
                    if (u % 2 == 0) {
                        p_.put(u, row + 2, v, p_.facing("iron_trapdoor", Side::front, "half=bottom,open=true,powered=false,waterlogged=false"));
                    } else if (u % 6 == 1) {
                        p_.put(u, row + 2, v, "light_gray_candle[candles=1,lit=false,waterlogged=false]");
                    }
                } else if (in_row == 2 && u % 2 == 0) {
                    p_.put(u, row + 1, v, p_.stairs("polished_blackstone", Side::front));
                }
            }
        }
        // The screen: a map of the world with the path of the flight on it.
        for (int u = r.u0 + 4; u <= r.u1 - 4; ++u) {
            for (int h = 3; h <= 10; ++h) {
                const double land = fbm2(p_.seed(), u / 6.0, h / 4.0, 3);
                const double path = 6.5 + 2.6 * std::sin((u - r.u0) * 0.33);
                const bool frame = u == r.u0 + 4 || u == r.u1 - 4 || h == 3 || h == 10;
                p_.put(u, h, r.v1, frame ? "black_concrete" : std::abs(h - path) < 0.55 ? "ochre_froglight[axis=y]" : land > 0.55 ? "lime_concrete" : "blue_concrete");
            }
        }
        for (const int v : {r.v0 + 5, r.v0 + 11, r.v0 + 17}) {
            for (int u = r.u0 + 5; u < r.u1 - 3; u += 6) {
                p_.put(u, H, v, "sea_lantern");
            }
        }
        for (int u = r.u0 + 1; u < r.u1; ++u) {
            for (int v = r.v0 + 1; v < r.v1; ++v) {
                p_.put_if_air(u, H, v, "gray_concrete");
            }
        }
        p_.put(r.mid_u() + 3, 1, back - 2, p_.facing("lectern", Side::front, "has_book=false,powered=false"));
        // Dishes on the roof.
        dish(r.u0 + 8, H + 2, r.v0 + 9, 5, 0.5);
        dish(r.u1 - 8, H + 2, r.v0 + 15, 4, -0.4);

        Building offices;
        offices.walls = kOffices;
        offices.floors = 3;
        offices.storey = 5;
        offices.bay = 5;
        offices.wide_windows = true;
        offices.doors = {{Side::front, 14, 2}, {Side::left, 7, 2}};
        offices.rooms = [](int floor, int index) {
            static constexpr std::array kPlan{Room::office, Room::lab, Room::lounge, Room::office, Room::store, Room::classroom, Room::office, Room::workshop, Room::kitchen};
            return kPlan[static_cast<std::size_t>(floor * 4 + index) % kPlan.size()];
        };
        build_storeys(p_, offices, skin, rng_);
        // A covered way joins the two.
        for (int v = 20; v <= 24; ++v) {
            for (int u = r.u1 + 1; u < kOffices.u0; ++u) {
                p_.put(u, 0, v, "smooth_stone");
                p_.put(u, 4, v, "smooth_quartz_slab[type=bottom]");
                for (int h = 1; h <= 3; ++h) {
                    p_.put(u, h, v, v == 20 || v == 24 ? "light_blue_stained_glass" : "air");
                }
            }
        }
        pave(p_, {kOffices.u0 + 11, 4, kOffices.u0 + 18, kOffices.v0 - 2}, stone_path(w()));
        pave(p_, {99, 3, kOffices.u0 + 18, 7}, stone_path(w()));
    }

    void dish(int u, int h, int v, int radius, double lean) {
        p_.fill(u - 1, h, v - 1, u + 1, h, v + 1, "gray_concrete");
        for (int k = 1; k <= 3; ++k) {
            p_.put(u, h + k, v, "light_gray_concrete");
        }
        for (int b = -radius; b <= radius; ++b) {
            for (int a = -radius; a <= radius; ++a) {
                const double d = std::hypot(a, b);
                if (d <= radius + 0.3) {
                    const int up = static_cast<int>(std::lround(d * d / (2.6 * radius) + lean * a + std::abs(lean) * radius * 0.6));
                    p_.put(u + a, h + 4 + up, v + b, d > radius - 0.8 ? "light_gray_concrete" : "white_concrete");
                    if (std::abs(lean * a) > 0.5) {
                        p_.put_if_air(u + a, h + 3 + up, v + b, "light_gray_concrete");
                    }
                }
            }
        }
        const int mid = h + 4 + static_cast<int>(std::lround(std::abs(lean) * radius * 0.6));
        for (int k = 1; k <= radius; ++k) {
            p_.put(u, mid + k, v, k == radius ? "red_concrete" : "iron_bars");
        }
    }

    // ---- The museum ----

    void museum() {
        const Rect2 r = kMuseum;
        const double half = (r.depth() - 1) / 2.0, mid = (r.v0 + r.v1) / 2.0;
        const int spring = 5;
        p_.mark(Rect2{r.u0 - 2, r.v0 - 2, r.u1 + 2, r.v1 + 2}, Cover::built);
        const auto arch = [&](double off) { return spring + std::sqrt(std::max(0.0, 1 - off * off / (half * half + 14))) * 12.5; };
        for (int u = r.u0; u <= r.u1; ++u) {
            const bool rib = (u - r.u0) % 6 == 0 || u == r.u1, end = u == r.u0 || u == r.u1;
            for (int v = r.v0; v <= r.v1; ++v) {
                const double off = v - mid;
                const int top = static_cast<int>(std::lround(arch(off)));
                const int next = std::min(static_cast<int>(std::lround(arch(off - 1))), static_cast<int>(std::lround(arch(off + 1))));
                p_.put(u, 0, v, (u + v) % 8 == 0 || (u - v) % 8 == 0 ? "polished_andesite" : "smooth_quartz");
                for (int h = 1; h <= top; ++h) {
                    const bool skin = h > std::min(next, top - 1) || v == r.v0 || v == r.v1;
                    const bool wall = v == r.v0 || v == r.v1;
                    if (skin) {
                        p_.put(u, h, v, rib ? "white_concrete" : wall && h == 1 ? "light_gray_concrete" : wall && h == spring ? "white_concrete" : "light_blue_stained_glass");
                    } else if (end) {
                        const bool beam = h % 5 == 0 || (v - r.v0) % 5 == 0;
                        p_.put(u, h, v, beam ? "white_concrete" : "light_blue_stained_glass");
                    } else {
                        p_.put(u, h, v, air);
                    }
                }
                if (rib && !end) {
                    p_.put(u, top + 1, v, "smooth_quartz_slab[type=bottom]");
                }
            }
            if (rib) {
                for (const int v : {r.v0 - 1, r.v1 + 1}) {  // feet of the arches
                    for (int h = 1; h <= 6; ++h) {
                        p_.put(u, h, v, h == 6 ? p_.stairs("smooth_quartz", v < mid ? Side::back : Side::front) : "white_concrete");
                    }
                    p_.put(u, 1, v + (v < mid ? -1 : 1), p_.stairs("smooth_quartz", v < mid ? Side::back : Side::front));
                }
            }
        }
        // Doors: wide, at the right end, and one at the back towards the old rockets.
        for (int v = static_cast<int>(mid) - 2; v <= static_cast<int>(mid) + 3; ++v) {
            for (int h = 1; h <= 4; ++h) {
                const bool frame = v == static_cast<int>(mid) - 2 || v == static_cast<int>(mid) + 3 || h == 4;
                p_.put(r.u1, h, v, frame ? colour("concrete") : "air");
            }
            for (int out = 1; out <= 3; ++out) {
                p_.put(r.u1 + out, 5, v, "smooth_quartz_slab[type=bottom]");
            }
        }
        for (int u = r.u0 + 38; u <= r.u0 + 39; ++u) {
            for (int h = 1; h <= 3; ++h) {
                p_.put(u, h, r.v1, air);
            }
        }
        // Desk and shop by the door.
        for (int v = r.v0 + 4; v <= r.v0 + 9; ++v) {
            p_.put(r.u1 - 6, 1, v, "white_concrete");
            p_.put(r.u1 - 6, 2, v, v % 2 == 0 ? "potted_blue_orchid" : "air");
        }
        p_.put(r.u1 - 4, 1, r.v0 + 6, p_.facing("lectern", Side::left, "has_book=false,powered=false"));
        for (int u = r.u1 - 14; u <= r.u1 - 9; ++u) {
            p_.put(u, 1, r.v0 + 2, "bookshelf");
            p_.put(u, 2, r.v0 + 2, u % 2 == 0 ? "decorated_pot[cracked=false,facing=north,waterlogged=false]" : "potted_cactus");
        }
        moon({r.u0 + 2, r.v0 + 2, r.u0 + 20, r.v1 - 2});
        planets(r, mid);
        capsule_on_show(r.u0 + 42, static_cast<int>(mid) + 7);
        for (int u = r.u0 + 24; u <= r.u1 - 16; u += 7) {
            bench_at(u, static_cast<int>(mid), 1);
        }
        for (int u = r.u0 + 6; u < r.u1; u += 12) {
            for (const int v : {r.v0 + 6, r.v1 - 6}) {
                const int top = static_cast<int>(std::lround(arch(v - mid)));
                hang_lamp(p_, u, top, v, 3);
            }
        }
    }

    void bench_at(int u, int v, int h) {
        p_.put(u, h, v, "smooth_quartz_slab[type=bottom]");
        p_.put(u + 1, h, v, "smooth_quartz_slab[type=bottom]");
    }

    // A piece of another world behind a low rail, with the first lander and footprints.
    void moon(const Rect2& a) {
        const Mix dust = w().mix({{"end_stone", 3}, {"light_gray_concrete", 2}, {"smooth_stone", 1}});
        const int cu = a.u0 + 9, cv = a.mid_v();
        for (int v = a.v0; v <= a.v1; ++v) {
            for (int u = a.u0; u <= a.u1; ++u) {
                const double crater = std::hypot(u - a.u0 - 4, v - a.v0 - 6), far = std::hypot(u - cu, v - cv);
                const double rough = 1.6 * noise2(p_.seed() ^ 5, u / 4.0, v / 4.0);
                int h = far < 5 ? 0 : static_cast<int>(rough + (crater > 2.6 && crater < 4.2 ? 1.3 : crater <= 2.6 ? -1.0 : 0));
                h = std::clamp(h, 0, 2);
                p_.put(u, 0, v, dust);
                for (int k = 1; k <= h; ++k) {
                    p_.put(u, k, v, dust);
                }
            }
            p_.put(a.u1 + 1, 1, v, (v - a.v0) % 6 == 0 ? "quartz_pillar[axis=y]" : "iron_bars");
        }
        for (const auto& [x, y] : {std::pair{-3, -3}, {3, -3}, {-3, 3}, {3, 3}}) {
            p_.put(cu + x, 1, cv + y, "gold_block");
            p_.put(cu + x * 2 / 3, 2, cv + y * 2 / 3, "iron_bars");
        }
        p_.fill(cu - 2, 3, cv - 2, cu + 2, 4, cv + 2, "gold_block");
        p_.fill(cu - 1, 5, cv - 1, cu + 1, 7, cv + 1, "light_gray_concrete");
        p_.put(cu + 1, 6, cv, "black_stained_glass");
        p_.put(cu, 8, cv, "end_rod[facing=up]");
        for (int h = 1; h <= 4; ++h) {
            p_.put(cu + 3, h, cv, p_.facing("ladder", Side::right));
        }
        for (int h = 1; h <= 4; ++h) {
            p_.put(cu + 5, h, cv - 5, "iron_bars");
        }
        p_.put(cu + 6, 4, cv - 5, colour("wool"));
        p_.put(cu + 7, 4, cv - 5, "white_wool");
        for (const auto& [x, y] : {std::pair{4, 0}, {5, 1}, {6, 0}, {7, 1}}) {
            p_.put(cu + x, 0, cv + y, "gray_concrete");
        }
    }

    // The planets hang from the vault, the largest as big as a cottage.
    void planets(const Rect2& r, double mid) {
        struct Planet {
            int u, v, h;
            double radius;
            std::string_view a, b;
        };
        const int c = static_cast<int>(mid);
        for (const Planet& it : {Planet{26, -5, 11, 3.6, "orange_terracotta", "white_terracotta"}, {34, 5, 11, 2.6, "blue_concrete", "lime_concrete"}, {41, -6, 12, 2.0, "red_terracotta", "orange_terracotta"},
                                 {47, 2, 13, 3.0, "yellow_terracotta", "sandstone"}, {54, -2, 13, 1.4, "light_blue_concrete", "white_concrete"}}) {
            const int u = r.u0 + it.u, v = c + it.v;
            for (int h = -4; h <= 4; ++h) {
                for (int b = -4; b <= 4; ++b) {
                    for (int a = -4; a <= 4; ++a) {
                        if (std::hypot(a, b, h) <= it.radius) {
                            p_.put(u + a, it.h + h, v + b, (h + (noise2(p_.seed(), a / 2.0 + it.u, b / 2.0) > 0.55 ? 1 : 0)) % 2 == 0 ? it.a : it.b);
                        }
                    }
                }
            }
            if (it.u == 47) {
                ring(p_, u, v, 3.7, 5.2, it.h, it.h, Mix(p_.id("smooth_sandstone_slab[type=bottom]")));
            }
            for (int h = it.h + static_cast<int>(it.radius) + 1; h < 22 && p_.get(u, h, v) == air; ++h) {
                p_.put(u, h, v, "iron_chain[axis=y]");
            }
        }
    }

    // It came back burnt on one side. Its door is open.
    void capsule_on_show(int u, int v) {
        for (int h = 0; h <= 5; ++h) {
            const double r = 3.4 - h * 0.42;
            for (int b = -4; b <= 4; ++b) {
                for (int a = -4; a <= 4; ++a) {
                    const double d = std::hypot(a, b);
                    if (d <= r && (d > r - 1.2 || h == 0 || h == 5)) {
                        p_.put(u + a, 1 + h, v + b, h == 0 ? "polished_blackstone" : b > 0 && noise2(p_.seed(), a / 2.0, h / 2.0) > 0.4 ? "gray_concrete" : "white_terracotta");
                    }
                }
            }
        }
        for (int h = 2; h <= 3; ++h) {
            p_.put(u, h, v - 3, air);
            p_.put(u, h, v - 2, air);
        }
        p_.put(u, 1, v - 4, "smooth_quartz_slab[type=bottom]");
        p_.put(u, 2, v + 1, p_.stairs("polished_blackstone", Side::back));
        p_.put(u, 5, v, "lantern[hanging=true]");
    }

    // ---- Outside ----

    void old_rockets() {
        static constexpr std::array kColours{"red", "blue", "yellow", "black", "orange", "green"};
        for (int i = 0; i < 4; ++i) {
            const int u = 18 + i * 14, v = 75, tall = 12 + rng_.pick(0, 10);
            const double r = i % 2 == 0 ? 1.5 : 2.3;
            const std::string paint = std::string(kColours[static_cast<std::size_t>(rng_.pick(0, 5))]) + "_concrete";
            disc(p_, u, v, 4.3, 0, Mix(p_.id("polished_andesite")));
            for (int b = -4; b <= 4; ++b) {
                for (int a = -4; a <= 4; ++a) {
                    p_.mark(u + a, v + b, Cover::built);
                }
            }
            engine(u, v, 1, r - 0.5);
            shell(u, v, r, 3, tall, i % 2 == 0 ? Mix(p_.id("white_concrete")) : steel_, false);
            shell(u, v, r, tall / 2, tall / 2 + 1, Mix(p_.id(paint)), false);
            shell(u, v, r, tall - 2, tall - 2, Mix(p_.id("black_concrete")), false);
            nose(u, v, r, tall + 1, 5 + i % 3, Mix(p_.id(paint)), 0.8);
            fins(u, v, 2, i % 2 == 0 ? 2 : 3, 3, 6, Mix(p_.id(paint)));
            p_.put(u + 4, 1, v - 4, "sea_lantern");
        }
        pave(p_, {12, 67, 88, 70}, stone_path(w()));
        pave(p_, {47, 65, 50, 67}, stone_path(w()));
    }

    // Where families sit on the day itself, with the best view of the pad.
    void grandstand() {
        const Rect2 r{18, 82, 66, 92};
        p_.mark(r, Cover::built);
        for (int v = r.v0; v <= r.v1; ++v) {
            const int row = (r.v1 - v) / 2;
            for (int u = r.u0; u <= r.u1; ++u) {
                const bool aisle = (u - r.u0) % 12 >= 10 || u == r.u0 || u == r.u1;
                for (int h = 1; h <= row; ++h) {
                    p_.put(u, h, v, "light_gray_concrete");
                }
                if (aisle) {
                    if ((r.v1 - v) % 2 == 1) {
                        p_.put(u, row + 1, v, "smooth_stone_slab[type=bottom]");
                    }
                } else if ((r.v1 - v) % 2 == 0) {
                    p_.put(u, row + 1, v, p_.stairs((u - r.u0) / 12 % 2 == 0 ? colour("concrete") : "white_concrete", Side::front));
                }
            }
        }
        for (int u = r.u0; u <= r.u1; u += 12) {
            for (int h = 6; h <= 10; ++h) {
                p_.put(u, h, r.v0, "gray_concrete");
            }
        }
        for (int v = r.v0 - 1; v <= r.v1 - 3; ++v) {
            for (int u = r.u0 - 1; u <= r.u1 + 1; ++u) {
                p_.put(u, 11 + (v < r.v0 + 3 ? 0 : 0), v, v == r.v1 - 3 || v == r.v0 - 1 ? "white_concrete" : "smooth_quartz_slab[type=bottom]");
            }
        }
        pave(p_, {r.u0, 93, 88, 96}, stone_path(w()));
        // A board that counts the days.
        for (int u = 70; u <= 80; ++u) {
            for (int h = 4; h <= 9; ++h) {
                const bool rim = u == 70 || u == 80 || h == 4 || h == 9;
                p_.put(u, h, 92, rim ? "gray_concrete" : digit(u - 71, h - 5) ? "ochre_froglight[axis=y]" : "black_concrete");
            }
        }
        for (int h = 1; h <= 3; ++h) {
            p_.put(72, h, 92, "gray_concrete");
            p_.put(78, h, 92, "gray_concrete");
        }
    }
    // "T-3" in dots, 9 wide and 4 high.
    static bool digit(int a, int h) {
        static constexpr std::array<std::string_view, 4> kRows{"###...##.", ".#......#", ".#..##.##", ".#.....##"};
        return a >= 0 && a < 9 && h >= 0 && h < 4 && kRows[static_cast<std::size_t>(3 - h)][static_cast<std::size_t>(a)] == '#';
    }

    void fuel() {
        for (const auto& [u, v, r] : {std::tuple{112, 166, 6.4}, {130, 170, 6.4}, {146, 164, 5.4}}) {
            for (int h = 0; h <= 14; ++h) {
                for (int b = -7; b <= 7; ++b) {
                    for (int a = -7; a <= 7; ++a) {
                        const double d = std::hypot(a, b, h - 8);
                        if (d <= r && d > r - 1.6) {
                            p_.put(u + a, h, v + b, std::abs(h - 8) < 1 ? Mix(p_.id(colour("concrete"))) : white_);
                        }
                    }
                }
            }
            for (const auto& [a, b] : {std::pair{-4, -4}, {4, -4}, {-4, 4}, {4, 4}}) {
                for (int h = 1; h <= 7; ++h) {
                    p_.put_if_air(u + a, h, v + b, "gray_concrete");
                }
                p_.mark(u + a, v + b, Cover::built);
            }
            for (int b = -6; b <= 6; ++b) {
                for (int a = -6; a <= 6; ++a) {
                    if (std::hypot(a, b) < 6.6) {
                        p_.put(u + a, 0, v + b, concrete_);
                        p_.mark(u + a, v + b, Cover::built);
                    }
                }
            }
            for (int h = 1; h <= 2; ++h) {
                p_.put(u, h, v, "gray_concrete");
            }
        }
        // Pipes to the pad.
        for (int u = kPadU + kPadHalf - 1; u <= 112; ++u) {
            p_.put(u, 1, 160, u % 6 == 0 ? "gray_concrete" : "white_concrete");
            p_.mark(u, 160, Cover::built);
        }
        // The water tower that drowns the noise.
        const int u = 104, v = 178;
        for (int h = 1; h <= 26; ++h) {
            for (const auto& [a, b] : {std::pair{-3, -3}, {3, -3}, {-3, 3}, {3, 3}}) {
                p_.put(u + a, h, v + b, "light_gray_concrete");
            }
            if (h % 6 == 0) {
                for (int i = -2; i <= 2; ++i) {
                    p_.put(u + i, h, v - 3, "iron_bars");
                    p_.put(u + i, h, v + 3, "iron_bars");
                    p_.put(u - 3, h, v + i, "iron_bars");
                    p_.put(u + 3, h, v + i, "iron_bars");
                }
            }
            p_.put(u, h, v, "white_concrete");
        }
        shell(u, v, 5.4, 27, 36, white_);
        shell(u, v, 5.4, 31, 32, Mix(p_.id(colour("concrete"))));
        disc(p_, u, v, 5.4, 27, white_);
        nose(u, v, 5.4, 37, 3, white_, 0.5);
        p_.mark(Rect2{u - 4, v - 4, u + 4, v + 4}, Cover::built);
    }

    Plot p_;
    Rng rng_;
    Craft craft_;
    std::string_view accent_;
    int boosters_ = 0;
    Mix white_, concrete_, steel_;
    int hatch_ = 0, hatch_u_ = 0, hatch_v_ = 0;
};

}  // namespace
}  // namespace special

void build_space_centre(World& world, const Atlas& atlas, const Site& site) { special::SpaceCentre(world, atlas, site).build(); }
