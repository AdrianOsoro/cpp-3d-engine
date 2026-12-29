#include "life/street_places.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <string_view>

#include "core/noise.hpp"
#include "life/real_roads.hpp"
#include "life/street_models.hpp"
#include "life/traffic.hpp"
#include "real/ground.hpp"
#include "real/lanes.hpp"

namespace {

constexpr double kNear = 45, kCrowded = 12;  // as for those who walk by, see real_walks.cpp
constexpr double kLevel = 0.3;               // the ground under one thing may differ by so much
constexpr double kOffTheWay = 1.45;          // from the middle of a footpath, where people walk to either side
constexpr int kRoomReach = 14;               // people in a shop stay this near to its till

double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }
bool any_of(std::string_view text, std::initializer_list<std::string_view> words) {
    return std::ranges::any_of(words, [&](std::string_view w) { return text.contains(w); });
}

class Places {
public:
    Places(const real::Tile& tile, const real::Ground& ground, const World& built, WalkPlan& walks)
        : tile_(tile), ground_(ground), built_(built), walks_(walks), region_(tile.region_x, tile.region_z), seed_(stream_seed(0x57ee7, "street places")) {}

    WorkPlan run() {
        for (const real::Spot& s : tile_.spots) {
            using enum real::SpotKind;
            const double weight = s.kind == shop || s.kind == food ? 1 : s.kind == tram_stop || s.kind == station_entrance ? 2 : s.kind == station ? 5 : 0;
            if (weight > 0) {
                out_.bustle.emplace_back(Spot{s.at.x, 0, s.at.z}, weight);
            }
        }
        for (const WalkPlan::Piece& piece : walks_.pieces) {
            for (const Spot& p : piece.path.points) {
                walked_[cell_of(p)].push_back(p);
            }
        }
        for (const WalkPlan::Piece& piece : walks_.pieces) {
            constexpr double kFine = 0.01;  // some only cut off the tip of a column
            for (double t = 0; !piece.crossing && t <= piece.path.length(); t += kFine) {
                const Spot at = piece.path.at(t).at;
                const int x = real::column(at.x), z = real::column(at.z);
                if (x < built_.x0() || z < built_.z0() || x >= built_.x0() + region_size || z >= built_.z0() + region_size) {
                    continue;
                }
                const real::Cover c = cover(x, z);
                const bool road = c == real::Cover::road || c == real::Cover::tram || c == real::Cover::train;
                if (road && std::abs(at.y - ground_at(x, z)) < 2 && (out_.grazes.empty() || flat(out_.grazes.back(), at) > 0.3)) {
                    out_.grazes.push_back(at);
                }
            }
        }
        find_shops();
        put_out_tables();
        set_up_pitches();
        find_music();
        find_benches();
        find_haunts();
        clear_squares();
        return std::move(out_);
    }

private:
    static constexpr double kCell = 4;
    static std::pair<int, int> cell_of(const Spot& p) { return {static_cast<int>(std::floor(p.x / kCell)), static_cast<int>(std::floor(p.z / kCell))}; }
    bool here(double x, double z) const { return region_of(x, z) == region_; }
    real::Cover cover(double x, double z) const { return ground_.cover.near(real::column(x), real::column(z)); }
    int ground_at(int x, int z) const { return ground_.y_on(x, z); }

    // Can somebody stand in this column with their feet at this height?
    bool stands(int x, int z, double y, int tall = 2) const { return surface_near(built_, x + 0.5, y, z + 0.5, kLevel, tall).has_value(); }
    // Open ground for people on foot: no road, no track, no kerb, nobody's floor.
    bool is_pavement(double x, double z) const {
        using enum real::Cover;
        const real::Cover c = cover(x, z);
        return here(x, z) && (c == footpath || c == path || c == green || c == strip);
    }
    bool clear_of_walks(const Spot& at, double reach) const {
        const auto [cx, cz] = cell_of(at);
        const int around = static_cast<int>(std::ceil(reach / kCell));
        for (int x = cx - around; x <= cx + around; ++x) {
            for (int z = cz - around; z <= cz + around; ++z) {
                const auto found = walked_.find({x, z});
                if (found != walked_.end() && std::ranges::any_of(found->second, [&](const Spot& p) { return std::abs(p.y - at.y) < 2.5 && flat(p, at) < reach; })) {
                    return false;
                }
            }
        }
        return true;
    }
    // From a place that looks along `yaw`: so far to its left, so far ahead.
    static Spot from(const Stand& s, double left, double ahead) {
        const double turned = s.yaw * std::numbers::pi / 180, c = std::cos(turned), n = std::sin(turned);
        return {s.at.x + left * c - ahead * n, s.at.y, s.at.z + left * n + ahead * c};
    }
    // Level pavement under all of a turned rectangle, with nothing on it.
    bool is_free(const Stand& s, double x0, double x1, double z0, double z1, double off_the_way, int tall) const {
        constexpr double kStep = 0.45;
        const int nx = std::max(1, static_cast<int>(std::ceil((x1 - x0) / kStep))), nz = std::max(1, static_cast<int>(std::ceil((z1 - z0) / kStep)));
        for (int i = 0; i <= nx; ++i) {
            for (int k = 0; k <= nz; ++k) {
                const Spot p = from(s, std::lerp(x0, x1, static_cast<double>(i) / nx), std::lerp(z0, z1, static_cast<double>(k) / nz));
                if (!is_pavement(p.x, p.z) || !stands(real::column(p.x), real::column(p.z), p.y, tall) || (off_the_way > 0 && !clear_of_walks(p, off_the_way)) ||
                    std::ranges::any_of(taken_, [&](const auto& t) { return flat(t.first, p) < t.second; })) {
                    return false;
                }
            }
        }
        return true;
    }
    void take(const Stand& s, double x0, double x1, double z0, double z1) {
        constexpr double kStep = 0.8;
        for (double x = x0; x <= x1 + kStep / 2; x += kStep) {
            for (double z = z0; z <= z1 + kStep / 2; z += kStep) {
                taken_.emplace_back(from(s, x, z), kStep * 0.75);
            }
        }
    }

    void find_shops();
    std::optional<WorkPlan::Shop> shop_at(int x, int y, int z) const;
    Trade trade_near(double x, double z, bool food) const;
    void put_out_tables();
    void set_up_pitches();
    void find_music();
    void find_benches();
    void find_haunts();
    void clear_squares();

    const real::Tile& tile_;
    const real::Ground& ground_;
    const World& built_;
    WalkPlan& walks_;
    RegionKey region_;
    std::uint64_t seed_;
    WorkPlan out_;
    std::map<std::pair<int, int>, std::vector<Spot>> walked_;
    std::vector<std::pair<Spot, double>> taken_;
};

Trade trade_of(std::string_view detail) {
    if (any_of(detail, {"cafe", "coffee", "bakery", "ice_cream"})) {
        return Trade::cafe;
    }
    return any_of(detail, {"pub", "bar", "nightclub"}) ? Trade::bar : Trade::restaurant;
}

Trade Places::trade_near(double x, double z, bool food) const {
    double nearest = 16;
    Trade found = !food ? Trade::shop : hash_at(seed_, real::column(x), 1, real::column(z)) % 2 == 0 ? Trade::cafe : Trade::restaurant;
    for (const real::Spot& s : tile_.spots) {
        const double away = std::hypot(s.at.x - x, s.at.z - z);
        if (away >= nearest || s.kind != (food ? real::SpotKind::food : real::SpotKind::shop)) {
            continue;
        }
        nearest = away;
        found = food ? trade_of(s.detail) : any_of(s.detail, {"supermarket", "convenience"}) ? Trade::supermarket : Trade::shop;
    }
    return found;
}

// The till stands on a counter: on one side its keeper with a wall behind them, on the other the customers.
std::optional<WorkPlan::Shop> Places::shop_at(int x, int y, int z) const {
    const double feet = y - 1;
    for (const Dir d : all_dirs) {
        const int bx = x + dx(d), bz = z + dz(d), fx = x - dx(d), fz = z - dz(d);
        if (!stands(bx, bz, feet) || !stands(fx, fz, feet) || stands(bx + dx(d), bz + dz(d), feet)) {
            continue;
        }
        WorkPlan::Shop shop;
        shop.y = feet;
        shop.till = {{bx + 0.5, feet, bz + 0.5}, yaw_of(-dx(d), -dz(d))};
        shop.before = {{fx + 0.5, feet, fz + 0.5}, yaw_of(dx(d), dz(d))};
        // Behind the counter only its keeper has any business.
        std::set<std::pair<int, int>> behind{{bx, bz}};
        const Dir side = turn(d, 1);
        for (const int way : {-1, 1}) {
            for (int n = 1; n < 7; ++n) {
                const int sx = bx + way * n * dx(side), sz = bz + way * n * dz(side);
                if (!stands(sx, sz, feet)) {
                    break;
                }
                behind.insert({sx, sz});
                if (stands(sx - dx(d), sz - dz(d), feet)) {
                    break;  // the end of the counter
                }
            }
        }
        std::set<std::pair<int, int>> known{{fx, fz}};
        std::vector<std::pair<int, int>> queue{{fx, fz}};
        for (std::size_t i = 0; i < queue.size(); ++i) {
            for (const Dir to : all_dirs) {
                const int nx = queue[i].first + dx(to), nz = queue[i].second + dz(to);
                if (std::abs(nx - x) <= kRoomReach && std::abs(nz - z) <= kRoomReach && here(nx, nz) && !behind.contains({nx, nz}) && cover(nx, nz) == real::Cover::building && stands(nx, nz, feet) &&
                    known.insert({nx, nz}).second) {
                    queue.emplace_back(nx, nz);
                }
            }
        }
        shop.floor.assign(known.begin(), known.end());
        shop.trade = trade_near(x + 0.5, z + 0.5, built_.state(built_.get(x, y - 1, z)) == "minecraft:polished_blackstone");
        return shop;
    }
    return std::nullopt;
}

void Places::find_shops() {
    constexpr int kUp = 4, kDown = 3, kFewest = 6;
    enum : std::uint8_t { nothing, till, table };
    std::vector<std::uint8_t> sort;
    for (const std::string& state : built_.palette().states()) {
        const bool is_table = state.ends_with("_pressure_plate[powered=false]") || state == "minecraft:white_carpet";
        sort.push_back(state == "minecraft:heavy_weighted_pressure_plate[power=0]" ? till : is_table ? table : nothing);
    }
    std::vector<std::array<int, 3>> tables;
    std::set<std::array<int, 3>> covered;  // floor that belongs to a shop
    for (int z = built_.z0(); z < built_.z0() + region_size; ++z) {
        for (int x = built_.x0(); x < built_.x0() + region_size; ++x) {
            if (cover(x, z) != real::Cover::building) {
                continue;
            }
            const int y0 = ground_at(x, z);
            for (int y = y0 - kDown; y <= y0 + kUp; ++y) {
                const std::uint8_t what = sort[built_.get(x, y, z)];
                if (what == table) {
                    tables.push_back({x, y, z});
                } else if (what == till) {
                    auto shop = shop_at(x, y, z);
                    if (!shop || static_cast<int>(shop->floor.size()) < kFewest || covered.contains({real::column(shop->before.at.x), y, real::column(shop->before.at.z)})) {
                        continue;
                    }
                    for (const auto& [fx, fz] : shop->floor) {
                        covered.insert({fx, y, fz});
                    }
                    out_.shops.push_back(std::move(*shop));
                }
            }
        }
    }
    for (const auto& [x, y, z] : tables) {
        for (const Dir d : all_dirs) {
            const int cx = x + dx(d), cz = z + dz(d);
            if (!built_.state(built_.get(cx, y - 1, cz)).contains("_stairs[facing=" + std::string(name_of(d)) + ",half=bottom")) {
                continue;
            }
            for (WorkPlan::Shop& shop : out_.shops) {
                if (shop.y == y - 1 && std::ranges::any_of(all_dirs, [&](Dir to) { return std::ranges::binary_search(shop.floor, std::pair{cx + dx(to), cz + dz(to)}); })) {
                    constexpr double kForward = 0.12;  // off the back of the chair
                    shop.seats.push_back({{cx + 0.5 - dx(d) * kForward, y - 0.5, cz + 0.5 - dz(d) * kForward}, yaw_of(-dx(d), -dz(d))});
                    break;
                }
            }
        }
    }
}

// Before cafes and restaurants, along the wall, where the footpath is wide enough.
void Places::put_out_tables() {
    constexpr double kFar = 13, kApart = 2.6, kWall = 2.4;
    constexpr int kMost = 4;
    constexpr double kLong = 1.25, kWide = 0.5;  // half of a table with its chairs
    for (const real::Spot& s : tile_.spots) {
        if (s.kind != real::SpotKind::food || !here(s.at.x, s.at.z)) {
            continue;
        }
        const Trade trade = trade_of(s.detail);
        struct Candidate {
            double cost;
            Stand at;
        };
        std::vector<Candidate> found;
        for (const WalkPlan::Piece& piece : walks_.pieces) {
            if (piece.crossing || piece.path.length() < 3) {
                continue;
            }
            for (double along = 1; along < piece.path.length() - 1; along += 0.5) {
                const Pose p = piece.path.at(along);
                const double away = std::hypot(p.at.x - s.at.x, p.at.z - s.at.z);
                if (away > kFar) {
                    continue;
                }
                const double toward = (s.at.x - p.at.x) * -p.along_z + (s.at.z - p.at.z) * p.along_x;
                const double side = toward < 0 ? -1 : 1;
                for (double out = kOffTheWay + 0.3; out < 5; out += 0.25) {
                    const Stand stand{{p.at.x - p.along_z * side * out, p.at.y, p.at.z + p.along_x * side * out}, yaw_of(p.along_x, p.along_z)};
                    if (cover(stand.at.x - p.along_z * side * kWall, stand.at.z + p.along_x * side * kWall) == real::Cover::building && is_free(stand, -kWide, kWide, -kLong, kLong, kOffTheWay - 0.3, 3)) {
                        found.push_back({away - out * 0.8, stand});
                    }
                }
            }
        }
        std::ranges::stable_sort(found, {}, &Candidate::cost);
        std::vector<Spot> mine;
        for (const Candidate& c : found) {
            if (static_cast<int>(mine.size()) >= kMost || std::ranges::any_of(mine, [&](const Spot& m) { return flat(m, c.at.at) < kApart; }) || !is_free(c.at, -kWide, kWide, -kLong, kLong, kOffTheWay - 0.3, 3)) {
                continue;
            }
            const std::uint64_t dice = hash_at(seed_, real::column(c.at.at.x), 2, real::column(c.at.at.z));
            out_.tables.push_back({c.at, trade, dice % 3 == 0 && is_free(c.at, -0.9, 0.9, -0.9, 0.9, 0, 4)});
            mine.push_back(c.at.at);
            take(c.at, -kWide, kWide, -kLong, kLong);
        }
    }
}

// Vans and stalls stand in squares only, each with room for its queue.
void Places::set_up_pitches() {
    constexpr double kApart = 42, kEnough = 0.15;
    constexpr int kEvery = 3, kTurns = 8, kInLine = 6;
    struct Candidate {
        std::uint64_t order;
        Spot at;
    };
    std::vector<Candidate> candidates;
    for (const WalkPlan::Square& q : walks_.squares) {
        if (q.cells_each > 30) {
            continue;  // a park
        }
        for (int i = 0; i < q.width * q.depth; ++i) {
            const int x = q.x0 + i % q.width, z = q.z0 + i / q.width;
            if (q.inside[static_cast<std::size_t>(i)] && x % kEvery == 0 && z % kEvery == 0) {
                const auto top = surface_near(built_, x + 0.5, ground_at(x, z), z + 0.5, 1, 4);
                if (top && out_.busy_at(x, z) > kEnough) {
                    candidates.push_back({hash_at(seed_, x, 3, z), {x + 0.5, *top, z + 0.5}});
                }
            }
        }
    }
    std::ranges::sort(candidates, {}, &Candidate::order);
    std::size_t number = hash_at(seed_, region_.first, 4, region_.second) % kVendors.size();
    for (const Candidate& c : candidates) {
        if (std::ranges::any_of(out_.pitches, [&](const WorkPlan::Pitch& p) { return flat(p.at.at, c.at) < kApart; })) {
            continue;
        }
        // The next region has its own, and does not know of these.
        const double edge = std::min({c.at.x - built_.x0(), built_.x0() + region_size - c.at.x, c.at.z - built_.z0(), built_.z0() + region_size - c.at.z});
        if (edge < kApart / 3) {
            continue;
        }
        const Vendor& vendor = kVendors[number % kVendors.size()];
        const double half = vendor.length / 2, deep = vendor.depth / 2;
        for (int n = 0; n < kTurns; ++n) {
            constexpr double kCityGrid = 28;  // degrees off the blocks
            WorkPlan::Pitch pitch;
            pitch.at = {c.at, static_cast<float>(std::remainder(kCityGrid + (static_cast<int>(c.order >> 8 & 7) + n) * 45.0, 360.0))};
            pitch.kind = static_cast<int>(number % kVendors.size());
            const double last = deep + 0.8 + (kInLine - 1) * 0.95;
            if (!is_free(pitch.at, -half - 0.4, half + 0.4, -deep - 0.4, deep + 0.4, 2, 4) || !is_free(pitch.at, -3.4, 3.4, deep + 0.4, last + 0.5, 0.9, 2)) {
                continue;
            }
            for (int i = 0; i < kInLine; ++i) {
                pitch.line.push_back({from(pitch.at, 0, deep + 0.8 + i * 0.95), static_cast<float>(std::remainder(pitch.at.yaw + 180.0, 360.0))});
            }
            for (const auto& [left, ahead] : {std::pair{-2.7, 2.2}, {2.6, 2.6}, {-2.9, 4.2}, {2.9, 4.6}}) {
                pitch.eating.push_back({from(pitch.at, left, deep + ahead), static_cast<float>(std::remainder(pitch.at.yaw + (left < 0 ? -70 : 70), 360.0))});
            }
            take(pitch.at, -half - 0.4, half + 0.4, -deep - 0.4, deep + 0.4);
            take(pitch.at, -3.4, 3.4, deep + 0.4, last + 0.5);
            out_.pitches.push_back(std::move(pitch));
            ++number;
            break;
        }
    }
}

// Where many pass, beside the footpath.
void Places::find_music() {
    constexpr double kApart = 70, kEnough = 0.6, kBeside = 2.2;
    struct Candidate {
        std::uint64_t order;
        Stand at;
        bool in_square = false;
    };
    std::vector<Candidate> candidates;
    for (const WalkPlan::Piece& piece : walks_.pieces) {
        if (piece.crossing || piece.path.length() < 6) {
            continue;
        }
        for (double along = 3; along < piece.path.length() - 3; along += 4) {
            const Pose p = piece.path.at(along);
            if (out_.busy_at(p.at.x, p.at.z) < kEnough) {
                continue;
            }
            for (const double side : {-1.0, 1.0}) {
                const Spot at{p.at.x - p.along_z * side * kBeside, p.at.y, p.at.z + p.along_x * side * kBeside};
                candidates.push_back({hash_at(seed_, real::column(at.x * 2), 5, real::column(at.z * 2)), {at, yaw_of(p.along_z * side, -p.along_x * side)}, false});
            }
        }
    }
    // In a square there is room for those who listen.
    constexpr int kEvery = 4;
    for (const WalkPlan::Square& q : walks_.squares) {
        for (int i = 0; i < q.width * q.depth; ++i) {
            const int x = q.x0 + i % q.width, z = q.z0 + i / q.width;
            if (q.cells_each < 30 && q.inside[static_cast<std::size_t>(i)] && x % kEvery == 0 && z % kEvery == 0) {
                const std::uint64_t order = hash_at(seed_, x, 8, z);
                if (const auto top = surface_near(built_, x + 0.5, ground_at(x, z), z + 0.5, 1, 3); top && out_.busy_at(x, z) > kEnough / 2) {
                    candidates.push_back({order >> 2, {{x + 0.5, *top, z + 0.5}, static_cast<float>(static_cast<int>(order % 8) * 45 - 152)}, true});
                }
            }
        }
    }
    std::ranges::sort(candidates, {}, &Candidate::order);
    for (const Candidate& c : candidates) {
        if (std::ranges::any_of(out_.music, [&](const WorkPlan::Music& m) { return flat(m.at.at, c.at.at) < kApart; }) || !is_free(c.at, -0.9, 0.9, -0.5, 0.6, kOffTheWay, 3)) {
            continue;
        }
        WorkPlan::Music music{c.at, {}};
        for (const double angle : {-62.0, 58.0, -36.0, 30.0, 4.0}) {
            const double turned = angle * std::numbers::pi / 180, away = 2.5 + std::abs(angle) / 90;
            const Spot at = from(c.at, std::sin(turned) * away, std::cos(turned) * away);
            const Stand listener{at, yaw_of(c.at.at.x - at.x, c.at.at.z - at.z)};
            if (is_free(listener, -0.35, 0.35, -0.35, 0.35, 1.1, 2)) {
                music.listeners.push_back(listener);
            }
        }
        if (c.in_square && music.listeners.size() < 3) {
            continue;
        }
        take(c.at, -0.9, 0.9, -0.5, 0.6);
        for (const Stand& listener : music.listeners) {
            taken_.emplace_back(listener.at, 0.6);
        }
        out_.music.push_back(std::move(music));
    }
}

void Places::find_benches() {
    std::set<std::array<int, 3>> known;
    for (const real::Spot& s : tile_.spots) {
        if (s.kind != real::SpotKind::bench) {
            continue;
        }
        constexpr int kMoved = 4;
        std::optional<std::pair<double, std::array<int, 3>>> best;
        for (int z = real::column(s.at.z) - kMoved; z <= real::column(s.at.z) + kMoved; ++z) {
            for (int x = real::column(s.at.x) - kMoved; x <= real::column(s.at.x) + kMoved; ++x) {
                if (!here(x, z)) {
                    continue;
                }
                for (int y = ground_at(x, z) - 1; y <= ground_at(x, z) + 1; ++y) {
                    const double away = std::hypot(x + 0.5 - s.at.x, z + 0.5 - s.at.z);
                    if ((!best || away < best->first) && built_.state(built_.get(x, y, z)).starts_with("minecraft:dark_oak_stairs[facing=")) {
                        best = {away, {x, y, z}};
                    }
                }
            }
        }
        if (!best || !known.insert(best->second).second) {
            continue;
        }
        const auto [x, y, z] = best->second;
        for (const Dir back : all_dirs) {
            if (built_.state(built_.get(x, y, z)).contains("facing=" + std::string(name_of(back)) + ",half=bottom") && built_.get(x, y + 1, z) == air && stands(x - dx(back), z - dz(back), y)) {
                out_.benches.push_back({{x + 0.5 - dx(back) * 0.12, y + 0.5, z + 0.5 - dz(back) * 0.12}, yaw_of(-dx(back), -dz(back))});
            }
        }
    }
}

// Water, a square, a park or the garden of a house: what lies round a place says who lives there.
void Places::find_haunts() {
    constexpr int kEvery = 22, kReach = 5, kShore = 5;
    constexpr std::size_t kFewest = 14;
    constexpr double kYard = 13;
    enum : std::uint8_t { elsewhere, square, park };
    std::vector<std::uint8_t> open(static_cast<std::size_t>(region_size) * region_size, elsewhere);
    for (const WalkPlan::Square& q : walks_.squares) {
        for (int i = 0; i < q.width * q.depth; ++i) {
            const int x = q.x0 + i % q.width - built_.x0(), z = q.z0 + i / q.width - built_.z0();
            if (q.inside[static_cast<std::size_t>(i)] && x >= 0 && z >= 0 && x < region_size && z < region_size) {
                open[static_cast<std::size_t>(z) * region_size + static_cast<std::size_t>(x)] = q.cells_each < 30 ? square : park;
            }
        }
    }
    std::vector<Spot> houses;
    for (const real::Building& b : tile_.buildings) {
        if (b.outline.outer.empty() || !any_of(b.sort, {"house", "detached", "semidetached_house", "terrace", "residential", "bungalow"}) || b.height > 12) {
            continue;
        }
        Spot middle;
        for (const real::Metres& p : b.outline.outer) {
            middle.x += p.x / static_cast<double>(b.outline.outer.size());
            middle.z += p.z / static_cast<double>(b.outline.outer.size());
        }
        houses.push_back(middle);
    }
    for (int gz = built_.z0(); gz < built_.z0() + region_size; gz += kEvery) {
        for (int gx = built_.x0(); gx < built_.x0() + region_size; gx += kEvery) {
            const std::uint64_t dice = hash_at(seed_, gx, 9, gz);
            const int x = gx + static_cast<int>(dice % kEvery), z = gz + static_cast<int>(dice / kEvery % kEvery);
            if (!is_pavement(x, z)) {
                continue;
            }
            const auto top = surface_near(built_, x + 0.5, ground_at(x, z), z + 0.5, 1, 2);
            if (!top) {
                continue;
            }
            bool shore = false;
            for (int oz = -kShore; oz <= kShore; ++oz) {
                for (int ox = -kShore; ox <= kShore; ++ox) {
                    shore = shore || cover(x + ox, z + oz) == real::Cover::water;
                }
            }
            Haunt haunt;
            haunt.at = {x + 0.5, *top, z + 0.5};
            const std::uint8_t around = open[static_cast<std::size_t>(z - built_.z0()) * region_size + static_cast<std::size_t>(x - built_.x0())];
            const bool green = cover(x, z) == real::Cover::green;
            if (shore) {
                haunt.sort = Haunt::Sort::gulls;
            } else if (around == square) {
                haunt.sort = Haunt::Sort::pigeons;
            } else if (around == park && green) {
                const auto which = dice >> 32 & 7;
                haunt.sort = which < 3 ? Haunt::Sort::magpies : which < 6 ? Haunt::Sort::dog : Haunt::Sort::possum;
            } else if (green && std::ranges::any_of(houses, [&](const Spot& h) { return flat(h, haunt.at) < kYard; })) {
                haunt.sort = (dice >> 32 & 3) == 0 ? Haunt::Sort::possum : Haunt::Sort::cat;
            } else {
                continue;
            }
            // On from there, wherever one can walk; a dog keeps off the footpaths.
            haunt.cells.push_back(haunt.at);
            for (std::size_t i = 0; i < haunt.cells.size(); ++i) {
                for (const Dir d : all_dirs) {
                    const Spot from = haunt.cells[i];
                    const int nx = real::column(from.x) + dx(d), nz = real::column(from.z) + dz(d);
                    if (std::hypot(nx - x, nz - z) > kReach || !is_pavement(nx, nz) || std::ranges::any_of(haunt.cells, [&](const Spot& s) { return real::column(s.x) == nx && real::column(s.z) == nz; }) ||
                        (haunt.sort == Haunt::Sort::dog && cover(nx, nz) != real::Cover::green)) {
                        continue;
                    }
                    const auto next = surface_near(built_, nx + 0.5, from.y, nz + 0.5, 0.6, 2);
                    if (next && std::ranges::none_of(taken_, [&](const auto& t) { return std::hypot(t.first.x - nx - 0.5, t.first.z - nz - 0.5) < t.second + 0.3; })) {
                        haunt.cells.push_back({nx + 0.5, *next, nz + 0.5});
                    }
                }
            }
            if (haunt.cells.size() >= kFewest) {
                out_.haunts.push_back(std::move(haunt));
            }
        }
    }
}

void Places::clear_squares() {
    for (WalkPlan::Square& q : walks_.squares) {
        for (const auto& [at, reach] : taken_) {
            for (const double ox : {-0.4, 0.4}) {
                for (const double oz : {-0.4, 0.4}) {
                    const int x = real::column(at.x + ox) - q.x0, z = real::column(at.z + oz) - q.z0;
                    if (x >= 0 && z >= 0 && x < q.width && z < q.depth) {
                        q.inside[static_cast<std::size_t>(z * q.width + x)] = false;
                    }
                }
            }
        }
    }
}

}  // namespace

double WorkPlan::busy_at(double x, double z) const {
    double busy = 0;
    for (const auto& [at, weight] : bustle) {
        busy += std::hypot(at.x - x, at.z - z) < kNear ? weight : 0;
    }
    return std::min(1.0, busy / kCrowded);
}

WorkPlan plan_work(const real::Tile& tile, const real::Ground& ground, const World& built, WalkPlan& walks) { return Places(tile, ground, built, walks).run(); }
