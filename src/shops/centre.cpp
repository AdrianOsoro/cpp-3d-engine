#include "shops/centre.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <format>
#include <string>

#include "country/props.hpp"
#include "shops/lamps.hpp"
#include "shops/letters.hpp"
#include "shops/place.hpp"
#include "shops/stairs.hpp"

namespace shops {

namespace {

// The site, seen from its front: u along the long side, v away from the front.
constexpr int kLong = kCentreLong, kDeep = kCentreDeep;
constexpr int kRingFront = 2, kRing = 6;                 // the road round everything
constexpr int kCarsU0 = 10, kCarsV0 = 12, kCarsU1 = 62, kCarsV1 = 116;  // the car park of five decks
constexpr int kHouseU = 66, kHouseV = 30;                // the building's near left corner

// The building's own coordinates.
constexpr int kWide = 224, kThick = 77;                  // outside walls included
constexpr int kLevels = 3, kRise = 10, kTop = kLevels * kRise;
constexpr int kShopWall = 14;                            // the front shops' windows on the hall
constexpr int kWalk0 = 15, kVoid0 = 21, kVoid1 = 32, kWalk1 = 38;
constexpr int kAnchorWall = 39;                          // the large shops' windows, across the hall
constexpr int kHallEnd = 181;                            // Myer's front, at the end of the hall
constexpr int kVoidU0 = 8, kVoidU1 = 172;
constexpr int kMiddle = 90;                              // of the way in and the dome
constexpr int kDome = 12;
constexpr int kSignU = kCarsU0 + 26;                     // the tall sign by the road, on the site
constexpr int kDeck = kRise / 2, kDecks = 5;             // of the car park

struct Anchor {
    std::string_view name;
    int level;
    int u0, u1;  // inside its walls
};
constexpr std::array kAnchors{Anchor{"Coles", 0, 38, 87},  Anchor{"ALDI", 0, 89, 122},    Anchor{"Woolworths", 0, 124, 180}, Anchor{"Kmart", 1, 38, 95},
                              Anchor{"JB Hi-Fi", 1, 97, 130}, Anchor{"Target", 1, 132, 180}, Anchor{"Big W", 2, 38, 95}};
constexpr int kStoreU1 = 36;                             // David Jones, on all levels at the back left
constexpr int kFoodU0 = 97, kFoodU1 = 144, kFilmU0 = 146, kFilmU1 = 180;

// The small shops along the front, by level: left of the way in, then right of it.
using Row = std::vector<std::string_view>;
const std::array<std::array<Row, 2>, kLevels>& rows() {
    static const std::array<std::array<Row, 2>, kLevels> all{
        std::array<Row, 2>{Row{"Chemist Warehouse", "Bakers Delight", "Green Grocer"}, Row{"Tasman Butchers", "ANZ", "BWS", "Newsagency"}},
        std::array<Row, 2>{Row{"Athlete's Foot", "Dymocks", "Just Cuts", "Australia Post"}, Row{"Michael Hill", "Specsavers", "Telstra"}},
        std::array<Row, 2>{Row{"Cotton On", "Uniqlo", "toilets"}, Row{"Sushi Hub", "Ali Baba Kebabs", "Donut King"}}};
    return all;
}

// Where the upper floors reach across the open middle, by level: at the ends of stairs and ramps, and halfway.
struct Bridge {
    int level, u0, u1;
};
constexpr std::array kBridges{Bridge{1, 28, 34}, Bridge{2, 28, 34}, Bridge{1, 56, 61}, Bridge{2, 40, 45}, Bridge{1, 142, 147}, Bridge{2, 126, 131}, Bridge{1, 116, 120}, Bridge{2, 116, 120}};

bool open_above(int level, int u) {
    return u >= kVoidU0 && u <= kVoidU1 && std::ranges::none_of(kBridges, [&](const Bridge& b) { return b.level == level && u >= b.u0 && u <= b.u1; });
}

class Centre {
public:
    Centre(World& world, const Atlas& atlas, const Site& site, Report* report)
        : w_(world), atlas_(atlas), site_(site), report_(report), s_(world, plot_of(site), site.ground, report == nullptr ? nullptr : &report->spots), b_(s_.part(kHouseU, kHouseV, kHouseU + kWide - 1, kHouseV + kThick - 1)) {}

    void build() {
        grounds();
        shell();
        roof();
        dome();
        hall_floors();
        way_in();
        small_shops();
        anchors();
        stores();
        food_court();
        cinema();
        moving_stairs();
        furnish_hall();
        front();
        back_and_sides();
        car_park();
        outside();
        brighten(w_, {site_.x0, site_.z0, site_.x1, site_.z1, site_.ground, site_.ground + 34});
        drive();
    }

private:
    // The centre always shows a long side to the road that is nearest to it, or to the one beside that.
    static metro::Plot plot_of(const Site& site) {
        const bool wide = site.width() >= site.depth();
        const bool looks_along_z = site.front == Dir::north || site.front == Dir::south;
        const Dir front = wide == looks_along_z ? site.front : wide ? Dir::south : Dir::east;
        return {site.x0, site.z0, site.x1, site.z1, front};
    }
    std::vector<Notice>* notices() const { return report_ == nullptr ? nullptr : &report_->notices; }
    std::uint64_t seed(int a, int b, int c) const { return hash_at(site_.seed, a, b, c); }

    // --- The site ---

    void grounds() {
        s_.box(0, -3, 0, kLong - 1, -1, kDeep - 1, "dirt");
        s_.box(0, 0, 0, kLong - 1, 0, kDeep - 1, "grass_block[snowy=false]");
        const int far_u = kLong - 1 - kRingFront, far_v = kDeep - 1 - kRingFront;
        // The road round the centre, two lanes with a broken line, and the asphalt inside it.
        s_.box(kRingFront, 0, kRingFront, far_u, 0, kRingFront + kRing - 1, "gray_concrete");
        s_.box(kRingFront, 0, far_v - kRing + 1, far_u, 0, far_v, "gray_concrete");
        s_.box(kRingFront, 0, kRingFront, kRingFront + kRing - 1, 0, far_v, "gray_concrete");
        s_.box(far_u - kRing + 1, 0, kRingFront, far_u, 0, far_v, "gray_concrete");
        for (int u = 12; u < kLong - 12; ++u) {
            if (u % 6 < 3) {
                s_.put(u, 0, kRingFront + kRing / 2, "white_concrete");
                s_.put(u, 0, far_v - kRing / 2, "white_concrete");
            }
        }
        for (int v = 12; v < kDeep - 12; ++v) {
            if (v % 6 < 3) {
                s_.put(kRingFront + kRing / 2, 0, v, "white_concrete");
                s_.put(far_u - kRing / 2, 0, v, "white_concrete");
            }
        }
        s_.box(kCarsU1 + 1, 0, 9, far_u - kRing, 0, kHouseV + kThick + 14, "gray_concrete");
        s_.box(kCarsU1 + 1, 0, 24, far_u - kRing, 0, kHouseV - 1, "light_gray_concrete");  // the footpath along the front
        for (int u = kCarsU1 + 1; u <= far_u - kRing; u += 3) {
            s_.box(u, 0, 25, u, 0, kHouseV - 1, "smooth_stone");
        }
    }

    // --- The building ---

    void shell() {
        const Mix white = w_.mix({{"white_concrete", 8}, {"calcite", 1}, {"smooth_quartz", 1}});
        b_.box(0, 0, 0, kWide - 1, 0, kThick - 1, "polished_diorite");
        b_.clear(0, 1, 0, kWide - 1, kTop + 20, kThick - 1);
        for (int level = 1; level <= kLevels; ++level) {
            b_.box(0, level * kRise, 0, kWide - 1, level * kRise, kThick - 1, "polished_diorite");
        }
        b_.ring(0, 1, 0, kWide - 1, kTop, kThick - 1, white);
        for (int level = 0; level < kLevels; ++level) {
            const int h = level * kRise;
            // Walls between the hall and the shops; their windows are cut into these later.
            b_.box(1, h + 1, kShopWall, kHallEnd, h + kRise - 1, kShopWall, "white_concrete");
            b_.box(1, h + 1, kAnchorWall, kHallEnd, h + kRise - 1, kAnchorWall, "white_concrete");
            b_.box(kHallEnd, h + 1, 1, kHallEnd, h + kRise - 1, kThick - 2, "white_concrete");
            b_.box(kStoreU1 + 1, h + 1, kAnchorWall, kStoreU1 + 1, h + kRise - 1, kThick - 2, "white_concrete");
        }
        for (const Anchor& a : kAnchors) {
            b_.box(a.u1 + 1, a.level * kRise + 1, kAnchorWall, a.u1 + 1, a.level * kRise + kRise - 1, kThick - 2, "white_concrete");
        }
        b_.box(kFoodU1 + 1, 2 * kRise + 1, kAnchorWall, kFoodU1 + 1, kTop - 1, kThick - 2, "white_concrete");
    }

    void hall_floors() {
        // Pale stone with darker lines, and the openings in the upper floors.
        for (int level = 0; level < kLevels; ++level) {
            const int h = level * kRise;
            for (int v = kWalk0; v <= kWalk1; ++v) {
                for (int u = 1; u < kHallEnd; ++u) {
                    const bool edge = v == kWalk0 || v == kWalk1 || v == kVoid0 - 1 || v == kVoid1 + 1;
                    const bool line = u % 12 == 6;
                    if (level > 0 && v >= kVoid0 && v <= kVoid1 && open_above(level, u)) {
                        b_.put(u, h, v, air);
                    } else {
                        b_.put(u, h, v, edge ? "smooth_quartz" : line ? "polished_andesite" : level == 0 && (u + v) % 6 == 0 ? "light_gray_concrete" : "polished_diorite");
                    }
                }
            }
            if (level == 0) {
                continue;
            }
            // Glass along every edge.
            for (int u = kVoidU0 - 1; u <= kVoidU1 + 1; ++u) {
                const bool here = open_above(level, u), beside = open_above(level, u - 1) || open_above(level, u + 1);
                if (here) {
                    b_.put(u, h + 1, kVoid0 - 1, "glass_pane");
                    b_.put(u, h + 1, kVoid1 + 1, "glass_pane");
                } else if (beside) {
                    for (int v = kVoid0 - 1; v <= kVoid1 + 1; ++v) {
                        b_.put(u, h + 1, v, "glass_pane");
                    }
                }
            }
        }
        // Slender columns, and lights under every gallery.
        for (int level = 0; level < kLevels; ++level) {
            const int h = level * kRise;
            for (int u = kVoidU0 - 2; u <= kVoidU1 + 4; u += 12) {
                for (const int v : {kVoid0 - 1, kVoid1 + 1}) {
                    b_.box(u, h + 1, v, u, h + kRise - 1, v, "quartz_pillar[axis=y]");
                    b_.put(u, h + kRise - 1, v, "chiseled_quartz_block");
                }
            }
            for (int u = 3; u < kHallEnd; u += 4) {
                for (const int v : {kWalk0 + 2, kWalk1 - 2}) {
                    b_.put(u, h + kRise, v, "sea_lantern");
                }
            }
            if (level > 0) {
                for (const Bridge& bridge : kBridges) {
                    if (bridge.level == level) {
                        b_.put((bridge.u0 + bridge.u1) / 2, h, 24, "sea_lantern");
                        b_.put((bridge.u0 + bridge.u1) / 2, h, 29, "sea_lantern");
                    }
                }
            }
        }
        b_.spot("centre west end", 4, 0, 26);
        b_.spot("centre hall", 60, 0, 17);
        b_.spot("centre first gallery", 100, kRise, 17);
        b_.spot("centre second gallery", 100, 2 * kRise, 36);
        b_.spot("centre second gallery front", 100, 2 * kRise, 17);
    }

    void roof() {
        b_.box(1, kTop, 1, kWide - 2, kTop, kThick - 2, "light_gray_concrete");
        for (int u = 4; u < kWide - 2; u += 6) {
            b_.box(u, kTop, 1, u, kTop, kThick - 2, "smooth_stone");
        }
        b_.ring(0, kTop + 1, 0, kWide - 1, kTop + 1, kThick - 1, "white_concrete");
        b_.ring(0, kTop + 2, 0, kWide - 1, kTop + 2, kThick - 1, "smooth_quartz_slab[type=bottom]");
        // The glass vault over the hall.
        const auto height = [](int v) {
            const double off = std::abs(v - 26.5) / 7.0;
            return static_cast<int>(std::lround(5.4 * std::sqrt(std::max(0.0, 1 - off * off))));
        };
        const BlockId rib = b_.id("white_concrete"), glass = b_.id("glass"), tint = b_.id("light_blue_stained_glass");
        for (int u = kVoidU0; u <= kVoidU1; ++u) {
            const bool end = u == kVoidU0 || u == kVoidU1;
            for (int v = kVoid0 - 1; v <= kVoid1 + 1; ++v) {
                if (v >= kVoid0 && v <= kVoid1) {
                    b_.put(u, kTop, v, air);
                }
                const int top = kTop + 1 + height(v), low = v < 27 ? kTop + 1 + height(v - 1) : kTop + 1 + height(v + 1);
                const bool foot = v == kVoid0 - 1 || v == kVoid1 + 1;
                for (int h = foot ? kTop + 1 : end ? kTop + 1 : std::min(top, low + 1); h <= top; ++h) {
                    b_.put(u, h, v, foot || u % 6 == 0 ? rib : (u % 6 == 3 ? tint : glass));
                }
            }
        }
        metro::roof_plant(b_, 2, 1, kMiddle - 16, 18, kTop, seed(1, 0, 0));
        metro::roof_plant(b_, kMiddle + 16, 1, kWide - 3, 18, kTop, seed(1, 0, 1));
        metro::roof_plant(b_, 2, 36, 140, kThick - 3, kTop, seed(1, 0, 2));
    }

    void dome() {
        const double cv = 26.5;
        const BlockId rib = b_.id("white_concrete"), glass = b_.id("glass"), tint = b_.id("light_blue_stained_glass"), gold = b_.id("gold_block");
        const auto away = [&](int u, int v) { return std::hypot(u - kMiddle, v - cv); };
        // A drum that rises above the vault, then the dome itself.
        constexpr int kDrum = 6;
        for (int v = static_cast<int>(cv) - kDome - 1; v <= static_cast<int>(cv) + kDome + 2; ++v) {
            for (int u = kMiddle - kDome - 1; u <= kMiddle + kDome + 1; ++u) {
                const double d = away(u, v);
                if (d > kDome + 0.6) {
                    continue;
                }
                const bool wall = d > kDome - 0.5;
                for (int h = kTop; h <= kTop + kDrum + 12; ++h) {
                    if (wall && h <= kTop + kDrum) {
                        const double angle = std::atan2(v - cv, u - kMiddle);
                        const bool post = std::abs(std::sin(angle * 8)) < 0.35;
                        b_.put(u, h, v, h == kTop || h == kTop + kDrum || post ? rib : tint);
                        continue;
                    }
                    const double up = h - (kTop + kDrum), round = std::hypot(d, up * 1.15);
                    if (up > 0 && round > kDome - 0.5 && round <= kDome + 0.6) {
                        const double angle = std::atan2(v - cv, u - kMiddle);
                        b_.put(u, h, v, d < 1.6 ? gold : std::abs(std::sin(angle * 4)) * d < 0.8 ? rib : glass);
                    } else if (round <= kDome - 0.5 || up <= 0) {
                        b_.put(u, h, v, air);
                    }
                }
            }
        }
        // A great lamp hangs in it.
        const int cu = kMiddle, v0 = 26;
        b_.box(cu, kTop + 1, v0, cu, kTop + kDrum + 9, v0, "iron_chain[axis=y]");
        for (int u = -3; u <= 3; ++u) {
            for (int v = -3; v <= 3; ++v) {
                const double r = std::hypot(u, v);
                if (r > 2.4 && r < 3.6) {
                    b_.put(cu + u, kTop, v0 + v, "sea_lantern");
                    b_.put(cu + u, kTop - 1, v0 + v, "white_stained_glass");
                } else if (u == 0 || v == 0) {
                    b_.put(cu + u, kTop, v0 + v, "smooth_quartz");
                }
            }
        }
    }

    // --- Shop fronts ---

    // The windows of one shop, seen from the hall: `front` is one block deep. Letters stand one block proud of the board.
    void shop_front(const Kit& front, const Brand& b, int door0, int door1, int first, int last) {
        const std::string board_block(b.board), accent(b.accent);
        const int w = front.width();
        for (int u = 0; u < w; ++u) {
            const bool open = u >= door0 && u <= door1, post = u == 0 || u == w - 1 || (u - door0 + 100) % 6 == 5;
            for (int h = 1; h <= 3; ++h) {
                front.put(u, h, 0, open ? "air" : post ? "white_concrete" : h == 1 && u % 4 == 1 ? accent : "glass");
            }
            for (int h = 4; h < kRise; ++h) {
                front.put(u, h, 0, board_block);
            }
            front.put(u, 4, 0, open ? "sea_lantern" : accent);
        }
        for (const int u : {door0 - 1, door1 + 1}) {
            if (u >= 0 && u < w) {
                front.box(u, 1, 0, u, 3, 0, board_block);
            }
        }
        const int wide = width_of(b.letters, Face::small);
        write(front, first + std::max(0, (last - first + 1 - wide) / 2), 5, -1, b.letters, Face::small, b.paint);
        front.spot(std::string(b.name) + " door", (door0 + door1) / 2, 0, 0);
    }

    void small_shops() {
        for (int level = 0; level < kLevels; ++level) {
            for (int side = 0; side < 2; ++side) {
                const Row& row = rows()[static_cast<std::size_t>(level)][static_cast<std::size_t>(side)];
                const int from = side == 0 ? 1 : kMiddle + 9, to = side == 0 ? kMiddle - 9 : kHallEnd - 1;
                int need = static_cast<int>(row.size()) - 1;
                std::vector<int> wide;
                for (const std::string_view name : row) {
                    wide.push_back(name == "toilets" ? 17 : std::max(11, width_of(brand(name).letters, Face::small) + 2));
                    need += wide.back();
                }
                int spare = to - from + 1 - need, u = from;
                for (std::size_t n = 0; n < row.size(); ++n) {
                    const int more = spare / static_cast<int>(row.size() - n);
                    spare -= more;
                    const int u1 = u + wide[n] + more - 1;
                    if (n + 1 < row.size()) {
                        b_.box(u1 + 1, level * kRise + 1, 1, u1 + 1, level * kRise + kRise - 1, kShopWall, "white_concrete");
                    }
                    if (row[n] == "toilets") {
                        toilets(u, u1, level);
                    } else {
                        small_shop(brand(row[n]), u, u1, level);
                    }
                    u = u1 + 2;
                }
            }
        }
    }

    void small_shop(const Brand& b, int u0, int u1, int level) {
        const Kit floor = b_.raised(level * kRise);
        const Kit front = floor.part(u0, kShopWall, u1, kShopWall, 2), room = floor.part(u0, 1, u1, kShopWall - 1, 2);
        const int w = room.width(), door = seed(u0, level, 7) % 2 == 0 ? w / 3 : w - 1 - w / 3;
        const Shop shop{room, b, seed(u0, level, 3), notices()};
        fit_small(shop, door, 7);
        shop_front(front, b, door - 1, door + 1, 0, w - 1);
        room.spot(std::string(b.name), door, 0, 1);
    }

    void toilets(int u0, int u1, int level) {
        const Kit floor = b_.raised(level * kRise);
        const Kit front = floor.part(u0, kShopWall, u1, kShopWall, 2), room = floor.part(u0, 1, u1, kShopWall - 1, 2);
        const int w = room.width(), d = room.depth(), middle = w / 2;
        room.box(0, 0, 0, w - 1, 0, d - 1, "light_gray_concrete");
        hang_ceiling(room, 0, 0, w - 1, d - 1, 7, "white_concrete", 4);
        // Women on the left, men on the right, and one for everybody with a wide door between.
        front.box(0, 1, 0, w - 1, kRise - 1, 0, "cyan_terracotta");
        room.box(middle - 3, 1, 0, middle - 3, 6, d - 1, "white_concrete");
        room.box(middle + 3, 1, 0, middle + 3, 6, d - 1, "white_concrete");
        for (const int u : {2, middle, w - 3}) {
            front.clear(u, 1, 0, u, 2, 0);
            front.door(u, 1, 0, Side::back, u == middle ? "birch" : u == 2 ? "cherry" : "spruce");
            front.put(u, 3, 0, "sea_lantern");
            room.spot("centre toilets", u, 0, 1);
        }
        write(front, middle - 3, 5, -1, "WC", Face::small, "white_concrete");
        for (const bool left : {true, false}) {
            const int a = left ? 0 : middle + 4, b = left ? middle - 4 : w - 1;
            for (int u = a; u <= b; u += 2) {
                room.put(u, 1, d - 1, room.stairs("quartz", Side::back));  // seats, with a partition between
                if (u + 1 <= b) {
                    room.box(u + 1, 1, d - 3, u + 1, 2, d - 1, "cyan_terracotta");
                }
            }
            const int wash = left ? 0 : w - 1;
            for (int v = 3; v <= 7; v += 2) {
                room.put(wash, 1, v, "cauldron");
                room.put(wash, 2, v, "light_blue_stained_glass_pane");
            }
        }
        room.put(middle, 1, d - 1, room.stairs("quartz", Side::back));
        room.put(middle - 2, 1, 5, "cauldron");
    }

    void anchors() {
        for (const Anchor& a : kAnchors) {
            const Brand& b = brand(a.name);
            const Kit floor = b_.raised(a.level * kRise);
            const Kit front = floor.part(a.u0, kAnchorWall, a.u1, kAnchorWall), room = floor.part(a.u0, kAnchorWall + 1, a.u1, kThick - 2);
            const Shop shop{room, b, seed(a.u0, a.level, 5), notices()};
            constexpr int kDoor0 = 3, kDoor1 = 12;
            if (b.trade == Trade::supermarket) {
                const bool aldi = b.name == "ALDI";
                fit_supermarket(shop, {.door0 = kDoor0, .door1 = kDoor1, .high = 9, .deli = !aldi, .bakery = !aldi, .special_buys = aldi});
            } else if (b.trade == Trade::electronics) {
                fit_electronics(shop, {.door0 = kDoor0, .door1 = kDoor1, .high = 9});
            } else {
                fit_store(shop, {.door0 = kDoor0, .door1 = kDoor1, .high = 9, .level = a.level});
            }
            shop_front(front, b, kDoor0, kDoor1, kDoor1 + 1, front.width() - 1);
        }
    }

    // Myer closes the end of the hall and David Jones the back left corner. Both have stairs of their own.
    void stores() {
        const Kit myer = b_.part(kHallEnd + 1, 1, kWide - 2, kThick - 2, 1), myer_front = b_.part(kHallEnd, 1, kHallEnd, kThick - 2, 1);
        const Kit jones = b_.part(1, kAnchorWall + 1, kStoreU1, kThick - 2), jones_front = b_.part(1, kAnchorWall, kStoreU1, kAnchorWall);
        for (int level = 0; level < kLevels; ++level) {
            const int h = level * kRise;
            store_floor(myer.raised(h), myer_front.raised(h), brand("Myer"), level, myer.width() - 1 - 37, 20);
            store_floor(jones.raised(h), jones_front.raised(h), brand("David Jones"), level, 6, 8);
        }
    }

    void store_floor(const Kit& room, const Kit& front, const Brand& b, int level, int stairs_u, int stairs_v) {
        const bool myer = b.name == "Myer";
        // For Myer only the part of its front at the hall's end is seen.
        const int from = myer ? kThick - 2 - kWalk1 : 0, to = myer ? kThick - 2 - kWalk0 : room.width() - 1;
        const int middle = (from + to) / 2;
        const Shop shop{room, b, seed(level, 1, myer ? 1 : 2), notices()};
        fit_store(shop, {.door0 = middle - 3, .door1 = middle + 3, .high = 9, .level = level, .tills = false, .keep_u0 = stairs_u - 2, .keep_v0 = stairs_v - 3, .keep_u1 = stairs_u + 11, .keep_v1 = stairs_v + kRise + 3});
        for (int u = from; u <= to; ++u) {
            for (int h = 1; h < kRise; ++h) {
                const bool pillar = (u - from) % 6 == 0;
                front.put(u, h, 0, h >= 4 ? b.board : pillar ? "smooth_quartz" : "glass");
            }
            front.put(u, 4, 0, "gold_block");
        }
        front.clear(middle - 3, 1, 0, middle + 3, 3, 0);
        const int wide = width_of(b.letters, Face::small);
        if (wide <= to - from + 1) {
            write(front, middle - wide / 2, 5, -1, b.letters, Face::small, b.paint);
        } else {
            write(front, middle - 9, 5, -1, "D", Face::small, b.paint);
            write(front, middle - 1, 5, -1, "J", Face::small, b.paint);
        }
        front.spot(std::string(b.name) + " door", middle, 0, 0);
        room.spot(std::string(b.name) + " floor", middle, 0, 1);
        // Two flights side by side, one from each floor to the next; they start at opposite ends.
        if (level + 1 < kLevels) {
            const bool back = level % 2 == 0;
            const int u = stairs_u + (back ? 0 : 5), v = back ? stairs_v : stairs_v + kRise - 1;
            room.clear(u, kRise, stairs_v, u + 3, kRise, stairs_v + kRise - 1);
            escalator(room, u, 0, v, back ? Side::back : Side::front, kRise);
        }
        if (level > 0) {
            // Glass round the hole that the stairs come up through.
            const bool back = level % 2 == 1;
            const int u = stairs_u + (back ? 0 : 5), low = back ? stairs_v - 1 : stairs_v + kRise;
            for (int a = -1; a <= 4; ++a) {
                room.put(u + a, 1, low, "glass_pane");
            }
            for (int c = stairs_v; c < stairs_v + kRise; ++c) {
                room.put(u - 1, 1, c, "glass_pane");
                room.put(u + 4, 1, c, "glass_pane");
            }
        }
    }

    // --- Food and films ---

    void food_court() {
        const Kit floor = b_.raised(2 * kRise);
        const int v0 = kAnchorWall, v1 = kThick - 2;
        floor.box(kFoodU0, 0, v0, kFoodU1, 0, v1, "birch_planks");
        floor.clear(kFoodU0, 1, v0, kFoodU1, kRise - 1, v1);
        hang_ceiling(floor, kFoodU0, v0, kFoodU1, v1, 9, "white_concrete", 6);
        for (int u = kFoodU0 + 3; u < kFoodU1; u += 6) {  // timber slats
            for (int v = v0; v <= v1; v += 2) {
                floor.put(u, 8, v, floor.axis("stripped_spruce_log", Side::back));
            }
        }
        // Counters on three sides. Each is a kit with its front towards the tables.
        constexpr int kKitchen = 8;
        const auto counter = [&](const Kit& room, std::string_view name) {
            const Brand& b = brand(name);
            const int w = room.width(), d = room.depth();
            fit_small({room, b, seed(static_cast<int>(name.size()), w, 9), notices()}, w / 2, 9);
            for (int u = 0; u < w; ++u) {
                room.box(u, 4, 0, u, 8, 0, std::string(b.board));
                room.put(u, 3, 0, u % 3 == 1 ? "sea_lantern" : "air");
            }
            const int wide = width_of(b.letters, Face::small);
            write(room, (w - wide) / 2, 4, -1, b.letters, Face::small, b.paint);
            for (const int u : {-1, w}) {
                room.box(u, 1, 0, u, 8, d - 1, "white_concrete");
            }
        };
        counter(floor.part(kFoodU0 + 1, v1 - kKitchen + 1, kFoodU0 + 21, v1), "Boost Juice");
        counter(floor.part(kFoodU0 + 23, v1 - kKitchen + 1, kFoodU1 - 1, v1), "La Porchetta");
        counter(floor.part(kFoodU0, v0 + 2, kFoodU0 + kKitchen - 1, v0 + 14, 3), "KFC");
        counter(floor.part(kFoodU1 - kKitchen + 1, v0 + 1, kFoodU1, v0 + 27, 1), "Noodle Box");
        // Tables for four in the middle.
        static constexpr std::array kTops{"white_carpet", "orange_carpet", "lime_carpet"};
        for (int v = v0 + 4; v <= v1 - kKitchen - 5; v += 5) {
            for (int u = kFoodU0 + kKitchen + 4; u <= kFoodU1 - kKitchen - 6; u += 5) {
                const std::string wood = (u + v) % 2 == 0 ? "birch" : "spruce";
                floor.furnish(u, 1, v, floor.stairs(wood, Side::left));
                floor.furnish(u + 1, 1, v, wood + "_fence");
                floor.furnish(u + 1, 2, v, kTops[seed(u, 1, v) % kTops.size()]);
                floor.furnish(u + 2, 1, v, floor.stairs(wood, Side::right));
            }
        }
        planter(floor, kFoodU0 + kKitchen + 2, v0, kFoodU0 + kKitchen + 9, v0 + 1, 0, "smooth_quartz", seed(4, 4, 4));
        planter(floor, kFoodU1 - kKitchen - 9, v0, kFoodU1 - kKitchen - 2, v0 + 1, 0, "smooth_quartz", seed(4, 4, 5));
        floor.spot("centre food court", (kFoodU0 + kFoodU1) / 2, 0, v0 + 2);
    }

    // A foyer with a bar for tickets, and one hall whose seats climb towards the back.
    void cinema() {
        const Kit floor = b_.raised(2 * kRise);
        const Brand& b = brand("Village Cinemas");
        const Kit front = floor.part(kFilmU0, kAnchorWall, kFilmU1, kAnchorWall), room = floor.part(kFilmU0, kAnchorWall + 1, kFilmU1, kThick - 2);
        const int w = room.width(), d = room.depth(), middle = w / 2;
        constexpr int kFoyer = 9, kHigh = 9;
        room.box(0, 0, 0, w - 1, 0, d - 1, "red_wool");
        room.box(0, 0, 0, w - 1, 0, kFoyer - 1, "black_terracotta");
        hang_ceiling(room, 0, 0, w - 1, kFoyer - 1, kHigh, "black_concrete", 3);
        room.box(0, 1, kFoyer, w - 1, kHigh, kFoyer, "black_concrete");
        for (int u = 6; u <= 20; ++u) {
            room.put(u, 1, 5, u % 2 == 0 ? "red_concrete" : "yellow_concrete");
            if (u % 5 != 2) {
                room.put(u, 2, 5, "glass");  // popcorn
            }
            room.put(u, 4, kFoyer, u % 5 == 1 ? "yellow_concrete" : "white_concrete");
            room.put(u, 5, kFoyer, u % 5 == 1 ? "yellow_concrete" : "light_blue_concrete");
        }
        const Shop shop{room, b, seed(6, 6, 6), notices()};
        shop.till("ticket desk", 7, 6, 7, 4);
        shop.till("snack bar", 17, 6, 17, 4);
        for (const int u : {25, 26, 27}) {
            room.furnish(u, 1, 2, room.stairs("red_wool", Side::front));
        }
        // The hall: rows of seats that step up, with aisles on both sides, and the screen on the back wall.
        room.box(0, 1, kFoyer + 1, 0, kHigh, d - 1, "black_wool");
        room.box(w - 1, 1, kFoyer + 1, w - 1, kHigh, d - 1, "black_wool");
        room.box(0, kHigh, kFoyer + 1, w - 1, kHigh, d - 1, "black_wool");
        const int screen = d - 1;
        room.box(3, 2, screen, w - 4, 7, screen, "white_concrete");
        for (int u = 4; u < w - 4; ++u) {  // a sunset over the sea
            for (int h = 2; h <= 7; ++h) {
                const bool sun = std::hypot(u - middle, h - 4) < 2.4;
                room.put(u, h, screen, h <= 3 ? "blue_concrete" : sun ? "yellow_concrete" : h <= 5 ? "orange_concrete" : "magenta_concrete");
            }
        }
        constexpr int kRows = 5;
        for (int row = 0; row < kRows; ++row) {
            const int v = kFoyer + 4 + row * 3, high = kRows - 1 - row;
            for (int c = v; c < v + 3; ++c) {
                room.box(1, 0, c, w - 2, high, c, "black_terracotta");
            }
            for (int u = 4; u < w - 4; ++u) {
                if (std::abs(u - middle) > 1) {
                    room.put(u, high + 1, v + 1, room.stairs("red_wool", Side::front));
                }
            }
            for (const int u : {1, w - 2}) {
                room.put(u, high, v + 1, "sea_lantern");
            }
        }
        for (int i = 0; i < kRows - 1; ++i) {  // steps up to the last row, by the door
            room.box(1, 0, kFoyer + 1, w - 2, 0, kFoyer + 3, "black_terracotta");
            for (int c = kFoyer + 1; c <= kFoyer + 3; ++c) {
                room.box(5 + i, 1, c, w - 2, i + 1, c, "black_terracotta");
            }
        }
        for (int row = 0; row < kRows - 1; ++row) {  // and down again to the screen
            const int c = kFoyer + 4 + row * 3 + 2, high = kRows - 1 - row;
            for (int u = middle - 1; u <= middle + 1; ++u) {
                room.put(u, high, c, room.stairs("polished_blackstone", Side::front));
            }
        }
        room.clear(2, 1, kFoyer, 4, 3, kFoyer);
        room.spot("cinema hall", middle, 0, d - 3);
        room.spot("cinema foyer", middle, 0, 2);
        shop_front(front, b, middle - 3, middle + 3, 0, w - 1);
        // The hall stands above the roof as well.
        const int u0 = kFilmU0 + 2, u1 = kFilmU1 - 2, v0 = kAnchorWall + 10, v1 = kThick - 2;
        b_.ring(u0, kTop + 1, v0, u1, kTop + 7, v1, "gray_concrete");
        b_.box(u0, kTop + 8, v0, u1, kTop + 8, v1, "smooth_stone_slab[type=bottom]");
        for (int u = u0; u <= u1; u += 4) {
            b_.box(u, kTop + 1, v0 - 1, u, kTop + 7, v0 - 1, "black_concrete");
            b_.box(u, kTop + 1, v1 + 1, u, kTop + 7, v1 + 1, "black_concrete");
        }
    }

    // --- In the hall ---

    void moving_stairs() {
        // Two ramps for trolleys from each level to the next at the car park's end, side by side.
        for (int level = 0; level + 1 < kLevels; ++level) {
            for (const int v : {21, 28}) {
                travelator(b_, kVoidU0, level * kRise, v, Side::right, kRise);
            }
        }
        // Two groups of moving stairs: up to the first bridge, then on from there the other way.
        for (const int u : {46, 132}) {
            for (int side = 0; side < 2; ++side) {
                escalator(b_, u, 0, kVoid0 + side * 3, Side::right, kRise);
            }
            escalator(b_, u + kRise - 1, kRise, kVoid1 - 4, Side::left, kRise);
        }
        // Openings in the glass where the moving stairs and ramps arrive or leave.
        for (int level = 1; level < kLevels; ++level) {
            const int h = level * kRise + 1;
            for (const int v : {22, 23, 24, 29, 30, 31}) {
                b_.put(kVoidU0 + 2 * kRise, h, v, air);
                if (level + 1 < kLevels) {
                    b_.put(kVoidU0 - 1, h, v, air);
                }
            }
        }
        for (const int u : {46, 132}) {
            for (const int v : {22, 23, 25, 26}) {
                b_.put(u + kRise, kRise + 1, v, air);
            }
            for (const int v : {29, 30}) {
                b_.put(u + kRise, kRise + 1, v, air);
                b_.put(u - 1, 2 * kRise + 1, v, air);
            }
        }
        for (const int u : {66, 110}) {
            lift(b_, u, kVoid1 + 1 - 1, Side::back, {0, kRise, 2 * kRise}, kTop - 1);
            for (int level = 0; level < kLevels; ++level) {
                b_.spot("centre lift", u + 1, level * kRise, kVoid1 + 3);
            }
        }
    }

    void furnish_hall() {
        // Under the dome: the information desk in a ring of light, with four trees.
        const int cu = kMiddle, cv = 26;
        for (int v = -3; v <= 3; ++v) {
            for (int u = -3; u <= 3; ++u) {
                const double r = std::hypot(u, v);
                if (r > 2.3 && r < 3.7 && !(v == 3 && std::abs(u) <= 0)) {
                    b_.put(cu + u, 1, cv + v, (u + v) % 2 == 0 ? "smooth_quartz" : "sea_lantern");
                }
                if (r > 3.7 || (r > 5)) {
                    continue;
                }
                b_.put(cu + u, 0, cv + v, "blue_concrete");
            }
        }
        b_.put(cu - 1, 2, cv - 3, "black_stained_glass_pane");
        b_.spot("work: Centre information", cu, 0, cv - 2);
        b_.spot("queue: Centre information", cu, 0, cv - 4);
        const auto indoor_tree = [&](int u, int v) {
            b_.ring(u - 1, 1, v - 1, u + 1, 1, v + 1, "smooth_quartz");
            b_.put(u, 0, v, "dirt");
            b_.put(u, 1, v, "moss_block");
            b_.palm(u, v, seed(u, 9, v), 1);
        };
        for (const int u : {cu - 9, cu + 9}) {
            for (const int v : {23, 30}) {
                indoor_tree(u, v);
            }
        }
        // A fountain, coffee, seats and plants down the middle.
        const auto pool = [&](int u0, int u1) {
            b_.ring(u0, 1, 24, u1, 1, 29, "smooth_quartz");
            b_.box(u0 + 1, 1, 25, u1 - 1, 1, 28, "water[level=0]");
            for (int u = u0 + 2; u < u1; u += 3) {
                b_.put(u, 0, 26, "sea_lantern");
                b_.put(u, 0, 27, "sea_lantern");
            }
        };
        pool(cu + 13, cu + 19);
        kiosk(74, "Coffee Club");
        kiosk(123, "Coffee Club");
        for (const int u : {34, 41, 60, 115, 149, 156, 163}) {
            for (const int v : {23, 28}) {
                planter(b_, u, v, u + 3, v + 1, 0, "smooth_quartz", seed(u, 2, v));
                for (int i = 0; i < 4; ++i) {
                    b_.furnish(u + i, 1, v - 1, b_.stairs("birch", Side::back));
                    b_.furnish(u + i, 1, v + 2, b_.stairs("birch", Side::front));
                }
            }
        }
        // Children play on a soft floor by the toy-coloured hills.
        for (int v = 22; v <= 31; ++v) {
            for (int u = 167; u <= 178; ++u) {
                static constexpr std::array kSoft{"lime_wool", "light_blue_wool", "yellow_wool", "orange_wool"};
                b_.put(u, 0, v, kSoft[static_cast<std::size_t>((u / 3 + v / 3) % 4)]);
                const bool edge = v == 22 || v == 31 || u == 178;
                if (edge && u % 4 != 1) {
                    b_.put(u, 1, v, "birch_fence");
                }
            }
        }
        for (const auto& [u, v, size] : {std::tuple{170, 25, 2}, std::tuple{175, 28, 1}, std::tuple{174, 24, 1}}) {
            for (int a = -size; a <= size; ++a) {
                for (int c = -size; c <= size; ++c) {
                    const int high = size + 1 - std::max(std::abs(a), std::abs(c));
                    for (int h = 1; h <= high; ++h) {
                        b_.put(u + a, h, v + c, h % 2 == 0 ? "red_wool" : "purple_wool");
                    }
                }
            }
        }
        b_.spot("centre play area", 172, 0, 29);
        // Pots along the galleries, and long lamps over the open middle.
        for (int level = 1; level < kLevels; ++level) {
            for (int u = 10; u < kHallEnd - 4; u += 12) {
                for (const int v : {kVoid0 - 2, kVoid1 + 2}) {
                    b_.furnish(u + 4, level * kRise + 1, v, "potted_azalea_bush");
                    if (u % 24 == 10) {
                        b_.furnish(u + 6, level * kRise + 1, v, b_.stairs("birch", v < 26 ? Side::back : Side::front));
                        b_.furnish(u + 7, level * kRise + 1, v, b_.stairs("birch", v < 26 ? Side::back : Side::front));
                    }
                }
            }
        }
        for (int u = 20; u < kVoidU1; u += 12) {
            if (std::abs(u - kMiddle) <= kDome + 1) {
                continue;
            }
            for (const int v : {26}) {
                b_.box(u, kTop + 1, v, u, kTop + 5, v, "iron_chain[axis=y]");
                for (int a = -2; a <= 2; ++a) {
                    b_.put(u + a, kTop, v, "sea_lantern");
                }
            }
        }
    }

    // Coffee under a small roof, with somebody in the middle and stools around.
    void kiosk(int u, std::string_view name) {
        const Brand& b = brand(name);
        const int v = 24;
        b_.box(u, 0, v, u + 5, 0, v + 4, "birch_planks");
        for (int a = 0; a <= 5; ++a) {
            for (int c = 0; c <= 4; ++c) {
                const bool edge = a == 0 || a == 5 || c == 0 || c == 4;
                if (edge && !(a == 5 && c == 2)) {
                    b_.put(u + a, 1, v + c, a % 2 == 0 ? "stripped_spruce_wood[axis=y]" : "dark_oak_planks");
                }
                b_.put(u + a, 4, v + c, edge ? std::string(b.board) : c == 2 && a % 2 == 1 ? "sea_lantern" : "smooth_quartz");
            }
        }
        for (const int a : {0, 5}) {
            for (const int c : {0, 4}) {
                b_.box(u + a, 2, v + c, u + a, 3, v + c, "dark_oak_fence");
            }
        }
        b_.put(u + 1, 2, v, "brewing_stand[has_bottle_0=false,has_bottle_1=false,has_bottle_2=false]");
        b_.put(u + 4, 2, v, "cake[bites=0]");
        b_.put(u + 2, 2, v + 4, "flower_pot");
        const Shop shop{b_, b, seed(u, 3, 3), notices()};
        shop.till("kiosk", u + 2, v + 1, u + 2, v - 1);
        shop.till("kiosk", u + 3, v + 3, u + 3, v + 5);
    }

    // --- The way in and the outside walls ---

    void way_in() {
        const int u0 = kMiddle - 8, u1 = kMiddle + 8;
        // Open to the roof, with glass at its end and glass walls to both sides.
        for (int level = 1; level < kLevels; ++level) {
            b_.clear(u0 + 1, level * kRise, 1, u1 - 1, level * kRise, kShopWall - 1);
        }
        for (const int u : {u0, u1}) {
            b_.box(u, 1, 1, u, kTop - 1, kShopWall, "smooth_quartz");
            for (int v = 3; v < kShopWall; v += 4) {
                b_.box(u, 1, v, u, kTop - 1, v, "stripped_oak_wood[axis=y]");
            }
        }
        for (int level = 0; level < kLevels; ++level) {
            const int h = level * kRise;
            b_.clear(u0 + 1, h + 1, kShopWall, u1 - 1, h + kRise - 1, kShopWall);
            if (level > 0) {
                b_.box(u0 + 1, h, kShopWall, u1 - 1, h, kShopWall, "smooth_quartz");
                b_.box(u0 + 1, h + 1, kShopWall, u1 - 1, h + 1, kShopWall, "glass_pane");
            }
        }
        for (int u = u0 + 1; u < u1; ++u) {
            for (int v = 1; v < kShopWall; ++v) {
                b_.put(u, 0, v, std::abs(u - kMiddle) < 2 ? "smooth_quartz" : (u + v) % 4 == 0 ? "light_gray_concrete" : "polished_diorite");
                b_.put(u, kTop, v, v % 4 == 0 || (u - kMiddle) % 4 == 0 ? "white_concrete" : "glass");
            }
            for (int h = 1; h <= kTop; ++h) {
                const bool beam = (u - kMiddle) % 4 == 0 || h % 5 == 0;
                b_.put(u, h, 0, beam ? "white_concrete" : "light_blue_stained_glass");
            }
        }
        for (const int v : {4, 10}) {
            for (int u = u0 + 3; u < u1; u += 5) {
                b_.put(u, kTop, v, "sea_lantern");
                b_.put(u, 0, v, "sea_lantern");
            }
        }
        // Three pairs of sliding doors, standing open.
        for (const int door : {-6, -2, 2, 6}) {
            b_.clear(kMiddle + door - 1, 1, 0, kMiddle + door + 1, 3, 0);
            b_.box(kMiddle + door - 1, 4, 0, kMiddle + door + 1, 4, 0, "sea_lantern");
        }
        // The portal: a tall frame that stands well out from the front, with the centre's name on top.
        const BlockId frame = b_.id("white_concrete"), inner = b_.id("stripped_oak_wood[axis=y]");
        for (int out = 1; out <= 4; ++out) {
            for (const int side : {-1, 1}) {
                b_.box(kMiddle + side * 10, 1, -out, kMiddle + side * 10, kTop + 3, -out, frame);
                b_.box(kMiddle + side * 9, 1, -out, kMiddle + side * 9, kTop + 1, -out, inner);
            }
            b_.box(kMiddle - 10, kTop + 2, -out, kMiddle + 10, kTop + 3, -out, frame);
            b_.box(kMiddle - 8, kTop + 1, -out, kMiddle + 8, kTop + 1, -out, b_.axis("stripped_oak_log", Side::right));
            b_.box(kMiddle - 8, 6, -out, kMiddle + 8, 6, -out, out % 2 == 0 ? "smooth_quartz" : "white_stained_glass");
        }
        for (int u = kMiddle - 6; u <= kMiddle + 6; u += 4) {
            b_.put(u, 6, -2, "sea_lantern");
            b_.put(u, kTop + 1, -2, "sea_lantern");
        }
        const int wide = width_of("CHADSTONE", Face::large);
        b_.box(kMiddle - wide / 2 - 2, kTop + 4, -2, kMiddle + wide / 2 + 2, kTop + 4, -2, "gray_concrete");
        for (int u = kMiddle - wide / 2; u <= kMiddle + wide / 2; u += 13) {
            b_.box(u, kTop + 1, -1, u, kTop + 11, -1, "iron_bars");
            b_.box(u, kTop + 3, -2, u, kTop + 3, -1, "gray_concrete");
        }
        write(b_, kMiddle - wide / 2, kTop + 5, -2, "CHADSTONE", Face::large, "red_concrete");
        b_.spot("centre main entrance", kMiddle - 2, 0, 0);
        b_.spot("centre entrance hall", kMiddle, 0, 8);
    }

    // One outside wall, in stretches of different make. `skip` says where something else stands.
    template <typename Skip>
    void outer_wall(const Kit& wall, int length, int height, std::uint64_t own, Skip skip) {
        int kind = static_cast<int>(own % 4), end = 0;
        for (int u = 0; u < length; ++u) {
            if (u >= end) {
                kind = (kind + 1 + static_cast<int>(hash_at(own, u, 0, 0) % 2)) % 4;
                end = u + 14 + static_cast<int>(hash_at(own, u, 1, 0) % 14);
            }
            const bool joint = u == 0 || u == length - 1 || u + 1 >= end;
            for (int h = 1; h <= height; ++h) {
                if (skip(u, h)) {
                    continue;
                }
                if (h <= 2) {
                    wall.put(u, h, 0, "polished_andesite");
                    wall.put(u, h, -1, joint || h == 1 ? "polished_andesite" : "air");
                    continue;
                }
                if (joint) {
                    wall.put(u, h, 0, "white_concrete");
                    wall.put(u, h, -1, "smooth_quartz");
                    continue;
                }
                if (h == height || h == height - 1) {
                    wall.put(u, h, 0, "white_concrete");
                    wall.put(u, h, -1, h == height ? "white_concrete" : "air");
                    continue;
                }
                switch (kind) {
                    case 0:  // pale panels with grooves
                        wall.put(u, h, 0, h % 5 == 0 ? "light_gray_concrete" : u % 7 == 0 ? "light_gray_concrete" : "white_concrete");
                        wall.put(u, h, -1, h % 5 == 0 ? "smooth_quartz_slab[type=top]" : "air");
                        break;
                    case 1:  // timber battens
                        wall.put(u, h, 0, "brown_terracotta");
                        wall.put(u, h, -1, u % 2 == 0 ? "stripped_spruce_wood[axis=y]" : "air");
                        break;
                    case 2:  // brick with tall slits
                        wall.put(u, h, 0, u % 5 == 2 && h > 5 && h < height - 3 && h % 10 != 0 ? "light_blue_stained_glass" : "bricks");
                        wall.put(u, h, -1, u % 5 == 0 ? "bricks" : h == 5 ? "smooth_quartz_slab[type=bottom]" : "air");
                        break;
                    default:  // green: plants in troughs up the wall
                        wall.put(u, h, 0, "green_terracotta");
                        wall.put(u, h, -1, h % 6 == 3 ? "stripped_oak_wood[axis=y]" : h % 6 == 4 || (h % 6 == 5 && hash_at(own, u, h, 5) % 3 != 0) ? "azalea_leaves[persistent=true]" : "air");
                        break;
                }
            }
        }
    }

    // The boards on the front, each two blocks out from the wall.
    struct Sign {
        std::string_view name;
        int middle, h;
    };

    void front() {
        const auto entrance = [](int u, int) { return std::abs(u - kMiddle) <= 10; };
        outer_wall(b_, kWide, kTop, seed(2, 0, 0), entrance);
        constexpr std::array kSigns{Sign{"Coles", 20, 5}, Sign{"Kmart", 58, 5}, Sign{"Target", 22, 18}, Sign{"ALDI", 60, 18}, Sign{"Woolworths", 138, 5},
                                    Sign{"Big W", 118, 18}, Sign{"JB Hi-Fi", 160, 18}, Sign{"Myer", 203, 14}};
        for (const Sign& sign : kSigns) {
            hang_board(b_, sign);
        }
        // Awnings between the piers keep the rain off the footpath.
        for (int u = 1; u < kWide - 1; ++u) {
            if (!entrance(u, 0)) {
                b_.put(u, 4, -1, "white_concrete");
                b_.put(u, 4, -2, u % 6 == 0 ? "sea_lantern" : "smooth_quartz_slab[type=top]");
                b_.put(u, 4, -3, "white_concrete_slab[type=top]");
            }
        }
    }

    void hang_board(const Kit& wall, const Sign& sign) {
        const Brand& b = brand(sign.name);
        const int wide = width_of(b.letters, Face::large), half = wide / 2;
        board(wall, sign.middle, sign.h, -2, b.letters, Face::large, b.board, b.board);
        write(wall, sign.middle - half, sign.h + 1, -3, b.letters, Face::large, b.paint);
        for (const int u : {sign.middle - half, sign.middle, sign.middle + half}) {  // brackets
            wall.box(u, sign.h + 1, -1, u, sign.h + 7, -1, "iron_block");
        }
        for (int u = sign.middle - half; u <= sign.middle + half; u += 5) {
            wall.put(u, sign.h + 9, -2, "sea_lantern");
        }
    }

    void back_and_sides() {
        const Kit back = b_.part(0, kThick - 1, kWide - 1, kThick - 1, 2);
        const Kit east = b_.part(kWide - 1, 0, kWide - 1, kThick - 1, 3), west = b_.part(0, 0, 0, kThick - 1, 1);
        outer_wall(back, kWide, kTop, seed(2, 0, 1), [](int, int) { return false; });
        outer_wall(east, kThick, kTop, seed(2, 0, 2), [](int, int) { return false; });
        // On the car park's side the hall ends in glass, with a way out on the levels of the first, third and fifth deck.
        const auto hall_end = [](int u, int) { return u >= kThick - 1 - kWalk1 && u <= kThick - 1 - kWalk0; };
        outer_wall(west, kThick, kTop, seed(2, 0, 3), hall_end);
        for (int v = kWalk0; v <= kWalk1; ++v) {
            for (int h = 1; h <= kTop; ++h) {
                b_.put(0, h, v, h % kRise == 0 || h % kRise == 5 || (v - kWalk0) % 6 == 5 ? "white_concrete" : "light_blue_stained_glass");
            }
        }
        for (int level = 0; level < kLevels; ++level) {
            b_.clear(0, level * kRise + 1, 24, 0, level * kRise + 3, 29);
        }
        hang_board(back, {"Woolworths", kWide - 1 - 150, 17});
        hang_board(back, {"Coles", kWide - 1 - 62, 17});
        hang_board(east, {"Myer", kThick / 2, 15});
        // Docks: one for each large shop on the ground, with a roller door, a bumper and a lamp.
        for (const int u : {18, 63, 106, 152, 202}) {
            const int at = kWide - 1 - u;
            back.box(at - 9, 1, -4, at + 9, 1, -2, "smooth_stone");
            back.box(at - 9, 1, -5, at + 9, 1, -5, "black_concrete");
            back.box(at - 10, 7, -5, at + 10, 7, -1, "light_gray_concrete");
            for (const int door : {-6, 6}) {
                back.box(at + door - 2, 2, -1, at + door + 2, 5, -1, "light_gray_concrete");
                for (int h = 2; h <= 5; h += 2) {
                    back.box(at + door - 2, h, -1, at + door + 2, h, -1, "gray_concrete");
                }
                back.put(at + door, 7, -3, "sea_lantern");
            }
            back.clear(at, 2, -1, at, 3, -1);
            back.clear(at, 1, 0, at, 3, 0);
            back.door(at, 2, 0, Side::back, "spruce");
            back.put(at, 1, 0, "smooth_stone");
            back.clear(at, 1, 1, at, 3, 3);
            back.put(at, 1, 1, back.stairs("smooth_quartz", Side::front));  // one step down into the store room
            for (int i = 0; i < 3; ++i) {
                back.put(at - 3 + i, 2, -2, i % 2 == 0 ? "barrel[facing=up,open=false]" : "hay_block[axis=y]");
            }
            back.spot("loading dock", at + 2, 1, -3);
        }
    }

    // --- The car park ---

    void car_park() {
        const Kit c = s_.part(kCarsU0, kCarsV0, kCarsU1, kCarsV1);
        const int w = c.width(), d = c.depth();
        static constexpr std::array kPaint{"red", "blue", "lime", "orange", "purple"};
        constexpr int kRampU = 36, kCoreU = 43;
        const int link = kHouseV + 24 - kCarsV0;            // the first row of the way across
        const int ramp = link - 12, core0 = link - 10, core1 = link + 24;
        const Mix floor = w_.mix({{"light_gray_concrete", 9}, {"smooth_stone", 1}});
        const BlockId white = c.id("white_concrete");
        for (int deck = 0; deck < kDecks; ++deck) {
            const int h = deck * kDeck;
            const std::string paint = kPaint[static_cast<std::size_t>(deck)];
            c.box(0, h, 0, w - 1, h, d - 1, floor);
            if (deck > 0) {
                c.ring(0, h, 0, w - 1, h + 1, d - 1, white);
            }
            // Bays along four rows, noses in, with an aisle between each two.
            for (int v = 9; v + 4 < d - 9; v += 4) {
                for (const int u : {1, 13, 18, 30}) {
                    if (u != 30 || v < ramp - 8 || v > core1) {
                        c.box(u, h, v, u + 4, h, v, white);
                    }
                }
            }
            for (int v = 14; v < d - 10; v += 12) {
                for (const int u : {9, 26}) {
                    c.box(u, h, v, u, h, v + 4, white);  // arrows
                    for (const int side : {-1, 1}) {
                        c.put(u + side, h, v + 3, white);
                        c.put(u + 2 * side, h, v + 2, white);
                    }
                }
            }
            // The level's number on the ground where people come out, and a band of its colour round the pillars.
            for (int v = 9; v < d - 5; v += 12) {
                for (const int u : {1, 17, 35}) {
                    if (deck + 1 < kDecks) {
                        c.box(u, h + 1, v, u, h + kDeck - 1, v, white);
                        c.put(u, h + 2, v, paint + "_concrete");
                    } else if (u == 17) {
                        c.box(u, h + 1, v, u, h + 4, v, "iron_bars");
                        c.put(u, h + 5, v, "sea_lantern");
                    }
                }
            }
            if (deck > 0) {  // lamps in this floor light the deck below
                for (int v = 3; v < d - 1; v += 6) {
                    for (const int u : {7, 11, 24, 28, 40, 48}) {
                        if (u < kCoreU || v < core0 - 1 || v > core1 + 1) {
                            c.put(u, h, v, "sea_lantern");
                        }
                    }
                }
            }
            c.box(24, h, link - 1, 30, h, link + 6, paint + "_concrete");
            write_flat(c.raised(h).part(24, link, 30, link + 5, 1), 0, 1, std::to_string(deck + 1), "white_concrete");
            c.spot("car park deck " + std::to_string(deck + 1), 9, h, d / 2);
            // Coloured fins outside tell the decks apart from the road.
            if (deck > 0) {
                for (int u = 1; u < w - 1; ++u) {
                    c.put(u, h, -1, u % 3 == 0 ? paint + "_concrete" : "white_concrete");
                    c.put(u, h + 1, -1, u % 3 == 0 ? paint + "_concrete" : "light_gray_concrete");
                    c.put(u, h, d, u % 3 == 0 ? paint + "_concrete" : "white_concrete");
                }
                for (int v = 1; v < d - 1; ++v) {
                    c.put(-1, h, v, v % 3 == 0 ? paint + "_concrete" : "white_concrete");
                    c.put(-1, h + 1, v, v % 3 == 0 ? paint + "_concrete" : "light_gray_concrete");
                }
            }
        }
        // Cars, fewer towards the top.
        Rng rng(seed(8, 0, 0));
        for (int deck = 0; deck < kDecks; ++deck) {
            for (int v = 10; v + 3 < d - 9; v += 4) {
                for (const int u : {1, 13, 18, 30}) {
                    if ((u != 30 || v < ramp - 8 || v > core1) && rng.chance(0.72 - 0.13 * deck)) {
                        const bool left = u == 1 || u == 18;
                        park(c, deck * kDeck, left ? u : u + 4, left ? v : v + 2, left ? Side::left : Side::right, rng);
                    }
                }
            }
        }
        // Ramps for cars, one above the other, each with the hole it goes through.
        for (int deck = 0; deck + 1 < kDecks; ++deck) {
            const int h = deck * kDeck;
            for (int i = 0; i < 2 * kDeck; ++i) {
                const int v = ramp + i, at = h + 1 + i / 2;
                c.clear(kRampU, h + kDeck, v, kRampU + 4, h + kDeck, v);
                for (int u = kRampU; u < kRampU + 5; ++u) {
                    c.put(u, at, v, i % 2 == 0 ? "smooth_stone_slab[type=bottom]" : "smooth_stone");
                    if (at - 1 > h) {
                        c.put(u, at - 1, v, "smooth_stone");
                    }
                }
                for (const int u : {kRampU - 1, kRampU + 5}) {
                    c.put(u, h + kDeck + 1, v, "white_concrete");
                }
            }
            for (int u = kRampU - 1; u <= kRampU + 5; ++u) {
                c.put(u, h + kDeck + 1, ramp - 1, "white_concrete");
            }
        }
        // Trolley ramps from deck to deck in a glass hall, beside the stairs.
        const std::vector<int> rises(static_cast<std::size_t>(kDecks - 1), kDeck);
        for (int deck = 0; deck < kDecks; ++deck) {
            const int h = deck * kDeck;
            for (int v = core0; v <= core1; ++v) {
                if (v < link || v > link + 5) {
                    for (int k = 1; k < kDeck; ++k) {
                        c.put(kCoreU, h + k, v, (v - core0) % 5 == 0 ? "white_concrete" : "light_blue_stained_glass");
                    }
                }
            }
            for (int k = 1; k < kDeck; ++k) {
                for (const int v : {core0, core1}) {
                    c.box(kCoreU, h + k, v, w - 2, h + k, v, "light_blue_stained_glass");
                }
                for (int v = core0; v <= core1; ++v) {
                    const bool way = deck % 2 == 0 && v >= link && v <= link + 5;
                    c.put(w - 1, h + k, v, way && k <= 3 ? "air" : (v - core0) % 5 == 0 ? "white_concrete" : "light_blue_stained_glass");
                }
            }
        }
        c.box(kCoreU, kDecks * kDeck, core0, w - 1, kDecks * kDeck, core1, "white_concrete");
        for (int deck = 0; deck + 1 < kDecks; ++deck) {
            const int h = deck * kDeck;
            c.clear(kCoreU + 3, h + kDeck, link + 9, kCoreU + 7, h + kDeck, link + 8 + 2 * kDeck);
            travelator(c, kCoreU + 3, h, link + 9, Side::back, kDeck);
            for (int v = link + 9; v < link + 9 + 2 * kDeck; ++v) {
                c.put(kCoreU + 2, h + kDeck + 1, v, "glass_pane");
                c.put(kCoreU + 8, h + kDeck + 1, v, "glass_pane");
            }
            for (int u = kCoreU + 3; u <= kCoreU + 7 && deck + 2 == kDecks; ++u) {
                c.put(u, h + kDeck + 1, link + 8, "glass_pane");
            }
        }
        for (int deck = 1; deck <= kDecks; ++deck) {
            for (const int v : {link + 2, link + 21}) {
                c.put(kCoreU + 4, deck * kDeck, v, "sea_lantern");
            }
        }
        c.stairwell(kCoreU, 0, core0 + 1, rises, white, "polished_andesite", false);
        for (int deck = 0; deck < kDecks; ++deck) {
            // The stairs open towards the front, so there must be a way to their doors along the glass.
            c.clear(kCoreU + 1, deck * kDeck + 1, core0, kCoreU + 1, deck * kDeck + 2, core0);
        }
        // The ways across to the centre.
        for (int deck = 0; deck < kDecks; deck += 2) {
            const int h = deck * kDeck;
            for (int u = kCarsU1 + 1; u < kHouseU; ++u) {
                for (int v = kHouseV + 23; v <= kHouseV + 30; ++v) {
                    const bool side = v == kHouseV + 23 || v == kHouseV + 30;
                    s_.put(u, h, v, side ? "white_concrete" : "polished_andesite");
                    for (int k = 1; k <= 3; ++k) {
                        s_.put(u, h + k, v, side ? "light_blue_stained_glass" : "air");
                    }
                    s_.put(u, h + 4, v, side || v % 3 != 0 ? "white_concrete" : "sea_lantern");
                }
            }
        }
        // Trolley bays on every deck, and the board over the way in.
        for (int deck = 0; deck < kDecks; ++deck) {
            for (int i = 0; i < 5; ++i) {
                c.furnish(41, deck * kDeck + 1, link + 9 + i, "cauldron");
            }
        }
        // Cars drive in and out at the front.
        for (int u = kRampU - 2; u <= kRampU + 6; ++u) {
            c.box(u, 0, -5, u, 0, 0, "gray_concrete");
        }
        board(c, w / 2, (kDecks - 1) * kDeck + 2, -1, "PARKING", Face::large, "blue_concrete", "white_concrete");
        c.spot("car park entrance", kRampU + 2, 0, 2);
        c.spot("car park top", 26, (kDecks - 1) * kDeck, 5);
    }

    // `u`, `v` is where the front left corner of the car stands, seen by its driver; the nose points towards `nose`.
    void park(const Kit& k, int h, int u, int v, Side nose, Rng& rng) const {
        const Dir ahead = k.dir(nose);
        // A plot starts at the car's tail, at its left side.
        const int tail_u = u - 4 * du(nose), tail_v = v - 4 * dv(nose);
        const ::Plot plot(w_, k.x(tail_u, tail_v), k.ground() + h, k.z(tail_u, tail_v), ahead);
        parked_car(plot, car_colour(rng));
    }

    // --- Around it ---

    void outside() {
        Rng rng(seed(9, 0, 0));
        // Two rows of bays before the front; the way in stays free, and buses and taxis have the right end.
        const int gate = kHouseU + kMiddle, bus = 232;
        for (const int v : {9, 19}) {
            for (int u = kCarsU1 + 4; u + 4 < bus - 2; u += 4) {
                if (std::abs(u + 2 - gate) < 12) {
                    continue;
                }
                s_.box(u, 0, v, u, 0, v + 4, "white_concrete");
                s_.box(u + 4, 0, v, u + 4, 0, v + 4, "white_concrete");
                if (rng.chance(0.6)) {
                    const bool front = v == 9;
                    park(s_, 0, front ? u + 3 : u + 1, front ? v : v + 4, front ? Side::front : Side::back, rng);
                }
            }
        }
        // A wide crossing from the ring road to the doors, with trees on both sides.
        for (int v = 8; v < 25; ++v) {
            for (int u = gate - 8; u <= gate + 8; ++u) {
                s_.put(u, 0, v, v >= 14 && v <= 18 ? (u % 2 == 0 ? "white_concrete" : "gray_concrete") : (u + v) % 5 == 0 ? "smooth_stone" : "light_gray_concrete");
            }
        }
        for (const int side : {-1, 1}) {
            for (const int v : {21}) {
                planter(s_, gate + side * 8 - 1, v, gate + side * 8 + 1, v + 2, 0, "smooth_stone", seed(side + 5, 1, v));
                s_.put(gate + side * 8, 1, v + 1, "grass_block[snowy=false]");
                s_.put(gate + side * 8, 2, v + 1, air);
                metro::plant_tree(w_, s_.x(gate + side * 8, v + 1), s_.ground() + 2, s_.z(gate + side * 8, v + 1), Tree::birch, Rng(seed(side + 5, 2, v)));
            }
        }
        for (int u = kCarsU1 + 8; u < kLong - 12; u += 16) {
            if (std::abs(u - gate) > 11) {
                s_.lamp(u, 25);
            }
            if (std::abs(u + 8 - gate) > 11 && u + 10 < kLong - 10) {
                s_.bench(u + 8, 1, 26, Side::back);
                s_.furnish(u + 6, 1, 26, "composter[level=0]");
            }
        }
        for (const int u : {80, 130, 200}) {
            // Trolley bays between the cars.
            s_.box(u, 1, 24, u + 4, 1, 24, "iron_bars");
            trolleys(s_, u, 25, 5, Side::right);
            s_.spot("trolley bay", u + 2, 0, 26);
        }
        // Buses along the kerb under a glass roof, and taxis ahead of them.
        s_.box(bus, 0, 19, kLong - 11, 0, 23, "gray_concrete");
        s_.box(bus, 0, 23, kLong - 11, 0, 23, "yellow_concrete");
        for (int u = bus + 2; u <= bus + 20; ++u) {
            s_.box(u, 4, 24, u, 4, 26, u % 5 == 0 ? "white_concrete" : "light_blue_stained_glass");
            if (u % 6 == 0) {
                s_.box(u, 1, 26, u, 3, 26, "white_concrete");
            } else {
                s_.furnish(u, 1, 26, s_.stairs("birch", Side::back));
            }
        }
        write_flat(s_.part(bus, 19, kLong - 11, 23, 0), 2, 0, "BUS", "yellow_concrete");
        write_flat(s_.part(bus, 19, kLong - 11, 23, 0), 26, 0, "TAXI", "yellow_concrete");
        s_.box(bus + 1, 1, 24, bus + 1, 4, 24, "iron_bars");
        s_.put(bus + 1, 5, 24, "orange_concrete");
        s_.spot("bus platform at the centre", bus + 10, 0, 25);
        s_.spot("taxi rank at the centre", bus + 36, 0, 25);
        // The tall sign stands before the car park, where it hides no shop's name, unless the drive comes in there.
        const int sign = from_drive(kSignU) > 26 ? kSignU : kSignU + 58;
        for (int u = kCarsU1 + 5; u < bus; ++u) {
            if (from_drive(u) > 11 && std::abs(u - gate) > 9 && std::abs(u - sign) > 18) {
                s_.put(u, 1, 0, "oak_leaves[persistent=true]");
            }
        }
        // Trees round the edge.
        for (int u = 6; u < kLong - 4; u += 9) {
            for (const int v : {0, kDeep - 1}) {
                if (v == 0 && (std::abs(u - sign) < 20 || from_drive(u) < 14)) {
                    continue;
                }
                if (v == 0 && u > kCarsU1 + 4 && u < bus) {
                    continue;  // trees here would hide the shops' names
                }
                metro::plant_tree(w_, s_.x(u, v), s_.ground() + 1, s_.z(u, v), u % 2 == 0 ? Tree::oak : Tree::birch, Rng(seed(u, 7, v)));
            }
        }
        // A tall sign by the road with the names of the largest shops.
        constexpr std::array kNames{"COLES", "WOOLIES", "ALDI", "KMART"};
        constexpr std::array kBoards{"red_concrete", "green_concrete", "blue_concrete", "white_concrete"};
        constexpr std::array kPaints{"white_concrete", "white_concrete", "orange_concrete", "red_concrete"};
        s_.box(sign - 16, 1, 0, sign - 15, 34, 0, "gray_concrete");
        s_.box(sign + 15, 1, 0, sign + 16, 34, 0, "gray_concrete");
        for (int n = 0; n < 4; ++n) {
            const int h = 6 + (3 - n) * 7;
            s_.box(sign - 14, h, 0, sign + 14, h + 6, 0, kBoards[static_cast<std::size_t>(n)]);
            write(s_, sign - width_of(kNames[static_cast<std::size_t>(n)], Face::small) / 2, h + 1, -1, kNames[static_cast<std::size_t>(n)], Face::small, kPaints[static_cast<std::size_t>(n)]);
            const Kit behind = s_.part(sign - 14, 0, sign + 14, 0, 2);
            write(behind, 14 - width_of(kNames[static_cast<std::size_t>(n)], Face::small) / 2, h + 1, -1, kNames[static_cast<std::size_t>(n)], Face::small, kPaints[static_cast<std::size_t>(n)]);
        }
        s_.box(sign - 16, 34, 0, sign + 16, 34, 0, "gray_concrete");
        // Lorries at the docks, lamps in the yard.
        for (const int u : {kHouseU + 40, kHouseU + 130}) {
            const int v = kHouseV + kThick + 7;
            const ::Plot plot(w_, s_.x(u, v), s_.ground(), s_.z(u, v), s_.dir(Side::right));
            parked_truck(plot, u % 4 == 0 ? "red" : "green");
        }
        for (int u = kHouseU + 6; u < kLong - 12; u += 28) {
            s_.lamp(u, kHouseV + kThick + 13);
        }
        s_.spot("centre ring road", kLong - 5, 0, kDeep / 2);
        s_.spot("centre yard", kHouseU + 100, 0, kHouseV + kThick + 11);
    }

    // How far a spot on the site's front row is from where the drive crosses it.
    double from_drive(int u) const {
        return std::hypot(s_.x(u, 0) - std::clamp(site_.road_x, site_.x0 + 5.0, site_.x1 - 5.0), s_.z(u, 0) - std::clamp(site_.road_z, site_.z0 + 5.0, site_.z1 - 5.0));
    }

    // The road from the ring to the public road, over whatever land lies between, half a block at a time. It is as wide as
    // that road and paved like it, and both ends open out so cars can turn.
    void drive() {
        constexpr double kHalf = 4, kVerge = 1, kRoadEdge = 4, kCorner = 4;
        const double ax = std::clamp(site_.road_x, site_.x0 + 5.0, site_.x1 - 5.0), az = std::clamp(site_.road_z, site_.z0 + 5.0, site_.z1 - 5.0);
        // From the middle of the ring road nearest to it.
        const double bx = site_.road_x, bz = site_.road_z, length = std::hypot(bx - ax, bz - az);
        if (length < 1) {
            return;
        }
        const double tx = (bx - ax) / length, tz = (bz - az) / length;
        const double end = length - kRoadEdge, start = 3;
        const auto level_at = [&](double along) { return lerp(site_.ground, site_.road_height, smoothstep(6, length - 5, along)); };
        const double uphill = site_.road_height > site_.ground ? 1 : -1;
        const int x0 = static_cast<int>(std::min(ax, bx)) - 12, x1 = static_cast<int>(std::max(ax, bx)) + 12, z0 = static_cast<int>(std::min(az, bz)) - 12, z1 = static_cast<int>(std::max(az, bz)) + 12;
        const Mix asphalt = w_.mix({{"gray_concrete", 3}, {"light_gray_concrete", 1}, {"cyan_terracotta", 1}});
        const BlockId low = w_.id("polished_deepslate_slab[type=bottom]"), line = w_.id("yellow_concrete"), stop = w_.id("white_concrete"), soil = w_.id("dirt"), grass = w_.id("grass_block[snowy=false]");
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                const double px = x + 0.5 - ax, pz = z + 0.5 - az, along = px * tx + pz * tz, off = std::abs(px * tz - pz * tx);
                // Rounded corners at both ends.
                const double to_end = std::min(along - start, end - along), in = kCorner - std::clamp(to_end, 0.0, kCorner);
                const double half_width = kHalf + kCorner - std::sqrt(kCorner * kCorner - in * in);
                if (to_end < 0 || off > half_width + kVerge) {
                    continue;
                }
                const double level = level_at(along);
                const int y = static_cast<int>(std::floor(level));
                const bool verge = off > half_width;
                const bool give_way = end - along < 2 && end - along >= 1 && off < kHalf && static_cast<int>(off + 10) % 2 == 0;
                w_.box(x, y - 4, z, x, y - 1, z, soil);
                w_.set(x, y, z, verge ? grass : give_way ? stop : off < 0.6 && to_end > 5 && static_cast<int>(along) % 9 < 5 ? line : asphalt.at(x, y, z));
                w_.box(x, y + 1, z, x, y + 8, z, air);
                // A slab eases each full step.
                if (!verge && level - y >= 0.5 && std::floor(level_at(along + uphill * 2.5)) > y) {
                    w_.set(x, y + 1, z, low);
                }
            }
        }
        if (report_ != nullptr) {
            const double at = length - 6;
            const double level = level_at(at);
            report_->spots.push_back({"centre drive", static_cast<int>(std::floor(ax + tx * at)), static_cast<int>(std::floor(level)) + 1, static_cast<int>(std::floor(az + tz * at))});
        }
    }

    World& w_;
    const Atlas& atlas_;
    Site site_;
    Report* report_;
    Kit s_, b_;
};

}  // namespace

void build_centre(World& world, const Atlas& atlas, const Site& site, Report* report) { Centre(world, atlas, site, report).build(); }

}  // namespace shops
