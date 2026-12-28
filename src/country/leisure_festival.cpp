// A music festival in a field: the gate, a main stage with its crowd's meadow, a big top, food, and tents behind.
#include <algorithm>
#include <array>
#include <cmath>

#include "country/leisure.hpp"
#include "country/leisure_kit.hpp"

namespace {

using namespace leisure;

class Festival {
public:
    Festival(World& world, const Atlas& atlas, const Site& site) : p_(world, atlas, site, "festival"), rng_(p_.seed()), W_(p_.width()), D_(p_.depth()), mid_(W_ / 2), w_(world) {
        static constexpr std::array<std::array<std::string_view, 4>, 4> kLooks{{{"magenta", "yellow", "cyan", "white"}, {"orange", "light_blue", "yellow", "white"}, {"lime", "purple", "orange", "white"}, {"red", "yellow", "blue", "white"}}};
        look_ = kLooks[static_cast<std::size_t>(rng_.pick(0, 3))];
        shell_ = rng_.chance(0.5);
        trodden_ = {w_.mix({{"packed_mud", 2}, {"coarse_dirt", 2}, {"rooted_dirt", 1}}), w_.mix({{"coarse_dirt", 1}, {"grass_block[snowy=false]", 1}}), ""};
        if (p_.climate() == Climate::dry) {
            trodden_ = {w_.mix({{"packed_mud", 3}, {"smooth_sandstone", 1}}), w_.mix({{"smooth_sandstone", 1}, {"cut_sandstone", 1}}), ""};
        }
    }

    void build() {
        gate();
        stage();
        crowd();
        big_top();
        food();
        art();
        for (const P2& door : doors_) {
            pave_way(p_, door, {mid_ + 0.0, field_.v0 - 2.0}, 2.1, trodden_);
        }
        stalls();
        camp();
        flags_and_lights();
        plant_rest(p_, 0.09, 0.12, 0.03);
        build_drive(p_, mid_, 3, trodden_);
    }

private:
    std::string of(int n, std::string_view what) const { return std::string(look_[static_cast<std::size_t>(((n % 4) + 4) % 4)]).append(what); }

    void gate() {
        // Cars on the grass on one side, a bus stop on the other.
        pave(p_, {mid_ - 3, 0, mid_ + 3, 17}, trodden_);
        for (const int side : {-1, 1}) {
            for (int i = 0; i < (W_ / 2 - 12) / 5; ++i) {
                for (const int v : {5, 12}) {
                    if (rng_.chance(0.62)) {
                        const int u = mid_ + side * (9 + i * 5);
                        vehicle(p_, u, v, v == 5 ? Side::front : Side::back, rng_.chance(0.25) ? Vehicle::van : Vehicle::car, car_colour(rng_));
                    }
                }
            }
        }
        const int v = 18;
        for (int u = 2; u < W_ - 2; ++u) {
            if (std::abs(u - mid_) > 8) {
                p_.put(u, 1, v, "spruce_fence");
                p_.put(u, 2, v, u % 4 == 0 ? of(u / 4, "_wool") : std::string("spruce_fence"));
                p_.mark(u, v, Cover::built);
            }
        }
        // The arch: two towers of coloured blocks and a wave between them.
        for (int u = mid_ - 8; u <= mid_ + 8; ++u) {
            const int a = std::abs(u - mid_), high = 11 + static_cast<int>(std::lround(2 * std::sin(u * 0.7)));
            for (int b = 0; b <= 1; ++b) {
                if (a >= 6) {
                    for (int h = 1; h <= high; ++h) {
                        p_.put(u, h, v + b, of((h + a) / 2, "_concrete"));
                    }
                    p_.mark(u, v + b, Cover::built);
                } else {
                    for (int h = 7; h <= high; ++h) {
                        p_.put(u, h, v + b, h == 7 ? "sea_lantern" : of(h / 2 + u / 3, "_concrete"));
                    }
                    p_.put(u, 0, v + b, trodden_.middle);
                    p_.mark(u, v + b, Cover::path);
                    if (a % 3 == 2) {
                        p_.put(u, 1, v + b, "iron_bars");
                        p_.mark(u, v + b, Cover::built);
                    }
                }
            }
        }
        for (const int side : {-1, 1}) {
            kiosk(p_, mid_ + side * 14, v + 1, Side::front, look_[static_cast<std::size_t>(side + 1)], "white", rng_);
        }
        field_ = {mid_ - 21, v + 22, mid_ + 21, D_ - 24};
        pave(p_, {mid_ - 3, v + 2, mid_ + 3, field_.v0}, trodden_);
    }

    // A raised deck under a roof hung from towers, or under a painted shell; screens and speakers on both sides.
    void stage() {
        const int v0 = D_ - 21, v1 = D_ - 6, half = 16;
        const Rect2 r{mid_ - half - 9, v0 - 1, mid_ + half + 9, v1 + 2};
        p_.mark(r, Cover::built);
        for (int v = v0; v <= v1; ++v) {
            for (int u = mid_ - half; u <= mid_ + half; ++u) {
                const bool edge = v == v0 || v == v1 || std::abs(u - mid_) == half;
                p_.put(u, 1, v, edge ? "black_concrete" : "gray_concrete");
                p_.put(u, 2, v, edge ? "polished_blackstone" : (u + v) % 7 == 0 ? "gray_concrete" : "black_concrete");
            }
        }
        for (int i = 0; i < 2; ++i) {  // steps at both ends
            for (const int side : {-1, 1}) {
                for (int v = v0 + 6; v <= v0 + 8; ++v) {
                    p_.put(mid_ + side * (half + 2 - i), 1 + i, v, p_.stairs("polished_blackstone", side < 0 ? Side::right : Side::left));
                    if (i == 1) {
                        p_.put(mid_ + side * (half + 1), 1, v, "black_concrete");
                    }
                }
            }
        }
        const int top = 15;
        if (shell_) {
            // Ribs in the festival's colours, each a little larger towards the crowd.
            for (int v = v0 - 1; v <= v1; ++v) {
                const double open = half + 2.5 - (v - v0) * 0.45, high = top + 2 - (v - v0) * 0.4;
                for (int u = mid_ - half - 4; u <= mid_ + half + 4; ++u) {
                    for (int h = 1; h <= top + 4; ++h) {
                        const double d = std::hypot((u - mid_) / open, h / high);
                        const bool ring = d <= 1 && d > 1 - 1.9 / std::min(open, high);
                        if (ring && !(h <= 5 && v >= v0 + 5 && v <= v0 + 9)) {
                            p_.put(u, h, v, of((v - v0) / 3, "_concrete"));
                        } else if (v == v1 && d <= 1) {
                            p_.put(u, h, v, h < 3 ? p_.id("black_concrete") : backdrop(u, h));
                        }
                    }
                }
            }
        } else {
            for (const int u : {mid_ - half - 1, mid_, mid_ + half + 1}) {
                for (const int v : {v0 - 1, v1 + 1}) {
                    if (u == mid_) {
                        continue;
                    }
                    for (int h = 1; h <= top + 1; ++h) {
                        p_.put(u, h, v, h % 4 == 0 ? "light_gray_concrete" : "iron_bars");
                    }
                }
            }
            for (int v = v0 - 1; v <= v1 + 1; ++v) {
                for (int u = mid_ - half - 1; u <= mid_ + half + 1; ++u) {
                    const bool edge = v == v0 - 1 || v == v1 + 1 || std::abs(u - mid_) == half + 1;
                    const int slope = (half + 1 - std::abs(u - mid_)) / 5;
                    if (edge) {
                        p_.put(u, top, v, "light_gray_concrete");
                    }
                    p_.put(u, top + 1 + slope, v, edge ? of(0, "_concrete") : std::string("gray_wool"));
                    for (int h = top + 1; edge && h < top + 1 + slope; ++h) {
                        p_.put(u, h, v, of(h, "_concrete"));
                    }
                }
            }
            for (int u = mid_ - half; u <= mid_ + half; ++u) {
                for (int h = 3; h < top; ++h) {
                    p_.put(u, h, v1, backdrop(u, h));
                }
            }
        }
        // Bars with lamps in many colours.
        for (const int v : {v0 + 2, v0 + 7}) {
            const int h = shell_ ? 11 : 13, reach = shell_ ? 8 : half;
            for (int u = mid_ - reach; u <= mid_ + reach; ++u) {
                p_.put(u, h, v, "iron_bars");
                if ((u - mid_) % 3 == 0) {
                    p_.put(u, h - 1, v, of((u - mid_) / 3 + v, "_stained_glass"));
                    p_.put(u, h, v, "sea_lantern");
                }
                if (std::abs(u - mid_) == reach || u == mid_) {
                    for (int k = h + 1; k < 24 && p_.get(u, k, v) == air; ++k) {
                        p_.put(u, k, v, "iron_chain[axis=y]");
                    }
                }
            }
        }
        // The band's things.
        const int bv = v0 + 9;
        for (int a = -2; a <= 2; ++a) {
            for (int b = 0; b <= 3; ++b) {
                p_.put(mid_ + a, 3, bv + b, b == 0 ? p_.stairs("polished_blackstone", Side::back) : std::string("polished_blackstone"));
            }
        }
        p_.put(mid_, 4, bv + 1, of(0, "_concrete"));
        for (const int k : {-1, 1}) {
            p_.put(mid_ + k, 4, bv + 1, "white_wool");
            p_.put(mid_ + k * 2, 4, bv + 2, "iron_bars");
            p_.put(mid_ + k * 2, 5, bv + 2, "light_weighted_pressure_plate[power=0]");
            p_.put(mid_ + k * 7, 3, bv + 2, "note_block");
            p_.put(mid_ + k * 7, 4, bv + 2, "black_wool");
            p_.put(mid_ + k * 9, 3, bv + 2, "note_block");
            p_.put(mid_ + k * 4, 3, v0 + 2, "black_wool_slab[type=bottom]");
        }
        p_.put(mid_ + 5, 3, v0 + 5, p_.stairs("quartz", Side::front));
        for (int k = 5; k <= 8; ++k) {
            p_.put(mid_ + k, 3, v0 + 6, "smooth_quartz_slab[type=top]");
        }
        for (const int k : {-6, 0, 6}) {
            p_.put(mid_ + k, 3, v0 + 2, "iron_bars");
            p_.put(mid_ + k, 4, v0 + 2, "end_rod[facing=up]");
        }
        for (const int side : {-1, 1}) {
            // Speakers hang in a curve; the screen stands beside them.
            const int su = mid_ + side * (half + (shell_ ? 5 : 3));
            for (int h = 4; h <= 13; ++h) {
                p_.put(su, h, v0 - 1 + (h < 7 ? 1 : 0), h % 2 == 0 ? "black_concrete" : "gray_concrete");
                p_.put(su, h, v0 + (h < 7 ? 1 : 0), "black_concrete");
            }
            for (int h = 1; h <= 14; ++h) {
                p_.put(su, h, v0 + 2, h == 14 ? "light_gray_concrete" : "iron_bars");
            }
            p_.put(su, 14, v0, "light_gray_concrete");
            p_.put(su, 14, v0 + 1, "light_gray_concrete");
            p_.put(su, 14, v0 - 1, "light_gray_concrete");
            for (int k = 1; k <= 6; ++k) {
                const int u = su + side * k;
                for (int h = 1; h <= 12; ++h) {
                    if (h >= 5) {
                        const bool frame = k == 1 || k == 6 || h == 5 || h == 12;
                        p_.put(u, h, v0 + 1, frame ? "black_concrete" : of((k + h) / 2, "_concrete"));
                    } else if (k == 1 || k == 6) {
                        p_.put(u, h, v0 + 1, "iron_bars");
                    }
                }
            }
            // Low speakers on the ground, and a rail before them.
            for (int k = 6; k <= 13; k += 7) {
                p_.fill(mid_ + side * k, 1, v0 - 1, mid_ + side * k, 1, v0 - 1, "black_concrete");
            }
        }
        for (int u = mid_ - half - 8; u <= mid_ + half + 8; ++u) {
            p_.put(u, 1, v0 - 4, "iron_bars");
            p_.mark(u, v0 - 4, Cover::built);
            for (int v = v0 - 3; v < v0; ++v) {
                p_.mark(u, v, Cover::path);
                p_.put(u, 0, v, trodden_.middle);
            }
        }
    }

    // A sun with rays behind the band.
    BlockId backdrop(int u, int h) const {
        const double d = std::hypot(u - mid_, h - 7);
        if (d < 3.6) {
            return p_.id(of(1, "_concrete"));
        }
        const int ray = static_cast<int>((std::atan2(h - 7, u - mid_) + 3.1416) / 6.2832 * 16);
        return p_.id(ray % 2 == 0 ? of(0, "_concrete") : d < 9 ? of(2, "_concrete") : std::string("black_concrete"));
    }

    void crowd() {
        for (int v = field_.v0; v <= field_.v1; ++v) {
            for (int u = field_.u0; u <= field_.u1; ++u) {
                if (p_.cover(u, v) == Cover::free) {
                    const double worn = smoothstep(field_.v0 - 6, field_.v1, v) + 0.7 * (noise2(p_.seed(), u / 5.0, v / 5.0) - 0.5) - 0.25 * std::abs(u - mid_) / 21.0;
                    if (worn > 0.4) {
                        p_.put(u, 0, v, trodden_.middle);
                    }
                    p_.mark(u, v, Cover::path);
                }
            }
        }
        // The sound desk under its own roof.
        const int dv0 = field_.v0 + 6;
        for (int v = dv0; v <= dv0 + 4; ++v) {
            for (int u = mid_ - 4; u <= mid_ + 4; ++u) {
                p_.mark(u, v, Cover::built);
                p_.put(u, 1, v, "spruce_slab[type=bottom]");
                const bool corner = std::abs(u - mid_) == 4 && (v == dv0 || v == dv0 + 4);
                if (corner) {
                    p_.fill(u, 1, v, u, 5, v, "iron_bars");
                }
                p_.put(u, 6, v, "black_wool");
                if (v == dv0 + 2) {
                    p_.put(u, 7, v, "black_wool_slab[type=bottom]");
                }
                if (v == dv0 + 3 && std::abs(u - mid_) < 4) {
                    p_.put(u, 1, v, "black_concrete");
                    p_.put(u, 2, v, u % 2 == 0 ? "gray_glazed_terracotta[facing=north]" : "light_gray_glazed_terracotta[facing=north]");
                }
            }
        }
        // Lighting towers at the corners of the field.
        for (const int side : {-1, 1}) {
            for (const int v : {field_.v0 + 3, field_.v1 - 8}) {
                const int u = mid_ + side * 19;
                for (int h = 1; h <= 12; ++h) {
                    for (const int a : {0, 1}) {
                        for (const int b : {0, 1}) {
                            p_.put(u + a, h, v + b, h == 12 ? "light_gray_concrete" : h % 4 == 0 ? "light_gray_concrete" : "iron_bars");
                        }
                    }
                }
                p_.put(u, 13, v + 1, "sea_lantern");
                p_.put(u + 1, 13, v + 1, "sea_lantern");
                p_.put(u, 13, v, of(v, "_stained_glass"));
                p_.put(u + 1, 13, v, of(v + 1, "_stained_glass"));
                p_.mark(Rect2{u, v, u + 1, v + 1}, Cover::built);
            }
        }
        // Rugs and bales at the back, for those who would rather sit.
        for (int i = 0; i < 9; ++i) {
            const int u = field_.u0 + 3 + i * 4 + rng_.pick(0, 1), v = field_.v0 + rng_.pick(1, 4);
            if (std::abs(u - mid_) > 5 && p_.get(u, 1, v) == air && p_.get(u + 1, 1, v + 1) == air) {
                if (i % 3 == 0) {
                    p_.put(u, 1, v, "hay_block[axis=x]");
                    p_.put(u + 1, 1, v, "hay_block[axis=x]");
                } else {
                    for (const int a : {0, 1}) {
                        for (const int b : {0, 1}) {
                            p_.put(u + a, 1, v + b, of(i + a + b, "_carpet"));
                        }
                    }
                }
            }
        }
    }

    // A round striped tent with two poles' worth of height and a small stage inside.
    void big_top() {
        const int side = rng_.chance(0.5) ? -1 : 1;
        top_side_ = side;
        const double radius = std::min(11.0, (W_ / 2 - 24) / 2.0 + 0.4);
        const int cu = mid_ + side * (22 + static_cast<int>(radius) + 1), cv = 25 + static_cast<int>(radius) + 6;
        const int r = static_cast<int>(radius) + 1;
        const auto stripe = [&](int a, int b) { return static_cast<int>((std::atan2(b, a) + 3.1416) / 6.2832 * 16) % 2 == 0 ? of(0, "_wool") : std::string("white_wool"); };
        for (int b = -r; b <= r; ++b) {
            for (int a = -r; a <= r; ++a) {
                const double d = std::hypot(a, b);
                if (d > radius + 0.3) {
                    continue;
                }
                const int u = cu + a, v = cv + b;
                p_.mark(u, v, Cover::built);
                p_.put(u, 0, v, trodden_.middle);
                const double t = d / radius;
                const int roof = 5 + static_cast<int>(std::lround(9 * std::pow(1 - t, 1.35)));
                const int next = 5 + static_cast<int>(std::lround(9 * std::pow(std::max(0.0, 1 - (d - 1) / radius), 1.35)));
                for (int h = roof; h <= std::max(roof, next - 1); ++h) {
                    p_.put(u, h, v, stripe(a, b));
                }
                const bool wall = d > radius - 0.8;
                const bool door = -side * a > 0 && std::abs(b) <= 2;
                if (wall && !door) {
                    for (int h = 1; h < 5; ++h) {
                        p_.put(u, h, v, stripe(a, b));
                    }
                }
            }
        }
        for (int h = 1; h <= 17; ++h) {
            p_.put(cu, h, cv, h > 14 ? "spruce_fence" : "stripped_spruce_log[axis=y]");
        }
        p_.put(cu, 18, cv, of(1, "_wool"));
        p_.put(cu + 1, 17, cv, of(1, "_wool"));
        p_.put(cu + 1, 18, cv, of(1, "_wool"));
        for (int b = -3; b <= 3; ++b) {  // the small stage at the far wall
            for (int a = static_cast<int>(radius) - 4; a <= static_cast<int>(radius) - 2; ++a) {
                p_.put(cu + side * a, 1, cv + b, a == static_cast<int>(radius) - 4 ? "spruce_slab[type=bottom]" : "spruce_planks");
            }
        }
        p_.put(cu + side * (static_cast<int>(radius) - 2), 2, cv, "jukebox[has_record=false]");
        p_.put(cu + side * (static_cast<int>(radius) - 2), 2, cv - 2, "note_block");
        p_.put(cu + side * (static_cast<int>(radius) - 2), 2, cv + 2, "note_block");
        for (const int b : {-4, 4}) {
            p_.put(cu, 4, cv + (b > 0 ? 1 : -1), "lantern[hanging=true]");
            p_.put(cu, 5, cv + (b > 0 ? 1 : -1), "spruce_fence");
            for (int a = -3; a <= 1; ++a) {
                p_.put(cu + side * a, 1, cv + b, "hay_block[axis=x]");
            }
        }
        doors_.push_back({cu - side * (radius + 2), cv + 0.0});
    }

    // Food trucks in a row, facing tables.
    void food() {
        const int side = -top_side_;
        static constexpr std::array kTrucks{"red", "yellow", "light_blue", "lime", "orange", "pink"};
        const int u = mid_ + side * (W_ / 2 - 6);
        int n = 0;
        for (int v = 26; v + 7 < D_ - 26 && n < 5; v += 9, ++n) {
            truck(u, v + 3, side, kTrucks[static_cast<std::size_t>(n + rng_.pick(0, 1)) % 6]);
        }
        const int tu = mid_ + side * (W_ / 2 - 15);
        for (int v = 27; v < 26 + n * 9; v += 5) {
            if (p_.all_free({tu - 2, v - 1, tu + 2, v + 2})) {
                if (v % 2 == 0) {
                    parasol(p_, tu, v, look_[static_cast<std::size_t>(v / 2) % 3]);
                } else {
                    picnic_table(p_, tu, v, false);
                }
                p_.mark(Rect2{tu - 1, v - 1, tu + 1, v + 1}, Cover::built);
            }
        }
        doors_.push_back({mid_ + side * (W_ / 2 - 11.0), 30});
        doors_.push_back({mid_ + side * (W_ / 2 - 11.0), 22.0 + n * 9});
        // Toilets in a row near the fence.
        const int wu = mid_ + top_side_ * (W_ / 2 - 5);
        for (int v = D_ - 24; v < D_ - 8; v += 2) {
            for (int h = 1; h <= 3; ++h) {
                for (int a = 0; a <= 2; ++a) {
                    for (int b = 0; b <= 1; ++b) {
                        const int pu = wu + top_side_ * (a - 1);
                        const bool room = a == 1 && b == 1;
                        p_.put(pu, h, v + b, h == 3 ? "white_concrete" : room ? "air" : b == 0 ? "blue_concrete" : a == 2 ? "blue_concrete" : "air");
                        p_.mark(pu, v + b, Cover::built);
                    }
                }
            }
            p_.door(wu - top_side_, 1, v + 1, top_side_ > 0 ? Side::right : Side::left, "birch");
            p_.put(wu, 1, v + 1, "quartz_slab[type=bottom]");
        }
        for (int h = 1; h <= 3; ++h) {
            for (int a = 0; a <= 2; ++a) {
                p_.put(wu + top_side_ * (a - 1), h, D_ - 8, h == 3 ? "white_concrete" : "blue_concrete");
                p_.mark(wu + top_side_ * (a - 1), D_ - 8, Cover::built);
            }
        }
        doors_.push_back({wu - top_side_ * 3.0, D_ - 20.0});
    }

    // Long side towards the field, with a hatch and an awning.
    void truck(int u, int v, int side, std::string_view colour) {
        const std::string body = std::string(colour).append("_concrete"), wool = std::string(colour).append("_wool_slab[type=bottom]");
        p_.mark(Rect2{std::min(u - side * 3, u + side * 2), v - 4, std::max(u - side * 3, u + side * 2), v + 3}, Cover::built);
        for (int b = -4; b <= 3; ++b) {
            for (int a = -1; a <= 1; ++a) {
                const int pu = u + side * a;
                const bool cab = b == 3;
                const bool wheel = a != 0 && (b == -3 || b == 2);
                p_.put(pu, 1, v + b, wheel ? "black_concrete" : "gray_concrete");
                const bool hatch = a == -1 && b >= -2 && b <= 0;
                for (int h = 2; h <= 4; ++h) {
                    const bool wall = a != 0 || b == -4 || b >= 2;
                    p_.put(pu, h, v + b, cab ? (h == 2 ? body : h == 3 ? "light_blue_stained_glass" : "white_concrete") : !wall || (hatch && h > 2) ? "air" : h == 2 ? "white_concrete" : body);
                }
                p_.put(pu, 5, v + b, cab ? "air" : "white_concrete_slab[type=bottom]");
            }
        }
        for (int b = -3; b <= 1; ++b) {
            p_.put(u - side * 2, 4, v + b, b % 2 == 0 ? wool : std::string("white_wool_slab[type=bottom]"));
        }
        p_.put(u, 2, v - 3, p_.facing("smoker", Side::back, "lit=false"));
        p_.put(u, 4, v - 1, "lantern[hanging=true]");
        p_.put(u, 5, v - 1, "white_concrete");
        p_.put(u - side, 3, v - 2, "potted_cactus");
    }

    // Something large and strange to meet at.
    void art() {
        const int v = 31, u = mid_ - 12;
        if (rng_.chance(0.5)) {  // a rainbow
            const std::array bands{"red", "orange", "yellow", "lime", "light_blue", "purple"};
            for (int a = -9; a <= 9; ++a) {
                for (int h = 1; h <= 10; ++h) {
                    const double d = std::hypot(a, h - 0.5);
                    const int band = static_cast<int>(9.6 - d);
                    if (d < 9.6 && band < 6) {
                        p_.put(u + a, h, v, std::string(bands[static_cast<std::size_t>(band)]).append("_concrete"));
                        p_.mark(u + a, v, Cover::built);
                    }
                }
            }
        } else {  // a heap of coloured cubes, each standing on another
            for (int i = 0; i < 5; ++i) {
                const int cu = u + (i % 2 == 0 ? 0 : 1) - i % 3, h = 1 + i * 3;
                p_.fill(cu - 1, h, v - 1, cu + 1, h + 2, v + 1, of(i, "_concrete"));
                p_.put(cu, h + 1, v - 1, "sea_lantern");
            }
            p_.mark(Rect2{u - 3, v - 1, u + 2, v + 1}, Cover::built);
        }
    }

    // Clothes, records, juice: stalls on both sides of the way in.
    void stalls() {
        for (int i = 0; i < 6; ++i) {
            const int side = i % 2 == 0 ? -1 : 1;
            if (const auto spot = free_spot(p_, 5, 5, {mid_ + side * (11.0 + i / 2 * 7), 30.0 + i / 2 * 2}, 1, 12)) {
                kiosk(p_, spot->mid_u(), spot->mid_v(), spot->mid_v() < 30 ? Side::back : Side::front, look_[static_cast<std::size_t>(i) % 3], i % 3 == 0 ? "yellow" : "white", rng_);
            }
        }
    }

    // Small tents wherever there is room at the sides and behind.
    void camp() {
        static constexpr std::array kColours{"orange", "lime", "light_blue", "red", "yellow", "purple", "cyan"};
        for (int i = 0; i < 26; ++i) {
            const Tent kind = i % 5 == 0 ? Tent::bell : i % 2 == 0 ? Tent::dome : Tent::ridge;
            const auto [wide, deep] = size_of(kind);
            const int side = i % 2 == 0 ? -1 : 1;
            const auto spot = free_spot(p_, wide, deep, {mid_ + side * (W_ / 2 - 12.0), D_ - 26.0 + i % 4 * 5}, 1, 26);
            if (!spot || spot->v0 < 24 || spot->u0 < 2 || spot->u1 > W_ - 3 || spot->v1 > D_ - 3) {
                continue;
            }
            tent(p_, *spot, Side::front, kind, kColours[static_cast<std::size_t>(rng_.pick(0, 6))], "white", rng_);
        }
        if (const auto spot = free_spot(p_, 5, 5, {mid_ - top_side_ * (W_ / 2 - 12.0), D_ - 24.0}, 0, 20)) {
            campfire_ring(p_, spot->mid_u(), spot->mid_v(), rng_);
        }
    }

    // Poles joined by strings of small flags and lamps.
    void flags_and_lights() {
        for (const int side : {-1, 1}) {
            int last = 0;
            for (int v = 21; v <= field_.v0 + 12; v += 9) {
                const int u = mid_ + side * 5;
                if (p_.cover(u, v) == Cover::built) {
                    continue;
                }
                for (int h = 1; h <= 6; ++h) {
                    p_.put(u, h, v, "spruce_fence");
                }
                p_.put(u, 7, v, "lantern[hanging=false]");
                p_.mark(u, v, Cover::built);
                for (int k = last + 1; last != 0 && k < v; ++k) {
                    p_.put_if_air(u, 6, k, p_.axis("iron_chain", false));
                    if (k % 2 == 0) {
                        p_.put_if_air(u, 5, k, k % 4 == 0 ? std::string("lantern[hanging=true]") : of(k / 2, "_wool_slab[type=top]"));
                    }
                }
                last = v;
            }
        }
        for (int i = 0; i < 10; ++i) {  // tall narrow banners along the fence
            const int u = 4 + i * (W_ - 9) / 9;
            if (p_.cover(u, 20) == Cover::free) {
                for (int h = 1; h <= 8; ++h) {
                    p_.put(u, h, 20, "birch_fence");
                    if (h > 3) {
                        p_.put_if_air(u + 1, h, 20, of(i, "_wool"));
                    }
                }
                p_.mark(u, 20, Cover::built);
            }
        }
    }

    Plot p_;
    Rng rng_;
    int W_, D_, mid_;
    World& w_;
    std::array<std::string_view, 4> look_{};
    bool shell_ = false;
    int top_side_ = 1;
    Rect2 field_{};
    Paving trodden_;
    std::vector<P2> doors_;
};

}  // namespace

void build_festival(World& world, const Atlas& atlas, const Site& site) { Festival(world, atlas, site).build(); }
