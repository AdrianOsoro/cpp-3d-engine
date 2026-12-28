// A palace with its gardens: a domed hall between two ranges of state rooms, lower wings round a court, and behind it
// clipped parterres, a fountain and a canal on one straight line. A real maze lies on one side; from the roof one can read it.
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "country/special.hpp"
#include "country/special_kit.hpp"

namespace special {
namespace {

constexpr double kMid = 93.5;         // the line of symmetry runs between two blocks
constexpr int kBase = 3;              // the palace stands on a terrace this high
constexpr int kStorey = 7;
constexpr int kRoof = kBase + 15;     // floor of the walk round the dome
constexpr Rect2 kHall{79, 56, 108, 86};
constexpr int kHallV = 71;
constexpr double kRound = 11;         // of the hall inside

class Palace {
public:
    Palace(World& world, const Atlas& atlas, const Site& site) : p_(world, atlas, site, "palace"), rng_(stream_seed(p_.seed(), "layout")) {
        const std::string slate = "deepslate_tile", copper = "waxed_oxidized_cut_copper";
        const bool green = rng_.chance(0.5);
        skin_.roof = green ? copper : slate;
        skin_.roof_fill = green ? world.mix({{"waxed_oxidized_copper", 1}, {"waxed_oxidized_cut_copper", 3}}) : world.mix({{"deepslate_tiles", 7}, {"cracked_deepslate_tiles", 1}});
        switch (rng_.pick(0, 2)) {
            case 0: skin_.wall = world.mix({{"yellow_terracotta", 1}, {"smooth_sandstone", 6}, {"cut_sandstone", 2}}); break;
            case 1: skin_.wall = world.mix({{"white_terracotta", 5}, {"stripped_cherry_wood[axis=y]", 1}}); break;
            default: skin_.wall = world.mix({{"bricks", 6}, {"granite", 1}});
        }
        skin_.plinth = world.mix({{"polished_andesite", 3}, {"andesite", 1}});
        skin_.post = "quartz_pillar[axis=y]";
        skin_.trim = "quartz";
        skin_.floor = rng_.chance(0.5) ? "dark_oak_planks" : "spruce_planks";
        skin_.wood = "dark_oak";
        dome_ = skin_.roof_fill;
        cloth_ = rng_.of(std::array<std::string_view, 4>{"red", "blue", "green", "purple"});
    }

    void build() {
        terrace();
        wing(14, true);
        wing(154, false);
        range(34);
        range(109);
        hall();
        portico();
        balcony();
        court();
        parterres();
        fountain();
        canal();
        maze();
        orangery();
        lake();
        topiary();
        avenue();
        plant_rest(p_, 0.10, 0.16, 0.05);
        build_drive(p_, 93, 3.5, gravel_path(p_.world()));
    }

private:
    World& w() { return p_.world(); }

    void balustrade(int u0, int v0, int u1, int v1, int h) {
        for (int v = v0; v <= v1; ++v) {
            for (int u = u0; u <= u1; ++u) {
                const int i = u - u0 + v - v0;
                p_.put(u, h, v, i % 6 == 0 ? "chiseled_quartz_block" : "diorite_wall");
                if (i % 12 == 0) {
                    p_.put(u, h + 1, v, "lantern[hanging=false]");
                }
            }
        }
    }

    void terrace() {
        const Mix flags = w().mix({{"polished_andesite", 3}, {"smooth_stone", 2}, {"andesite", 1}});
        const auto raise = [&](const Rect2& r) {
            for (int v = r.v0; v <= r.v1; ++v) {
                for (int u = r.u0; u <= r.u1; ++u) {
                    p_.set_top(u, v, kBase, flags, skin_.plinth);
                    p_.mark(u, v, Cover::path);
                }
            }
        };
        raise({34, 52, 153, 95});
        raise({12, 87, 175, 95});
        const int top = kBase + 1;
        balustrade(36, 52, 83, 52, top);
        balustrade(104, 52, 151, 52, top);
        balustrade(12, 95, 83, 95, top);
        balustrade(104, 95, 175, 95, top);
        balustrade(12, 88, 12, 94, top);
        balustrade(175, 88, 175, 94, top);
        steps_up(p_, 84, 0, 49, Side::back, 3, 20, "quartz", skin_.plinth);
        steps_up(p_, 84, 0, 98, Side::front, 3, 20, "quartz", skin_.plinth);
        for (const int u : {40, 56, 72, 115, 131, 147}) {
            for (const int v : {54, 92}) {
                tub(u, v);
            }
        }
    }

    // A clipped tree in a box.
    void tub(int u, int v) {
        const int h = p_.top(u, v);
        p_.fill(u - 1, h + 1, v - 1, u + 1, h + 1, v + 1, "stripped_birch_wood[axis=y]");
        p_.put(u, h + 1, v, "rooted_dirt");
        p_.put(u, h + 2, v, "oak_log[axis=y]");
        for (int k = 3; k <= 5; ++k) {
            for (int b = -1; b <= 1; ++b) {
                for (int a = -1; a <= 1; ++a) {
                    if (k == 4 || a == 0 || b == 0) {
                        p_.put(u + a, h + k, v + b, unit_at(p_.seed(), u + a, k, v + b) < 0.25 ? "flowering_azalea_leaves[persistent=true]" : "azalea_leaves[persistent=true]");
                    }
                }
            }
        }
        p_.mark(Rect2{u - 1, v - 1, u + 1, v + 1}, Cover::built);
    }

    void wing(int u, bool left) {
        Building b;
        b.walls = {u, 26, u + 19, 86};
        b.base = kBase;
        b.floors = 2;
        b.storey = 5;
        b.top = Top::mansard;
        // One is for the people who run the house, the other for books and pictures.
        const Side inner = left ? Side::right : Side::left;
        b.doors = {{Side::front, 9, 2}, {inner, 10, 2}};
        b.rooms = [left](int floor, int index) {
            static constexpr std::array kWork{Room::kitchen, Room::store, Room::dining, Room::workshop, Room::kitchen, Room::office};
            static constexpr std::array kSleep{Room::bedroom, Room::bedroom, Room::bath, Room::bedroom, Room::lounge};
            static constexpr std::array kBooks{Room::library, Room::library, Room::gallery, Room::study, Room::gallery};
            const auto i = static_cast<std::size_t>(index);
            return !left ? kBooks[(i + static_cast<std::size_t>(floor) * 2) % kBooks.size()] : floor == 0 ? kWork[i % kWork.size()] : kSleep[i % kSleep.size()];
        };
        const int top = build_storeys(p_, b, skin_, rng_).roof + 7;
        for (const int v : {38, 54, 70}) {
            chimney(u + 4, v, top);
            chimney(u + 14, v, top);
        }
        steps_up(p_, u + 9, 0, 22, Side::back, 3, 2, "quartz", skin_.plinth);
        if (left) {
            steps_up(p_, u + 23, 0, 36, Side::left, 3, 2, "quartz", skin_.plinth);
        } else {
            steps_up(p_, u - 4, 0, 36, Side::right, 3, 2, "quartz", skin_.plinth);
        }
    }

    void range(int u) {
        Building b;
        b.walls = {u, 60, u + 44, 82};
        b.base = kBase;
        b.floors = 2;
        b.storey = kStorey;
        b.top = Top::mansard;
        b.doors = {{Side::back, 6, 2}, {Side::front, 6, 2}};
        const int turn = u > 90 ? 3 : 0;
        b.rooms = [turn](int floor, int index) {
            static constexpr std::array kState{Room::salon, Room::dining, Room::music, Room::gallery, Room::salon, Room::library, Room::study};
            static constexpr std::array kPrivate{Room::bedroom, Room::salon, Room::study, Room::bedroom, Room::bath, Room::bedroom, Room::music};
            const auto i = static_cast<std::size_t>(index + turn) % 7;
            return floor == 0 ? kState[i] : kPrivate[i];
        };
        const int top = build_storeys(p_, b, skin_, rng_).roof + 7;
        for (const int a : {10, 22, 33}) {
            chimney(u + a, 64, top);
            chimney(u + a, 76, top);
        }
    }

    // The round hall, open from its marble floor up into the painted dome.
    void hall() {
        const Rect2& r = kHall;
        const Mix inner = w().mix({{"smooth_quartz", 5}, {"calcite", 1}}), pillar(p_.id("quartz_pillar[axis=y]"));
        const int upper = kBase + kStorey, spring = kRoof + 8;
        p_.mark(Rect2{r.u0 - 1, r.v0 - 1, r.u1 + 1, r.v1 + 1}, Cover::built);
        p_.clear(r.u0, kBase + 1, r.v0, r.u1, kRoof + 9, r.v1);
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                const double a = u - kMid, b = v - kHallV, d = std::hypot(a, b), angle = std::atan2(b, a);
                const bool rim = u == r.u0 || u == r.u1 || v == r.v0 || v == r.v1;
                for (int h = kBase; h <= kRoof; ++h) {
                    if (d > kRound) {
                        p_.put(u, h, v, h == kRoof ? Mix(p_.id("smooth_stone")) : !rim ? inner : h <= kBase + 1 ? skin_.plinth : skin_.wall);
                    }
                }
                if (d <= kRound) {
                    // Rays and rings of coloured stone.
                    const bool ray = std::abs(std::remainder(angle, std::numbers::pi / 4)) * d < 0.35 + d * 0.12;
                    p_.put(u, kBase, v, d < 2.2 ? "gold_block" : d < 3.2 || (d > 8.6 && d < 9.6) ? "polished_blackstone" : ray ? "polished_granite" : "smooth_quartz");
                    if (d > kRound - 2.7) {
                        p_.put(u, upper, v, d > kRound - 1.8 ? "smooth_quartz" : "chiseled_quartz_block");
                        if (d <= kRound - 1.8) {
                            p_.put(u, upper + 1, v, "diorite_wall");
                        }
                    }
                }
                // Half pillars on the outer wall.
                if (rim) {
                    const int i = v == r.v0 || v == r.v1 ? u - r.u0 : v - r.v0;
                    const int length = v == r.v0 || v == r.v1 ? r.width() : r.depth();
                    const bool pier = std::min(i, length - 1 - i) % 5 == 0;
                    if (pier) {
                        for (int h = kBase + 2; h < kRoof; ++h) {
                            p_.put(u, h, v, pillar);
                        }
                    }
                    p_.put(u, kRoof, v, "chiseled_quartz_block");
                    p_.put(u, kRoof + 1, v, i % 5 == 0 ? "chiseled_quartz_block" : "diorite_wall");
                }
            }
        }
        // Pillars round the room carry the gallery and the drum.
        for (int i = 0; i < 16; ++i) {
            const double a = (i + 0.5) * std::numbers::pi / 8;
            const int u = static_cast<int>(std::lround(kMid + std::cos(a) * (kRound + 0.2))), v = static_cast<int>(std::lround(kHallV + std::sin(a) * (kRound + 0.2)));
            for (int h = kBase + 1; h < kRoof; ++h) {
                if (h != upper) {
                    p_.put(u, h, v, pillar);
                }
            }
        }
        // Doors on the four sides, on both floors.
        for (const int f : {kBase, upper}) {
            const int tall = f == kBase ? 5 : 4;
            for (int h = f + 1; h <= f + tall; ++h) {
                for (int u = 92; u <= 95; ++u) {
                    for (int v = r.v0; v <= r.v1; ++v) {
                        if (std::hypot(u - kMid, v - kHallV) > kRound - 0.5) {
                            p_.put(u, h, v, air);
                            p_.put(u, f, v, "smooth_quartz");
                        }
                    }
                }
                if (h > f + 4) {
                    continue;
                }
                for (int v = kHallV - 1; v <= kHallV + 1; ++v) {
                    for (int u = r.u0 - 1; u <= r.u1 + 1; ++u) {
                        if (std::hypot(u - kMid, v - kHallV) > kRound - 0.5) {
                            p_.put(u, h, v, air);
                            p_.put(u, f, v, "smooth_quartz");
                        }
                    }
                }
            }
        }
        for (int u = 92; u <= 95; ++u) {  // a window over the front door
            for (int h = upper + 1; h <= upper + 4; ++h) {
                p_.put(u, h, r.v0, "light_blue_stained_glass_pane");
            }
        }
        // Two flights curve up from the front door to the galleries at the sides.
        spiral(p_, kMid, kHallV, kRound - 0.1, kBase + 1, upper + 1, -1.36, "quartz_slab");
        spiral(p_, kMid, kHallV, kRound - 0.1, kBase + 1, upper + 1, -std::numbers::pi + 1.36, "quartz_slab", false);
        // The drum with its windows, and the dome, painted as an evening sky.
        for (int v = r.v0; v <= r.v1; ++v) {
            for (int u = r.u0; u <= r.u1; ++u) {
                const double a = u - kMid, b = v - kHallV, d = std::hypot(a, b), angle = std::atan2(b, a);
                if (d > kRound && d <= kRound + 1.9) {
                    const bool window = std::abs(std::remainder(angle, std::numbers::pi / 8)) * d < 1.1;
                    for (int h = kRoof; h < spring; ++h) {
                        const bool glass = window && h >= kRoof + 2 && h <= spring - 3;
                        p_.put(u, h, v, !glass ? (d > kRound + 1 && !window ? pillar : inner) : Mix(d > kRound + 1 ? BlockId(air) : p_.id("yellow_stained_glass")));
                    }
                }
                if (d > kRound && d <= kRound + 2.7) {
                    p_.put(u, spring, v, d > kRound + 1.9 ? "quartz_slab[type=top]" : "smooth_quartz");
                }
            }
        }
        dome(p_, kMid, spring + 1, kHallV, kRound + 1.6, 15, 1.1, dome_);
        gild(spring + 1);
        const Mix sky = w().mix({{"blue_terracotta", 1}, {"blue_concrete", 2}, {"light_blue_terracotta", 1}});
        for (int k = 0; k <= 15; ++k) {
            for (int b = -13; b <= 13; ++b) {
                for (int a = -13; a <= 14; ++a) {
                    const double x = a - 0.5, d = std::hypot(x, b, k * (kRound + 0.4) / 13.8), angle = std::atan2(b, x);
                    if (d <= kRound + 0.4 && d > kRound - 0.8) {
                        const int u = 93 + a, v = kHallV + b;
                        const bool rib = std::abs(std::remainder(angle, std::numbers::pi / 4)) * std::hypot(x, b) < 0.6;
                        p_.put(u, spring + 1 + k, v, rib ? Mix(p_.id("gold_block")) : unit_at(p_.seed(), u, k, v) < 0.03 ? Mix(p_.id("sea_lantern")) : sky);
                    }
                }
            }
        }
        // The lantern on top.
        const int crown = spring + 15;
        for (int k = 0; k <= 6; ++k) {
            ring(p_, kMid, kHallV, -1, k == 0 || k == 5 ? 2.9 : k == 6 ? 1.6 : 2.2, crown + k, crown + k, k == 0 || k == 5 ? Mix(p_.id("smooth_quartz")) : k == 6 ? dome_ : Mix(p_.id("ochre_froglight[axis=y]")));
        }
        for (const int u : {93, 94}) {
            p_.put(u, crown + 7, kHallV, "gold_block");
            p_.put(u, crown + 8, kHallV, "gold_block");
        }
        p_.put(93, crown + 9, kHallV, "waxed_lightning_rod[facing=up,powered=false,waterlogged=false]");
        chandelier(spring + 13, upper + 5);
        roof_stair(upper);
        for (const double a : {0.8, 2.34}) {  // the garden half of the hall has two urns
            const int u = static_cast<int>(std::lround(kMid + std::cos(a) * 9.4)), v = static_cast<int>(std::lround(kHallV + std::sin(a) * 9.4));
            urn(u, kBase, v);
        }
        for (int v = r.v0 + 1; v <= r.v1 - 1; ++v) {
            if (std::abs(v - kHallV) > 3) {
                for (const int u : {93, 94}) {
                    p_.put_if_air(u, kBase + 1, v, std::string(cloth_) + "_carpet");
                }
            }
        }
    }

    // Eight gilded ribs over the outside of the dome.
    void gild(int foot) {
        for (int i = 0; i < 8; ++i) {
            const double a = (i + 0.5) * std::numbers::pi / 4;
            for (double t = 0.04; t < 1.45; t += 0.03) {
                const double r = (kRound + 2.1) * std::cos(t);
                p_.put(static_cast<int>(std::lround(kMid + std::cos(a) * r)), foot + static_cast<int>(std::lround(15.2 * std::sin(t))), static_cast<int>(std::lround(kHallV + std::sin(a) * r)), "gold_block");
            }
        }
    }

    void chimney(int u, int v, int h) {
        p_.fill(u, h, v, u + 1, h + 6, v + 2, skin_.wall);
        p_.fill(u, h + 7, v, u + 1, h + 7, v + 2, "smooth_quartz");
        for (const int b : {0, 2}) {
            p_.put(u, h + 8, v + b, "flower_pot");
            p_.put(u + 1, h + 8, v + b, "flower_pot");
        }
    }

    void chandelier(int from, int to) {
        for (int h = from; h > to; --h) {
            p_.put(93, h, kHallV, "iron_chain[axis=y]");
        }
        for (int b = -3; b <= 3; ++b) {
            for (int a = -3; a <= 3; ++a) {
                const double d = std::hypot(a, b);
                if (d < 0.5 || (d > 2.4 && d < 3.3) || (d < 3 && (a == 0 || b == 0))) {
                    p_.put(93 + a, to, kHallV + b, "gold_block");
                    if (d > 2.4 && (a + b) % 2 == 0) {
                        p_.put(93 + a, to + 1, kHallV + b, "candle[candles=4,lit=true,waterlogged=false]");
                    }
                    if (d > 2.4 && (a + b) % 2 != 0) {
                        p_.put(93 + a, to - 1, kHallV + b, "lantern[hanging=true]");
                    }
                }
            }
        }
    }

    // Hidden in the thick of the wall: a narrow stair from the gallery to the walk round the dome.
    void roof_stair(int upper) {
        const double cu = kMid + 10.5, cv = kHallV + 10.5;
        const int u0 = static_cast<int>(std::lround(cu)), v0 = static_cast<int>(std::lround(cv));
        ring(p_, u0, v0, -1, 2.7, upper + 1, kRoof - 1, Mix(air));
        ring(p_, u0, v0, -1, 2.7, upper, upper, Mix(p_.id("smooth_stone")));
        spiral(p_, u0, v0, 2.6, upper + 1, kRoof + 1, 3.6, "smooth_stone_slab");
        for (int h = upper + 1; h <= kRoof; ++h) {
            p_.put(u0, h, v0, "quartz_pillar[axis=y]");
        }
        p_.put(u0, kRoof + 1, v0, "lantern[hanging=false]");
        for (double d = kRound - 1.5; d < 13.5; d += 0.3) {
            const int u = static_cast<int>(std::lround(kMid + d * 0.7071)), v = static_cast<int>(std::lround(kHallV + d * 0.7071));
            for (int a = 0; a <= 1; ++a) {
                for (int h = upper + 1; h <= upper + 2; ++h) {
                    if (std::hypot(u + a - u0, v - v0) > 0.5 && std::hypot(u + a - kMid, v - kHallV) > kRound - 1.7 && std::hypot(u + a - u0, v - v0) > 2.4) {
                        p_.put(u + a, h, v, air);
                        p_.put(u + a, upper, v, "smooth_quartz");
                    }
                }
            }
        }
    }

    void urn(int u, int h, int v) {
        p_.put(u, h + 1, v, "chiseled_quartz_block");
        p_.put(u, h + 2, v, "quartz_pillar[axis=y]");
        p_.put(u, h + 3, v, "decorated_pot[cracked=false,facing=" + std::string(name_of(p_.dir(Side::front))) + ",waterlogged=false]");
    }

    void portico() {
        const Mix stone(p_.id("smooth_quartz"));
        const int top = kRoof - 1;
        for (const int c : {84, 88, 98, 102}) {
            for (int v = 53; v <= 54; ++v) {
                for (int u = c; u <= c + 1; ++u) {
                    p_.put(u, kBase + 1, v, "chiseled_quartz_block");
                    for (int h = kBase + 2; h < top - 1; ++h) {
                        p_.put(u, h, v, "quartz_pillar[axis=y]");
                    }
                    p_.put(u, top - 1, v, "chiseled_quartz_block");
                }
            }
        }
        p_.fill(83, top, 53, 104, top + 1, 55, stone);
        for (int u = 82; u <= 105; ++u) {
            p_.put(u, top + 1, 52, p_.stairs("quartz", Side::back, true));
        }
        // The gable with a gold sun in it.
        for (int k = 0; k <= 6; ++k) {
            const int in = k * 2;
            for (int v = 53; v <= 58; ++v) {
                for (int u = 82 + in; u <= 105 - in; ++u) {
                    p_.put(u, top + 2 + k, v, v == 53 ? (std::hypot(u - kMid, k - 3) < 2.6 ? Mix(p_.id("gold_block")) : skin_.wall) : skin_.roof_fill);
                }
            }
            for (int v = 52; v <= 53; ++v) {
                for (const int d : {0, 1}) {
                    p_.put(82 + in + d, top + 2 + k, v, d == 0 ? "quartz_slab[type=top]" : "smooth_quartz");
                    p_.put(105 - in - d, top + 2 + k, v, d == 0 ? "quartz_slab[type=top]" : "smooth_quartz");
                }
            }
        }
        for (const int u : {90, 97}) {
            p_.put(u, top - 1, 54, "lantern[hanging=true]");
        }
    }

    // Behind the hall, a round balcony from which the whole garden lies in one line.
    void balcony() {
        const int f = kBase + kStorey;
        for (int v = 87; v <= 93; ++v) {
            for (int u = 84; u <= 103; ++u) {
                const double d = std::hypot((u - kMid) / 9.6, (v - 86.0) / 6.2);
                if (d <= 1) {
                    p_.put(u, f, v, "smooth_quartz");
                    if (std::hypot((std::abs(u - kMid) + 1) / 9.6, (v - 86.0) / 6.2) > 1 || std::hypot((u - kMid) / 9.6, (v - 85.0) / 6.2) > 1) {
                        p_.put(u, f + 1, v, "diorite_wall");
                    }
                }
            }
        }
        for (const auto& [u, v] : {std::pair{86, 89}, {90, 91}, {97, 91}, {101, 89}}) {
            for (int h = kBase + 1; h < f; ++h) {
                p_.put(u, h, v, "quartz_pillar[axis=y]");
            }
        }
        p_.put(92, f - 1, 89, "lantern[hanging=true]");
        p_.put(95, f - 1, 89, "lantern[hanging=true]");
    }

    void court() {
        const Paving gravel = gravel_path(w()), stone = stone_path(w());
        pave(p_, {90, 0, 97, 21}, gravel);
        car_park(p_, {106, 2, 154, 17}, 0.55, rng_);
        pave(p_, {98, 7, 106, 12}, gravel);
        kiosk(p_, 80, 10, Side::right, cloth_, "white", rng_);
        for (const int v : {5, 14}) {
            bench(p_, 86, v, Side::right, "dark_oak");
        }
        // Railings with gilded points, and a gate that stands open.
        for (int u = 4; u <= 183; ++u) {
            if (u >= 90 && u <= 97) {
                continue;
            }
            const bool pier = std::min(u, 187 - u) % 9 == 8 || u == 89 || u == 98;
            const int tall = u == 89 || u == 98 ? 5 : 3;
            for (int h = 1; h <= (pier ? tall : 3); ++h) {
                p_.put(u, h, 20, pier ? "chiseled_quartz_block" : "iron_bars");
            }
            if (pier) {
                p_.put(u, tall + 1, 20, "lantern[hanging=false]");
            } else if (u % 2 == 0) {
                p_.put(u, 4, 20, "end_rod[facing=up]");
            }
            p_.mark(u, 20, Cover::built);
        }
        pave(p_, {42, 21, 145, 48}, gravel);
        pave(p_, {90, 21, 97, 48}, stone);
        // Two lawns with a rider's plinth between them, seen as one comes in.
        for (const int side : {0, 1}) {
            for (int v = 27; v <= 43; ++v) {
                for (int u = 52; u <= 84; ++u) {
                    const double d = std::hypot((u - 68) / 16.5, (v - 35) / 8.5);
                    const int at = side == 0 ? u : 187 - u;
                    if (d <= 1) {
                        p_.put(at, 0, v, soil(p_));
                        p_.mark(at, v, Cover::planted);
                        if (d > 0.86) {
                            hedge(p_, at, v, at, v);
                        } else if (d < 0.32) {
                            p_.put(at, 0, v, "grass_block[snowy=false]");
                            p_.put(at, 1, v, d < 0.16 ? "red_tulip" : "white_tulip");
                        }
                    }
                }
            }
        }
        pave(p_, {14, 21, 41, 25}, gravel);
        pave(p_, {146, 21, 173, 25}, gravel);
        pave(p_, {34, 26, 41, 51}, gravel);
        pave(p_, {146, 26, 153, 51}, gravel);
        for (const int u : {44, 88, 99, 143}) {
            for (const int v : {24, 46}) {
                lamp(p_, u, v, "polished_blackstone_wall", 3);
            }
        }
    }

    // ---- The garden ----

    void parterres() {
        const Paving gravel = gravel_path(w());
        pave(p_, {62, 99, 125, 124}, gravel);
        pave(p_, {90, 99, 97, 184}, gravel);
        const int kind = rng_.pick(1, 2);
        const std::string_view first = "bricks", second = "white_terracotta";
        const BlockId leaf = p_.id(p_.climate() == Climate::cold ? "spruce_leaves[persistent=true]" : "oak_leaves[persistent=true]");
        for (const int side : {0, 1}) {
            for (int v = 101; v <= 122; ++v) {
                for (int u = 64; u <= 87; ++u) {
                    const int at = side == 0 ? u : 187 - u;
                    const double a = u - 75.5, b = std::abs(v - 111.5) - 5.5, r = std::hypot(a, b), angle = std::atan2(b, a) / (2 * std::numbers::pi);
                    const bool rim = u == 64 || u == 87 || v == 101 || v == 122;
                    const double wave = r / 4.0 - kind * angle, part = wave - std::floor(wave);
                    p_.mark(at, v, Cover::planted);
                    if (rim || (r < 10 && part < 0.30)) {
                        p_.put(at, 0, v, "grass_block[snowy=false]");
                        p_.put(at, 1, v, leaf);
                    } else if (r >= 10 || part > 0.82) {
                        p_.put(at, 0, v, "grass_block[snowy=false]");
                        p_.put(at, 1, v, part > 0.5 ? "allium" : "pink_tulip");
                    } else {
                        p_.put(at, 0, v, part < 0.56 ? first : second);
                    }
                }
            }
            for (const int u : {64, 87}) {
                for (const int v : {101, 122}) {
                    cone(side == 0 ? u : 187 - u, v, 5);
                }
            }
        }
    }

    void cone(int u, int v, int tall) {
        const std::string_view leaf = p_.climate() == Climate::cold ? "spruce_leaves[persistent=true]" : "dark_oak_leaves[persistent=true]";
        const int g = p_.top(u, v);
        for (int h = 1; h <= tall; ++h) {
            for (int b = -1; b <= 1; ++b) {
                for (int a = -1; a <= 1; ++a) {
                    if (std::abs(a) + std::abs(b) <= (h <= 2 ? 2 : h < tall ? 1 : 0)) {
                        p_.put(u + a, g + h, v + b, leaf);
                        p_.mark(u + a, v + b, Cover::planted);
                    }
                }
            }
        }
    }

    void fountain() {
        const double cv = 137;
        pave_disc(p_, kMid, cv, 17, gravel_path(w()));
        dig_water(p_, {80, 124, 107, 150}, 2, Mix(p_.id("dark_prismarine")), [&](int u, int v) { return std::hypot(u - kMid, v - cv) <= 11.5; });
        ring(p_, kMid, cv, 11.5, 12.7, 1, 1, Mix(p_.id("quartz_slab[type=bottom]")));
        for (const auto& [radius, h] : {std::pair{4.2, 0}, {4.2, 1}, {1.2, 2}, {1.2, 3}, {2.8, 4}, {0.8, 5}, {0.8, 6}, {1.8, 7}}) {
            ring(p_, kMid, cv, -1, radius, h, h, Mix(p_.id(h == 0 ? "prismarine_bricks" : "smooth_quartz")));
        }
        // Jets of glass; they stay where they are, and shine at night.
        const Mix jet(p_.id("light_blue_stained_glass"));
        ring(p_, kMid, cv, -1, 0.8, 8, 10, jet);
        for (int i = 0; i < 12; ++i) {
            const double a = (i + 0.5) * std::numbers::pi / 6;
            for (double t = 0; t <= 1; t += 0.06) {
                const double r = 9.5 - 6 * t;
                p_.put_if_air(static_cast<int>(std::lround(kMid + std::cos(a) * r)), static_cast<int>(std::lround(0.6 + 16 * t * (1 - t) * 1.4)), static_cast<int>(std::lround(cv + std::sin(a) * r)), "light_blue_stained_glass_pane");
            }
            p_.put(static_cast<int>(std::lround(kMid + std::cos(a) * 9.5)), 0, static_cast<int>(std::lround(cv + std::sin(a) * 9.5)), "sea_lantern");
        }
        for (const int side : {-1, 1}) {
            bench(p_, static_cast<int>(kMid + side * 15), 136, side < 0 ? Side::right : Side::left, "dark_oak");
        }
    }

    void canal() {
        const Paving gravel = gravel_path(w());
        pave(p_, {80, 153, 107, 184}, gravel);
        dig_water(p_, {85, 156, 102, 174}, 2, Mix(p_.id("dark_prismarine")), [](int, int) { return true; });
        for (int v = 155; v <= 175; ++v) {
            for (int u = 84; u <= 103; ++u) {
                if (u == 84 || u == 103 || v == 155 || v == 175) {
                    p_.put(u, 0, v, "smooth_quartz");
                    p_.mark(u, v, Cover::path);
                }
            }
        }
        // A round temple of love closes the view.
        ring(p_, kMid, 181, -1, 4.6, 0, 0, Mix(p_.id("smooth_quartz")));
        for (int i = 0; i < 8; ++i) {
            const double a = (i + 0.5) * std::numbers::pi / 4;
            for (int h = 1; h <= 5; ++h) {
                p_.put(static_cast<int>(std::lround(kMid + std::cos(a) * 4)), h, static_cast<int>(std::lround(181 + std::sin(a) * 4)), "quartz_pillar[axis=y]");
            }
        }
        ring(p_, kMid, 181, -1, 4.9, 6, 6, Mix(p_.id("smooth_quartz")));
        dome(p_, kMid, 7, 181, 4.4, 4.4, 1.1, dome_);
        p_.put(93, 5, 181, "lantern[hanging=true]");
        urn(94, 0, 181);
        p_.mark(Rect2{88, 176, 99, 186}, Cover::built);
    }

    // Every place in it can be reached by one way only, so the maze can always be solved.
    void maze() {
        constexpr int kCells = 17, kPitch = 3, kU = 8, kV = 100;
        const auto cell = [](int a, int b) { return static_cast<std::size_t>(b * kCells + a); };
        std::array<bool, static_cast<std::size_t>(kCells) * kCells> seen{}, right{}, back{};
        constexpr int kHeart = 7;  // three cells wide, in the middle
        for (int b = 0; b < 3; ++b) {
            for (int a = 0; a < 3; ++a) {
                seen[cell(kHeart + a, kHeart + b)] = true;
                right[cell(kHeart + a, kHeart + b)] = a < 2;
                back[cell(kHeart + a, kHeart + b)] = b < 2;
            }
        }
        std::vector<std::pair<int, int>> trail{{kCells - 1, kCells / 2}};
        seen[cell(kCells - 1, kCells / 2)] = true;
        while (!trail.empty()) {
            const auto [a, b] = trail.back();
            std::array<Side, 4> open{};
            int many = 0;
            for (const Side side : all_sides) {
                const int na = a + du(side), nb = b + dv(side);
                if (na >= 0 && nb >= 0 && na < kCells && nb < kCells && !seen[cell(na, nb)]) {
                    open[static_cast<std::size_t>(many++)] = side;
                }
            }
            if (many == 0) {
                trail.pop_back();
                continue;
            }
            const Side side = open[static_cast<std::size_t>(rng_.pick(0, many - 1))];
            const int na = a + du(side), nb = b + dv(side);
            (dv(side) == 0 ? right : back)[cell(std::min(a, na), std::min(b, nb))] = true;
            seen[cell(na, nb)] = true;
            trail.emplace_back(na, nb);
        }
        back[cell(kHeart + 1, kHeart - 1)] = true;  // the way into the middle is on the far side from the palace's door
        const Rect2 all{kU, kV, kU + kCells * kPitch, kV + kCells * kPitch};
        pave(p_, all, gravel_path(w()));
        const auto wall = [&](int u, int v) {
            for (int h = 1; h <= 3; ++h) {
                p_.put(u, h, v, unit_at(p_.seed(), u, h, v) < 0.08 ? "azalea_leaves[persistent=true]" : p_.climate() == Climate::cold ? "spruce_leaves[persistent=true]" : "oak_leaves[persistent=true]");
            }
            p_.put(u, 0, v, "grass_block[snowy=false]");
            p_.mark(u, v, Cover::planted);
        };
        for (int b = -1; b < kCells; ++b) {
            for (int a = -1; a < kCells; ++a) {
                const int u = kU + (a + 1) * kPitch, v = kV + (b + 1) * kPitch;  // the corner after this cell
                const bool heart = a >= kHeart && a < kHeart + 2 && b >= kHeart && b < kHeart + 2;
                if (!heart) {
                    wall(u, v);
                }
                if (b >= 0 && (a < 0 || !right[cell(a, b)]) && !(a == kCells - 1 && b == kCells / 2)) {
                    wall(u, v - 1);
                    wall(u, v - 2);
                }
                if (a >= 0 && (b < 0 || !back[cell(a, b)])) {
                    wall(u - 1, v);
                    wall(u - 2, v);
                }
            }
        }
        // In the middle a small raised pavilion, high enough to see the way back over the hedges.
        const int mu = kU + (kHeart + 1) * kPitch + 1, mv = kV + (kHeart + 1) * kPitch + 1;
        p_.fill(mu - 1, 1, mv - 1, mu + 2, 3, mv + 2, skin_.plinth);
        steps_up(p_, mu + 3, 0, mv - 1 - 1, Side::back, 3, 1, "quartz", skin_.plinth);
        p_.put(mu + 3, 3, mv + 1, "smooth_quartz");
        for (int k = 1; k <= 2; ++k) {
            p_.put(mu + 3, k, mv + 1, "smooth_quartz");
        }
        for (const int a : {-1, 2}) {
            for (const int b : {-1, 2}) {
                for (int h = 4; h <= 6; ++h) {
                    p_.put(mu + a, h, mv + b, "quartz_pillar[axis=y]");
                }
            }
        }
        p_.fill(mu - 1, 7, mv - 1, mu + 2, 7, mv + 2, "smooth_quartz");
        p_.fill(mu, 8, mv, mu + 1, 8, mv + 1, dome_);
        p_.put(mu, 6, mv, "lantern[hanging=true]");
        p_.put(mu - 1, 4, mv, p_.facing("chest", Side::right, "type=single,waterlogged=false"));
        p_.put(mu - 1, 4, mv + 1, p_.facing("lectern", Side::right, "has_book=false,powered=false"));
        // From the parterre to its only gate.
        pave(p_, {kU + kCells * kPitch + 1, kV + kCells / 2 * kPitch, 62, kV + kCells / 2 * kPitch + 3}, gravel_path(w()));
        lamp(p_, 61, kV + kCells / 2 * kPitch - 1, "polished_blackstone_wall", 3);
    }

    void orangery() {
        const Paving gravel = gravel_path(w());
        pave(p_, {126, 100, 178, 121}, gravel);
        Hall hall;
        hall.walls = {130, 101, 174, 112};
        hall.height = 7;
        hall.cap = Cap::flat;
        hall.openings = {{Side::back, 21, 3}, {Side::left, 4, 3}};
        build_hall(p_, hall, skin_);
        // Tall windows towards the sun, and a roof of glass.
        for (int u = 132; u <= 172; ++u) {
            if ((u - 130) % 4 != 0 && std::abs(u - 152) > 3) {
                p_.fill(u, 2, 112, u, 6, 112, "light_blue_stained_glass_pane");
            }
            if ((u - 130) % 4 != 0) {
                p_.fill(u, 8, 104, u, 8, 109, "light_blue_stained_glass");
            }
        }
        for (int u = 134; u <= 170; u += 6) {
            if (std::abs(u - 152) > 1) {
                orange(u, 104);
                orange(u, 109);
            }
        }
        for (int u = 133; u <= 171; u += 6) {
            if (std::abs(u - 152) > 4) {
                tub(u, 117);
            }
        }
        p_.put(171, 1, 106, "crafting_table");
        p_.put(171, 1, 107, "barrel[facing=up,open=false]");
    }

    void orange(int u, int v) {
        p_.put(u, 1, v, "terracotta");
        p_.put(u, 2, v, "oak_log[axis=y]");
        for (int k = 3; k <= 5; ++k) {
            for (int b = -1; b <= 1; ++b) {
                for (int a = -1; a <= 1; ++a) {
                    if (k == 4 || std::abs(a) + std::abs(b) < 2) {
                        p_.put_if_air(u + a, k, v + b, unit_at(p_.seed(), u + a, k, v + b) < 0.18 ? "orange_wool" : "jungle_leaves[persistent=true]");
                    }
                }
            }
        }
    }

    // Beyond the straight lines, a corner left to look wild: a lake, an old bridge, and the graves of the family's dogs.
    void lake() {
        const std::uint64_t noise = stream_seed(p_.seed(), "lake");
        const auto wet = [&](int u, int v) { return std::hypot((u - 148) / 27.0, (v - 153) / 17.0) + 0.22 * (noise2(noise, u / 9.0, v / 9.0) - 0.5) < 1 && std::hypot((u - 143) / 8.5, (v - 153) / 7.0) > 1; };
        dig_water(p_, {118, 132, 178, 174}, 3, Mix(p_.id("clay")), wet);
        const std::vector<P2> walk = curve(std::vector<P2>{{108, 136}, {116, 140}, {113, 156}, {120, 173}, {146, 179}, {172, 176}, {180, 158}, {177, 134}, {155, 129}, {152, 121}});
        pave_along(p_, walk, 1.3, gravel_path(w()));
        // The bridge to the island.
        for (int u = 111; u <= 137; ++u) {
            const double t = (u - 111) / 26.0;
            const int h = static_cast<int>(std::lround(8 * 1.0 * t * (1 - t)));
            for (int v = 151; v <= 155; ++v) {
                const bool rail = v == 151 || v == 155;
                const bool over = wet(u, v) || h > 0;
                if (!over) {
                    continue;
                }
                p_.put(u, h, v, "stone_bricks");
                if (rail) {
                    p_.put(u, h + 1, v, "mossy_stone_brick_wall");
                }
                p_.mark(u, v, Cover::built);
            }
        }
        ring(p_, 143, 153, -1, 3.8, 0, 0, Mix(p_.id("mossy_stone_bricks")));
        for (int i = 0; i < 6; ++i) {
            const double a = (i + 0.5) * std::numbers::pi / 3;
            for (int h = 1; h <= 5 - (i % 3 == 1 ? 3 : 0); ++h) {
                p_.put(static_cast<int>(std::lround(143 + std::cos(a) * 3.4)), h, static_cast<int>(std::lround(153 + std::sin(a) * 3.4)), "stone_brick_wall");
            }
        }
        p_.put(145, 1, 153, p_.facing("lectern", Side::left, "has_book=false,powered=false"));
        p_.mark(Rect2{139, 149, 147, 157}, Cover::built);
        rowing_boat(p_, 160, 0, 150, true, "spruce");
        for (int i = 0; i < 5; ++i) {
            const int u = 156 + i * 3, v = 182;
            p_.put(u, 0, v, "grass_block[snowy=false]");
            p_.put(u, 1, v, i % 2 == 0 ? "mossy_cobblestone_wall" : "stone_brick_wall");
            p_.put(u, 0, v - 1, "grass_block[snowy=false]");
            p_.put(u, 1, v - 1, i % 2 == 0 ? "poppy" : "oxeye_daisy");
            p_.mark(Rect2{u, v - 1, u, v}, Cover::built);
        }
    }

    void topiary() {
        for (int j = 0; j < 3; ++j) {
            for (int i = 0; i < 6; ++i) {
                const int u = 12 + i * 9, v = 159 + j * 9;
                if (u > 58) {
                    continue;
                }
                if ((i + j) % 3 == 0) {
                    egg(p_, {static_cast<double>(u), 3.0, static_cast<double>(v)}, 2.3, 2.3, 2.3, Mix(p_.id(p_.climate() == Climate::cold ? "spruce_leaves[persistent=true]" : "azalea_leaves[persistent=true]")));
                    p_.mark(Rect2{u - 2, v - 2, u + 2, v + 2}, Cover::planted);
                } else {
                    cone(u, v, (i + j) % 3 == 1 ? 7 : 4);
                }
            }
        }
    }

    // Clipped limes on both sides of the long walk.
    void avenue() {
        const std::string_view leaf = p_.climate() == Climate::cold ? "spruce_leaves[persistent=true]" : "birch_leaves[persistent=true]";
        for (int v = 154; v <= 182; v += 7) {
            for (const int u : {77, 110}) {
                if (!p_.all_free({u - 1, v - 1, u + 1, v + 1})) {
                    continue;
                }
                p_.fill(u, 1, v, u, 4, v, "birch_log[axis=y]");
                p_.fill(u - 2, 5, v - 2, u + 2, 8, v + 2, leaf);
                p_.fill(u, 5, v, u, 7, v, "birch_log[axis=y]");
                p_.mark(u, v, Cover::planted);
            }
        }
    }

    Plot p_;
    Rng rng_;
    Skin skin_;
    Mix dome_;
    std::string_view cloth_;
};

}  // namespace
}  // namespace special

void build_palace(World& world, const Atlas& atlas, const Site& site) { special::Palace(world, atlas, site).build(); }
