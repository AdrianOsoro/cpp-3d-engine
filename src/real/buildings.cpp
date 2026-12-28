#include "real/buildings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>

#include "real/country.hpp"
#include "real/landmarks/landmarks.hpp"
#include "real/landmarks/towns.hpp"
#include "real/site.hpp"

namespace real {

int ground_y(const Tile& tile, int x, int z) { return kSea + static_cast<int>(std::floor(tile.height(x, z) + 0.5F)); }

namespace built {

namespace {

constexpr float kStreetReach = 24;   // how far from its kerb a street is known
constexpr int kSureOf = 30;          // both tiles at a border know what stands and runs this close to it
constexpr int kStandsIn = 85;        // per cent of a building inside a higher one that make it a part of that

bool is_street(const Way& way) {
    switch (way.kind) {
        case WayKind::trunk:
        case WayKind::primary:
        case WayKind::secondary:
        case WayKind::tertiary:
        case WayKind::residential:
        case WayKind::laneway:
        case WayKind::pedestrian: return !way.tunnel && !way.bridge;
        default: return false;
    }
}

}  // namespace

Field::Field(const Tile& tile)
    : x0_(tile.region_x * region_size - kMargin), z0_(tile.region_z * region_size - kMargin) {
    constexpr std::size_t kCount = static_cast<std::size_t>(kTileSide) * kTileSide;
    owner_.assign(kCount, -1);
    under_.assign(kCount, -1);
    stands_.assign(kCount, 0);
    street_.assign(kCount, kFarAway);
    lane_.assign(kCount, 0);
    for (const Way& way : tile.ways) {
        if (!is_street(way)) {
            continue;
        }
        const double half = way.width / 2, reach = half + kStreetReach;
        for (std::size_t i = 0; i + 1 < way.points.size(); ++i) {
            const Metres a = way.points[i], b = way.points[i + 1];
            const double ax = b.x - a.x, az = b.z - a.z, length = ax * ax + az * az;
            const int lx = std::max(x0_, static_cast<int>(std::min(a.x, b.x) - reach)), hx = std::min(x0_ + kTileSide - 1, static_cast<int>(std::max(a.x, b.x) + reach));
            const int lz = std::max(z0_, static_cast<int>(std::min(a.z, b.z) - reach)), hz = std::min(z0_ + kTileSide - 1, static_cast<int>(std::max(a.z, b.z) + reach));
            for (int z = lz; z <= hz; ++z) {
                for (int x = lx; x <= hx; ++x) {
                    const double px = x + 0.5 - a.x, pz = z + 0.5 - a.z, t = length > 0 ? std::clamp((px * ax + pz * az) / length, 0.0, 1.0) : 0;
                    const float off = static_cast<float>(std::hypot(px - t * ax, pz - t * az) - half);
                    if (off < street_[at(x, z)] && off <= kStreetReach) {
                        street_[at(x, z)] = off;
                        lane_[at(x, z)] = way.kind == WayKind::laneway ? 1 : 0;
                    }
                }
            }
        }
    }
}

void Field::put(int building, const Shape& shape, const std::vector<Building>& all) {
    // Roofs on posts and stations are open, and people walk under a part that hangs three metres up.
    constexpr float kOverhead = 3;
    const Building& part = all[static_cast<std::size_t>(building)];
    const bool closed = part.from < kOverhead && part.sort != "roof" && part.sort != "train_station";
    const auto higher = [&](int a, int b) {
        const Building &p = all[static_cast<std::size_t>(a)], &q = all[static_cast<std::size_t>(b)];
        return p.height != q.height ? p.height > q.height : p.id > q.id;
    };
    for (int z = std::max(shape.z0, z0_); z < std::min(shape.z0 + shape.d, z0_ + kTileSide); ++z) {
        for (int x = std::max(shape.x0, x0_); x < std::min(shape.x0 + shape.w, x0_ + kTileSide); ++x) {
            if (shape.cell(x, z) == Cell::outside) {
                continue;
            }
            stands_[at(x, z)] |= closed ? 1 : 0;
            int &top = owner_[at(x, z)], &low = under_[at(x, z)];
            if (top == -1 || higher(building, top)) {
                low = top;
                top = building;
            } else if (low == -1 || higher(building, low)) {
                low = building;
            }
        }
    }
}

namespace {

// Where two regions build the same thing, both may only use what both know. This says which places those are.
class CommonGround {
public:
    explicit CommonGround(const Shape& s) {
        constexpr int kSticksOut = 9;
        const auto border = [](int low, int high) -> std::optional<int> {
            const int line = static_cast<int>(std::floor(static_cast<double>(high) / region_size)) * region_size;
            return line > low ? std::optional(line) : std::nullopt;
        };
        x_ = border(s.x0 - kSticksOut, s.x0 + s.w + kSticksOut);
        z_ = border(s.z0 - kSticksOut, s.z0 + s.d + kSticksOut);
        cx_ = x_.value_or(s.x0 + s.w / 2);
        cz_ = z_.value_or(s.z0 + s.d / 2);
    }
    bool sure(int x, int z) const { return (!x_ || std::abs(x - *x_) <= kSureOf) && (!z_ || std::abs(z - *z_) <= kSureOf); }
    int middle_x() const { return cx_; }
    int middle_z() const { return cz_; }

private:
    std::optional<int> x_, z_;
    int cx_, cz_;
};

struct Draft {
    int index;
    Shape shape;
};

// What a later part of the same building needs to know of the one that carries it.
struct Done {
    int base = 0, area = 1;
    std::vector<int> floors;
    Look look;
};

// The building under most of a tower or an upper part; -1 if it stands on the ground or hangs between others.
int host_of(const Job& j) {
    std::vector<std::pair<int, int>> votes;
    int total = 0;
    for (const WallSpot& w : j.shape.walls) {
        if (!j.field.known(w.x, w.z)) {
            continue;
        }
        ++total;
        const int under = j.field.owner(w.x, w.z) == j.index ? j.field.under(w.x, w.z) : -1;
        if (under == -1 || std::abs(j.tile.buildings[static_cast<std::size_t>(under)].height - static_cast<float>(std::max(j.lowest, 3))) > (j.lowest > 0 ? 3 : 1e6F)) {
            continue;
        }
        const auto found = std::ranges::find(votes, under, &std::pair<int, int>::first);
        if (found == votes.end()) {
            votes.emplace_back(under, 1);
        } else {
            ++found->second;
        }
    }
    const auto most = std::ranges::max_element(votes, {}, &std::pair<int, int>::second);
    return most != votes.end() && most->second * 2 > total ? most->first : -1;
}

// Outlines of underground stations and of roofs over a street are no houses.
bool in_the_street(const Job& j, const CommonGround& common) {
    if (j.lowest > 0 || j.b.name == "Shrine of Remembrance") {  // paths lead over its terraces
        return false;
    }
    int street = 0, all = 0;
    const Shape& s = j.shape;
    for (int z = s.z0; z < s.z0 + s.d; ++z) {
        for (int x = s.x0; x < s.x0 + s.w; ++x) {
            if (s.cell(x, z) != Cell::outside && common.sure(x, z)) {
                ++all;
                street += j.field.street(x, z) < -0.5F ? 1 : 0;
            }
        }
    }
    return street * 5 > all;
}

void choose_front(Job& j, const CommonGround& common) {
    const Shape& s = j.shape;
    std::vector<double> worth(s.faces.size(), 0);
    double shared = 0;
    for (const WallSpot& w : s.walls) {
        const Face& face = s.faces[static_cast<std::size_t>(w.face)];
        double& value = worth[static_cast<std::size_t>(w.face)];
        value += face.courtyard ? 0 : 0.001;
        if (!common.sure(w.x, w.z) || face.courtyard) {
            continue;
        }
        const int other = j.field.owner(w.x + dx(w.out), w.z + dz(w.out));
        shared += other != -1 && other != j.index ? 1 : 0;
        if (const int steps = street_beyond(j, w); steps > 0 && can_enter(j, w)) {
            const int x = static_cast<int>(std::floor(w.x + 0.5 + w.nx * steps)), z = static_cast<int>(std::floor(w.z + 0.5 + w.nz * steps));
            value += (j.field.lane(x, z) ? 0.35 : 1) / (1 + steps / 20.0);
        }
    }
    const auto pick = [&] {
        for (std::size_t tries = 0; tries < worth.size() && j.door == -1; ++tries) {
            const std::size_t face = static_cast<std::size_t>(std::ranges::max_element(worth) - worth.begin());
            double best = 1e9;
            for (std::size_t n = 0; n < s.walls.size(); ++n) {
                const WallSpot& w = s.walls[n];
                if (w.face != static_cast<int>(face) || !common.sure(w.x, w.z) || !can_enter(j, w) || j.starts_at(w.x, w.z) > 0) {
                    continue;
                }
                const double off = std::abs(w.i - s.faces[face].count / 2) + (w.i == 0 || w.i == s.faces[face].count - 1 ? 50 : 0);
                if (off < best) {
                    best = off;
                    j.front = static_cast<int>(face);
                    j.door = static_cast<int>(n);
                }
            }
            worth[face] = -1;
        }
    };
    const std::vector<double> kept = worth;
    pick();
    if (j.front == -1) {
        j.front = static_cast<int>(std::ranges::max_element(kept) - kept.begin());
    }
    const Face& face = s.faces[static_cast<std::size_t>(j.front)];
    const WallSpot *first = nullptr, *last = nullptr;
    for (const WallSpot& w : s.walls) {
        if (w.face == j.front) {
            first = first == nullptr ? &w : first;
            last = &w;
        }
    }
    Axis& a = j.axis;
    a.ix = -face.nx, a.iz = -face.nz, a.tx = face.nz, a.tz = -face.nx;
    if (first != nullptr) {
        if ((last->x - first->x) * a.tx + (last->z - first->z) * a.tz < 0) {
            a.tx = -a.tx, a.tz = -a.tz;
        }
        a.ox = first->x + 0.5 - 0.5 * a.tx, a.oz = first->z + 0.5 - 0.5 * a.tz;
    }
    j.shared_walls = s.walls.empty() ? 0 : shared / static_cast<double>(s.walls.size());
}

// `below` are the floors of the building it stands on, if any: the stairs of a tower serve its podium too.
void divide_height(Job& j, const std::vector<int>& below) {
    const Look& l = j.look;
    if (!below.empty() && j.lowest == 0) {
        j.lowest = below.back() + 1;  // it was measured from the ground, but starts on the roof of its podium
    }
    const int foot = below.empty() ? j.from : j.lowest;
    const int deck = std::max(foot + 2, eaves_of(j)), ground = std::min(below.empty() ? l.ground : static_cast<int>(std::lround(l.storey)), deck - foot);
    j.floors = below;
    if (!below.empty()) {
        j.floors.pop_back();
    }
    j.floors.push_back(foot);
    const int left = deck - foot - ground;
    if (left >= 3) {
        int n = std::max(1, static_cast<int>(std::lround(left / l.storey)));
        if (j.b.storeys > 1 && below.empty()) {
            n = std::clamp(static_cast<int>(j.b.storeys) - 1, std::max(1, left / 6), left / 3);
        }
        n = std::clamp(n, 1, left / 3);
        for (int k = 0; k < n; ++k) {
            j.floors.push_back(foot + ground + static_cast<int>(std::lround(static_cast<double>(left) * k / n)));
        }
    }
    j.floors.push_back(deck);
}

void clear_and_floor(Job& j, const Stairs& stairs) {
    const Shape& s = j.shape;
    const BlockId floor = j.id(j.look.floor), plinth = j.id(j.look.plinth), ceiling = j.id(j.look.partition);
    for (int z = std::max(s.z0, j.world.z0()); z < std::min(s.z0 + s.d, j.world.z0() + region_size); ++z) {
        for (int x = std::max(s.x0, j.world.x0()); x < std::min(s.x0 + s.w, j.world.x0() + region_size); ++x) {
            if (!s.inner(x, z)) {
                continue;
            }
            const int start = j.starts_at(x, z);
            if (start == 0) {
                for (int h = std::min(0, ground_y(j.tile, x, z) - j.base) - 1; h < 0; ++h) {
                    j.world.set(x, j.base + h, z, plinth);
                }
                j.world.set(x, j.base, z, floor);
            }
            for (int h = start + 1; h <= j.deck(); ++h) {
                j.world.set(x, j.base + h, z, air);
            }
            const bool shaft = stairs.covers(x, z, stairs.walled ? 1 : 0);
            for (const int f : j.floors) {
                if (f > start && (!shaft || f == j.deck())) {
                    j.world.set(x, j.base + f, z, f == j.deck() ? ceiling : floor);
                }
            }
            if (start > 0 && !shaft) {
                j.world.set(x, j.base + start, z, floor);
            }
        }
    }
}

void set_down(Job& j, const Plan& plan, int low, int high, bool top) {
    World& w = j.world;
    const BlockId lamp = j.id("sea_lantern"), lantern = j.id("lantern[hanging=true,waterlogged=false]"), chain = j.id("iron_chain[axis=y,waterlogged=false]");
    constexpr int kLampHigh = 6;  // lamps in halls hang down to this height, or the floor would lie in the dark
    for (const Thing& t : plan.things) {
        if (!j.mine(t.x, t.z) || j.starts_at(t.x, t.z) > low) {
            continue;
        }
        const int from = t.h == kPartition ? 1 : t.h == kLintel ? 3 : t.h, to = t.h >= kPartition ? high - low - 1 : t.h;
        for (int h = from; h <= to; ++h) {
            // Nothing may stand right under a lamp in the ceiling of a low room.
            const bool shades = low + h == high - 1 && t.h < kPartition && std::ranges::find(plan.lamps, std::pair{t.x, t.z}) != plan.lamps.end();
            if (low + h < high && !shades) {
                w.set(t.x, j.base + low + h, t.z, t.block);
            }
        }
    }
    for (const auto& [x, z] : plan.lamps) {
        if (!j.mine(x, z) || j.starts_at(x, z) > low) {
            continue;
        }
        const int tall = high - low;
        if (tall > kLampHigh + 1) {
            for (int h = kLampHigh + 1; h < tall; ++h) {
                w.set(x, j.base + low + h, z, chain);
            }
            w.set(x, j.base + low + kLampHigh, z, lantern);
        } else if ((plan.hanging || top) && tall >= 4) {
            w.set(x, j.base + high - 1, z, lantern);
        } else {
            w.set(x, j.base + high, z, lamp);
        }
    }
}

void furnish(Job& j, const Stairs& stairs) {
    const Shape& s = j.shape;
    Setup setup;
    setup.use = j.from > 0 ? j.look.use_upper : j.look.use_ground;
    setup.axis = j.axis;
    setup.units = j.units;
    setup.mall = j.mall;
    setup.partition = j.look.partition;
    setup.wood = j.look.wood;
    setup.seed = j.seed;
    setup.platforms = j.look.open_sides;
    if (is_flinders(j.b)) {
        for (int z = s.z0; z < s.z0 + s.d; ++z) {
            for (int x = s.x0; x < s.x0 + s.w; ++x) {
                if (s.inner(x, z) && in_flinders_hall(x, z)) {
                    setup.keep.emplace_back(x, z);  // the hall has its own things
                }
            }
        }
    }
    for (std::size_t n = 0; n < s.walls.size(); ++n) {
        const WallSpot& w = s.walls[n];
        const int count = s.faces[static_cast<std::size_t>(w.face)].count;
        const double in_unit = j.axis.u(w.x, w.z) / setup.unit_width;
        const bool shop_door = setup.use == Use::shops && w.face == j.front && std::abs(in_unit - std::floor(in_unit) - 0.5) < 0.32;
        if (static_cast<int>(n) == j.door || w.i == count / 2 || shop_door) {
            setup.keep.emplace_back(w.x - dx(w.out), w.z - dz(w.out));
        }
    }
    const int storeys = static_cast<int>(j.floors.size()) - 1;
    const int first = static_cast<int>(std::ranges::find(j.floors, j.lowest) - j.floors.begin());
    const auto level = [&](int k) { return j.floors[static_cast<std::size_t>(k)]; };
    if (first == 0) {
        set_down(j, plan_floor(j.world, s, stairs, setup), level(0), level(1), storeys == 1);
    }
    const int upper = std::max(first, 1);
    if (upper >= storeys) {
        return;
    }
    // A few plans take turns, as in real towers.
    constexpr int kPlans = 3;
    const BlockId lamp = j.id("sea_lantern"), rug = j.id("light_gray_carpet");
    std::vector<Plan> plans;
    setup.use = j.look.use_upper;
    setup.keep.clear();
    for (int n = 0; n < std::min(kPlans, storeys - upper); ++n) {
        setup.seed = hash_at(j.seed, n, 1, 1);
        plans.push_back(plan_floor(j.world, s, stairs, setup));
    }
    for (int k = upper; k < storeys; ++k) {
        const std::size_t which = static_cast<std::size_t>(k - upper) % plans.size();
        set_down(j, plans[which], level(k), level(k + 1), k == storeys - 1);
        // Lamps of the storey below that lie in this floor get a carpet.
        for (int z = std::max(s.z0, j.world.z0()); z < std::min(s.z0 + s.d, j.world.z0() + region_size); ++z) {
            for (int x = std::max(s.x0, j.world.x0()); x < std::min(s.x0 + s.w, j.world.x0() + region_size); ++x) {
                if (s.inner(x, z) && j.world.get(x, j.base + level(k), z) == lamp) {
                    j.world.set_if_air(x, j.base + level(k) + 1, z, rug);
                }
            }
        }
    }
}

void build(Job& j) {
    const Look& l = j.look;
    int tallest = 4;
    for (std::size_t k = 0; k + 2 < j.floors.size(); ++k) {
        tallest = std::max(tallest, j.floors[k + 1] - j.floors[k]);
    }
    Stairs stairs;
    if (j.floors.size() > 2 && j.from == 0) {
        const bool walled = j.shape.area > 160 && l.use_upper != Use::home_upper;
        const Frame f = frame_of(j.b.outline);
        const double wide = f.half_v;
        const auto liking = [&](double x, double z) {
            const int cx = static_cast<int>(x), cz = static_cast<int>(z);
            if (walled && wide > 9) {
                return -std::hypot(x - f.cx, z - f.cz) + 0.5 * std::min(j.shape.deep(cx, cz), 6);
            }
            // In narrow buildings at the back and against a side wall.
            return 0.6 * j.axis.v(cx, cz) - j.shape.deep(cx, cz);
        };
        // A lower building keeps its stairs out of the towers that stand in it.
        const auto allowed = [&](int x, int z) {
            const int owner = j.field.owner(x, z);
            return owner == j.index || owner == -1;
        };
        stairs = place_stairs(j.shape, tallest, walled, liking, allowed);
        if (!stairs.any && walled) {
            stairs = place_stairs(j.shape, tallest, false, liking, allowed);
        }
    }
    clear_and_floor(j, stairs);
    build_walls(j);
    if (l.use_ground != Use::empty || j.floors.size() > 2) {
        furnish(j, stairs);
    }
    if (stairs.any) {
        build_stairs(j.world, stairs, j.base, j.floors, l.partition, l.step, [](int) { return true; });
        const BlockId lantern = j.id("lantern[hanging=true,waterlogged=false]"), chain = j.id("iron_chain[axis=y,waterlogged=false]");
        for (std::size_t k = 0; j.host != -1 && k + 1 < j.floors.size() && j.floors[k] < j.lowest; ++k) {
            // The podium was furnished before the tower came: a corridor round the stairs joins the rooms they cut apart.
            const int low = j.base + j.floors[k], high = j.base + j.floors[k + 1], wall = stairs.walled ? 1 : 0;
            for (int v = -wall - 1; v <= stairs.length + wall; ++v) {
                for (int lane = -wall - 1; lane <= 2 + wall; ++lane) {
                    const int x = stairs.x(v, lane), z = stairs.z(v, lane);
                    for (int y = low + 1; y < high && j.shape.inner(x, z) && !stairs.covers(x, z, wall); ++y) {
                        if (j.world.get(x, y, z) != lantern && j.world.get(x, y, z) != chain) {
                            j.world.set(x, y, z, air);
                        }
                    }
                }
            }
        }
    }
    build_roof(j);
    build_ground_front(j);
}

std::vector<Unit> units_of(const Job& j, const std::vector<const Spot*>& spots) {
    std::vector<Unit> units;
    std::vector<const Spot*> sorted = spots;
    std::ranges::sort(sorted, {}, [&](const Spot* s) { return std::pair{j.axis.u(static_cast<int>(std::floor(s->at.x)), static_cast<int>(std::floor(s->at.z))), s->id}; });
    const int count = j.front >= 0 ? j.shape.faces[static_cast<std::size_t>(j.front)].count : 0;
    const std::size_t room = static_cast<std::size_t>(std::max(1, count / 7));
    units.resize(room);
    // Each shop takes the free place nearest to where the map has it.
    for (const Spot* s : sorted) {
        const double wish = j.axis.u(static_cast<int>(std::floor(s->at.x)), static_cast<int>(std::floor(s->at.z))) / 7 - 0.5;
        int best = -1;
        for (std::size_t n = 0; n < room; ++n) {
            if (units[n].name.empty() && units[n].trade.empty() && (best == -1 || std::abs(static_cast<double>(n) - wish) < std::abs(static_cast<double>(best) - wish))) {
                best = static_cast<int>(n);
            }
        }
        if (best != -1) {
            units[static_cast<std::size_t>(best)] = {s->name, s->kind == SpotKind::food && s->detail.empty() ? "restaurant" : s->kind == SpotKind::bank ? "bank" : s->detail};
        }
    }
    return units;
}

}  // namespace
}  // namespace built

std::shared_ptr<const built::Field> build_buildings(World& world, const Tile& tile, std::vector<SignText>* signs) {
    using namespace built;
    const auto kept = std::make_shared<Field>(tile);
    Field& field = *kept;
    std::vector<Draft> drafts;
    for (std::size_t n = 0; n < tile.buildings.size(); ++n) {
        if (tile.buildings[n].sort == "platform") {
            continue;  // tram stops belong to the streets
        }
        Shape shape = shape_of(tile.buildings[n].outline);
        if (shape.area >= 4) {
            drafts.push_back({static_cast<int>(n), std::move(shape)});
        }
    }
    const auto building = [&](int index) -> const Building& { return tile.buildings[static_cast<std::size_t>(index)]; };
    // Low ones first: a tower then rises out of its podium.
    std::ranges::sort(drafts, [&](const Draft& a, const Draft& b) {
        const Building &p = building(a.index), &q = building(b.index);
        return p.height != q.height ? p.height < q.height : p.id < q.id;
    });
    for (const Draft& d : drafts) {
        field.put(d.index, d.shape, tile.buildings);
    }
    lay_piers(world, tile, field);
    const Passages passages(world, tile, field);
    const WaterGuard water(world, tile, field, world.id("water[level=0]"));
    std::vector<std::vector<const Spot*>> shops(tile.buildings.size());
    for (const Spot& spot : tile.spots) {
        if (spot.kind != SpotKind::shop && spot.kind != SpotKind::food && spot.kind != SpotKind::bank) {
            continue;
        }
        const int x = static_cast<int>(std::floor(spot.at.x)), z = static_cast<int>(std::floor(spot.at.z));
        for (int r = 0, found = -1; r <= 4 && found == -1; ++r) {
            for (const Dir d : all_dirs) {
                found = found == -1 ? field.owner(x + r * dx(d), z + r * dz(d)) : found;
            }
            if (found != -1) {
                shops[static_cast<std::size_t>(found)].push_back(&spot);
            }
        }
    }
    std::vector<Done> done(tile.buildings.size());
    std::vector<Shape> shops_of_towns;
    std::map<std::string, float, std::less<>> tallest;  // parts with the same name are one building
    for (const Building& b : tile.buildings) {
        if (b.part && !b.name.empty()) {
            float& most = tallest[b.name];
            most = std::max(most, b.height);
        }
    }
    for (Draft& d : drafts) {
        const Building& b = building(d.index);
        int covered = 0, known = 0;
        for (int z = d.shape.z0; z < d.shape.z0 + d.shape.d; ++z) {
            for (int x = d.shape.x0; x < d.shape.x0 + d.shape.w; ++x) {
                if (d.shape.cell(x, z) != Cell::outside && field.known(x, z)) {
                    ++known;
                    const int owner = field.owner(x, z);
                    covered += owner != d.index && owner != -1 && building(owner).from < 3 ? 1 : 0;
                }
            }
        }
        Job j(world, tile, field, b);
        j.index = d.index;
        j.seed = stream_seed(static_cast<std::uint64_t>(b.id), "building");
        j.shape = std::move(d.shape);
        j.signs = signs;
        if (!j.touches_region(9)) {
            continue;
        }
        const CommonGround common(j.shape);
        constexpr int kCanopy = 5;  // high enough for a van
        j.high = std::max(b.sort == "roof" ? kCanopy : 2, static_cast<int>(std::lround(b.height)));
        j.lowest = b.from < 3 ? 0 : static_cast<int>(std::lround(b.from));
        if (b.sort == "roof" && j.high < 12) {
            // The map gives a canopy's lower edge; its posts still stand on the ground, unless a street runs under it.
            const int edge = j.lowest;
            j.lowest = 0;
            j.lowest = in_the_street(j, common) ? edge : 0;
        }
        j.host = host_of(j);
        j.from = j.host == -1 ? j.lowest : 0;
        if (in_the_street(j, common)) {
            continue;
        }
        choose_front(j, common);
        std::vector<Unit> sure;
        for (const Spot* s : shops[static_cast<std::size_t>(d.index)]) {
            if (common.sure(static_cast<int>(std::floor(s->at.x)), static_cast<int>(std::floor(s->at.z)))) {
                sure.push_back({s->name, s->detail});
            }
        }
        // All parts of a building that rise from about the same outline look alike.
        const Done* host = j.host == -1 ? nullptr : &done[static_cast<std::size_t>(j.host)];
        const bool same = host != nullptr && j.shape.area > host->area * 6 / 10;
        Building whole = b;
        if (const auto found = tallest.find(b.name); b.part && found != tallest.end()) {
            j.seed = stream_seed(b.name.size(), b.name);
            whole.height = found->second;
        }
        whole.from = 0;
        j.look = same ? host->look : look_of(tile, whole, j.shape, j.shared_walls, sure, j.seed);
        if (b.part) {
            j.look.plant = 0;  // measured parts show the rooms for machines by themselves
        }
        j.units = units_of(j, shops[static_cast<std::size_t>(d.index)]);
        if (j.door >= 0) {
            const WallSpot& w = j.shape.walls[static_cast<std::size_t>(j.door)];
            j.base = ground_y(tile, w.x + dx(w.out), w.z + dz(w.out));
        } else {
            j.base = host != nullptr && !host->floors.empty() ? host->base : ground_y(tile, common.middle_x(), common.middle_z());
        }
        const double cx = j.shape.x0 + j.shape.w / 2.0, cz = j.shape.z0 + j.shape.d / 2.0;
        if (on_pier(cx, cz) || on_deck(tile, cx, cz)) {
            j.base = kPierDeck;
        }
        if (known > 0 && covered * 100 > known * kStandsIn) {
            continue;
        }
        if (j.look.use_ground == Use::mall) {
            for (const Spot* s : shops[static_cast<std::size_t>(d.index)]) {
                const int x = static_cast<int>(std::floor(s->at.x)), z = static_cast<int>(std::floor(s->at.z));
                if (const int key = mall_place(j.axis.u(x, z), j.axis.v(x, z)).key; key != kAvenue) {
                    j.mall.try_emplace(key, Unit{s->name, s->kind == SpotKind::food && s->detail.empty() ? "restaurant" : s->detail});
                }
            }
        }
        dress_country(j, sure, [&common](int x, int z) { return common.sure(x, z); });
        dress_landmark(j);
        divide_height(j, host != nullptr ? host->floors : std::vector<int>{});
        done[static_cast<std::size_t>(d.index)] = {j.base, j.shape.area, j.floors, j.look};
        if (!build_landmark(j) && !build_country(j)) {
            build(j);
            build_yard(j, [&common](int x, int z) { return common.sure(x, z); });
        }
        crown_landmark(j);
        if (crown_country(j)) {
            shops_of_towns.push_back(j.shape);
        }
        crown_church(j);
        crown_mall(j);
    }
    pave_towns(world, tile, field, shops_of_towns);
    build_grounds(world, tile, field);
    build_st_kilda(world, tile, field);
    build_monuments(world, tile, field, signs);
    passages.clear(world, tile, field);
    open_courtyards(world, tile, field);
    water.restore(world);
    name_shops(world, tile, field);
    return kept;
}

}  // namespace real
