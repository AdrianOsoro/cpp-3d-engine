// Tents, campers and playgrounds, and the camp sites made of them. A camp's theme, lane and pitches come from its seed.
#include <algorithm>
#include <array>
#include <cmath>

#include "country/leisure.hpp"
#include "country/leisure_kit.hpp"

namespace leisure {

std::pair<int, int> size_of(Tent kind) {
    switch (kind) {
        case Tent::ridge: return {3, 4};
        case Tent::big_ridge: return {7, 7};
        case Tent::dome: return {7, 7};
        case Tent::bell: return {9, 9};
        case Tent::yurt: return {9, 9};
        case Tent::tarp: return {5, 4};
    }
    return {3, 3};
}

void tent(Plot& p, const Rect2& room, Side faces, Tent kind, std::string_view colour, std::string_view second, Rng& rng) {
    const bool along_v = dv(faces) != 0;
    const int across_front = along_v ? room.width() : room.depth(), deep = along_v ? room.depth() : room.width(), half = across_front / 2;
    const int g = p.top(room.mid_u(), room.mid_v());
    // k runs across the front from -half to half, i from the front inwards.
    const auto at = [&](int k, int i) {
        const int u = along_v ? room.mid_u() + k : faces == Side::left ? room.u0 + i : room.u1 - i;
        const int v = along_v ? (faces == Side::front ? room.v0 + i : room.v1 - i) : room.mid_v() + k;
        return std::pair{u, v};
    };
    const auto put = [&](int k, int i, int h, const auto& what) {
        const auto [u, v] = at(k, i);
        p.put(u, g + h, v, what);
    };
    const Side low = along_v ? Side::right : Side::back, high = across(low);  // up towards the ridge, from each side
    const std::string a(colour), b(second), wool = a + "_wool", accent = b + "_wool";
    const Mix ground = p.world().mix({{"coarse_dirt", 2}, {"podzol[snowy=false]", 1}});
    p.mark(room, Cover::built);
    const auto sleep = [&](int k, int i) {  // a mat with a pillow
        const auto [u, v] = at(k, i);
        p.bed(u, g + 1, v, across(faces), rng.of(std::array{"red", "blue", "green", "orange", "gray"}));
    };
    switch (kind) {
        case Tent::ridge:
            for (int i = 0; i < deep; ++i) {
                put(-1, i, 1, p.stairs(i % 3 == 1 ? accent : wool, low));
                put(1, i, 1, p.stairs(i % 3 == 1 ? accent : wool, high));
                put(0, i, 2, wool + "_slab[type=bottom]");
                put(0, i, 0, ground);
            }
            put(0, deep - 1, 1, wool);
            sleep(0, 1);
            break;
        case Tent::big_ridge: {
            for (int i = 0; i < deep; ++i) {
                const std::string& cloth = i % 3 == 0 ? accent : wool;
                for (int k = -half; k <= half; ++k) {
                    const int t = half - std::abs(k), h = 1 + t;
                    put(k, i, h, k == 0 ? cloth + "_slab[type=bottom]" : p.stairs(cloth, k < 0 ? low : high));
                    if (i == deep - 1 || (i == 1 && std::abs(k) > 1)) {
                        for (int y = 1; y < h; ++y) {
                            put(k, i, y, wool);
                        }
                    }
                    put(k, i, 0, i > 0 && std::abs(k) < half ? Mix(p.id("birch_planks")) : ground);
                }
            }
            for (int y = 1; y <= half; ++y) {
                put(0, deep - 2, y, "birch_fence");
            }
            sleep(-1, 3);
            sleep(1, 3);
            put(-2, 2, 1, "barrel[facing=up,open=false]");
            put(0, 3, half, "lantern[hanging=true]");
            break;
        }
        case Tent::dome:
            for (int i = 0; i < deep; ++i) {
                for (int k = -half; k <= half; ++k) {
                    const double r = std::hypot(k, i - half);
                    for (int h = 1; h <= 3; ++h) {
                        const double d = std::hypot(r, (h - 0.6) * 1.2);
                        if (d < 3.45 && d > 2.35) {
                            const bool stripe = std::abs(k) == std::abs(i - half) || k == 0;
                            if (!(i < half && k == 0 && h < 3)) {
                                put(k, i, h, stripe ? accent : wool);
                            }
                        }
                    }
                    if (r < 2.5) {
                        put(k, i, 0, ground);
                    }
                }
            }
            sleep(-1, 3);
            sleep(1, 3);
            break;
        case Tent::bell:
            for (int i = 0; i < deep; ++i) {
                for (int k = -half; k <= half; ++k) {
                    const double r = std::hypot(k, i - half);
                    const bool door = i < half && std::abs(k) < 1;
                    if (r < 3.6) {
                        put(k, i, 0, "birch_planks");
                        for (int h = 1; h <= 6; ++h) {
                            const double edge = h == 1 ? 3.6 : 3.6 - (h - 1.4) * 0.78;
                            if (r < edge && r > edge - 1.15 && !(door && h < 3)) {
                                put(k, i, h, h == 1 || (std::abs(k) + std::abs(i - half)) % 4 == 0 ? wool : h == 2 ? accent : wool);
                            }
                        }
                    }
                }
            }
            for (int h = 1; h <= 5; ++h) {
                put(0, half, h, "birch_fence");
            }
            put(0, half, 6, wool);
            put(0, half, 7, accent + "_slab[type=bottom]");
            for (const auto& [k, i] : {std::pair{-4, half}, {4, half}, {0, 2 * half}}) {
                put(k, i, 1, "birch_fence");
            }
            sleep(-2, half);
            sleep(2, half);
            put(-1, half + 2, 1, "lantern[hanging=false]");
            break;
        case Tent::yurt:
            for (int i = 0; i < deep; ++i) {
                for (int k = -half; k <= half; ++k) {
                    const double r = std::hypot(k, i - half);
                    if (r > 4.4) {
                        continue;
                    }
                    put(k, i, 0, "spruce_planks");
                    for (int h = 1; h <= 3; ++h) {
                        if (r > 3.4) {
                            put(k, i, h, h == 3 ? accent : h == 1 ? std::string("stripped_spruce_wood[axis=y]") : wool);
                        }
                    }
                    const int h = 4 + (r < 3.3) + (r < 1.5);
                    put(k, i, h, r > 1 ? wool + "_slab[type=bottom]" : std::string("glass"));
                    if (r <= 3.4 && h > 4 && r >= 1.5) {
                        put(k, i, 4, r > 2.4 ? Mix(p.id(wool)) : Mix(air));
                    }
                    if (r < 2.4 && r >= 1.5) {
                        put(k, i, 4, air);
                    }
                    if (r < 2.4 && r > 0.9) {
                        put(k, i, 5, wool);
                        put(k, i, 6, r < 1.5 ? wool + "_slab[type=bottom]" : std::string("air"));
                    }
                }
            }
            for (int h = 1; h <= 2; ++h) {
                put(0, 0, h, air);
            }
            {
                const auto [u, v] = at(0, 0);
                p.door(u, g + 1, v, across(faces), "spruce");
            }
            put(0, half, 5, "air");
            put(0, half, 6, "glass");
            p.bed(at(-2, half).first, g + 1, at(-2, half).second, across(faces), "brown");
            p.bed(at(2, half).first, g + 1, at(2, half).second, across(faces), "brown");
            put(0, half, 0, "smooth_stone");
            put(0, half, 1, p.facing("furnace", faces, "lit=false"));
            put(0, half + 2, 1, "bookshelf");
            put(1, half + 2, 1, "lantern[hanging=false]");
            break;
        case Tent::tarp:
            for (int k = -half; k <= half; ++k) {
                for (int i = 0; i < deep; ++i) {
                    put(k, i, i < 2 ? 3 : 2, wool + (i == 0 || i == 2 ? "_slab[type=bottom]" : i == 1 ? "_slab[type=bottom]" : "_slab[type=bottom]"));
                    put(k, i, 0, ground);
                }
                put(k, deep - 1, 1, wool);
                put(k, 2, 2, wool);
            }
            for (const int k : {-half, half}) {
                put(k, 0, 1, "spruce_fence");
                put(k, 0, 2, "spruce_fence");
            }
            sleep(-1, 1);
            sleep(1, 1);
            break;
    }
}

void camper(Plot& p, const Rect2& room, Side faces, bool motor, std::string_view colour, Rng& rng) {
    const bool along_u = dv(faces) != 0;
    const int length = along_u ? room.width() : room.depth(), g = p.top(room.mid_u(), room.mid_v());
    // i along the vehicle, k from its back wall (0..2) out under the awning (3..5).
    const auto at = [&](int i, int k) {
        const int u = along_u ? room.u0 + i : faces == Side::left ? room.u1 - k : room.u0 + k;
        const int v = along_u ? (faces == Side::front ? room.v1 - k : room.v0 + k) : room.v0 + i;
        return std::pair{u, v};
    };
    const auto put = [&](int i, int k, int h, const auto& what) {
        const auto [u, v] = at(i, k);
        p.put(u, g + h, v, what);
    };
    p.mark(room, Cover::built);
    const std::string stripe = std::string(colour) + "_concrete", glass = "gray_stained_glass";
    const Side low_end = along_u ? Side::left : Side::front;
    for (int i = 0; i < length; ++i) {
        const bool cab = motor && i < 2, end = i == 0 || i == length - 1;
        for (int k = 0; k <= 2; ++k) {
            const bool shell = end || k == 0 || k == 2;
            const bool wheel = k != 1 && (motor ? i == 1 || i == length - 2 : i == length / 2);
            put(i, k, 1, wheel ? "black_concrete" : i == 0 && motor ? "light_gray_concrete" : stripe);
            if (cab) {
                put(i, k, 2, i == 0 ? p.stairs("white_concrete", across(low_end)) : glass);
                put(i, k, 3, i == 0 ? std::string("air") : std::string("white_concrete"));
            } else {
                const bool window = shell && i % 3 != (motor ? 1 : 0) && !(end && k != 1);
                put(i, k, 2, shell ? (window ? std::string(glass) : std::string("white_concrete")) : std::string("air"));
                put(i, k, 3, "white_concrete");
            }
            if (!cab || i == 1) {
                put(i, k, 4, end ? "air" : k == 1 && i % 3 == 1 ? "gray_concrete_slab[type=bottom]" : "white_concrete_slab[type=bottom]");
            }
        }
    }
    if (!motor) {  // the shaft it is towed by
        put(length / 2 + 1, 2, 2, "birch_trapdoor[facing=north,half=bottom,open=false,powered=false,waterlogged=false]");
        put(length / 2 + 1, 2, 2, "white_concrete");
    }
    // An awning, a mat, and chairs under it.
    const std::string cloth(rng.of(std::array{"green", "blue", "orange", "red", "yellow"}));
    const int from = motor ? 3 : 1, to = length - 2;
    for (int i = from; i <= to; ++i) {
        for (int k = 3; k <= 4; ++k) {
            put(i, k, 3, (i % 2 == 0 ? cloth : std::string("white")) + "_wool_slab[type=" + (k == 3 ? "top]" : "bottom]"));
            put(i, k, 0, "coarse_dirt");
        }
    }
    for (const int i : {from, to}) {
        for (int h = 1; h <= 2; ++h) {
            put(i, 4, h, "birch_fence");
        }
    }
    put(from + 1, 3, 1, "birch_slab[type=top]");
    put(from + 2, 3, 1, p.stairs("birch", along_u ? Side::right : Side::back));
    put(from + 1, 3, 2, "potted_red_tulip");
}

void canoe(Plot& p, int u, int h, int v, bool along_u, std::string_view colour) {
    const std::string hull = std::string(colour) + "_concrete";
    for (int i = -2; i <= 2; ++i) {
        const Side end = along_u ? (i < 0 ? Side::left : Side::right) : (i < 0 ? Side::front : Side::back);
        p.put(u + (along_u ? i : 0), h, v + (along_u ? 0 : i), std::abs(i) == 2 ? p.stairs(hull, end) : hull + "_slab[type=bottom]");
    }
}

void playground(Plot& p, const Rect2& a, Rng& rng) {
    const int g = p.top(a.mid_u(), a.mid_v());
    const Mix chips = p.world().mix({{"packed_mud", 2}, {"coarse_dirt", 1}, {"stripped_oak_wood[axis=y]", 1}});
    p.fill(a.u0, g, a.v0, a.u1, g, a.v1, chips);
    p.mark(a, Cover::built);
    static constexpr std::array kBright{"red", "blue", "yellow", "lime", "orange", "cyan", "magenta"};
    const std::string one(rng.of(kBright)), two(rng.of(kBright));
    // Swings: a frame with seats on chains.
    const int su = a.u0 + 1, sv = a.v0 + 2;
    for (int i = 0; i <= 6; ++i) {
        p.put(su + i, g + 4, sv, p.axis("stripped_oak_log", true));
        if (i % 3 == 0) {
            for (int h = 1; h <= 3; ++h) {
                p.put(su + i, g + h, sv, "oak_fence");
            }
        } else if (i % 3 == 1) {
            p.put(su + i, g + 3, sv, "iron_chain[axis=y]");
            p.put(su + i, g + 2, sv, "iron_chain[axis=y]");
            p.put(su + i, g + 1, sv, one + "_concrete_slab[type=top]");
        }
    }
    // A tower with a ladder, and a slide down from it.
    const int tu = a.u1 - 2, tv = a.v1 - 1;
    for (int k = -1; k <= 1; ++k) {
        for (int i = 0; i <= 2; ++i) {
            const bool corner = k != 0 && i != 1;
            p.put(tu + k, g + 3, tv - i, "oak_planks");
            for (int h = 1; h <= 6; ++h) {
                if (corner) {
                    p.put(tu + k, g + h, tv - i, "stripped_oak_log[axis=y]");
                }
            }
            p.put(tu + k, g + 7, tv - i, k == 0 ? two + "_concrete" : p.stairs(two + "_concrete", k < 0 ? Side::right : Side::left));
        }
    }
    for (int h = 1; h <= 3; ++h) {
        p.put(tu, g + h, tv - 1, "oak_planks");
        p.put(tu, g + h, tv, p.facing("ladder", Side::back, "waterlogged=false"));
    }
    p.put(tu + 1, g + 4, tv - 1, "oak_fence");
    p.put(tu, g + 4, tv - 2, "oak_fence");
    for (int i = 0; i < 3 && tu - 2 - i > a.u0; ++i) {
        p.put(tu - 2 - i, g + 3 - i, tv - 1, p.stairs("smooth_quartz", Side::right));
        for (int h = 1; h < 3 - i; ++h) {
            p.put(tu - 2 - i, g + h, tv - 1, one + "_concrete");
        }
    }
    // A sandpit and a seesaw.
    if (a.width() >= 11 && a.depth() >= 9) {
        for (int v = a.v1 - 3; v <= a.v1 - 1; ++v) {
            for (int u = a.u0 + 1; u <= a.u0 + 4; ++u) {
                p.put(u, g, v, "sand");
            }
        }
        p.put(a.u0 + 2, g + 1, a.v1 - 2, two + "_carpet");
        const int wu = a.u1 - 2, wv = a.v0 + 2;
        p.put(wu, g + 1, wv, "oak_fence");
        for (int i = -2; i <= 2; ++i) {
            p.put(wu, g + (i < 0 ? 1 : 2), wv + i, i == 0 ? one + "_concrete_slab[type=bottom]" : one + (i < 0 ? "_concrete_slab[type=top]" : "_concrete_slab[type=bottom]"));
        }
        p.put(wu, g + 1, wv + 2, "oak_fence");
        p.put(wu, g + 1, wv + 1, "oak_fence");
    }
}

std::optional<Rect2> free_spot(const Plot& p, int across_u, int across_v, P2 wish, int margin, double most) {
    std::optional<Rect2> best;
    double least = most;
    for (int v = 1 + margin; v + across_v + margin < p.depth(); ++v) {
        for (int u = 1 + margin; u + across_u + margin < p.width(); ++u) {
            const double away = std::hypot(u + across_u / 2.0 - wish.u, v + across_v / 2.0 - wish.v);
            if (away < least && p.all_free({u - margin, v - margin, u + across_u - 1 + margin, v + across_v - 1 + margin})) {
                least = away;
                best = Rect2{u, v, u + across_u - 1, v + across_v - 1};
            }
        }
    }
    return best;
}

}  // namespace leisure

namespace {

using namespace leisure;

enum class Theme { family, scouts, comfort, caravans, lake, forest };

class Camp {
public:
    Camp(World& world, const Atlas& atlas, const Site& site)
        : p_(world, atlas, site, "camp site"), rng_(p_.seed()), W_(p_.width()), D_(p_.depth()), theme_(static_cast<Theme>(rng_.pick(0, 5))) {
        static constexpr std::array<std::array<std::string_view, 4>, 6> kColours{{{"orange", "white", "blue", "yellow"},
                                                                                   {"green", "yellow", "brown", "white"},
                                                                                   {"white", "light_gray", "light_blue", "pink"},
                                                                                   {"red", "white", "cyan", "orange"},
                                                                                   {"blue", "white", "lime", "yellow"},
                                                                                   {"green", "lime", "gray", "orange"}}};
        colours_ = kColours[static_cast<std::size_t>(rng_.pick(0, 5))];
        lane_ = rng_.chance(0.5) ? gravel_path(world) : Paving{world.mix({{"dirt_path", 4}, {"coarse_dirt", 1}}), world.mix({{"coarse_dirt", 1}}), ""};
        trees_ = theme_ == Theme::forest ? 0.95 : rng_.range(0.45, 0.75);
    }

    void build() {
        gate_u_ = W_ / 2 + rng_.pick(-12, 12);
        middle();
        lanes();
        gate();
        wash_house();
        if (theme_ != Theme::forest && theme_ != Theme::scouts) {
            const auto spot = free_spot(p_, 13, 10, {rng_.range(12, W_ - 12), D_ - 12.0}, 1, 60);
            if (spot) {
                playground(p_, *spot, rng_);
                link({spot->mid_u() + 0.0, spot->v0 - 1.0});
            }
        }
        pitches();
        extras();
        border();
        plant_rest(p_, trees_, 0.26, theme_ == Theme::comfort ? 0.12 : 0.05);
        build_drive(p_, gate_u_, 2.3, lane_);
    }

private:
    // What the camp gathers round.
    void middle() {
        centre_ = {W_ / 2.0 + rng_.range(-3, 3), D_ / 2.0 + rng_.range(-1, 4)};
        const int cu = static_cast<int>(centre_.u), cv = static_cast<int>(centre_.v);
        if (theme_ == Theme::lake) {
            const std::uint64_t shore = rng_.bits();
            const double ru = rng_.range(11, 15), rv = rng_.range(8, 11);
            const auto wet = [&](int u, int v) {
                return std::hypot((u - centre_.u) / ru, (v - centre_.v) / rv) + 0.5 * (noise2(shore, u / 6.0, v / 6.0) - 0.5) < 1;
            };
            const Rect2 around{cu - 19, cv - 15, cu + 19, cv + 15};
            const Mix beach = p_.world().mix({{"sand", 4}, {"gravel", 1}});
            for (int v = around.v0; v <= around.v1; ++v) {
                for (int u = around.u0; u <= around.u1; ++u) {
                    if (!wet(u, v) && (wet(u + 1, v) || wet(u - 1, v) || wet(u, v + 1) || wet(u, v - 1) || wet(u + 1, v + 1) || wet(u - 1, v - 1))) {
                        p_.put(u, 0, v, beach);
                        p_.mark(u, v, Cover::path);
                    }
                }
            }
            dig_water(p_, around, 1, p_.world().mix({{"clay", 1}, {"mud", 1}, {"stone", 1}}), wet);
            // Deeper in the middle, with lilies near the shore.
            dig_water(p_, {cu - 6, cv - 4, cu + 6, cv + 4}, 3, Mix(p_.id("clay")), [&](int u, int v) { return std::hypot((u - centre_.u) / 6, (v - centre_.v) / 4) < 1; });
            for (int i = 0; i < 12; ++i) {
                const int u = cu + rng_.pick(-12, 12), v = cv + rng_.pick(-8, 8);
                if (p_.cover(u, v) == Cover::water) {
                    p_.put_if_air(u, 1, v, "lily_pad");
                }
            }
            // A jetty from the front shore, and boats tied to it.
            int from = cv;
            while (p_.cover(cu, from) == Cover::water) {
                --from;
            }
            for (int v = from; v <= cv + 1; ++v) {
                for (int k = 0; k <= 1; ++k) {
                    p_.put(cu + k, 1, v, "spruce_slab[type=bottom]");
                    if ((v - from) % 3 == 0 && p_.cover(cu + k, v) == Cover::water) {
                        for (int h = -1; h <= 0; ++h) {
                            p_.put(cu + k, h, v, "spruce_log[axis=y]");
                        }
                    }
                }
            }
            p_.put(cu, 2, cv + 1, "spruce_fence");
            p_.put(cu, 3, cv + 1, "lantern[hanging=false]");
            canoe(p_, cu - 2, 1, cv - 1, false, "red");
            canoe(p_, cu + 4, 1, cv - 2, false, "yellow");
            jetty_ = {cu + 0.5, from - 1.0};
            around_ = {ru + 5, rv + 5};
        } else if (theme_ == Theme::scouts) {
            // A parade ground: a flag, a log tower and a big fire.
            pave_disc(p_, centre_.u, centre_.v, 9, {p_.world().mix({{"coarse_dirt", 2}, {"dirt_path", 2}, {"podzol[snowy=false]", 1}}), p_.world().mix({{"coarse_dirt", 1}}), ""});
            campfire_ring(p_, cu, cv, rng_);
            flag(p_, cu, cv + 7, 9, colours_[0], colours_[1]);
            around_ = {13, 13};
        } else {
            const double r = theme_ == Theme::forest ? 5.5 : 6.5;
            pave_disc(p_, centre_.u, centre_.v, r, lane_);
            campfire_ring(p_, cu, cv, rng_);
            around_ = {r + 5 + rng_.range(0, 3), r + 5 + rng_.range(0, 2)};
        }
    }

    void lanes() {
        const double front = centre_.v - around_.v;
        std::vector<P2> loop;
        const int points = 10;
        // A full ring, a bow to one side, or a bow that ends in a spur: always a ring round a lake or a parade ground.
        const bool ring = theme_ == Theme::lake || theme_ == Theme::scouts || (theme_ != Theme::forest && rng_.chance(0.4));
        const double open = ring ? 6.2832 : rng_.range(2.8, 4.4) * (rng_.chance(0.5) ? 1 : -1);
        for (int i = 0; i < points; ++i) {
            const double angle = -1.5708 + open * i / points;
            loop.push_back({centre_.u + std::cos(angle) * around_.u * rng_.range(0.94, 1.1), centre_.v + std::sin(angle) * around_.v * rng_.range(0.94, 1.1)});
        }
        ring_ = curve(loop, ring);
        pave_along(p_, ring_, 1.9, lane_);
        const std::vector<P2> way = curve(std::vector<P2>{{gate_u_ + 0.0, 0}, {gate_u_ + 0.0, 4}, {lerp(gate_u_, centre_.u, 0.5), (4 + front) / 2 + 1}, {centre_.u, front}});
        pave_along(p_, way, 2.3, lane_);
        ring_.insert(ring_.end(), way.begin(), way.end());
        const std::vector<P2> inner = curve(std::vector<P2>{{centre_.u, front}, {theme_ == Theme::lake ? jetty_.u : centre_.u, theme_ == Theme::lake ? jetty_.v : centre_.v - 4}});
        pave_along(p_, inner, 1.5, lane_);
        // Branches towards the corners.
        for (const auto& [u, v] : {std::pair{8.0, 9.0}, {W_ - 9.0, 9.0}, {8.0, D_ - 9.0}, {W_ - 9.0, D_ - 9.0}}) {
            if (rng_.chance(0.75)) {
                const P2 from = nearest({u, v});
                const std::vector<P2> branch = curve(std::vector<P2>{from, {(from.u + u) / 2 + rng_.range(-3, 3), (from.v + v) / 2}, {lerp(from.u, u, 0.8), lerp(from.v, v, 0.8)}});
                pave_along(p_, branch, 1.5, lane_);
                branches_.insert(branches_.end(), branch.begin(), branch.end());
            }
        }
        ring_.insert(ring_.end(), branches_.begin(), branches_.end());
    }

    P2 nearest(P2 to) const {
        P2 best = ring_.front();
        for (const P2& each : ring_) {
            if (std::hypot(each.u - to.u, each.v - to.v) < std::hypot(best.u - to.u, best.v - to.v)) {
                best = each;
            }
        }
        return best;
    }
    // A trodden path from somebody's door to the lane.
    void link(P2 from) {
        const P2 to = nearest(from);
        const Mix worn = p_.world().mix({{"dirt_path", 3}, {"coarse_dirt", 1}});
        const int steps = static_cast<int>(2 * std::hypot(to.u - from.u, to.v - from.v)) + 1;
        for (int i = 0; i <= steps; ++i) {
            const int u = static_cast<int>(std::lround(lerp(from.u, to.u, static_cast<double>(i) / steps))), v = static_cast<int>(std::lround(lerp(from.v, to.v, static_cast<double>(i) / steps)));
            if (p_.cover(u, v) == Cover::free) {
                p_.put(u, p_.top(u, v), v, worn);
                p_.mark(u, v, Cover::path);
            }
        }
    }
    Side towards_lane(const Rect2& r) const {
        const P2 at{(r.u0 + r.u1) / 2.0, (r.v0 + r.v1) / 2.0}, to = nearest(at);
        const double a = to.u - at.u, b = to.v - at.v;
        return std::abs(a) > std::abs(b) ? (a > 0 ? Side::right : Side::left) : (b > 0 ? Side::back : Side::front);
    }

    void gate() {
        // An arch of logs, and a hut where people check in.
        for (const int side : {-1, 1}) {
            for (int h = 1; h <= 5; ++h) {
                p_.put(gate_u_ + 3 * side, h, 2, "stripped_spruce_log[axis=y]");
            }
            p_.mark(gate_u_ + 3 * side, 2, Cover::built);
            p_.put(gate_u_ + 3 * side, 4, 1, p_.facing("wall_torch", Side::front));
        }
        for (int k = -4; k <= 4; ++k) {
            p_.put(gate_u_ + k, 6, 2, p_.axis("spruce_log", true));
            if (std::abs(k) < 3) {
                p_.put(gate_u_ + k, 5, 2, std::string(colours_[static_cast<std::size_t>(std::abs(k) % 2)]) + "_wool_slab[type=top]");
            }
        }
        const int side = gate_u_ > W_ / 2 ? -1 : 1;
        const auto spot = free_spot(p_, 8, 7, {gate_u_ + side * 9.0, 7}, 1, 14);
        if (spot) {
            Hall hut{.walls = *spot, .height = 4, .openings = {{side > 0 ? Side::left : Side::right, 3}}, .bay = 4};
            build_hall(p_, hut, make_skin(p_.world(), theme_ == Theme::caravans ? "white" : theme_ == Theme::comfort ? "sandstone" : "chalet"));
            for (int v = spot->v0 + 2; v <= spot->v1 - 1; ++v) {
                p_.put(spot->mid_u() + (side > 0 ? 1 : 0), 1, v, "spruce_planks");
            }
            p_.put(spot->mid_u() + (side > 0 ? 1 : 0), 2, spot->v0 + 3, "bell[attachment=floor,facing=north,powered=false]");
            link({side > 0 ? spot->u0 - 1.0 : spot->u1 + 1.0, spot->v0 + 3.0});
        }
    }

    // Showers and basins, for women on one side and men on the other.
    void wash_house() {
        const bool left = rng_.chance(0.5);
        const auto spot = free_spot(p_, 12, 8, {left ? 11.0 : W_ - 12.0, centre_.v + rng_.range(-6, 10)}, 1, 40);
        if (!spot) {
            return;
        }
        const Rect2 r = *spot;
        Hall hall{.walls = r, .height = 4, .openings = {{Side::front, 2}, {Side::front, 9}}, .bay = 4};
        build_hall(p_, hall, make_skin(p_.world(), rng_.chance(0.5) ? "white" : p_.climate() == Climate::dry ? "sandstone" : "brick"));
        const int wall = r.u0 + 6;
        for (int v = r.v0 + 1; v < r.v1; ++v) {
            for (int h = 1; h <= 4; ++h) {
                p_.put(wall, h, v, "white_terracotta");
            }
        }
        for (int u = r.u0 + 1; u < r.u1; ++u) {
            if (u == wall) {
                continue;
            }
            p_.put(u, 0, r.v0 + 1, "polished_diorite");
            if ((u - r.u0) % 2 == 1) {
                p_.put(u, 1, r.v1 - 1, "water_cauldron[level=3]");
                p_.put(u, 2, r.v1 - 1, p_.facing("birch_trapdoor", Side::front, "half=top,open=true,powered=false,waterlogged=false"));
            } else {
                for (int h = 1; h <= 2; ++h) {
                    p_.put(u, h, r.v1 - 1, "white_terracotta");
                }
            }
        }
        link({r.u0 + 2.0, r.v0 - 2.0});
        link({r.u0 + 9.0, r.v0 - 2.0});
        lamp(p_, r.u0 + 5, r.v0 - 2, "spruce_fence", 2);
    }

    void pitches() {
        const auto tents = [&]() -> Tent {
            switch (theme_) {
                case Theme::scouts: return rng_.chance(0.6) ? Tent::ridge : Tent::big_ridge;
                case Theme::comfort: return rng_.chance(0.55) ? Tent::bell : Tent::yurt;
                case Theme::forest: return std::array{Tent::ridge, Tent::tarp, Tent::dome}[static_cast<std::size_t>(rng_.pick(0, 2))];
                default: return std::array{Tent::ridge, Tent::big_ridge, Tent::dome, Tent::dome, Tent::bell}[static_cast<std::size_t>(rng_.pick(0, 4))];
            }
        };
        const double wheels = theme_ == Theme::caravans ? 0.75 : theme_ == Theme::family || theme_ == Theme::lake ? 0.35 : 0;
        const int wanted = theme_ == Theme::forest ? 7 : theme_ == Theme::comfort ? 9 : 16;
        // Pitches are spread along the lane, by trying places beside it in a shuffled order.
        const auto count = static_cast<int>(ring_.size());
        for (int i = 0, made = 0; i < 90 && made < wanted; ++i) {
            const P2 near = ring_[static_cast<std::size_t>((i * 37 + 11) % count)];
            const P2 wish{near.u + rng_.range(-9, 9), near.v + rng_.range(-9, 9)};
            if (std::hypot(wish.u - centre_.u, wish.v - centre_.v) < 9) {
                continue;
            }
            const bool camper_here = rng_.chance(wheels);
            const Tent kind = tents();
            const bool turned = rng_.chance(0.5), motor = rng_.chance(0.4);
            auto [w, d] = camper_here ? std::pair{motor ? 9 : 7, 6} : size_of(kind);
            if (turned) {
                std::swap(w, d);
            }
            const auto spot = free_spot(p_, w, d, wish, 1, 5);
            if (!spot) {
                continue;
            }
            Side faces = towards_lane(*spot);
            // The long side decides which way it can face.
            if (turned != (du(faces) != 0)) {
                const P2 at{(spot->u0 + spot->u1) / 2.0, (spot->v0 + spot->v1) / 2.0}, to = nearest(at);
                faces = turned ? (to.u > at.u ? Side::right : Side::left) : (to.v > at.v ? Side::back : Side::front);
            }
            ++made;
            const P2 door{spot->mid_u() + du(faces) * (spot->width() / 2 + 1.0), spot->mid_v() + dv(faces) * (spot->depth() / 2 + 1.0)};
            if (camper_here) {
                camper(p_, *spot, faces, motor, rng_.of(colours_), rng_);
            } else {
                tent(p_, *spot, faces, kind, rng_.of(colours_), rng_.of(colours_), rng_);
            }
            link(door);
            // Something beside each pitch: a car, a table, a small fire or washing.
            const double roll = rng_.unit();
            if (roll < 0.35 && theme_ != Theme::scouts && theme_ != Theme::forest) {
                if (const auto bay = free_spot(p_, 3, 5, door, 1, 8)) {
                    vehicle(p_, bay->mid_u(), bay->mid_v(), rng_.chance(0.5) ? Side::front : Side::back, Vehicle::car, car_colour(rng_));
                }
            } else if (roll < 0.6) {
                if (const auto place = free_spot(p_, 3, 3, door, 0, 7)) {
                    picnic_table(p_, place->mid_u(), place->mid_v(), rng_.chance(0.5));
                }
            } else if (roll < 0.8) {
                if (const auto place = free_spot(p_, 7, 7, door, 0, 8)) {
                    campfire_ring(p_, place->mid_u(), place->mid_v(), rng_, rng_.chance(0.5));
                }
            } else if (const auto place = free_spot(p_, 6, 1, door, 1, 8)) {
                washing_line(p_, place->u0, place->v0, 6, true, rng_);
            }
        }
    }

    void extras() {
        if (theme_ == Theme::scouts) {
            // A lookout made of poles, with a platform to climb to.
            if (const auto spot = free_spot(p_, 5, 5, {centre_.u + 13, centre_.v + 9}, 1, 30)) {
                for (int h = 1; h <= 10; ++h) {
                    for (const int u : {spot->u0, spot->u1}) {
                        for (const int v : {spot->v0, spot->v1}) {
                            p_.put(u, h, v, "stripped_spruce_log[axis=y]");
                        }
                    }
                    p_.put(spot->mid_u(), h, spot->v1 - 1, h <= 7 ? p_.facing("ladder", Side::front, "waterlogged=false") : std::string("air"));
                    if (h <= 7) {
                        p_.put(spot->mid_u(), h, spot->v1, "stripped_spruce_log[axis=y]");
                    }
                }
                for (int v = spot->v0; v <= spot->v1; ++v) {
                    for (int u = spot->u0; u <= spot->u1; ++u) {
                        const bool edge = u == spot->u0 || u == spot->u1 || v == spot->v0 || v == spot->v1;
                        if (!(u == spot->mid_u() && v == spot->v1 - 1)) {
                            p_.put(u, 7, v, "spruce_planks");
                        }
                        if (edge) {
                            p_.put_if_air(u, 8, v, "spruce_fence");
                        }
                        p_.put(u, 11, v, "spruce_slab[type=bottom]");
                    }
                }
                p_.mark(*spot, Cover::built);
                link({spot->mid_u() + 0.0, spot->v0 - 1.0});
            }
        }
        if (theme_ == Theme::comfort) {  // strings of lights over the fire
            for (const auto& [a, b] : {std::pair{-7, 0}, {7, 0}, {0, 8}}) {
                const int u = static_cast<int>(centre_.u) + a, v = static_cast<int>(centre_.v) + b;
                lamp(p_, u, v, "birch_fence", 4);
            }
        }
        for (std::size_t i = 14; i < ring_.size(); i += 26) {
            const int u = static_cast<int>(ring_[i].u) + 3, v = static_cast<int>(ring_[i].v) + (i % 2 == 0 ? 2 : -2);
            if (p_.all_free({u, v, u, v})) {
                lamp(p_, u, v, "spruce_fence", 2);
            }
        }
        for (int i = 0; i < 5; ++i) {
            if (const auto place = free_spot(p_, 3, 3, {rng_.range(6, W_ - 6), rng_.range(6, D_ - 6)}, 1, 6)) {
                if (rng_.chance(0.5)) {
                    picnic_table(p_, place->mid_u(), place->mid_v(), rng_.chance(0.5));
                } else {
                    parasol(p_, place->mid_u(), place->mid_v(), rng_.of(colours_));
                }
            }
        }
        for (int i = 0; i < 3; ++i) {  // stacked firewood
            if (const auto place = free_spot(p_, 4, 1, {rng_.range(6, W_ - 6), rng_.range(6, D_ - 6)}, 1, 6)) {
                for (int u = place->u0; u <= place->u1; ++u) {
                    for (int h = 1; h <= (u % 2 == 0 ? 2 : 1); ++h) {
                        p_.put(u, h, place->v0, p_.axis("spruce_log", false));
                    }
                }
                p_.mark(*place, Cover::built);
            }
        }
    }

    // A hedge, a rail fence, or only bushes, with the gate left open.
    void border() {
        const int kind = rng_.pick(0, 2);
        for (int v = 1; v < D_ - 1; ++v) {
            for (int u = 1; u < W_ - 1; ++u) {
                if ((u != 1 && u != W_ - 2 && v != 1 && v != D_ - 2) || p_.cover(u, v) != Cover::free) {
                    continue;
                }
                if (kind == 0 && p_.climate() != Climate::dry) {
                    hedge(p_, u, v, u, v, unit_at(p_.seed(), u, 0, v) < 0.3 ? 2 : 1);
                } else if (kind == 1 || p_.climate() == Climate::dry) {
                    p_.put(u, p_.top(u, v) + 1, v, "spruce_fence");
                    p_.mark(u, v, Cover::planted);
                }
            }
        }
    }

    Plot p_;
    Rng rng_;
    int W_, D_;
    Theme theme_;
    std::array<std::string_view, 4> colours_{};
    Paving lane_;
    double trees_;
    int gate_u_ = 0;
    P2 centre_{}, around_{}, jetty_{};
    std::vector<P2> ring_, branches_;
};

}  // namespace

void build_camp_site(World& world, const Atlas& atlas, const Site& site) { Camp(world, atlas, site).build(); }
