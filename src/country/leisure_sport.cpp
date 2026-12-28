// The two largest grounds: a race track and a golf course. Both are planned along the site's longer side, whichever
// side the road is on: a runs along it and b across.
#include <algorithm>
#include <array>
#include <cmath>

#include "country/leisure.hpp"
#include "country/leisure_kit.hpp"

namespace {

using namespace leisure;

struct Along {
    explicit Along(const Plot& p) : turned(p.depth() > p.width()), L(std::max(p.width(), p.depth())), S(std::min(p.width(), p.depth())) {}
    bool turned;
    int L, S;
    int u(int a, int b) const { return turned ? b : a; }
    int v(int a, int b) const { return turned ? a : b; }
    P2 at(double a, double b) const { return turned ? P2{b, a} : P2{a, b}; }
    Rect2 rect(int a0, int b0, int a1, int b1) const { return turned ? Rect2{b0, a0, b1, a1} : Rect2{a0, b0, a1, b1}; }
    // Written for the untilted plan, where right is along a and back is along b.
    Side side(Side s) const {
        if (!turned) {
            return s;
        }
        return s == Side::right ? Side::back : s == Side::back ? Side::right : s == Side::left ? Side::front : Side::left;
    }
};

// ---- Race track ----

class RaceTrack {
public:
    RaceTrack(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "race track"), rng_(p_.seed()), at_(p_), w_(world), away_(static_cast<std::size_t>(p_.width() * p_.depth()), 1e9), nearest_(away_.size(), 0) {
        static constexpr std::array<std::array<std::string_view, 2>, 4> kTeams{{{"red", "white"}, {"blue", "yellow"}, {"orange", "blue"}, {"lime", "black"}}};
        house_ = kTeams[static_cast<std::size_t>(rng_.pick(0, 3))];
    }

    void build() {
        circuit();
        surface();
        pits();
        grandstand();
        footbridge();
        tower();
        start();
        paddock();
        car_parks();
        extras();
        plant_rest(p_, 0.3, 0.16, 0.03);
        build_drive(p_, gate_u_, 3.2, asphalt(w_));
    }

private:
    static constexpr int kStraight = 42;  // b of the start and finish straight
    static constexpr double kHalf = 5.5;

    void put(int a, int h, int b, std::string_view what) const { p_.put(at_.u(a, b), h, at_.v(a, b), what); }
    void put(int a, int h, int b, const Mix& what) const { p_.put(at_.u(a, b), h, at_.v(a, b), what); }
    void mark(int a, int b, Cover c) { p_.mark(at_.u(a, b), at_.v(a, b), c); }
    std::string stairs(std::string_view family, Side up, bool down = false) const { return p_.stairs(family, at_.side(up), down); }

    void circuit() {
        const double L = at_.L, S = at_.S, k = L / 300.0;
        std::vector<P2> corners;
        const int plan = rng_.pick(0, 2);
        if (plan == 0) {
            corners = {{60, 42}, {105, 42}, {150, 42}, {195, 42}, {240, 43}, {266, 49}, {281, 64}, {279, 82}, {263, 90}, {240, 86}, {222, 93}, {213, 108}, {194, 116},
                       {170, 113}, {157, 100}, {138, 92}, {118, 96}, {104, 109}, {82, 117}, {50, 114}, {27, 103}, {17, 84}, {20, 62}, {35, 47}};
        } else if (plan == 1) {
            corners = {{60, 42}, {105, 42}, {150, 42}, {195, 42}, {236, 42}, {262, 47}, {282, 60}, {284, 86}, {276, 108}, {254, 117}, {232, 110}, {226, 94}, {208, 86},
                       {190, 94}, {182, 110}, {160, 117}, {120, 116}, {84, 116}, {66, 104}, {70, 86}, {58, 74}, {36, 78}, {18, 72}, {17, 54}, {34, 44}};
        } else {
            corners = {{60, 42}, {105, 42}, {150, 42}, {195, 42}, {230, 42}, {252, 50}, {262, 66}, {280, 78}, {283, 98}, {268, 115}, {240, 117}, {216, 112}, {200, 99},
                       {178, 96}, {150, 104}, {126, 115}, {96, 112}, {84, 98}, {64, 92}, {44, 102}, {26, 98}, {17, 80}, {18, 58}, {36, 45}};
        }
        for (std::size_t i = 0; i < corners.size(); ++i) {
            const bool straight = i < 5 || i + 1 == corners.size();
            corners[i].u = corners[i].u * k + (straight ? 0 : rng_.range(-2.5, 2.5));
            corners[i].v = std::min(S - 13, corners[i].v + (straight ? 0 : rng_.range(-2, 2)));
        }
        line_ = curve(corners, true, 0.5);
        const int reach = 13, n = static_cast<int>(line_.size());
        for (int i = 0; i < n; ++i) {
            const P2 q = at_.at(line_[static_cast<std::size_t>(i)].u, line_[static_cast<std::size_t>(i)].v);
            for (int v = static_cast<int>(q.v) - reach; v <= q.v + reach; ++v) {
                for (int u = static_cast<int>(q.u) - reach; u <= q.u + reach; ++u) {
                    if (!p_.inside(u, v)) {
                        continue;
                    }
                    const double d = std::hypot(u - q.u, v - q.v);
                    const std::size_t at = static_cast<std::size_t>(v * p_.width() + u);
                    if (d < away_[at]) {
                        away_[at] = d;
                        nearest_[at] = i;
                    }
                }
            }
        }
        // How sharply the line turns, positive to one side, averaged over a car's length.
        for (int i = 0; i < n; ++i) {
            const P2 a = near(i - 12), b = near(i), c = near(i + 12);
            const double one = std::atan2(b.v - a.v, b.u - a.u), two = std::atan2(c.v - b.v, c.u - b.u);
            bends_.push_back(std::remainder(two - one, 6.2831853) / 6);
        }
    }
    P2 near(int i) const {
        const int n = static_cast<int>(line_.size());
        return line_[static_cast<std::size_t>((i % n + n) % n)];
    }

    void surface() {
        const Mix tar = w_.mix({{"gray_concrete", 8}, {"cyan_terracotta", 1}}), trap = w_.mix({{"smooth_sandstone", 4}, {"sandstone", 1}, {"cut_sandstone", 1}});
        const Mix lawn = w_.mix({{"grass_block[snowy=false]", 1}});
        for (int b = 1; b < at_.S - 1; ++b) {
            for (int a = 1; a < at_.L - 1; ++a) {
                const int u = at_.u(a, b), v = at_.v(a, b);
                const std::size_t i = static_cast<std::size_t>(v * p_.width() + u);
                const double d = away_[i];
                if (d > 12.4) {
                    continue;
                }
                const P2 here = near(nearest_[i]), ahead = near(nearest_[i] + 3);
                const double bend = bends_[static_cast<std::size_t>(nearest_[i])];
                const double side = (ahead.u - here.u) * (b - here.v) - (ahead.v - here.v) * (a - here.u);
                const bool turning = std::abs(bend) > 0.03, outside = side * bend < 0;
                if (d <= kHalf - 0.6) {
                    p_.put(u, 0, v, tar);
                    p_.mark(u, v, Cover::path);
                } else if (d <= kHalf + 0.5) {
                    p_.put(u, 0, v, turning ? (nearest_[i] / 5 % 2 == 0 ? "red_concrete" : "white_concrete") : "white_concrete");
                    p_.mark(u, v, Cover::path);
                } else if (d <= 10.4) {
                    p_.put(u, 0, v, turning && outside ? trap : p_.climate() == Climate::cold ? soil(p_) : lawn);
                    p_.mark(u, v, Cover::path);
                } else if (d <= 11.5) {
                    // Barriers: tyres on the outside of a bend, concrete elsewhere.
                    if (turning && outside) {
                        p_.put(u, 1, v, nearest_[i] / 7 % 3 == 0 ? "white_wool" : nearest_[i] / 7 % 3 == 1 ? "red_wool" : "black_wool");
                        p_.put(u, 2, v, "iron_bars");
                    } else {
                        p_.put(u, 1, v, "stone_brick_wall");
                    }
                    p_.mark(u, v, Cover::built);
                }
            }
        }
    }

    // A single-seater, 3 x 6, pointing along +a (or -a).
    void racer(int a, int b, int way, std::string_view colour, std::string_view second) {
        const std::string body = std::string(colour).append("_concrete"), trim = std::string(second).append("_concrete");
        const Side ahead = way > 0 ? Side::right : Side::left;
        const auto cell = [&](int i, int k, int h, std::string_view what) { put(a + way * i, h, b + k, what); };
        for (const int k : {-1, 1}) {
            cell(-2, k, 1, "black_concrete");
            cell(2, k, 1, "black_concrete");
            cell(0, k, 1, trim + "_slab[type=bottom]");
            cell(3, k, 1, trim + "_slab[type=bottom]");
            cell(-3, k, 2, trim + "_slab[type=bottom]");
        }
        cell(3, 0, 1, trim + "_slab[type=bottom]");
        cell(2, 0, 1, body + "_slab[type=bottom]");
        cell(1, 0, 1, stairs(body, across(ahead)));
        cell(0, 0, 1, body + "_slab[type=bottom]");
        cell(-1, 0, 1, body);
        cell(-1, 0, 2, stairs(body, across(ahead)));
        cell(-2, 0, 1, body);
        cell(-3, 0, 1, body);
        cell(-3, 0, 2, trim + "_slab[type=bottom]");
    }

    int A(double share) const { return static_cast<int>(share * at_.L / 300.0); }

    // Garages with a lounge above, and the lane in front of them.
    void pits() {
        const Paving tar{w_.mix({{"gray_concrete", 5}, {"light_gray_concrete", 1}}), Mix(p_.id("white_concrete")), ""};
        const int a0 = A(112), a1 = A(204), b = kStraight + 9;
        // Openings in the barrier where the lane leaves the track and joins it again.
        std::vector<P2> lane;
        const double k = at_.L / 300.0;
        for (const P2& q : curve(std::vector<P2>{{80 * k, kStraight + 2.0}, {94 * k, kStraight + 6.0}, {108 * k, b + 0.0}, {(a0 + a1) / 2.0, b + 0.0}, {208 * k, b + 0.0}, {220 * k, kStraight + 6.0}, {234 * k, kStraight + 2.0}})) {
            lane.push_back(at_.at(q.u, q.v));
            for (int off = -3; off <= 3; ++off) {
                const int la = static_cast<int>(std::lround(q.u)), lb = static_cast<int>(std::lround(q.v)) + off;
                if (p_.cover(at_.u(la, lb), at_.v(la, lb)) == Cover::built) {
                    put(la, 1, lb, "air");
                    put(la, 2, lb, "air");
                    mark(la, lb, Cover::free);
                }
            }
        }
        pave_along(p_, lane, 3, tar);
        for (int a = a0 - 4; a <= a1 + 4; ++a) {  // the pit wall
            put(a, 1, b - 3, "light_gray_concrete");
            put(a, 2, b - 3, a % 6 == 0 ? std::string("light_gray_concrete") : std::string("iron_bars"));
            mark(a, b - 3, Cover::built);
            mark(a, b - 4, Cover::path);
        }
        const std::string first = std::string(house_[0]).append("_concrete"), second = std::string(house_[1]).append("_concrete");
        const int f0 = b + 4, f1 = b + 15;
        for (int a = a0; a <= a1; ++a) {
            const int bay = (a - a0) % 7;
            for (int v = f0; v <= f1; ++v) {
                const bool front = v == f0, back = v == f1, end = a == a0 || a == a1;
                mark(a, v, Cover::built);
                put(a, 0, v, (a + v) % 2 == 0 && v < f1 - 2 && v > f0 ? "light_gray_concrete" : "smooth_stone");
                for (int h = 1; h <= 10; ++h) {
                    std::string_view what = "air";
                    if (h == 5 || h == 10) {
                        what = front || back || end ? std::string_view(first) : "white_concrete";
                    } else if (h < 5) {
                        what = end || bay == 0 ? "white_concrete" : back ? (h == 1 || h == 4 || bay == 3 ? "white_concrete" : "light_gray_concrete") : front && h == 4 ? std::string_view(second) : "air";
                    } else if (front || back) {
                        what = bay == 0 || h == 6 ? "white_concrete" : "light_blue_stained_glass";
                    } else if (end) {
                        what = "white_concrete";
                    }
                    put(a, h, v, what);
                }
            }
            // A terrace over the lane, and a flat roof that reaches out.
            for (int v = f0 - 2; v < f0; ++v) {
                put(a, 5, v, "smooth_stone_slab[type=top]");
                put(a, 10, v, "white_concrete_slab[type=top]");
            }
            put(a, 6, f0 - 2, "iron_bars");
            if (bay == 3) {
                put(a, 11, f0 + 3, "iron_bars");
                put(a, 12, f0 + 3, "iron_bars");
                put(a, 13, f0 + 3, std::string(a % 2 == 0 ? house_[0] : house_[1]).append("_wool"));
                put(a + 1, 13, f0 + 3, "white_wool");
            }
            if (bay == 3 && a + 3 < a1) {  // each garage: a car or a workshop, lit from above
                put(a, 4, f0 + 5, "sea_lantern");
                static constexpr std::array kCars{"red", "blue", "yellow", "lime", "orange", "cyan", "white", "purple", "pink", "green", "light_blue", "black", "magenta"};
                const auto n = static_cast<std::size_t>((a - a0) / 7);
                if (n % 3 != 2) {
                    // Cars stand across the lane here, so they are drawn as short trolleys with their covers on.
                    for (int v = f0 + 3; v <= f0 + 7; ++v) {
                        for (int side = -1; side <= 1; ++side) {
                            const bool wheel = side != 0 && (v == f0 + 4 || v == f0 + 7);
                            put(a + side, 1, v, wheel ? std::string("black_concrete") : std::string(kCars[n % 13]).append(side == 0 ? "_concrete" : "_concrete_slab[type=bottom]"));
                        }
                    }
                    put(a, 2, f0 + 6, std::string(kCars[n % 13]).append("_concrete_slab[type=bottom]"));
                    put(a - 1, 2, f0 + 7, std::string(kCars[(n + 3) % 13]).append("_concrete_slab[type=bottom]"));
                }
                put(a - 2, 1, f1 - 1, "crafting_table");
                put(a - 1, 1, f1 - 1, "smithing_table");
                put(a + 1, 1, f1 - 1, "barrel[facing=up,open=false]");
                put(a + 2, 1, f1 - 1, "black_wool");
                put(a + 2, 2, f1 - 1, "black_wool");
                for (int v = f0 + 3; v < f1 - 1; v += 3) {  // seats in the lounge
                    put(a, 6, v, stairs("birch", Side::back));
                    put(a + 1, 6, v, stairs("birch", Side::back));
                }
            }
        }
        // Stairs to the lounge at the far end, outside.
        for (int i = 0; i < 5; ++i) {
            put(a1 + 7 - i - 1, 1 + i, f1 - 1, stairs("smooth_quartz", Side::left));
            put(a1 + 7 - i - 1, 1 + i, f1 - 2, stairs("smooth_quartz", Side::left));
            for (int h = 1; h <= i; ++h) {
                put(a1 + 6 - i, h, f1 - 1, "white_concrete");
                put(a1 + 6 - i, h, f1 - 2, "white_concrete");
            }
        }
        for (int i = 1; i <= 7; ++i) {
            mark(a1 + i, f1 - 1, Cover::built);
            mark(a1 + i, f1 - 2, Cover::built);
        }
        put(a1 + 1, 5, f1 - 1, "white_concrete");
        put(a1 + 1, 5, f1 - 2, "white_concrete");
        for (int h = 6; h <= 8; ++h) {
            for (const int v : {f1 - 1, f1 - 2}) {
                put(a1, h, v, "air");
                put(a1 + 1, h, v, "air");
            }
        }
        pit_end_ = a1;
        pit_back_ = f1;
        doors_.push_back(at_.at(a1 + 8.0, f1 - 1.0));
    }

    // Rows of seats under a roof held from behind. People enter from the back, through openings half way up.
    void grandstand() {
        const int a0 = A(106), a1 = A(212), b1 = kStraight - 13, rows = 9;
        const Mix grey = w_.mix({{"light_gray_concrete", 5}, {"smooth_stone", 1}});
        for (int a = a0; a <= a1; ++a) {
            const bool aisle = (a - a0) % 13 == 6 || (a - a0) % 13 == 7, end = a == a0 || a == a1;
            for (int i = 0; i < rows; ++i) {
                const int b = b1 - i, h = 2 + i;
                mark(a, b, Cover::built);
                for (int k = 1; k < h; ++k) {
                    if (end || i == 0 || k == h - 1 || i == rows - 1) {
                        put(a, k, b, grey);
                    }
                }
                const std::string_view seat = (a / 9 + i / 3) % 2 == 0 ? house_[0] : house_[1];
                put(a, h, b, aisle || end ? stairs("smooth_quartz", Side::front) : stairs(std::string(seat).append("_concrete"), Side::front));
            }
            // The walk along the top, with the wall and roof behind it.
            for (int k = 1; k <= 3; ++k) {
                const int b = b1 - rows + 1 - k;
                mark(a, b, Cover::built);
                put(a, 10, b, "smooth_stone");
                if (k == 3) {
                    const bool pier = (a - a0) % 13 == 0;
                    for (int h = 1; h <= 17; ++h) {
                        // The back: glazed halls below, a band in the first team's colour, and open air above.
                        const int bay = (a - a0) % 13;
                        const bool pane = bay > 1 && bay < 12 && (h < 5 || (h > 5 && h < 9)) && bay % 5 != 1;
                        const std::string band = std::string(h == 5 ? house_[1] : house_[0]).append("_concrete");
                        put(a, h, b, pier ? Mix(p_.id("white_concrete")) : h == 5 || h == 9 || h == 10 ? Mix(p_.id(band)) : h < 9 ? (pane ? Mix(p_.id("light_blue_stained_glass")) : grey) : h < 12 ? Mix(p_.id("white_concrete")) : h < 16 ? Mix(p_.id("glass_pane")) : grey);
                        if (pier && h < 16) {
                            put(a, h, b - 1, h == 15 ? Mix(p_.id(stairs("smooth_quartz", Side::back))) : Mix(p_.id("white_concrete")));
                            mark(a, b - 1, Cover::built);
                        }
                    }
                }
            }
            for (int k = -4; k <= rows + 1; ++k) {
                const int b = b1 - rows + 1 - 3 + k + 3, h = 17 + (k + 4) / 5;
                if (b <= b1) {
                    put(a, h, b, (a - a0) % 13 == 0 ? std::string("white_concrete") : (k + 4) % 5 == 4 ? std::string("white_concrete") : std::string("light_gray_concrete_slab[type=top]"));
                }
            }
            if ((a - a0) % 13 == 6) {
                put(a, 17, b1 - rows - 1, "sea_lantern");
            }
            // The rail in front.
            put(a, 1, b1 + 1, grey);
            put(a, 2, b1 + 1, "iron_bars");
            mark(a, b1 + 1, Cover::built);
        }
        // Two outer stairs, one at each end, up to the walk along the top.
        for (const int side : {-1, 1}) {
            const int from = side < 0 ? a0 - 1 : a1 + 1, b = b1 - rows - 1;
            for (int i = 0; i < 10; ++i) {
                const int a = from + side * (10 - i - 1);
                for (const int k : {0, 1}) {
                    put(a, 1 + i, b + k, stairs("smooth_quartz", side < 0 ? Side::right : Side::left));
                    for (int h = 1; h <= i; ++h) {
                        put(a, h, b + k, grey);
                    }
                    mark(a, b + k, Cover::built);
                }
            }
            for (int h = 11; h <= 13; ++h) {
                for (const int k : {0, 1}) {
                    put(side < 0 ? a0 : a1, h, b + k, "air");
                }
            }
            doors_.push_back(at_.at(from + side * 11.0, b + 0.0));
        }
        stand_back_ = b1 - rows - 2;
    }

    void footbridge() {
        const int a = A(92), h = 8, b0 = kStraight - 22, b1 = kStraight + 17;
        for (int k = 0; k <= 3; ++k) {
            for (int b = b0; b <= b1 + 8; ++b) {
                const int up = b - b0, down = b1 + 8 - b;
                const int here = std::min({up + 1, down + 1, h});
                const bool rail = k == 0 || k == 3;
                const bool step = here < h;
                const bool pier = !step && (b == b0 + 9 || b == b1 - 2) && rail;
                put(a + k, here, b, rail ? std::string(house_[0]).append("_concrete") : step ? stairs("smooth_quartz", up < down ? Side::back : Side::front) : std::string("smooth_stone"));
                if (rail) {
                    put(a + k, here + 1, b, "iron_bars");
                    if (!step) {
                        put(a + k, here + 2, b, "iron_bars");
                    }
                }
                if (step || pier) {
                    for (int y = 1; y < here; ++y) {
                        put(a + k, y, b, "light_gray_concrete");
                    }
                    mark(a + k, b, Cover::built);
                }
            }
        }
        doors_.push_back(at_.at(a + 1.0, b0 - 1.0));
        doors_.push_back(at_.at(a + 1.0, b1 + 9.0));
    }

    void tower() {
        const int a = A(97) - 8, b = kStraight + 21;
        const Rect2 r = at_.rect(a - 14, b - 2, a - 8, b + 4);
        const int cu = r.mid_u(), cv = r.mid_v();
        for (int h = 1; h <= 25; ++h) {
            for (int k = -3; k <= 3; ++k) {
                for (int i = -3; i <= 3; ++i) {
                    const int ring = std::max(std::abs(i), std::abs(k));
                    const bool cab = h >= 19 && h <= 22;
                    if (ring == 2 && h < 18) {
                        const bool corner = std::abs(i) == 2 && std::abs(k) == 2;
                        p_.put(cu + i, h, cv + k, corner || h % 6 == 0 ? "white_concrete" : (i == 0 || k == 0) ? "light_blue_stained_glass" : "light_gray_concrete");
                    } else if (h == 18 || h == 23) {
                        p_.put(cu + i, h, cv + k, ring == 3 ? std::string(house_[0]).append("_concrete") : std::string("white_concrete"));
                    } else if (cab && ring == 3) {
                        p_.put(cu + i, h, cv + k, h == 19 || (std::abs(i) == 3 && std::abs(k) == 3) ? "white_concrete" : "light_blue_stained_glass");
                    } else if (h > 23 && ring == 0) {
                        p_.put(cu, h, cv, "iron_bars");
                    }
                }
            }
        }
        // A ladder in one corner of the shaft.
        for (int h = 1; h <= 19; ++h) {
            p_.put(cu - 1, h, cv + 1, p_.facing("ladder", Side::right, "waterlogged=false"));
        }
        p_.put(cu, 19, cv + 2, "barrel[facing=up,open=false]");
        p_.put(cu + 1, 19, cv + 2, "note_block");
        p_.mark(r, Cover::built);
        p_.door(cu, 1, cv - 2, Side::back, "birch");
        doors_.push_back({cu + 0.0, cv - 4.0});
    }

    void start() {
        const int a = A(156);
        for (int b = kStraight - 5; b <= kStraight + 5; ++b) {
            for (int k = 0; k <= 2; ++k) {
                put(a + k, 0, b, (k + b) % 2 == 0 ? "black_concrete" : "white_concrete");
            }
        }
        // The gantry with five red lights.
        for (const int b : {kStraight - 9, kStraight + 5}) {
            for (int h = 1; h <= 9; ++h) {
                put(a + 5, h, b, "light_gray_concrete");
            }
        }
        for (int b = kStraight - 9; b <= kStraight + 5; ++b) {
            put(a + 5, 8, b, std::string(house_[0]).append("_concrete"));
            put(a + 5, 9, b, std::string(house_[0]).append("_concrete"));
            put(a + 5, 7, b, std::abs(b - kStraight) <= 4 && b % 2 == 0 ? "redstone_lamp[lit=false]" : "iron_bars");
            if (b % 2 == 0) {
                put(a + 5, 10, b, "white_concrete_slab[type=bottom]");
            }
        }
        // The grid: cars in two rows, each in its box.
        static constexpr std::array<std::array<std::string_view, 2>, 10> kField{{{"red", "white"}, {"blue", "yellow"}, {"yellow", "black"}, {"lime", "white"}, {"orange", "blue"},
                                                                                  {"white", "red"}, {"cyan", "black"}, {"purple", "yellow"}, {"pink", "blue"}, {"black", "red"}}};
        for (int i = 0; i < 10; ++i) {
            const int nose = a - 5 - i * 6, b = kStraight + (i % 2 == 0 ? -2 : 2);
            for (int k = -2; k <= 2; ++k) {
                put(nose + 1, 0, b + k, "white_concrete");
            }
            if (nose - 6 > A(97)) {
                racer(nose - 3, b, 1, kField[static_cast<std::size_t>(i)][0], kField[static_cast<std::size_t>(i)][1]);
            }
        }
        // Tyre marks on the way to the first corner.
        for (int k = 0; k < 26; ++k) {
            put(a + 8 + k, 0, kStraight - 2 + k / 13, "black_concrete");
            put(a + 8 + k, 0, kStraight + 1 + k / 13, "black_concrete");
        }
    }

    // Behind the pits: transporters, awnings, and the podium.
    void paddock() {
        const int b0 = pit_back_ + 1, a0 = A(112), a1 = A(204);
        int deep = 0;
        while (deep < 26 && b0 + deep < at_.S - 14) {
            bool clear = true;
            for (int a = a0; a <= a1 && clear; ++a) {
                clear = p_.cover(at_.u(a, b0 + deep), at_.v(a, b0 + deep)) == Cover::free || p_.cover(at_.u(a, b0 + deep), at_.v(a, b0 + deep)) == Cover::built;
                clear &= away_[static_cast<std::size_t>(at_.v(a, b0 + deep) * p_.width() + at_.u(a, b0 + deep))] > 13;
            }
            if (!clear) {
                break;
            }
            ++deep;
        }
        if (deep < 5) {
            return;
        }
        pave(p_, at_.rect(a0 - 2, b0, a1 + 2, b0 + deep - 1), {w_.mix({{"gray_concrete", 4}, {"light_gray_concrete", 1}, {"cyan_terracotta", 1}}), Mix(p_.id("light_gray_concrete")), ""});
        static constexpr std::array kTeams{"red", "blue", "yellow", "lime", "orange", "cyan"};
        for (int i = 0; deep >= 12 && i < (a1 - a0) / 14; ++i) {
            const P2 q = at_.at(a0 + 6 + i * 14, b0 + deep - 6.0);
            vehicle(p_, static_cast<int>(q.u), static_cast<int>(q.v), at_.side(Side::front), Vehicle::truck, kTeams[static_cast<std::size_t>(i) % 6]);
        }
        // The podium stands at the start of the row.
        const int pa = a0 - 12, pb = b0 - 4;
        for (int k = -4; k <= 4; ++k) {
            const int high = std::abs(k) <= 1 ? 3 : k < 0 ? 2 : 1;
            for (int d = 0; d <= 2; ++d) {
                for (int h = 1; h <= high; ++h) {
                    put(pa + k, h, pb + d, h == high ? "white_concrete" : d == 0 ? (std::abs(k) <= 1 ? "gold_block" : k < 0 ? "iron_block" : "waxed_copper_block") : "smooth_stone");
                }
                mark(pa + k, pb + d, Cover::built);
            }
            for (int h = 1; h <= 7; ++h) {
                put(pa + k, h, pb + 3, (k + h) % 2 == 0 ? std::string(house_[0]).append("_concrete") : std::string("white_concrete"));
            }
            mark(pa + k, pb + 3, Cover::built);
        }
    }

    void car_parks() {
        const int a0 = 4, a1 = at_.L - 5;
        const int mid = at_.turned ? 0 : A(70);
        gate_u_ = at_.turned ? 9 : mid;
        const Paving road = asphalt(w_);
        if (at_.turned) {
            pave(p_, {5, 0, 13, 8}, road);
            car_park(p_, at_.rect(9, 3, A(200), 15), 0.6, rng_, false);
            car_park(p_, at_.rect(A(200) + 8, 3, a1, 15), 0.35, rng_, false);
        } else {
            pave(p_, {mid - 4, 0, mid + 4, 15}, road);
            car_park(p_, {a0, 3, mid - 5, 15}, 0.45, rng_);
            car_park(p_, {mid + 5, 3, a1, 15}, 0.6, rng_);
        }
        const Paving walk{w_.mix({{"smooth_stone", 3}, {"light_gray_concrete", 1}}), Mix(p_.id("polished_andesite")), ""};
        pave(p_, at_.rect(6, 16, a1 - 2, 18), walk);
        for (int a = 7; a < a1 - 3; ++a) {
            put(a, 0, 17, walk.middle);
        }
        for (const P2& door : doors_) {
            const double b = at_.turned ? door.u : door.v, a = at_.turned ? door.v : door.u;
            if (b < kStraight) {
                pave_way(p_, door, at_.at(a, 17), 1.6, walk);
            } else {
                pave_way(p_, door, at_.at(A(92) + 1.0, kStraight + 26.0), 1.6, walk);
            }
        }
        // Stalls behind the grandstand.
        static constexpr std::array kStripes{"red", "yellow", "orange", "light_blue", "lime"};
        for (int i = 0; i < 6; ++i) {
            const P2 wish = at_.at(A(40) + i * A(38), 21);
            if (const auto spot = free_spot(p_, 5, 5, wish, 0, 14)) {
                kiosk(p_, spot->mid_u(), spot->mid_v(), at_.side(Side::front), kStripes[static_cast<std::size_t>(i) % 5], "white", rng_);
            }
        }
    }

    void extras() {
        // Two cars out on the far side, where the track runs straight enough.
        int placed = 0;
        for (std::size_t i = line_.size() / 3; i < line_.size() - 60 && placed < 3; i += 9) {
            const P2 q = line_[i], next = near(static_cast<int>(i) + 6);
            if (std::abs(next.v - q.v) < 0.25 && std::abs(bends_[i]) < 0.02 && q.v > 60) {
                racer(static_cast<int>(q.u), static_cast<int>(std::lround(q.v)) + (placed % 2 == 0 ? 1 : -2), next.u > q.u ? 1 : -1, placed == 0 ? "red" : placed == 1 ? "blue" : "yellow", "white");
                ++placed;
                i += 50;
            }
        }
        // Banks for spectators with a big screen, marshals' posts, and floodlights round the track.
        for (std::size_t i = 60; i < line_.size(); i += 95) {
            const P2 a = near(static_cast<int>(i)), c = near(static_cast<int>(i) + 4);
            const double length = std::hypot(c.u - a.u, c.v - a.v), nu = -(c.v - a.v) / length, nv = (c.u - a.u) / length;
            for (const int side : {-1, 1}) {
                const int la = static_cast<int>(std::lround(a.u + nu * side * 14)), lb = static_cast<int>(std::lround(a.v + nv * side * 14));
                const int u = at_.u(la, lb), v = at_.v(la, lb);
                if (!p_.all_free({u - 1, v - 1, u + 1, v + 1})) {
                    continue;
                }
                if (i / 95 % 2 == 0) {
                    for (int h = 1; h <= 14; ++h) {
                        p_.put(u, h, v, h < 3 ? "light_gray_concrete" : "iron_bars");
                    }
                    for (int k = -1; k <= 1; ++k) {
                        p_.put(u + k, 15, v, "sea_lantern");
                        p_.put(u + k, 16, v, "light_gray_concrete_slab[type=bottom]");
                    }
                } else {
                    for (int k = -1; k <= 1; ++k) {
                        for (int d = -1; d <= 1; ++d) {
                            p_.put(u + k, 3, v + d, "orange_wool_slab[type=bottom]");
                            if (k != 0 && d != 0) {
                                p_.put(u + k, 1, v + d, "birch_fence");
                                p_.put(u + k, 2, v + d, "birch_fence");
                            }
                        }
                    }
                }
                p_.mark(Rect2{u - 1, v - 1, u + 1, v + 1}, Cover::built);
                break;
            }
        }
        const int sa = A(225), sb = kStraight + 24;
        const Rect2 screen = at_.rect(sa - 6, sb - 1, sa + 6, sb + 1);
        if (p_.all_free(screen)) {
            for (int k = -6; k <= 6; ++k) {
                for (int h = 1; h <= 13; ++h) {
                    if (h >= 6 || std::abs(k) == 5) {
                        put(sa + k, h, sb, h < 6 ? "light_gray_concrete" : std::abs(k) == 6 || h == 6 || h == 13 ? "black_concrete" : h < 9 ? "gray_concrete" : (k + h) % 7 == 0 ? "red_concrete" : h == 9 ? "white_concrete" : "light_blue_concrete");
                    }
                }
            }
            p_.mark(screen, Cover::built);
        }
        // A pond in the infield.
        const P2 pond = at_.at(A(60), 84);
        if (rng_.chance(0.7)) {
            const std::uint64_t shore = rng_.bits();
            dig_water(p_, {static_cast<int>(pond.u) - 14, static_cast<int>(pond.v) - 14, static_cast<int>(pond.u) + 14, static_cast<int>(pond.v) + 14}, 2, Mix(p_.id("clay")), [&](int u, int v) {
                const double d = std::hypot(u - pond.u, v - pond.v) / 9 + 0.7 * (noise2(shore, u / 6.0, v / 6.0) - 0.5);
                return d < 1 && p_.cover(u, v) == Cover::free && away_[static_cast<std::size_t>(v * p_.width() + u)] > 13;
            });
        }
    }

    Plot p_;
    Rng rng_;
    Along at_;
    World& w_;
    std::array<std::string_view, 2> house_{};
    std::vector<P2> line_;
    std::vector<double> bends_;
    std::vector<double> away_;
    std::vector<int> nearest_;
    std::vector<P2> doors_;
    int pit_end_ = 0, pit_back_ = 0, stand_back_ = 0, gate_u_ = 0;
};

// ---- Golf ----

class Golf {
public:
    Golf(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "golf course"), rng_(p_.seed()), at_(p_), w_(world), relief_(rng_.bits()), height_(static_cast<std::size_t>(p_.width() * p_.depth()), 0.0) {
        // The rough is dark, the fairway mown in two lighter shades, and the greens are the brightest of all.
        rough_ = w_.mix({{"moss_block", 5}, {"grass_block[snowy=false]", 1}, {"podzol[snowy=false]", 1}});
        fair_ = w_.mix({{"lime_terracotta", 1}});
        light_ = w_.mix({{"grass_block[snowy=false]", 1}});
        green_ = w_.mix({{"lime_wool", 1}});
        trap_ = w_.mix({{"sand", 1}});
        cart_ = {w_.mix({{"packed_mud", 3}, {"mud_bricks", 1}}), w_.mix({{"packed_mud", 1}}), ""};
    }

    void build() {
        plan();
        land();
        for (std::size_t i = 0; i < holes_.size(); ++i) {
            hole(holes_[i], static_cast<int>(i));
        }
        clubhouse();
        range();
        cart_paths();
        plant_rest(p_, 0.75, 0.42, 0.05);
        build_drive(p_, gate_u_, 3, asphalt(w_));
    }

private:
    struct Hole {
        std::vector<P2> line;  // from tee to green, in plot coordinates
        P2 tee, green;
        double wide;
        std::vector<P3> traps;  // u, radius, v
        std::optional<P3> pond;
    };

    void plan() {
        std::vector<Rect2> lanes;  // in a and b
        const int rows = 5, deep = (at_.S - 6) / rows, half = at_.L / 2;
        for (int i = 0; i < rows; ++i) {
            const int b0 = 3 + i * deep, b1 = b0 + deep - 1;
            if (at_.turned) {
                lanes.push_back({56, b0, (at_.L + 56) / 2 - 4, b1});
                lanes.push_back({(at_.L + 56) / 2 + 4, b0, at_.L - 6, b1});
            } else if (i == 0) {
                lanes.push_back({6, b0, half - 44, b1});
                lanes.push_back({half + 44, b0, at_.L - 7, b1});
            } else {
                lanes.push_back({6, b0, half - 4, b1});
                lanes.push_back({half + 4, b0, at_.L - 7, b1});
            }
        }
        // One lane becomes the practice range; the others are played to and fro.
        const std::size_t skip = at_.turned ? 4 : 1;
        for (std::size_t i = 0; i < lanes.size(); ++i) {
            const Rect2 r = lanes[i];
            if (i == skip) {
                range_ = r;
                continue;
            }
            Hole h;
            const bool forward = (i / 2 + i) % 2 == 0;
            const double mid = (r.v0 + r.v1) / 2.0, sway = rng_.range(2.0, 5.5) * (rng_.chance(0.5) ? 1 : -1), twist = rng_.range(-1, 1.5);
            const double shorter = rng_.range(0, 0.16) * r.width();
            std::vector<P2> through;
            for (const double t : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                const double along = lerp(r.u0 + 5, r.u1 - 8 - shorter, t), over = mid + sway * std::sin(t * 3.14159) * (t < 0.5 ? 1 : twist) * (t == 1.0 || t == 0.0 ? 0 : 1);
                through.push_back(forward ? at_.at(along, over) : at_.at(r.u0 + r.u1 - along, over));
            }
            h.line = curve(through);
            h.tee = through.front();
            h.green = through.back();
            h.wide = rng_.range(4.8, 6.8);
            const auto beside = [&](double t, double off) {
                const auto k = static_cast<std::size_t>(t * static_cast<double>(h.line.size() - 8));
                const P2 a = h.line[k], b = h.line[k + 6];
                const double length = std::hypot(b.u - a.u, b.v - a.v);
                return P2{a.u - (b.v - a.v) / length * off, a.v + (b.u - a.u) / length * off};
            };
            const double side = rng_.chance(0.5) ? 1 : -1;
            for (const auto& [t, off, size] : {std::tuple{0.9, 7.0 * side, 2.8}, {0.95, -6.8 * side, 2.2}, {rng_.range(0.4, 0.65), -6.5 * side, 2.6}}) {
                const P2 q = beside(t, off);
                h.traps.push_back({q.u, size + rng_.range(-0.4, 0.6), q.v});
            }
            if (rng_.chance(0.6)) {
                const P2 q = beside(rng_.range(0.3, 0.72), 6.5 * side);
                h.pond = P3{q.u, rng_.range(4.5, 6.5), q.v};
            }
            holes_.push_back(h);
        }
    }

    double& height(int u, int v) { return height_[static_cast<std::size_t>(v * p_.width() + u)]; }

    // Low swells between the lanes, levelled where something must lie flat.
    void land() {
        for (int v = 0; v < p_.depth(); ++v) {
            for (int u = 0; u < p_.width(); ++u) {
                const double edge = smoothstep(1, 12, std::min({u, p_.width() - 1 - u, v, p_.depth() - 1 - v}));
                height(u, v) = 11 * std::max(0.0, fbm2(relief_, u / 27.0, v / 27.0, 2) - 0.34) * edge;
            }
        }
        const auto level = [&](P2 at, double inner, double outer, double to) {
            for (int v = static_cast<int>(at.v - outer); v <= at.v + outer; ++v) {
                for (int u = static_cast<int>(at.u - outer); u <= at.u + outer; ++u) {
                    if (p_.inside(u, v)) {
                        height(u, v) = lerp(to, height(u, v), smoothstep(inner, outer, std::hypot(u - at.u, v - at.v)));
                    }
                }
            }
        };
        for (const Hole& h : holes_) {
            level(h.green, 6.5, 12, std::floor(height(static_cast<int>(h.green.u), static_cast<int>(h.green.v))) + 0.5);
            level(h.tee, 4, 8, std::floor(height(static_cast<int>(h.tee.u), static_cast<int>(h.tee.v))) + 1.4);
        }
        for (const Hole& h : holes_) {
            if (h.pond) {
                level({h.pond->u, h.pond->v}, h.pond->h + 2.5, h.pond->h + 8, 0.4);
            }
        }
        // The clubhouse and what surrounds it.
        club_ = at_.turned ? at_.rect(2, 2, 50, at_.S - 3) : at_.rect(at_.L / 2 - 40, 2, at_.L / 2 + 40, 26);
        for (int v = 0; v < p_.depth(); ++v) {
            for (int u = 0; u < p_.width(); ++u) {
                const int off = std::max({club_.u0 - u, u - club_.u1, club_.v0 - v, v - club_.v1, 0});
                height(u, v) *= smoothstep(0, 9, off);
                const Rect2 range = at_.rect(range_.u0, range_.v0, range_.u1, range_.v1);
                const int far = std::max({range.u0 - u, u - range.u1, range.v0 - v, v - range.v1, 0});
                height(u, v) *= smoothstep(0, 5, far);
                const Mix dirt(p_.id("dirt"));
                p_.set_top(u, v, static_cast<int>(height(u, v)), rough_, dirt);
            }
        }
    }

    void surface(int u, int v, const Mix& what) {
        if (p_.cover(u, v) == Cover::water || p_.cover(u, v) == Cover::built) {
            return;
        }
        p_.put(u, p_.top(u, v), v, what);
        p_.put(u, p_.top(u, v) - 1, v, "dirt");
    }

    void hole(const Hole& h, int number) {
        const std::uint64_t edge = relief_ + static_cast<std::uint64_t>(number) * 17;
        // Longer grass, then the fairway mown in stripes across the line of play.
        const auto swath = [&](double wide, bool mown) {
            for (std::size_t i = 0; i < h.line.size(); ++i) {
                const P2 q = h.line[i];
                const double t = static_cast<double>(i) / static_cast<double>(h.line.size());
                if (mown && (t < 0.1 || t > 0.97)) {
                    continue;
                }
                const double r = wide + 2.4 * (noise2(edge, static_cast<double>(i) / 24.0, 0) - 0.5);
                for (int v = static_cast<int>(q.v - r); v <= q.v + r + 1; ++v) {
                    for (int u = static_cast<int>(q.u - r); u <= q.u + r + 1; ++u) {
                        if (std::hypot(u - q.u, v - q.v) <= r && p_.inside(u, v)) {
                            surface(u, v, mown ? (i / 12 % 2 == 0 ? fair_ : light_) : light_);
                            p_.mark(u, v, Cover::path);
                        }
                    }
                }
            }
        };
        swath(h.wide + 3, false);
        swath(h.wide, true);
        if (h.pond) {
            const P3 q = *h.pond;
            const int r = static_cast<int>(q.h) + 3;
            for (int v = static_cast<int>(q.v) - r; v <= q.v + r; ++v) {
                for (int u = static_cast<int>(q.u) - r; u <= q.u + r; ++u) {
                    const double d = std::hypot(u - q.u, (v - q.v) * 1.15) / q.h + 0.6 * (noise2(edge ^ 5, u / 4.0, v / 4.0) - 0.5);
                    if (d < 1 && p_.inside(u, v) && p_.top(u, v) == 0) {
                        p_.put(u, 0, v, "water[level=0]");
                        p_.put(u, -1, v, d < 0.7 ? "water[level=0]" : "clay");
                        p_.put(u, -2, v, "clay");
                        p_.mark(u, v, Cover::water);
                        if (d > 0.7 && unit_at(edge, u, 1, v) < 0.12) {
                            p_.put(u, 1, v, "lily_pad");
                        }
                    }
                }
            }
        }
        // The green on its fringe.
        for (int v = static_cast<int>(h.green.v) - 7; v <= h.green.v + 7; ++v) {
            for (int u = static_cast<int>(h.green.u) - 7; u <= h.green.u + 7; ++u) {
                const double d = std::hypot((u - h.green.u) / 1.1, v - h.green.v) + 1.6 * (noise2(edge ^ 3, u / 4.0, v / 4.0) - 0.5);
                if (d < 5.8) {
                    surface(u, v, d < 4.6 ? green_ : fair_);
                    p_.mark(u, v, Cover::path);
                }
            }
        }
        for (const P3& t : h.traps) {
            for (int v = static_cast<int>(t.v) - 4; v <= t.v + 4; ++v) {
                for (int u = static_cast<int>(t.u) - 5; u <= t.u + 5; ++u) {
                    const double d = std::hypot((u - t.u) / 1.25, v - t.v) / t.h + 0.7 * (noise2(edge ^ 7, u / 2.5, v / 2.5) - 0.5);
                    if (d < 1 && p_.inside(u, v) && p_.cover(u, v) != Cover::water && std::hypot(u - h.green.u, v - h.green.v) > 5) {
                        const int top = p_.top(u, v);
                        if (d < 0.62 && top > 0) {
                            p_.set_top(u, v, top - 1, trap_, Mix(p_.id("sandstone")));
                        } else {
                            p_.put(u, top, v, trap_);
                            p_.put(u, top - 1, v, "sandstone");
                        }
                        p_.mark(u, v, Cover::path);
                    }
                }
            }
        }
        // The flag, a little off the middle.
        const int fu = static_cast<int>(std::lround(h.green.u + rng_.range(-2, 2))), fv = static_cast<int>(std::lround(h.green.v + rng_.range(-1.5, 1.5))), g = p_.top(fu, fv);
        static constexpr std::array kFlags{"red", "yellow", "white", "blue"};
        p_.put(fu, g, fv, "black_concrete");
        for (int k = 1; k <= 4; ++k) {
            p_.put(fu, g + k, fv, "birch_fence");
        }
        p_.put(fu, g + 5, fv, std::string(kFlags[static_cast<std::size_t>(number) % 4]).append("_wool"));
        p_.put(fu + 1, g + 5, fv, std::string(kFlags[static_cast<std::size_t>(number) % 4]).append("_wool_slab[type=top]"));
        // The tee, with its markers and a bench.
        const int tu = static_cast<int>(h.tee.u), tv = static_cast<int>(h.tee.v), top = p_.top(tu, tv);
        for (int b = -2; b <= 2; ++b) {
            for (int a = -2; a <= 2; ++a) {
                p_.set_top(tu + a, tv + b, top, fair_, Mix(p_.id("dirt")));
                p_.mark(tu + a, tv + b, Cover::path);
            }
        }
        const P2 aim = h.line[8];
        const bool over_u = std::abs(aim.v - h.tee.v) > std::abs(aim.u - h.tee.u);
        for (const int k : {-2, 2}) {
            p_.put(tu + (over_u ? k : 0), top + 1, tv + (over_u ? 0 : k), "red_carpet");
        }
        const int bu = tu + (over_u ? 4 : 0), bv = tv + (over_u ? 0 : 4);
        if (p_.inside(bu, bv) && p_.inside(bu + 1, bv + 1) && p_.cover(bu, bv) != Cover::water) {
            bench(p_, bu, bv, over_u ? Side::left : Side::front, "birch");
        }
        ends_.push_back({tu + (over_u ? -4.0 : 0.0), tv + (over_u ? 0.0 : -4.0)});
        ends_.push_back({h.green.u + (over_u ? -7.0 : 0.0), h.green.v + (over_u ? 0.0 : -7.0)});
    }

    // A long white house with a terrace, a car park in front, a practice green and carts beside it.
    void clubhouse() {
        const Rect2 c = club_;
        const Paving terrace{w_.mix({{"smooth_sandstone", 2}, {"cut_sandstone", 1}}), Mix(p_.id("polished_andesite")), ""};
        gate_u_ = c.mid_u();
        const int cu = c.mid_u();
        // In front of a wide site there is little depth, so house and cars lie side by side.
        const bool side_by_side = !at_.turned;
        const Rect2 cars = side_by_side ? Rect2{c.u0 + 2, 3, cu - 6, 15} : Rect2{cu - 34, 3, cu + 34, 15};
        const Rect2 house = side_by_side ? Rect2{cu + 6, 6, c.u1 - 6, 18} : Rect2{cu - 15, 24, cu + 15, 36};
        const Paving road = asphalt(w_);
        if (side_by_side) {
            pave(p_, {cu - 5, 0, cu + 3, 16}, road);
        } else {
            pave(p_, {cu - 4, 0, cu + 4, 2}, road);
        }
        car_park(p_, cars, 0.7, rng_);
        const Skin skin = make_skin(w_, p_.climate() == Climate::dry ? "sandstone" : rng_.chance(0.5) ? "white" : "brick");
        build_hall(p_, {.walls = house, .height = 6, .cap = Cap::hip, .openings = {{Side::front, house.width() / 2 - 1, 2}, {Side::back, house.width() / 2 - 1, 2}, {Side::left, house.depth() / 2, 1}}}, skin);
        // A gabled porch in the middle of the front.
        const int hu = house.mid_u();
        for (int k = -3; k <= 3; ++k) {
            for (int v = house.v0 - 4; v < house.v0; ++v) {
                p_.put(hu + k, 0, v, terrace.middle);
                p_.mark(hu + k, v, Cover::path);
                p_.put(hu + k, 5 + (3 - std::abs(k)), v, k == 0 ? skin.roof + "_slab[type=bottom]" : p_.stairs(skin.roof, k < 0 ? Side::right : Side::left));
                if (v == house.v0 - 4) {
                    for (int h = 5; h < 5 + 3 - std::abs(k); ++h) {
                        p_.put(hu + k, h, v, skin.wall);
                    }
                }
            }
            if (std::abs(k) == 3) {
                for (int h = 1; h <= 4; ++h) {
                    p_.put(hu + k, h, house.v0 - 4, "quartz_pillar[axis=y]");
                }
                p_.mark(hu + k, house.v0 - 4, Cover::built);
            }
        }
        // A small clock tower on the ridge.
        const int cv = house.mid_v(), low = 6 + house.depth() / 2;
        for (int b = -2; b <= 2; ++b) {
            for (int a = -2; a <= 2; ++a) {
                const int ring = std::max(std::abs(a), std::abs(b));
                for (int h = low - 1; h <= low + 7; ++h) {
                    const int k = h - low;
                    if (ring == 2) {
                        if (k == 4) {
                            const Side in = std::abs(a) == 2 ? (a > 0 ? Side::left : Side::right) : (b > 0 ? Side::front : Side::back);
                            p_.put(hu + a, h, cv + b, p_.stairs(skin.roof, in));
                        }
                    } else if (k < 4) {
                        p_.put(hu + a, h, cv + b, k == 2 && (a == 0) != (b == 0) ? Mix(p_.id("glowstone")) : k == 3 && ring == 1 && (a == 0 || b == 0) ? Mix(p_.id(skin.glass)) : k < 3 || std::abs(a) + std::abs(b) == 2 ? skin.wall : Mix(air));
                    } else if (k == 4 || (k == 5 && ring <= 1)) {
                        p_.put(hu + a, h, cv + b, skin.roof_fill);
                    } else if (k == 6 && ring == 0) {
                        p_.put(hu, h, cv, skin.roof_fill);
                    } else if (k == 7 && ring == 0) {
                        p_.put(hu, h, cv, "waxed_lightning_rod[facing=up,powered=false]");
                    }
                }
            }
        }
        // Inside: a bar, tables, trophies.
        for (int u = house.u0 + 3; u <= house.u0 + 9; ++u) {
            p_.put(u, 1, house.v1 - 3, "dark_oak_planks");
            p_.put(u, 1, house.v1 - 1, u % 2 == 0 ? "bookshelf" : p_.facing("barrel", Side::front, "open=false"));
            p_.put(u, 2, house.v1 - 1, u % 3 == 0 ? "gold_block" : "potted_fern");
        }
        for (int u = house.u1 - 9; u < house.u1 - 1; u += 4) {
            for (const int v : {house.v0 + 3, house.v1 - 4}) {
                picnic_table(p_, u, v, false, "dark_oak");
            }
        }
        const Rect2 back{house.u0, house.v1 + 2, house.u1, house.v1 + 6};
        pave(p_, back, terrace);
        for (int u = back.u0 + 3; u < back.u1 - 1; u += 6) {
            if (std::abs(u - hu) > 1) {
                parasol(p_, u, back.v0 + 2, u % 4 < 2 ? "green" : "white");
            }
        }
        for (int v = house.v1 + 1; v <= back.v0; ++v) {
            for (int k = -1; k <= 1; ++k) {
                p_.put(hu + k, 0, v, terrace.middle);
            }
        }
        start_ = {hu + 0.0, back.v1 + 1.0};
        pave_way(p_, start_, {hu + 0.0, back.v1 - 1.0}, 1.6, terrace);
        pave_way(p_, {hu + 0.0, house.v0 - 5.0}, {side_by_side ? cu + 2.0 : cu + 0.0, side_by_side ? house.v0 - 3.0 : 17.0}, 2, terrace);
        if (!side_by_side) {
            pave_way(p_, {cu + 0.0, 17}, {cu + 0.0, 14}, 2, terrace);
        }
        // Carts in a row.
        const int gu = side_by_side ? cu - 30 : house.u1 + 7, gv = side_by_side ? 20 : house.v0 + 4;
        for (int i = 0; i < 5; ++i) {
            const int u = gu + i * 3;
            for (int k = 0; k <= 1; ++k) {
                for (int d = 0; d <= 2; ++d) {
                    p_.put(u + k, 0, gv + d, "smooth_stone");
                    p_.put(u + k, 1, gv + d, d == 1 ? p_.stairs("smooth_quartz", Side::back) : std::string("smooth_quartz_slab[type=bottom]"));
                    p_.mark(u + k, gv + d, Cover::built);
                }
                p_.put(u + k, 2, gv + 2, "birch_fence");
                p_.put(u + k, 3, gv + 2, "white_wool_slab[type=bottom]");
                p_.put(u + k, 3, gv + 1, "white_wool_slab[type=bottom]");
            }
        }
        // The practice green, with three small flags.
        const P2 putt = side_by_side ? P2{cu - 12.0, 21} : P2{house.u0 - 12.0, 32};
        for (int v = static_cast<int>(putt.v) - 5; v <= putt.v + 5; ++v) {
            for (int u = static_cast<int>(putt.u) - 8; u <= putt.u + 8; ++u) {
                const double d = std::hypot((u - putt.u) / 1.6, v - putt.v);
                if (d < 4.6 && p_.cover(u, v) == Cover::free) {
                    surface(u, v, d < 3.7 ? green_ : fair_);
                    p_.mark(u, v, Cover::path);
                }
            }
        }
        for (const int k : {-4, 0, 4}) {
            p_.put(static_cast<int>(putt.u) + k, 1, static_cast<int>(putt.v) + k / 4, "birch_fence");
            p_.put(static_cast<int>(putt.u) + k, 2, static_cast<int>(putt.v) + k / 4, "red_wool_slab[type=bottom]");
        }
        for (int i = 0; i < 10; ++i) {
            if (const auto bed = free_spot(p_, 4, 2, {house.u0 - 3.0 + i * house.width() / 8.0, house.v0 - 3.0}, 0, 9)) {
                flower_bed(p_, *bed, rng_);
            }
        }
    }

    // Covered bays from which balls are hit at coloured marks.
    void range() {
        const Rect2 r = at_.rect(range_.u0, range_.v0, range_.u1, range_.v1);
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                const int along = at_.turned ? v - r.v0 : u - r.u0;
                surface(u, v, along / 10 % 2 == 0 ? fair_ : light_);
                p_.mark(u, v, Cover::path);
            }
        }
        const int length = range_.width();
        static constexpr std::array kMarks{"red", "yellow", "white", "blue"};
        for (int i = 1; i * 20 < length - 8; ++i) {
            const int a = range_.u0 + i * 20, b = range_.mid_v() + (i % 2 == 0 ? -4 : 4);
            for (int d = -2; d <= 2; ++d) {
                for (int k = -2; k <= 2; ++k) {
                    if (std::hypot(d, k) < 2.4) {
                        p_.put(at_.u(a + k, b + d), 0, at_.v(a + k, b + d), std::string(kMarks[static_cast<std::size_t>(i) % 4]).append(std::hypot(d, k) < 1.2 ? "_concrete" : "_wool"));
                    }
                }
            }
            p_.put(at_.u(a, b), 1, at_.v(a, b), "birch_fence");
            p_.put(at_.u(a, b), 2, at_.v(a, b), std::string(kMarks[static_cast<std::size_t>(i) % 4]).append("_wool"));
        }
        for (int b = range_.v0 + 1; b <= range_.v1 - 1; ++b) {
            for (int a = range_.u0; a <= range_.u0 + 4; ++a) {
                const int u = at_.u(a, b), v = at_.v(a, b);
                const bool wall = (b - range_.v0 - 1) % 4 == 0;
                p_.put(u, 0, v, a < range_.u0 + 2 ? "spruce_planks" : "green_concrete");
                p_.put(u, 4, v, a == range_.u0 + 4 ? "spruce_slab[type=bottom]" : "spruce_planks");
                if (wall && a >= range_.u0 + 2) {
                    p_.put(u, 1, v, "spruce_fence");
                }
                if (wall && (a == range_.u0 + 4 || a == range_.u0)) {
                    p_.put(u, 1, v, "spruce_fence");
                    p_.put(u, 2, v, "spruce_fence");
                    p_.put(u, 3, v, "spruce_fence");
                }
            }
        }
        ends_.push_back(at_.at(range_.u0 - 1.0, range_.mid_v()));
    }

    void cart_paths() {
        for (const P2& end : ends_) {
            const P2 to{std::clamp(end.u, 2.0, p_.width() - 3.0), std::clamp(end.v, 2.0, p_.depth() - 3.0)};
            pave_way(p_, to, start_, 1.1, cart_);
        }
    }

    Plot p_;
    Rng rng_;
    Along at_;
    World& w_;
    std::uint64_t relief_;
    std::vector<double> height_;
    Mix rough_, fair_, light_, green_, trap_;
    Paving cart_;
    std::vector<Hole> holes_;
    Rect2 range_{}, club_{};
    std::vector<P2> ends_;
    P2 start_{};
    int gate_u_ = 0;
};

}  // namespace

void build_race_track(World& world, const Atlas& atlas, const Site& site) { RaceTrack(world, atlas, site).build(); }
void build_golf_course(World& world, const Atlas& atlas, const Site& site) { Golf(world, atlas, site).build(); }
