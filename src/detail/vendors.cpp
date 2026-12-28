// Street food and everything else that is sold, drunk and waited for out of doors.
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <initializer_list>
#include <string>
#include <vector>

#include "detail/town.hpp"

namespace jobs {

namespace {

using Names = std::vector<std::string_view>;

// What one kind of stall sells. Goods are blocks on the counter, wares are items that lie beside them.
struct Trade {
    std::string_view name;
    Role role;
    Names cloths;    // colours of the awning, one of them with white
    Names goods;
    Names wares;
    bool fire = false;  // an open grill at the end of the counter, out from under the awning so its smoke can rise
    Hours open = hours::food;
};

const std::vector<Trade>& city_trades() {
    static const std::vector<Trade> kTrades{
        {"grill", Role::grill_cook, {"red", "orange"}, {"barrel[facing=up]", "dried_kelp_block"}, {"cooked_beef", "cooked_chicken", "bread", "cooked_porkchop"}, true},
        {"hot rolls", Role::vendor, {"yellow", "red"}, {"hay_block[axis=y]"}, {"bread", "cooked_porkchop", "baked_potato"}, true},
        {"skewers", Role::grill_cook, {"brown", "orange"}, {"dried_kelp_block"}, {"cooked_mutton", "cooked_rabbit", "bread"}, true, {11, 24}},
        {"fried fish", Role::grill_cook, {"light_blue", "blue"}, {"packed_ice"}, {"cooked_cod", "cooked_salmon", "baked_potato"}, true},
        {"noodles", Role::cook, {"red", "black"}, {"decorated_pot[facing=north]", "water_cauldron[level=3]"}, {"mushroom_stew", "rabbit_stew", "beetroot_soup"}, false, {11, 24}},
        {"cakes", Role::baker, {"pink", "magenta"}, {"cake[bites=0]", "cake[bites=2]"}, {"cookie", "pumpkin_pie", "bread"}, false, hours::bakery},
        {"fruit", Role::greengrocer, {"lime", "green"}, {"melon", "pumpkin", "composter[level=8]"}, {"apple", "melon_slice", "sweet_berries", "carrot", "glow_berries"}, false, hours::shop},
        {"flowers", Role::florist, {"pink", "lime"}, {"potted_red_tulip", "potted_cornflower", "potted_oxeye_daisy", "potted_allium", "potted_poppy", "potted_pink_tulip"}, {}, false, hours::shop},
        {"drinks", Role::vendor, {"cyan", "light_blue"}, {"packed_ice", "water_cauldron[level=3]"}, {"honey_bottle", "potion", "milk_bucket"}},
        {"papers", Role::keeper, {"blue", "gray"}, {"bookshelf"}, {"book", "paper", "map"}, false, {6, 19}},
    };
    return kTrades;
}

const std::vector<Trade>& old_trades() {
    static const std::vector<Trade> kTrades{
        {"roast meat", Role::grill_cook, {"red", "brown"}, {"barrel[facing=up]"}, {"cooked_beef", "cooked_mutton", "cooked_chicken"}, true},
        {"bread", Role::baker, {"yellow", "orange"}, {"hay_block[axis=y]", "barrel[facing=up]"}, {"bread", "cookie", "pumpkin_pie"}, false, hours::bakery},
        {"soup", Role::cook, {"orange", "brown"}, {"water_cauldron[level=3]", "decorated_pot[facing=north]"}, {"mushroom_stew", "rabbit_stew"}},
        {"fish", Role::keeper, {"light_blue", "blue"}, {"packed_ice", "barrel[facing=up]"}, {"cod", "salmon", "cooked_cod"}, false, {5, 17}},
        {"fruit", Role::greengrocer, {"lime", "green"}, {"melon", "pumpkin", "composter[level=8]"}, {"apple", "carrot", "beetroot", "sweet_berries"}, false, hours::shop},
        {"flowers", Role::florist, {"pink", "magenta"}, {"potted_red_tulip", "potted_cornflower", "potted_poppy", "potted_allium"}, {}, false, hours::shop},
        {"pots and cloth", Role::keeper, {"purple", "cyan"}, {"decorated_pot[facing=north]", "white_wool", "red_wool"}, {"leather", "string"}, false, hours::shop},
    };
    return kTrades;
}

// A piece of ground seen by someone who stands before it: a runs to one side, b away from the customer. Row 0 is the
// counter, customers stand in row -1. h = 1 is the space above the ground.
class Pitch {
public:
    Pitch(Town& town, int x, int half, int z, Dir out) : t_(town), x_(x), half_(half), y_(bottom_y + half / 2 - 1), z_(z), out_(out), side_(turn(out, 1)) {}
    int x(int a, int b) const { return x_ + a * dx(side_) - b * dx(out_); }
    int z(int a, int b) const { return z_ + a * dz(side_) - b * dz(out_); }
    int feet() const { return y_ + 1; }
    int half() const { return half_; }
    Dir out() const { return out_; }
    Dir in() const { return opposite(out_); }
    Dir side() const { return side_; }

    void put(int a, int h, int b, std::string_view state) const { t_.world.set(x(a, b), y_ + h, z(a, b), t_.world.id(state)); }
    void item(int a, double h, int b, std::string_view name, Hours open, double da = 0, double db = 0, float scale = 0.45F) const {
        Ware& ware = t_.world.posts().ware(x(a, b) + 0.5 + da * dx(side_) - db * dx(out_), y_ + h, z(a, b) + 0.5 + da * dz(side_) - db * dz(out_), name);
        ware.hours = open;
        ware.scale = scale;
        ware.yaw = yaw_towards(out_) + static_cast<float>(hash_at(t_.seed, x(a, b), a, z(a, b)) % 50) - 25;
    }
    Post& work(int a, int b, Dir facing, Role role, Hours open) const {
        Post& post = t_.world.posts().work(x(a, b), feet(), z(a, b), facing, role);
        post.hours = open;
        return post;
    }
    void queue(int a, int b, int length, Hours open) const { t_.world.posts().queue(x(a, b), feet(), z(a, b), in(), length, open, side_); }

private:
    Town& t_;
    int x_, half_, y_, z_;
    Dir out_, side_;
};

class Vendors {
public:
    Vendors(Town& town, const Survey& survey) : t_(town), s_(survey), w_(town.world), rng_(hash_at(stream_seed(town.seed, "vendors"), town.world.x0(), 0, town.world.z0())) {}

    void run() {
        measure();
        if (t_.kind == PlaceKind::city) {
            modern_ = true;
            night_market();
        }
        struct Candidate {
            std::uint64_t order;
            int x, z;
        };
        std::vector<Candidate> candidates;
        constexpr float kFromLane = 11;
        for (int z = 3; z < region_size - 3; ++z) {
            for (int x = 3; x < region_size - 3; ++x) {
                if (t_.busy(x, z) > 0.02F && t_.lane(x, z) == 0 && t_.taken(x, z) == 0 && t_.beach(x, z) == 0 && (from_lane_(x, z) <= kFromLane || (t_.kind == PlaceKind::country && t_.modern(x, z) != 0))) {
                    candidates.push_back({hash_at(t_.seed ^ 0x5a11, t_.x(x), 1, t_.z(z)), x, z});
                }
            }
        }
        std::ranges::sort(candidates, {}, &Candidate::order);
        for (const Candidate& c : candidates) {
            Rng own(c.order);
            // The busier the place, the closer together. Where little happens only a few places are tried at all.
            const double busy = t_.busy(c.x, c.z), apart = lerp(34, 9, busy);
            if (std::ranges::any_of(placed_, [&](const Vec3& p) { return std::hypot(p.x - c.x, p.z - c.z) < apart * (p.y != 0 ? 0.8 : 1); })) {
                continue;
            }
            if (one(c.x, c.z, own)) {
                placed_.push_back({c.x, 0, c.z});
            }
        }
        seats();
    }

private:
    // How far every place is from where people pass, in blocks.
    void measure() {
        for (const Posts::Place& p : w_.posts().kept_free()) {
            for (int b = -1; b <= 1; ++b) {
                for (int a = -1; a <= 1; ++a) {
                    const int cx = p.x - w_.x0() + a, cz = p.z - w_.z0() + b;
                    if (Map<int>::inside(cx, cz) && t_.taken(cx, cz) == 0) {
                        t_.taken(cx, cz) = 2;
                    }
                }
            }
        }
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                from_lane_(x, z) = t_.lane(x, z) != 0 ? 0.0F : 999.0F;
                const int half = t_.level(x, z);
                for (int up = 0; up < 2 && half > 0; ++up) {
                    if (s_.is(t_.x(x), bottom_y + half / 2 + up, t_.z(z), Survey::kDoor)) {
                        // Doors keep their fronts free.
                        constexpr int kBefore = 3;
                        for (int a = -kBefore; a <= kBefore; ++a) {
                            for (int b = -kBefore; b <= kBefore; ++b) {
                                if (Map<int>::inside(x + a, z + b) && std::min(std::abs(a), std::abs(b)) <= 1 && t_.taken(x + a, z + b) == 0) {
                                    t_.taken(x + a, z + b) = 2;
                                }
                            }
                        }
                    }
                }
            }
        }
        const auto relax = [&](int x, int z, int ox, int oz) {
            if (Map<int>::inside(x + ox, z + oz)) {
                from_lane_(x, z) = std::min(from_lane_(x, z), from_lane_(x + ox, z + oz) + (ox != 0 && oz != 0 ? 1.414F : 1.0F));
            }
        };
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                relax(x, z, -1, 0), relax(x, z, 0, -1), relax(x, z, -1, -1), relax(x, z, 1, -1);
            }
        }
        for (int z = region_size - 1; z >= 0; --z) {
            for (int x = region_size - 1; x >= 0; --x) {
                relax(x, z, 1, 0), relax(x, z, 0, 1), relax(x, z, 1, 1), relax(x, z, -1, 1);
            }
        }
    }

    // Level ground with nothing on it, open above, on which somebody can walk all round what is put there.
    bool fits(int x, int z, Dir out, int width, int depth, int front) const {
        const int half = t_.level(x, z);
        if (half == 0 || half % 2 != 0) {
            return false;
        }
        const Dir side = turn(out, 1);
        for (int b = -front; b <= depth; ++b) {
            for (int a = -1; a <= width; ++a) {
                const int cx = x + a * dx(side) - b * dx(out), cz = z + a * dz(side) - b * dz(out);
                if (!Map<int>::inside(cx, cz) || t_.level(cx, cz) != half || t_.road(cx, cz) != 0 || t_.taken(cx, cz) == 1) {
                    return false;
                }
                const bool within = a >= 0 && a < width && b >= 0 && b < depth;
                if (within && (t_.lane(cx, cz) != 0 || t_.taken(cx, cz) != 0)) {
                    return false;
                }
                constexpr int kClear = 5;
                for (int h = 1; h < kClear && b >= -1; ++h) {
                    if (w_.get(t_.x(cx), bottom_y + half / 2 + h, t_.z(cz)) != air) {
                        return false;
                    }
                }
            }
        }
        return true;
    }

    Pitch take(int x, int z, Dir out, int width, int depth, int front) {
        const Dir side = turn(out, 1);
        for (int b = -front; b <= depth; ++b) {
            for (int a = -1; a <= width; ++a) {
                const int cx = x + a * dx(side) - b * dx(out), cz = z + a * dz(side) - b * dz(out);
                const bool within = a >= 0 && a < width && b >= 0 && b < depth;
                t_.taken(cx, cz) = within ? 1 : 2;
                if (within) {
                    w_.set(t_.x(cx), bottom_y + t_.level(cx, cz) / 2, t_.z(cz), air);  // flowers and grass make room
                }
            }
        }
        return {t_, t_.x(x), t_.level(x, z), t_.z(z), out};
    }

    // Which way a stall at this place looks: towards where people come from.
    std::array<Dir, 4> towards_people(int x, int z) const {
        std::array<Dir, 4> dirs{Dir::north, Dir::east, Dir::south, Dir::west};
        const auto away = [&](Dir d) {
            const int cx = x + dx(d) * 2, cz = z + dz(d) * 2;
            return Map<int>::inside(cx, cz) ? from_lane_(cx, cz) : 999.0F;
        };
        std::ranges::stable_sort(dirs, {}, away);
        return dirs;
    }

    bool one(int x, int z, Rng& rng) {
        modern_ = t_.modern(x, z) != 0;
        const std::array<Dir, 4> dirs = towards_people(x, z);
        const bool natural = s_.is(t_.x(x), bottom_y + t_.level(x, z) / 2 - 1, t_.z(z), Survey::kNatural);
        const double roll = rng.unit();
        for (std::size_t i = 0; i < 2; ++i) {
            const Dir out = dirs[i];
            if (modern_) {
                if (roll < 0.1 && fits(x, z, out, 6, 3, 2)) {
                    return truck(take(x, z, out, 6, 3, 2), rng), true;
                }
                if (roll < 0.36 && !natural) {
                    for (const int sets : {3, 2, 1}) {
                        if (fits(x, z, out, sets * 4 - 1, 3, 1)) {
                            return terrace(take(x, z, out, sets * 4 - 1, 3, 1), sets, rng), true;
                        }
                    }
                }
                if (roll < 0.44 && near_road(x, z, out) && fits(x, z, out, 5, 2, 2)) {
                    return shelter(take(x, z, out, 5, 2, 2), rng), true;
                }
                if (roll < 0.86) {
                    const Trade& trade = rng.of(city_trades());
                    const int width = (rng.chance(0.5) ? 5 : 4) + (trade.fire ? 1 : 0);
                    if (fits(x, z, out, width, 2, 2)) {
                        return stall(take(x, z, out, width, 2, 2), trade, width, rng), true;
                    }
                }
                if (fits(x, z, out, 3, 1, 1)) {
                    return cart(take(x, z, out, 3, 1, 1), rng), true;
                }
            } else {
                const Trade& trade = rng.of(old_trades());
                const int width = (rng.chance(0.4) ? 5 : 4) + (trade.fire ? 1 : 0);
                if (roll < 0.25 && fits(x, z, out, 3, 3, 1)) {
                    return terrace(take(x, z, out, 3, 3, 1), 1, rng), true;
                }
                if (fits(x, z, out, width, 2, 2)) {
                    return stall(take(x, z, out, width, 2, 2), trade, width, rng), true;
                }
                if (fits(x, z, out, 3, 1, 1)) {
                    return barrow(take(x, z, out, 3, 1, 1), rng), true;
                }
            }
        }
        return false;
    }

    bool near_road(int x, int z, Dir out) const {
        for (int i = 1; i <= 7; ++i) {
            const int cx = x + dx(out) * i, cz = z + dz(out) * i;
            if (Map<int>::inside(cx, cz) && t_.road(cx, cz) != 0) {
                return true;
            }
        }
        return false;
    }

    std::string_view wood(Rng& rng) const {
        static constexpr std::array<std::string_view, 3> kOld{"spruce", "oak", "dark_oak"}, kNew{"birch", "oak", "spruce"};
        return modern_ ? rng.of(kNew) : rng.of(kOld);
    }

    // A counter under a striped awning. The keeper stands behind it and comes and goes at the back.
    void stall(const Pitch& p, const Trade& trade, int width, Rng& rng) {
        w_.posts().begin_scene();
        const std::string post(wood(rng)), cloth(rng.of(trade.cloths));
        const int covered = width - (trade.fire ? 1 : 0), middle = covered / 2;
        for (int a = 0; a < covered; ++a) {
            const bool shelf = a % 2 == 1;
            p.put(a, 1, 0, shelf ? post + "_slab[type=top]" : std::string("barrel[facing=up]"));
            if (a == middle) {
                // Room to hand things over, with a few samples.
                if (!trade.wares.empty()) {
                    p.item(a, 2.04, 0, trade.wares.front(), trade.open, -0.25, -0.15);
                    p.item(a, 2.04, 0, trade.wares.back(), trade.open, 0.25, -0.15);
                }
            } else if (shelf && !trade.wares.empty()) {
                for (const double da : {-0.25, 0.25}) {
                    p.item(a, 2.04, 0, rng.of(trade.wares), trade.open, da, da * 0.5);
                }
            } else {
                p.put(a, 2, 0, rng.of(trade.goods));
            }
        }
        for (const int a : {0, covered - 1}) {
            p.put(a, 1, 1, post + "_fence");
            p.put(a, 2, 1, post + "_fence");
        }
        for (int b = -1; b <= 1; ++b) {
            for (int a = 0; a < covered; ++a) {
                const std::string colour = a % 2 == 0 ? cloth : "white";
                p.put(a, 3, b, colour + "_wool");
                if (b == 0) {
                    p.put(a, 4, b, colour + "_carpet");
                }
            }
        }
        p.put(middle == 1 ? 2 : 1, 2, 1, "lantern[hanging=true]");
        if (trade.fire) {
            p.put(covered, 1, 0, std::format("smoker[facing={},lit=true]", ::name_of(p.out())));
            p.put(covered, 2, 0, std::format("campfire[facing={},lit=true,signal_fire=false]", ::name_of(p.out())));
            p.item(covered, 2.5, 0, trade.wares.front(), trade.open, -0.2, 0, 0.4F);
            p.item(covered, 2.5, 0, trade.wares.front(), trade.open, 0.2, 0.1, 0.4F);
            p.put(covered, 1, 1, "barrel[facing=up]");
        }
        // The keeper's own row: free of the lantern, near the grill if there is one.
        const int keeper = middle == 1 ? 1 : 2;
        p.work(keeper, 1, p.out(), trade.role, trade.open);
        if (trade.fire && covered >= 5) {
            p.work(3, 1, p.out(), Role::vendor, trade.open);
        }
        p.queue(std::min(middle, keeper), -1, 4, trade.open);
        w_.posts().end_scene();
    }

    // One block deep, for narrow pavements: a box on wheels under a parasol, with its owner beside it.
    void cart(const Pitch& p, Rng& rng) {
        w_.posts().begin_scene();
        const bool ice = t_.climate != Climate::cold && rng.chance(0.45);
        static constexpr std::array<std::string_view, 5> kPaint{"red", "yellow", "light_blue", "lime", "orange"};
        const std::string paint(ice ? "pink" : rng.of(kPaint));
        p.put(0, 1, 0, ice ? "smooth_quartz" : paint + "_concrete");
        p.put(1, 1, 0, ice ? "pink_concrete" : "barrel[facing=up]");
        p.put(1, 2, 0, "birch_fence");
        p.put(1, 3, 0, "birch_fence");
        for (int b = -1; b <= 1; ++b) {
            for (int a = 0; a <= 2; ++a) {
                p.put(a, 4, b, a == 1 ? paint + "_wool" : std::string("white_wool"));
            }
        }
        static constexpr std::array<std::string_view, 3> kIces{"snowball", "slime_ball", "magma_cream"};
        static constexpr std::array<std::string_view, 5> kSnacks{"cookie", "bread", "honey_bottle", "baked_potato", "cooked_chicken"};
        for (const double da : {-0.27, 0.0, 0.27}) {
            p.item(0, 2.04, 0, ice ? rng.of(kIces) : rng.of(kSnacks), hours::food, da, -0.12, 0.38F);
        }
        p.work(2, 0, p.out(), ice ? Role::ice_cream_seller : Role::vendor, hours::food);
        p.queue(0, -1, 3, hours::food);
        w_.posts().end_scene();
    }

    // The same for the old town and villages: a barrow of fruit or bread.
    void barrow(const Pitch& p, Rng& rng) {
        w_.posts().begin_scene();
        const Trade& trade = old_trades()[rng.chance(0.5) ? 1 : 4];
        p.put(0, 1, 0, "composter[level=8]");
        p.put(1, 1, 0, "spruce_slab[type=top]");
        for (const double da : {-0.25, 0.25}) {
            p.item(1, 2.04, 0, rng.of(trade.wares), trade.open, da, 0);
            p.item(0, 2.04, 0, trade.wares.front(), trade.open, da, da);
        }
        p.work(2, 0, p.out(), trade.role, trade.open);
        p.queue(0, -1, 3, trade.open);
        w_.posts().end_scene();
    }

    // A van with one side open. Whoever cooks in it stands at street level, so that faces meet over the counter.
    void truck(const Pitch& p, Rng& rng) {
        w_.posts().begin_scene();
        static constexpr std::array<std::string_view, 5> kPaint{"orange", "light_blue", "red", "lime", "yellow"};
        const std::string body = std::string(rng.of(kPaint)) + "_concrete";
        const Hours open{11, 23};
        for (int h = 1; h <= 3; ++h) {
            for (int a = 1; a <= 5; ++a) {
                const bool hatch = h > 1 && a >= 2 && a <= 4;
                if (!hatch) {
                    p.put(a, h, 0, h == 1 && a != 3 ? "black_concrete" : h == 3 ? "white_concrete" : body);
                }
                if (a != 3) {
                    p.put(a, h, 2, h == 3 ? "white_concrete" : body);  // the way in at the back is at a = 3
                }
            }
            p.put(5, h, 1, body);
            p.put(1, h, 1, h == 1 ? "smoker[facing=" + std::string(::name_of(p.side())) + ",lit=true]" : body);
        }
        for (const int a : {2, 4}) {
            p.put(a, 1, 0, body);
        }
        // The cab.
        for (int b = 0; b <= 2; ++b) {
            p.put(0, 1, b, body);
            p.put(0, 2, b, "light_blue_stained_glass");
            p.put(0, 3, b, "smooth_quartz_slab[type=bottom]");
            for (int a = 1; a <= 5; ++a) {
                p.put(a, 4, b, a == 3 && b == 1 ? "sea_lantern" : "white_concrete");
            }
        }
        for (int a = 1; a <= 5; ++a) {
            p.put(a, 4, -1, a % 2 == 0 ? "white_wool" : body.substr(0, body.find("_concrete")) + "_wool");
        }
        static constexpr std::array<std::string_view, 6> kMenu{"cooked_beef", "bread", "baked_potato", "cooked_chicken", "cookie", "honey_bottle"};
        for (const int a : {2, 4}) {
            for (const double da : {-0.25, 0.25}) {
                p.item(a, 2.04, 0, rng.of(kMenu), open, da, -0.1);
            }
        }
        p.work(2, 1, p.out(), Role::grill_cook, open);
        p.work(4, 1, p.out(), Role::vendor, open);
        p.queue(3, -1, 4, open);
        w_.posts().end_scene();
    }

    // Tables with a parasol over each, two chairs to a table, and someone who waits on them.
    void terrace(const Pitch& p, int sets, Rng& rng) {
        w_.posts().begin_scene();
        static constexpr std::array<std::string_view, 6> kPaint{"red", "green", "blue", "yellow", "white", "cyan"};
        static constexpr std::array<std::string_view, 8> kServed{"cookie", "pumpkin_pie", "bread", "mushroom_stew", "honey_bottle", "cooked_salmon", "potion", "beetroot_soup"};
        const std::string timber(wood(rng)), paint(rng.of(kPaint)), corner = rng.chance(0.5) ? paint : modern_ ? "white" : "brown";
        for (int n = 0; n < sets; ++n) {
            const int a = n * 4 + 1;
            p.put(a, 1, 1, timber + "_slab[type=top]");
            p.put(a, 2, 1, timber + "_fence");
            p.put(a, 3, 1, timber + "_fence");
            for (int b = 0; b <= 2; ++b) {
                for (int k = -1; k <= 1; ++k) {
                    p.put(a + k, 4, b, (std::abs(k) + std::abs(b - 1) == 2 ? corner : paint) + "_wool");
                }
            }
            for (const int k : {-1, 1}) {
                const Dir back = k < 0 ? opposite(p.side()) : p.side();
                p.put(a + k, 1, 1, std::format("{}_stairs[facing={},half=bottom]", timber, ::name_of(back)));
                Post& guest = w_.posts().seat(p.x(a + k, 1), p.feet(), p.z(a + k, 1), opposite(back));
                guest.hours = {8, 24};
                p.item(a, 2.04, 1, rng.of(kServed), {8, 24}, k * 0.3, 0.12 * k, 0.36F);
            }
        }
        // Between the tables, or along the front of the only one.
        Post& waiter = p.work(0, -1, p.in(), Role::waiter, {8, 24});
        const int far = std::max(2, sets * 4 - 2);
        waiter.until(p.x(far, -1), p.z(far, -1));
        w_.posts().end_scene();
    }

    void shelter(const Pitch& p, Rng& rng) {
        w_.posts().begin_scene();
        for (int a = 0; a < 5; ++a) {
            for (int h = 1; h <= 2; ++h) {
                p.put(a, h, 1, a % 4 == 0 ? "iron_block" : "light_blue_stained_glass");
            }
            for (int b = 0; b <= 1; ++b) {
                p.put(a, 3, b, b == 0 ? "smooth_stone_slab[type=bottom]" : "smooth_stone");
            }
        }
        for (int a = 1; a <= 2; ++a) {
            p.put(a, 1, 0, std::format("birch_stairs[facing={},half=bottom]", ::name_of(p.in())));
            w_.posts().seat(p.x(a, 0), p.feet(), p.z(a, 0), p.out(), Role::commuter).hours = hours::commute;
        }
        p.put(4, 1, 0, "yellow_concrete");
        p.put(4, 2, 0, "blue_concrete");
        p.work(3, 0, p.out(), Role::commuter, hours::commute);
        p.work(0, -1, p.out(), Role::commuter, hours::commute);
        if (rng.chance(0.6)) {
            p.work(2, -1, p.side(), Role::commuter, hours::commute);
        }
        w_.posts().end_scene();
    }

    // Two rows of stalls that face each other across a lane under lanterns, open in the evening. One for each city.
    void night_market() {
        struct Found {
            float busy;
            std::uint64_t order;
            int x, z;
            Dir out;
            int stalls;
        };
        constexpr int kDeep = 9, kEach = 6;  // stall, aisle of five, stall; and the length of each
        std::vector<Found> found;
        for (int z = 40; z < region_size - 40; z += 2) {
            for (int x = 40; x < region_size - 40; x += 2) {
                if (t_.busy(x, z) < 0.5F || t_.taken(x, z) != 0) {
                    continue;
                }
                for (const Dir out : {Dir::south, Dir::east}) {
                    for (const int stalls : {4, 3, 2}) {
                        if (fits(x, z, out, stalls * kEach - 1, kDeep, 1)) {
                            found.push_back({t_.busy(x, z) + static_cast<float>(stalls), hash_at(t_.seed, x, 7, z), x, z, out, stalls});
                            break;
                        }
                    }
                }
            }
        }
        if (found.empty()) {
            return;
        }
        const Found& best = *std::ranges::max_element(found, [](const Found& a, const Found& b) { return a.busy != b.busy ? a.busy < b.busy : a.order < b.order; });
        const int length = best.stalls * kEach - 1;
        const Pitch ground = take(best.x, best.z, best.out, length, kDeep, 1);
        for (int n = 0; n < best.stalls; ++n) {
            for (const bool far : {false, true}) {
                Trade trade = city_trades()[(static_cast<std::size_t>(n) * 2 + (far ? 1 : 0)) % 6];
                trade.open = {17, 24};
                const int width = trade.fire ? 5 : 4;
                // Both rows look into the aisle, so each has its back to the outside.
                const Dir out = far ? best.out : opposite(best.out);
                const int a = n * kEach + (far ? 0 : width - 1), b = far ? kDeep - 2 : 1;
                stall(Pitch(t_, ground.x(a, b), t_.level(best.x, best.z), ground.z(a, b), out), trade, width, rng_);
            }
            // Lanterns on a line over the aisle, between two poles.
            const int a = n * kEach + 5;
            if (n + 1 < best.stalls) {
                for (const int b : {1, kDeep - 2}) {
                    for (int h = 1; h <= 4; ++h) {
                        ground.put(a, h, b, "spruce_fence");
                    }
                }
                for (int b = 1; b <= kDeep - 2; ++b) {
                    ground.put(a, 5, b, "spruce_fence");
                }
                for (const int b : {3, 5}) {
                    ground.put(a, 4, b, "lantern[hanging=true]");
                }
            }
        }
        placed_.push_back({best.x + (best.out == Dir::south ? -length / 2 : 0), 1, best.z + (best.out == Dir::east ? length / 2 : 0)});
    }

    // Benches where people have a view of others passing, with their backs to whatever is behind.
    void seats() {
        std::vector<Vec3> benches;
        for (int z = 4; z < region_size - 4; ++z) {
            for (int x = 4; x < region_size - 4; ++x) {
                const std::uint64_t own = hash_at(t_.seed ^ 0xbe9c, t_.x(x), 2, t_.z(z));
                const double busy = t_.busy(x, z);
                if (own % 23 != 0 || busy < 0.1 || t_.lane(x, z) != 0 || t_.taken(x, z) != 0 || (from_lane_(x, z) > 6 && (t_.kind != PlaceKind::country || t_.modern(x, z) == 0)) ||
                    std::ranges::any_of(benches, [&](const Vec3& p) { return std::hypot(p.x - x, p.z - z) < lerp(30, 13, busy); })) {
                    continue;
                }
                const Dir out = towards_people(x, z)[0];
                modern_ = t_.modern(x, z) != 0;
                if (t_.beach(x, z) != 0 || !fits(x, z, out, 2, 1, 1)) {
                    continue;
                }
                const Pitch p = take(x, z, out, 2, 1, 1);
                Rng rng(own);
                const std::string_view timber = wood(rng);
                for (int a = 0; a < 2; ++a) {
                    p.put(a, 1, 0, std::format("{}_stairs[facing={},half=bottom]", timber, ::name_of(p.in())));
                    w_.posts().seat(p.x(a, 0), p.feet(), p.z(a, 0), p.out());
                }
                benches.push_back({x, 0, z});
            }
        }
    }

    Town& t_;
    const Survey& s_;
    World& w_;
    Rng rng_;
    Map<float> from_lane_;
    bool modern_ = false;       // what is being put up now
    std::vector<Vec3> placed_;  // y is 1 for the night market
};

}  // namespace

void set_up_stalls(Town& town, const Survey& survey) { Vendors(town, survey).run(); }

}  // namespace jobs
