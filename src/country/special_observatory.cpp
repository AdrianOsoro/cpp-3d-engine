// An observatory on a bare hill: a road winds up past models of the planets to three domes, one of which holds a telescope
// twenty blocks long. At the foot stand a planetarium and a radio dish that listens day and night.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "country/special.hpp"
#include "country/special_kit.hpp"

namespace special {
namespace {

constexpr double kHillU = 112, kHillV = 106;
constexpr double kSummitU = 37, kSummitV = 25;  // half axes of the level top
constexpr double kSlope = 45;                   // how far the hill reaches beyond it
constexpr int kDishU = 32, kDishV = 152;

class Observatory {
public:
    Observatory(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "observatory"), rng_(stream_seed(p_.seed(), "layout")), noise_(rng_.bits()), tall_(rng_.pick(42, 54)), aim_(rng_.range(3.5, 5.9)) {
        switch (rng_.pick(0, 2)) {
            case 0: shell_ = world.mix({{"white_concrete", 5}, {"smooth_quartz", 2}}); break;
            case 1: shell_ = world.mix({{"waxed_oxidized_copper", 3}, {"waxed_oxidized_cut_copper", 2}}); break;
            default: shell_ = world.mix({{"iron_block", 3}, {"light_gray_concrete", 1}});
        }
        rib_ = Mix(p_.id("light_gray_concrete"));
        skin_ = make_skin(world, p_.climate() == Climate::dry ? "sandstone" : rng_.chance(0.5) ? "brick" : "stone");
        skin_.wood = "dark_oak";
    }

    void build() {
        hill();
        winding_road();
        summit();
        planetarium();
        radio_dish();
        foot();
        plant_rest(p_, 0.11, 0.3, 0.10);
        build_drive(p_, 40, 3.5, asphalt(p_.world()));
    }

private:
    World& w() { return p_.world(); }

    void hill() {
        shape(p_, [&](double u, double v) {
            const double a = u - kHillU, b = v - kHillV, angle = std::atan2(b, a);
            const double inner = 1 / std::hypot(std::cos(angle) / kSummitU, std::sin(angle) / kSummitV), out = std::hypot(a, b) - inner;
            if (out <= 0) {
                return static_cast<double>(tall_);
            }
            const double edge = std::min({u, v, p_.width() - u, p_.depth() - v});
            const double reach = kSlope * (0.85 + 0.35 * noise2(noise_, angle * 2 + 9, 0.5));
            double h = tall_ * (1 - smoothstep(-6, reach, out));
            h += 7 * (fbm2(noise_ ^ 1, u / 14, v / 14, 3) - 0.45) * smoothstep(1, 8, out) * smoothstep(0, 14, h);
            // Bands of harder rock stand out as ledges.
            const double ledge = 8, part = h / ledge - std::floor(h / ledge);
            h = lerp(h, (std::floor(h / ledge) + smoothstep(0.35, 0.75, part)) * ledge, 0.7 * smoothstep(4, 12, h) * smoothstep(0.35, 0.6, noise2(noise_ ^ 2, u / 20, v / 20)));
            return h * smoothstep(0, 14, edge);
        }, natural_slopes(p_), 2);
    }

    void winding_road() {
        // One turn round the hill, from the visitors' square to the terrace before the domes.
        std::vector<P2> line;
        const double from = -2.45, turns = 5.6;
        for (int i = 0; i <= 40; ++i) {
            const double t = i / 40.0, angle = from - t * turns;
            const double inner = 1 / std::hypot(std::cos(angle) / kSummitU, std::sin(angle) / kSummitV);
            const double off = lerp(kSlope - 3, -5, std::pow(t, 0.9));
            line.push_back({kHillU + std::cos(angle) * (inner + off), std::clamp(kHillV + std::sin(angle) * (inner + off), 7.0, p_.depth() - 9.0)});
        }
        line.front() = {58, 36};
        const std::vector<P2> way = curve(line);
        std::vector<P3> level = over_land(p_, way, 0.42);
        // An even climb is more pleasant than one that follows every ledge.
        const auto n = level.size();
        for (std::size_t i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(n - 1);
            level[i].h = tall_ * smoothstep(0.0, 1.0, t * 0.93 + 0.035) * 0.35 + tall_ * t * 0.65;
        }
        level.front().h = 0;
        level.back().h = tall_;
        lay_path(p_, level, 3, asphalt(w()), 1.3);
        // The planets, each as far along the road as it is from the sun: the inner ones crowd at the start.
        struct Ball {
            double along, radius;
            std::string_view a, b;
        };
        for (const Ball& it : {Ball{0.012, 2.6, "ochre_froglight[axis=y]", "yellow_concrete"}, {0.05, 0.6, "gray_concrete", "gray_concrete"}, {0.09, 0.9, "sandstone", "sandstone"},
                               {0.13, 0.9, "blue_concrete", "green_concrete"}, {0.18, 0.7, "red_terracotta", "orange_terracotta"}, {0.32, 2.2, "orange_terracotta", "white_terracotta"},
                               {0.50, 1.9, "yellow_terracotta", "sandstone"}, {0.72, 1.4, "light_blue_concrete", "light_blue_terracotta"}, {0.92, 1.4, "blue_concrete", "blue_terracotta"}}) {
            const auto i = static_cast<std::size_t>(it.along * static_cast<double>(n - 8)) + 3;
            const P3 &here = level[i], &next = level[std::min(n - 1, i + 3)];
            const double length = std::hypot(next.u - here.u, next.v - here.v) + 1e-9, out = 3.4 + it.radius + 0.8;
            const int u = static_cast<int>(std::lround(here.u + (next.v - here.v) / length * out)), v = static_cast<int>(std::lround(here.v - (next.u - here.u) / length * out));
            if (!p_.inside(u - 5, v - 5) || !p_.inside(u + 5, v + 5)) {
                continue;
            }
            const int ground = static_cast<int>(here.h), up = ground + 3 + static_cast<int>(it.radius);
            for (int h = std::min(p_.top(u, v), ground) + 1; h < up; ++h) {
                p_.put(u, h, v, h <= ground + 1 ? "polished_andesite" : "andesite_wall");
            }
            for (int h = -3; h <= 3; ++h) {
                for (int b = -3; b <= 3; ++b) {
                    for (int a = -3; a <= 3; ++a) {
                        if (std::hypot(a, b, h) <= it.radius) {
                            p_.put(u + a, up + h, v + b, noise2(noise_, a / 1.7 + it.along * 90, h / 1.3) > 0.5 ? it.a : it.b);
                        }
                    }
                }
            }
            if (it.along == 0.50) {
                ring(p_, u, v, 2.3, 3.4, up, up, Mix(p_.id("smooth_sandstone_slab[type=bottom]")));
            }
            p_.mark(Rect2{u - 1, v - 1, u + 1, v + 1}, Cover::built);
        }
        for (std::size_t i = 20; i + 10 < n; i += 34) {
            const P3 &here = level[i], &next = level[i + 3];
            const double length = std::hypot(next.u - here.u, next.v - here.v) + 1e-9;
            const int u = static_cast<int>(std::lround(here.u - (next.v - here.v) / length * 3.9)), v = static_cast<int>(std::lround(here.v + (next.u - here.u) / length * 3.9));
            if (p_.cover(u, v) == Cover::free) {
                // Low lamps under caps, so that no light goes up into the sky.
                const int g = p_.top(u, v);
                p_.put(u, g + 1, v, "polished_deepslate_wall");
                p_.put(u, g + 2, v, "lantern[hanging=false]");
                p_.put(u, g + 3, v, "polished_deepslate_slab[type=bottom]");
                p_.mark(u, v, Cover::built);
            }
        }
    }

    // ---- The domes ----

    // A round building under a dome with a slit, and a telescope looking out of it. `drum` is the height of its walls.
    void dome_building(int cu, int cv, double r, int drum, double tube, double aim, const std::vector<std::pair<Side, int>>& doors) {
        const int s = tall_;
        const std::string deck = "polished_andesite";
        for (int v = cv - static_cast<int>(r) - 3; v <= cv + static_cast<int>(r) + 3; ++v) {
            for (int u = cu - static_cast<int>(r) - 3; u <= cu + static_cast<int>(r) + 3; ++u) {
                const double d = std::hypot(u - cu, v - cv), angle = std::atan2(v - cv, u - cu);
                if (d > r + 2.4) {
                    continue;
                }
                p_.mark(u, v, d <= r + 1.2 ? Cover::built : p_.cover(u, v));
                const double pier = std::abs(std::remainder(angle, std::numbers::pi / 8)) * d;
                if (d <= r) {
                    p_.put(u, s, v, d > r - 1.5 ? skin_.plinth : (static_cast<int>(d) % 4 == 0) ? Mix(p_.id("polished_deepslate")) : Mix(p_.id("polished_andesite")));
                    for (int h = 1; h <= drum; ++h) {
                        const bool wall = d > r - 1.5;
                        const bool window = pier > r * 0.13 && h >= 3 && h <= drum - 3 && wall;
                        p_.put(u, s + h, v, !wall ? Mix(air) : window ? Mix(d > r - 0.7 ? air : p_.id("light_blue_stained_glass")) : h <= 1 ? skin_.plinth : skin_.wall);
                    }
                } else if (d <= r + 1.1) {
                    for (int h = 1; h <= drum; ++h) {
                        if (h <= 1 || pier < 1.0 || h == drum) {
                            p_.put(u, s + h, v, h == 1 ? skin_.plinth : h == drum ? Mix(p_.id(deck)) : Mix(p_.id("polished_andesite")));
                        }
                    }
                }
                // The gallery outside, at the foot of the dome, and one inside.
                if (d > r - 0.2) {
                    p_.put(u, s + drum, v, deck);
                    if (d > r + 1.5) {
                        p_.put(u, s + drum + 1, v, "iron_bars");
                        p_.put_if_air(u, s + drum - 1, v, p_.stairs("polished_andesite", std::abs(u - cu) > std::abs(v - cv) ? (u < cu ? Side::right : Side::left) : (v < cv ? Side::back : Side::front), true));
                    }
                } else if (d > r - 3.6) {
                    p_.put(u, s + drum, v, d > r - 1.5 ? Mix(p_.id(deck)) : Mix(p_.id("dark_oak_planks")));
                    if (d <= r - 2.7) {
                        p_.put(u, s + drum + 1, v, "iron_bars");
                    }
                }
            }
        }
        const double du_ = std::cos(aim), dv_ = std::sin(aim);
        const auto slit = [&](double a, double h, double b) { return a * du_ + b * dv_ > -r * 0.2 && std::abs(b * du_ - a * dv_) < r * 0.17 && h > 1.5; };
        dome(p_, cu, s + drum + 1, cv, r - 0.1, r * 0.98, 1.1, shell_, slit);
        // Ribs over the dome, and the open shutters beside the slit.
        for (int v = cv - static_cast<int>(r) - 2; v <= cv + static_cast<int>(r) + 2; ++v) {
            for (int u = cu - static_cast<int>(r) - 2; u <= cu + static_cast<int>(r) + 2; ++u) {
                for (int h = 0; h <= r + 2; ++h) {
                    const double a = u - cu, b = v - cv, d = std::hypot(a, b, h), side = std::abs(b * du_ - a * dv_), front = a * du_ + b * dv_;
                    if (d > r && d <= r + 1.05 && side >= r * 0.17 && side < r * 0.17 + 1.5 && front > -r * 0.3 && h > 0) {
                        p_.put(u, s + drum + 1 + h, v, rib_);
                    }
                    if (h == 0 && std::hypot(a, b) > r - 1.2 && std::hypot(a, b) <= r) {
                        p_.put(u, s + drum + 1, v, "gray_concrete");
                    }
                }
            }
        }
        telescope(cu, cv, s + 1, s + drum + 1, tube, aim);
        spiral(p_, cu, cv, r - 1.9, s + 1, s + drum + 1, aim + 1.2, "polished_andesite_slab");
        // From the inner gallery out onto the walk round the dome, behind the telescope.
        const int bu = cu - static_cast<int>(std::lround(du_ * (r - 0.5))), bv = cv - static_cast<int>(std::lround(dv_ * (r - 0.5)));
        for (int h = 1; h <= 2; ++h) {
            for (int b = -1; b <= 1; ++b) {
                for (int a = -1; a <= 1; ++a) {
                    if (std::hypot(bu + a - cu, bv + b - cv) < r + 1.4) {
                        p_.put(bu + a, s + drum + h, bv + b, air);
                    }
                }
            }
        }
        for (const auto& [side, at] : doors) {
            for (int out = static_cast<int>(r) - 3; out <= static_cast<int>(r) + 2; ++out) {
                for (int k = -1; k <= 1; ++k) {
                    const int u = cu + du(side) * out + (dv(side) != 0 ? k + at : 0), v = cv + dv(side) * out + (du(side) != 0 ? k + at : 0);
                    if (std::hypot(u - cu, v - cv) > r - 1.6) {
                        for (int h = 1; h <= 4; ++h) {
                            p_.put(u, s + h, v, h == 4 ? "polished_deepslate" : k == 0 || r > 9 ? "air" : "polished_deepslate");
                        }
                        p_.put(u, s, v, deck);
                    }
                }
            }
        }
        for (int i = 0; i < 4; ++i) {
            const double a = aim + 0.8 + i * std::numbers::pi / 2;
            p_.put(cu + static_cast<int>(std::lround(std::cos(a) * (r - 4.4))), s + 1, cv + static_cast<int>(std::lround(std::sin(a) * (r - 4.4))), "lantern[hanging=false]");
        }
    }

    void telescope(int cu, int cv, int floor, int dome_foot, double tube, double aim) {
        const double lift = 0.9, along = std::cos(lift);
        const double hu = cu, hh = dome_foot + tube * 0.06, hv = cv;
        // The pier and the fork.
        const double pier = tube > 12 ? 2.3 : 1.2;
        for (int h = floor; h < hh - 1; ++h) {
            ring(p_, cu, cv, -1, h < floor + 2 ? pier + 1 : pier, h, h, Mix(p_.id(h < floor + 2 ? "polished_deepslate" : "blue_terracotta")));
        }
        const Mix body(p_.id("white_concrete")), dark(p_.id("black_concrete")), brass(p_.id("waxed_cut_copper"));
        const double reach = tube * 0.62, rear = tube * 0.38, thick = tube > 12 ? 2.1 : 1.3;
        for (double t = -rear; t <= reach; t += 0.3) {
            const double u = hu + std::cos(aim) * along * t, v = hv + std::sin(aim) * along * t, h = hh + std::sin(lift) * t + 1.5;
            const double r = t < -rear + 2 ? thick + 0.6 : t > reach - 2 ? thick + 0.35 : thick;
            for (int c = static_cast<int>(-r) - 1; c <= r + 1; ++c) {
                for (int b = static_cast<int>(-r) - 1; b <= r + 1; ++b) {
                    for (int a = static_cast<int>(-r) - 1; a <= r + 1; ++a) {
                        if (std::hypot(a, b, c) <= r) {
                            const bool band = std::fmod(t + rear, 4.5) < 0.9;
                            p_.put(static_cast<int>(std::lround(u + a)), static_cast<int>(std::lround(h + c)), static_cast<int>(std::lround(v + b)), t > reach - 0.5 ? dark : band ? brass : body);
                        }
                    }
                }
            }
        }
        // The seat at the eyepiece, up a few steps.
        const int eu = static_cast<int>(std::lround(hu - std::cos(aim) * (along * rear + 2.4))), ev = static_cast<int>(std::lround(hv - std::sin(aim) * (along * rear + 2.4)));
        p_.put(eu, floor, ev, p_.facing("lectern", std::abs(std::cos(aim)) > std::abs(std::sin(aim)) ? (std::cos(aim) > 0 ? Side::left : Side::right) : (std::sin(aim) > 0 ? Side::front : Side::back), "has_book=false,powered=false"));
    }

    void summit() {
        const int s = tall_, cu = static_cast<int>(kHillU), cv = static_cast<int>(kHillV);
        const Paving stone = stone_path(w());
        // The terrace.
        for (int v = cv - 26; v <= cv + 26; ++v) {
            for (int u = cu - 38; u <= cu + 38; ++u) {
                const double e = std::hypot((u - kHillU) / (kSummitU - 1.5), (v - kHillV) / (kSummitV - 1.5));
                if (e > 1 || p_.top(u, v) != s || p_.cover(u, v) == Cover::path) {
                    continue;
                }
                p_.put(u, s, v, v < cv - 5 ? stone.middle : soil(p_));
                p_.mark(u, v, v < cv - 5 ? Cover::path : Cover::free);
                if (e > 0.95 && v < cv + 12) {
                    p_.put(u, s + 1, v, (u + v) % 5 == 0 ? "chiseled_stone_bricks" : "stone_brick_wall");
                    p_.mark(u, v, Cover::built);
                }
            }
        }
        Building house;
        house.walls = {cu - 6, cv - 3, cu + 18, cv + 11};
        house.base = s;
        house.floors = 2;
        house.storey = 5;
        house.top = Top::hip;
        house.doors = {{Side::front, 11, 2}, {Side::left, 6, 2}, {Side::right, 6, 2}};
        house.rooms = [](int floor, int index) {
            static constexpr std::array kGround{Room::library, Room::office, Room::study, Room::kitchen, Room::lab};
            static constexpr std::array kUpper{Room::bedroom, Room::study, Room::bedroom, Room::bedroom, Room::office};
            const auto i = static_cast<std::size_t>(index) % 5;
            return floor == 0 ? kGround[i] : kUpper[i];
        };
        build_storeys(p_, house, skin_, rng_);
        dome_building(cu - 21, cv + 2, 13.3, 9, 19, aim_, {{Side::right, 2}, {Side::front, 0}});
        dome_building(cu + 27, cv + 3, 7.4, 6, 9, aim_ + 0.5, {{Side::left, 1}, {Side::front, 0}});
        // Short passages between the house and the domes.
        for (const auto& [from, to] : {std::pair{cu - 9, cu - 7}, {cu + 19, cu + 20}}) {
            for (int u = from; u <= to; ++u) {
                for (int v = cv + 2; v <= cv + 6; ++v) {
                    const bool wall = v == cv + 2 || v == cv + 6;
                    if (p_.get(u, s + 4, v) == air || wall) {
                        p_.put(u, s + 4, v, "polished_andesite");
                        p_.put(u, s, v, "polished_andesite");
                        for (int h = 1; h <= 3; ++h) {
                            p_.put(u, s + h, v, wall ? (h == 2 ? Mix(p_.id("light_blue_stained_glass")) : skin_.wall) : Mix(air));
                        }
                    }
                    p_.mark(u, v, Cover::built);
                }
            }
        }
        // A sundial with hours in the paving, and glasses on posts along the wall.
        const double du_ = cu - 1.0, dv_ = cv - 14.0;
        for (int i = 0; i < 12; ++i) {
            const double a = i * std::numbers::pi / 6;
            p_.put(static_cast<int>(std::lround(du_ + std::cos(a) * 5)), s, static_cast<int>(std::lround(dv_ + std::sin(a) * 5)), i % 3 == 0 ? "gold_block" : "polished_blackstone");
        }
        for (int k = 0; k < 4; ++k) {
            for (int h = 1; h <= 4 - k; ++h) {
                p_.put(static_cast<int>(du_), s + h, static_cast<int>(dv_) + k, h == 4 - k ? p_.stairs("waxed_cut_copper", Side::front) : "waxed_cut_copper");
            }
        }
        for (const int u : {cu - 14, cu + 12, cu + 20}) {
            const int v = cv - 20;
            if (p_.top(u, v) == s) {
                p_.put(u, s + 1, v, "polished_andesite");
                p_.put(u, s + 2, v, "waxed_lightning_rod[facing=" + std::string(name_of(p_.dir(Side::front))) + ",powered=false,waterlogged=false]");
            }
        }
        for (const int u : {cu - 10, cu + 8, cu + 16}) {
            bench(p_, u, cv - 8, Side::front, "dark_oak");
        }
    }

    // ---- At the foot ----

    void foot() {
        const Paving stone = stone_path(w()), road = asphalt(w());
        pave(p_, {36, 0, 44, 34}, road);
        car_park(p_, {50, 5, 98, 21}, 0.6, rng_);
        pave(p_, {44, 9, 50, 15}, road);
        pave(p_, {44, 28, 62, 40}, stone);
        for (int v = 4; v <= 30; v += 9) {
            lamp(p_, 46, v == 13 ? 18 : v, "polished_deepslate_wall", 2);
        }
        kiosk(p_, 66, 28, Side::left, "blue", "white", rng_);
        picnic_table(p_, 72, 27, false);
        picnic_table(p_, 72, 32, false);
        pave_along(p_, curve(std::vector<P2>{{38, 32}, {34, 60}, {30, 90}, {36, 112}, {34, 126}}), 2.2, gravel_path(w()));
    }

    // A dark room full of stars.
    void planetarium() {
        const int cu = 18, cv = 36;
        const double r = 13.2;
        p_.mark(Rect2{cu - 15, cv - 15, cu + 15, cv + 15}, Cover::free);
        for (int v = cv - 15; v <= cv + 15; ++v) {
            for (int u = cu - 15; u <= cu + 15; ++u) {
                const double d = std::hypot(u - cu, v - cv);
                if (d <= r + 1.2) {
                    p_.mark(u, v, Cover::built);
                    p_.put(u, 0, v, d <= r - 2 ? "blue_wool" : "polished_deepslate");
                    for (int h = 1; h <= 4; ++h) {
                        p_.put(u, h, v, d > r - 1.6 ? (h == 1 ? Mix(p_.id("polished_deepslate")) : d > r ? (static_cast<int>(std::floor(std::atan2(v - cv, u - cu) * 6)) % 2 == 0 ? rib_ : Mix(air)) : skin_.wall) : Mix(air));
                    }
                    if (d > r - 1.6) {
                        p_.put(u, 5, v, "gray_concrete");
                    }
                }
            }
        }
        dome(p_, cu, 5, cv, r, r * 0.86, 1.0, shell_);
        // The sky inside: black, with stars of three sizes and one bright band.
        for (int h = 0; h <= 12; ++h) {
            for (int b = -13; b <= 13; ++b) {
                for (int a = -13; a <= 13; ++a) {
                    const double d = std::hypot(a, b, h / 0.86);
                    if (d <= r - 1.0 && d > r - 2.3) {
                        const double roll = unit_at(noise_, a, h, b), band = std::abs(a * 0.6 + b * 0.4 + h * 0.5 - 3);
                        p_.put(cu + a, 5 + h, cv + b, roll < (band < 2 ? 0.14 : 0.035) ? (roll < 0.015 ? "ochre_froglight[axis=y]" : "sea_lantern") : band < 2 && roll > 0.7 ? "blue_concrete" : "black_concrete");
                    }
                }
            }
        }
        // Rings of seats that all look up, with four aisles, and the projector.
        for (const double ring_r : {4.5, 7.0, 9.5}) {
            for (int b = -11; b <= 11; ++b) {
                for (int a = -11; a <= 11; ++a) {
                    if (std::abs(std::hypot(a, b) - ring_r) < 0.5 && std::abs(a) > 1 && std::abs(b) > 1) {
                        p_.put(cu + a, 1, cv + b, p_.stairs("dark_oak", std::abs(a) > std::abs(b) ? (a > 0 ? Side::right : Side::left) : (b > 0 ? Side::back : Side::front)));
                    }
                }
            }
        }
        p_.put(cu, 1, cv, "polished_blackstone");
        p_.put(cu, 2, cv, "conduit[waterlogged=false]");
        p_.put(cu, 3, cv, "end_rod[facing=up]");
        // The foyer, on the side of the square.
        Hall hall;
        hall.walls = {32, 26, 42, 42};
        hall.height = 5;
        hall.cap = Cap::flat;
        hall.openings = {{Side::right, 7, 2}};
        build_hall(p_, hall, skin_);
        for (int u = cu + 10; u <= 33; ++u) {
            for (int v = cv - 2; v <= cv + 2; ++v) {
                const bool wall = std::abs(v - cv) == 2;
                p_.put(u, 0, v, "polished_deepslate");
                for (int h = 1; h <= 4; ++h) {
                    if (std::hypot(u - cu, v - cv) > r - 3) {
                        p_.put(u, h, v, wall || h == 4 ? "black_concrete" : "air");
                    }
                }
            }
        }
        for (int v = 28; v <= 32; ++v) {
            p_.put(35, 1, v, "dark_oak_planks");
        }
        p_.put(35, 2, 29, "potted_blue_orchid");
        p_.put(35, 2, 31, "lantern[hanging=false]");
        p_.put(34, 1, 40, "bookshelf");
        p_.put(35, 1, 40, "bookshelf");
        p_.put(37, 1, 40, p_.facing("lectern", Side::front, "has_book=false,powered=false"));
        p_.put(39, 1, 40, "amethyst_cluster[facing=up,waterlogged=false]");
        p_.put(40, 1, 40, "amethyst_cluster[facing=up,waterlogged=false]");
    }

    // A bowl forty-six blocks across on a turning mount, tipped towards the sky it is listening to.
    void radio_dish() {
        const double r = 23, focus = r * 0.46;
        const double azimuth = aim_ + 0.4, tip = 0.62;
        const double nu = std::cos(azimuth) * std::sin(tip), nv = std::sin(azimuth) * std::sin(tip), nh = std::cos(tip);
        const double base = 22;
        const auto local = [&](double u, double h, double v) {
            const double a = u - kDishU, b = v - kDishV, c = h - base, along = a * nu + b * nv + c * nh;
            return std::pair{along, std::sqrt(std::max(0.0, a * a + b * b + c * c - along * along))};
        };
        const Mix face(p_.id("white_concrete")), back(p_.id("light_gray_concrete")), frame(p_.id("gray_concrete"));
        for (int v = std::max(1, kDishV - 27); v <= std::min(p_.depth() - 2, kDishV + 27); ++v) {
            for (int u = std::max(1, kDishU - 27); u <= kDishU + 27; ++u) {
                for (int h = 2; h <= 62; ++h) {
                    const auto [along, away] = local(u, h, v);
                    const double bowl = away * away / (4 * focus);
                    if (away <= r && along >= bowl - 0.75 && along < bowl + 0.45) {
                        p_.put(u, h, v, away > r - 1.2 ? frame : face);
                    } else if (away <= r - 1 && along < bowl - 0.75 && along > bowl - (4.2 - 3 * away / r)) {
                        // Ribs and rings behind the bowl.
                        const double a = (u - kDishU) * -std::sin(azimuth) + (v - kDishV) * std::cos(azimuth);
                        const double spoke = std::abs(std::remainder(std::atan2(a, std::sqrt(std::max(0.0, away * away - a * a))), 0.42)) * away;
                        if (spoke < 0.75 || std::abs(std::remainder(away, 6.5)) < 0.6) {
                            p_.put(u, h, v, back);
                        }
                    }
                }
            }
        }
        // The receiver over its focus, on three legs.
        const auto point = [&](double along, double turn, double away) {
            // Two directions square to the axis.
            const double s_u = -std::sin(azimuth), s_v = std::cos(azimuth);
            const double t_u = -std::cos(azimuth) * std::cos(tip), t_v = -std::sin(azimuth) * std::cos(tip), t_h = std::sin(tip);
            return P3{kDishU + nu * along + (s_u * std::cos(turn) + t_u * std::sin(turn)) * away, base + nh * along + t_h * std::sin(turn) * away,
                      kDishV + nv * along + (s_v * std::cos(turn) + t_v * std::sin(turn)) * away};
        };
        for (int leg = 0; leg < 3; ++leg) {
            const double turn = 0.5 + leg * 2.094;
            beam(p_, point(r * 0.62 * r * 0.62 / (4 * focus), turn, r * 0.62), point(focus + 3, turn, 1), back);
        }
        const P3 eye = point(focus + 3, 0, 0);
        for (int c = -2; c <= 2; ++c) {
            for (int b = -2; b <= 2; ++b) {
                for (int a = -2; a <= 2; ++a) {
                    if (std::hypot(a, b, c) < 2.3) {
                        p_.put(static_cast<int>(std::lround(eye.u)) + a, static_cast<int>(std::lround(eye.h)) + c, static_cast<int>(std::lround(eye.v)) + b, std::hypot(a, b, c) < 1.2 ? "red_concrete" : "light_gray_concrete");
                    }
                }
            }
        }
        // The mount: a ring on the ground, a round house for the machines, and two arms up to the hub.
        ring(p_, kDishU, kDishV, 13.5, 15.5, 0, 0, frame);
        ring(p_, kDishU, kDishV, -1, 13.5, 0, 0, w().mix({{"andesite", 3}, {"smooth_stone", 2}, {"stone", 1}}));
        ring(p_, kDishU, kDishV, 14, 15, 1, 1, Mix(p_.id("polished_deepslate_slab[type=bottom]")));
        for (int v = kDishV - 16; v <= kDishV + 16; ++v) {
            for (int u = kDishU - 16; u <= kDishU + 16; ++u) {
                if (std::hypot(u - kDishU, v - kDishV) <= 16) {
                    p_.mark(u, v, Cover::built);
                }
            }
        }
        const double hub_h = base - 2.5;
        for (const int side : {-1, 1}) {
            const double su = -std::sin(azimuth) * side, sv = std::cos(azimuth) * side;
            for (const double lean : {-1.0, 1.0}) {
                const P3 low{kDishU + su * 9 + std::cos(azimuth) * lean * 9, 1, kDishV + sv * 9 + std::sin(azimuth) * lean * 9}, high{kDishU + su * 6, hub_h, kDishV + sv * 6};
                for (const double shift : {0.0, 1.0}) {
                    beam(p_, {low.u + shift, low.h, low.v}, {high.u + shift, high.h, high.v}, back);
                    beam(p_, {low.u, low.h, low.v + shift}, {high.u, high.h, high.v + shift}, back);
                }
            }
            beam(p_, {kDishU + su * 7.5, hub_h, kDishV + sv * 7.5}, {kDishU + nu * -1.0, base - 1.5, kDishV + nv * -1.0}, frame);
            beam(p_, {kDishU + su * 7.5, hub_h - 1, kDishV + sv * 7.5}, {kDishU + nu * -1.0, base - 2.5, kDishV + nv * -1.0}, frame);
        }
        listening_room();
    }

    // Under the dish somebody is always awake. The lamps on the wall repeat what was heard once: 2, 3, 5, 7.
    void listening_room() {
        const int cu = kDishU, cv = kDishV;
        const double r = 6.4;
        for (int v = cv - 7; v <= cv + 7; ++v) {
            for (int u = cu - 7; u <= cu + 7; ++u) {
                const double d = std::hypot(u - cu, v - cv);
                if (d > r + 0.9) {
                    continue;
                }
                for (int h = 0; h <= 6; ++h) {
                    const bool wall = d > r - 1.1;
                    if (h == 0) {
                        p_.put(u, 0, v, "gray_concrete");
                    } else if (h == 6) {
                        p_.put(u, 6, v, "light_gray_concrete");
                    } else if (d > r) {
                        p_.put(u, h, v, h == 1 || h == 5 ? "gray_concrete" : "air");
                    } else {
                        p_.put(u, h, v, !wall ? "air" : h == 3 && (u + v) % 3 != 0 ? "gray_stained_glass" : "white_concrete");
                    }
                }
                if (d > r - 0.6 && d <= r + 0.9) {
                    p_.put(u, 7, v, "iron_bars");
                }
            }
        }
        for (int h = 7; h <= 20; ++h) {  // the post that turns the dish
            ring(p_, cu, cv, -1, h > 16 ? 2.6 : 1.6, h, h, Mix(p_.id("gray_concrete")));
        }
        // The door on the side of the path.
        for (int h = 1; h <= 3; ++h) {
            for (int v = cv - 8; v <= cv - 5; ++v) {
                p_.put(cu, h, v, h == 3 && v < cv - 5 ? "gray_concrete" : "air");
            }
        }
        p_.door(cu, 1, cv - 6, Side::back, "dark_oak");
        pave(p_, {cu - 1, cv - 27, cu + 1, cv - 8}, gravel_path(w()));
        for (int v = cv - 16; v <= cv - 8; ++v) {
            for (int u = cu - 1; u <= cu + 1; ++u) {
                p_.put(u, 0, v, "gravel");
                p_.put(u, 1, v, air);
            }
        }
        for (int u = cu - 3; u <= cu + 3; ++u) {
            p_.put(u, 1, cv + 3, "smooth_quartz_slab[type=top]");
            if (u % 2 == 0) {
                p_.put(u, 2, cv + 3, p_.facing("iron_trapdoor", Side::back, "half=bottom,open=true,powered=false,waterlogged=false"));
                p_.put(u, 1, cv + 2, p_.stairs("polished_blackstone", Side::front));
            }
        }
        for (int u = cu - 4; u <= cu + 4; ++u) {
            for (int h = 3; h <= 4; ++h) {
                if (std::hypot(u - cu, 5) <= r) {
                    p_.put(u, h, cv + 5, "black_concrete");
                }
            }
        }
        static constexpr std::string_view kHeard = "#.#..###.";
        for (int i = 0; i < 9; ++i) {
            if (kHeard[static_cast<std::size_t>(i)] == '#') {
                p_.put(cu - 4 + i, 4, cv + 5, "ochre_froglight[axis=y]");
            }
            if (i % 2 == 0) {
                p_.put(cu - 4 + i, 3, cv + 5, i < 6 ? "ochre_froglight[axis=y]" : "black_concrete");
            }
        }
        p_.put(cu + 4, 1, cv, p_.facing("lectern", Side::left, "has_book=false,powered=false"));
        p_.bed(cu - 4, 1, cv - 1, Side::back, "gray");
        p_.put(cu - 4, 1, cv + 2, "barrel[facing=up,open=false]");
        p_.put(cu, 5, cv, "lantern[hanging=true]");
    }

    Plot p_;
    Rng rng_;
    std::uint64_t noise_;
    int tall_;
    double aim_;
    Mix shell_, rib_;
    Skin skin_;
};

}  // namespace
}  // namespace special

void build_observatory(World& world, const Atlas& atlas, const Site& site) { special::Observatory(world, atlas, site).build(); }
