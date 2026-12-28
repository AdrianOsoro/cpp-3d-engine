// Finds out from the finished blocks who belongs where, and checks every post before it leaves the generator.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <tuple>

#include "core/block_state.hpp"
#include "detail/town.hpp"

namespace jobs {

namespace {

enum class Thing : std::uint8_t { none, oven, forge, bench, lectern, books, brewing, counter, chair, field, scaffold, white_bed, blackboard, screen };

Thing thing_of(const BlockState& state) {
    const std::string_view name = state.name;
    if (name == "smoker" || name == "furnace") { return Thing::oven; }
    if (name.ends_with("anvil") || name == "smithing_table" || name == "blast_furnace" || name == "grindstone" || name == "stonecutter") { return Thing::forge; }
    if (name == "loom" || name == "cartography_table" || name == "fletching_table") { return Thing::bench; }
    if (name == "lectern") { return Thing::lectern; }
    if (name.ends_with("bookshelf")) { return Thing::books; }
    if (name == "brewing_stand") { return Thing::brewing; }
    if (name == "barrel" || (name.ends_with("_slab") && state.get("type") == "top")) { return Thing::counter; }
    if (name.ends_with("_stairs") && state.get("half", "bottom") == "bottom") { return Thing::chair; }
    if (name == "farmland") { return Thing::field; }
    if (name == "scaffolding") { return Thing::scaffold; }
    if (name == "white_bed") { return Thing::white_bed; }
    if (name == "green_terracotta") { return Thing::blackboard; }
    if (name.ends_with("_pane")) { return Thing::screen; }
    return Thing::none;
}

Dir facing_of(const BlockState& state) {
    const auto text = state.get("facing", "north");
    return text == "east" ? Dir::east : text == "south" ? Dir::south : text == "west" ? Dir::west : Dir::north;
}

class Finder {
public:
    Finder(Town& town, const Survey& survey) : t_(town), s_(survey), w_(town.world), posts_(town.world.posts()) {
        for (const std::string& text : w_.palette().states()) {
            const BlockState state(text);
            things_.push_back(thing_of(state));
            facings_.push_back(facing_of(state));
            names_.push_back(state.name);
        }
        for (const Post& p : posts_.all()) {
            explicit_.insert(near_key(static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), static_cast<int>(std::floor(p.z))));
        }
    }

    void run() {
        line_up();
        // What some rooms are shows on their walls, so walls come first.
        each_thing([&](Thing thing, int x, int y, int z, BlockId) {
            if (thing == Thing::blackboard) {
                blackboard(x, y, z);
            }
        });
        each_thing([&](Thing thing, int x, int y, int z, BlockId id) {
            switch (thing) {
                case Thing::counter: counter(x, y, z); break;
                case Thing::chair: chair(x, y, z, facings_[id]); break;
                case Thing::oven: beside(x, y, z, facings_[id], t_.kind == PlaceKind::city && upstairs(x, y, z) ? Role::resident : Role::cook, 7, 0.5); break;
                case Thing::forge: beside(x, y, z, facings_[id], t_.kind == PlaceKind::city ? Role::mechanic : Role::smith, 7, 1); break;
                case Thing::bench: beside(x, y, z, facings_[id], Role::artisan, 8, 0.7); break;
                case Thing::lectern: beside(x, y, z, facings_[id], ceiling(x, y, z) > 6 ? Role::priest : Role::scholar, 8, 1); break;
                case Thing::books: beside(x, y, z, facings_[id], Role::reader, 12, 0.5); break;
                case Thing::brewing: beside(x, y, z, facings_[id], t_.kind == PlaceKind::city ? Role::doctor : Role::scholar, 8, 1); break;
                case Thing::white_bed: beside(x, y, z, facings_[id], Role::nurse, 9, t_.kind == PlaceKind::city ? 1 : 0); break;
                case Thing::field: field(x, y, z); break;
                case Thing::scaffold: scaffold(x, y, z); break;
                default: break;
            }
        });
    }

private:
    // A generator that names only the first place of a queue leaves it to us where the others stand.
    void line_up() {
        const std::size_t told = posts_.all().size();
        for (std::size_t i = 0; i < told; ++i) {
            const Post first = posts_.all()[i];
            if (first.doing != Doing::queues || first.yaw != kTowardsWork) {
                continue;
            }
            const int x = static_cast<int>(std::floor(first.x)), y = static_cast<int>(std::floor(first.y)), z = static_cast<int>(std::floor(first.z));
            // Towards whoever serves there, else towards any counter.
            double best = 7;
            float yaw = 0;
            for (const Post& other : posts_.all()) {
                const double away = std::hypot(other.x - first.x, other.z - first.z);
                if (other.doing != Doing::queues && other.trade == first.trade && std::abs(other.y - first.y) < 1 && away < best) {
                    best = away;
                    yaw = static_cast<float>(std::atan2(-(other.x - first.x), other.z - first.z) * 180 / 3.14159265358979);
                }
            }
            const Dir towards = all_dirs[static_cast<std::size_t>(((static_cast<int>(std::lround(yaw / 90)) + 6) % 4))];
            Dir along = opposite(towards);
            int longest = 0;
            for (const Dir d : {opposite(towards), turn(towards, 1), turn(towards, 3)}) {
                int length = 0;
                while (length < 3 && stands(x + dx(d) * (length + 1), y, z + dz(d) * (length + 1))) {
                    ++length;
                }
                if (length > longest) {
                    longest = length;
                    along = d;
                }
            }
            const int scene = posts_.begin_scene();
            posts_.all()[i].scene = scene;
            posts_.all()[i].yaw = yaw_towards(towards);
            for (int k = 1; k <= longest; ++k) {
                Post& next = posts_.browse(x + dx(along) * k, y, z + dz(along) * k, opposite(along), first.hours);
                next.doing = Doing::queues;
                next.place = k;
            }
            posts_.end_scene();
        }
    }

    template <typename Action>
    void each_thing(Action action) {
        std::vector<bool> wanted;
        for (const Thing t : things_) {
            wanted.push_back(t != Thing::none);
        }
        for (int y = bottom_y; y < top_y; ++y) {
            for (int z = w_.z0(); z < w_.z0() + region_size; ++z) {
                for (int x = w_.x0(); x < w_.x0() + region_size; ++x) {
                    const BlockId id = w_.get(x, y, z);
                    if (id < wanted.size() && wanted[id]) {
                        action(things_[id], x, y, z, id);
                    }
                }
            }
        }
    }

    Thing at(int x, int y, int z) const {
        const BlockId id = w_.get(x, y, z);
        return id < things_.size() ? things_[id] : Thing::none;
    }
const std::string& name_at(int x, int y, int z) const {
        static const std::string kNew;  // towels and opened doors, which say nothing about who works there
        const BlockId id = w_.get(x, y, z);
        return id < names_.size() ? names_[id] : kNew;
    }
    bool stands(int x, int y, int z) const { return s_.reached(x, Survey::half_of(y), z); }
    double chance(int x, int y, int z, int salt) const { return unit_at(t_.seed ^ static_cast<std::uint64_t>(salt), x, y, z); }

    static std::tuple<int, int, int> near_key(int x, int y, int z) { return {x >> 2, y >> 2, z >> 2}; }
    // Somebody said themselves who works here.
    bool is_told(int x, int y, int z) const {
        for (const int ox : {-3, 0, 3}) {
            for (const int oz : {-3, 0, 3}) {
                if (explicit_.contains(near_key(x + ox, y, z + oz))) {
                    return true;
                }
            }
        }
        return false;
    }
    // One of a kind for so many blocks, or a wall of ovens would have a cook each.
    bool enough(Role role, int x, int y, int z, int apart) {
        auto& known = found_[role];
        if (std::ranges::any_of(known, [&](const Vec3& p) { return std::abs(p.y - y) < 3 && std::abs(p.x - x) < apart && std::abs(p.z - z) < apart; })) {
            return true;
        }
        known.push_back({x, y, z});
        return false;
    }

    int street_level(int x, int z) const {
        const int cx = x - w_.x0(), cz = z - w_.z0();
        return Map<int>::inside(cx, cz) ? near_level_(cx, cz) : 0;
    }
    bool upstairs(int x, int y, int z) const { return std::abs(Survey::half_of(y) - street_level(x, z)) > 5; }

    int ceiling(int x, int y, int z) const {
        int h = 1;
        while (h < 12 && w_.get(x, y + h, z) == air) {
            ++h;
        }
        return h;
    }

    // Someone who stands before a piece of furniture and faces it.
    void beside(int x, int y, int z, Dir front, Role role, int apart, double share) {
        if (chance(x, y, z, 3) >= share || is_told(x, y, z)) {
            return;
        }
        for (const Dir d : {front, turn(front, 1), turn(front, 3), opposite(front)}) {
            const int px = x + dx(d), pz = z + dz(d);
            if (stands(px, y, pz)) {
                if (!enough(role, x, y, z, apart)) {
                    posts_.work(px, y, pz, opposite(d), role);
                }
                return;
            }
        }
    }

    // An open shop has an open door, and people walk through.
    void open_door(int x, int y, int z) {
        for (int h = 0; h < 2; ++h) {
            std::string state = w_.state(w_.get(x, y + h, z));
            if (const auto at = state.find("open=false"); state.contains("_door[") && at != std::string::npos) {
                w_.set(x, y + h, z, w_.id(state.replace(at, 10, "open=true").substr(std::string_view("minecraft:").size())));
            }
        }
    }
    void open_way_out(const Vec3& from) {
        std::vector<Vec3> way;
        if (steps_out(from.x, from.y, from.z, &way) == kFar) {
            return;
        }
        for (const Vec3& p : way) {
            const int y = bottom_y + p.y / 2;
            if (!s_.is(p.x, y, p.z, Survey::kDoor)) {
                continue;
            }
            open_door(p.x, y, p.z);
            for (const Dir d : all_dirs) {  // the other wing
                open_door(p.x + dx(d), y, p.z + dz(d));
            }
        }
    }

    static constexpr int kFar = 999;
    // How many steps from here to the open air, up to a limit, and which.
    int steps_out(int x, int y, int z, std::vector<Vec3>* way = nullptr) const {
        constexpr std::size_t kMost = 700;
        const int half = Survey::half_of(y);
        std::vector<std::pair<Vec3, int>> queue{{{x, half, z}, 0}};
        std::vector<std::size_t> came{0};
        std::set<std::pair<int, int>> seen{{x, z}};
        for (std::size_t i = 0; i < queue.size() && i < kMost; ++i) {
            const auto [p, steps] = queue[i];
            if (s_.under_sky(p.x, p.y, p.z)) {
                for (std::size_t k = i; way != nullptr && k != 0; k = came[k]) {
                    way->push_back(queue[k].first);
                }
                return steps;
            }
            for (const Dir d : all_dirs) {
                const int nx = p.x + dx(d), nz = p.z + dz(d);
                const int h = s_.feet_near(nx, p.y, nz, 1);
                if (h != 0 && seen.insert({nx, nz}).second) {
                    queue.push_back({{nx, h, nz}, steps + 1});
                    came.push_back(i);
                }
            }
        }
        return kFar;
    }

    // A row at hand height with room to stand on both sides is a counter: its keeper stands on the side further from the
    // street, the customers on the other.
    void counter(int x, int y, int z) {
        for (const Dir along : {Dir::east, Dir::south}) {
            const Dir across = turn(along, 1);
            const auto part = [&](int i) {
                const int cx = x + dx(along) * i, cz = z + dz(along) * i;
                return at(cx, y, cz) == Thing::counter && stands(cx + dx(across), y, cz + dz(across)) && stands(cx - dx(across), y, cz - dz(across));
            };
            if (!part(0) || part(-1)) {
                continue;
            }
            int length = 1;
            while (length < 24 && part(length)) {
                ++length;
            }
            if (length < 2) {
                continue;
            }
            const auto place = [&](int i, Dir side, int away) { return Vec3{x + dx(along) * i + dx(side) * away, y, z + dz(along) * i + dz(side) * away}; };
            constexpr int kEach = 7;  // of a long counter
            for (int first = 0; first + 1 < length; first += kEach) {
                const int i = first + (std::min(length - first, kEach) - 1) / 2;
                const Vec3 a = place(i, across, 1), b = place(i, opposite(across), 1);
                if (is_told(x + dx(along) * i, y, z + dz(along) * i)) {
                    continue;
                }
                const int out_a = steps_out(a.x, a.y, a.z), out_b = steps_out(b.x, b.y, b.z);
                const bool keeper_at_a = out_a != out_b ? out_a > out_b : !s_.under_sky(a.x, Survey::half_of(y), a.z) || s_.under_sky(b.x, Survey::half_of(y), b.z);
                const Dir back = keeper_at_a ? across : opposite(across), front = opposite(back);
                const Vec3 keeper = place(i, back, 1), first_customer = place(i, front, 1);
                Role role = Role::keeper;
                for (int k = -2; k <= 2; ++k) {
                    const Vec3 on = place(std::clamp(i + k, 0, length - 1), back, 0);
                    const std::string& goods = name_at(on.x, y + 1, on.z);
                    role = goods.contains("cake") || goods.contains("hay_block")          ? Role::baker
                           : goods.starts_with("potted_")                                ? Role::florist
                           : goods.contains("melon") || goods.contains("pumpkin")        ? Role::greengrocer
                           : goods.contains("ice")                                       ? Role::keeper
                                                                                         : role;
                }
                posts_.begin_scene();
                posts_.work(keeper.x, keeper.y, keeper.z, front, role);
                const Hours open = habit_of(role).hours;
                posts_.queue(first_customer.x, first_customer.y, first_customer.z, back, 3, open);
                if (length > 4) {
                    const Vec3 look = place(std::min(i + 2, length - 1), front, 1);
                    posts_.browse(look.x, look.y, look.z, back, open);
                }
                posts_.end_scene();
                open_way_out(first_customer);
                goods_round(first_customer, open);
            }
        }
    }

    // Customers who look at what stands along the walls of a shop.
    void goods_round(const Vec3& from, Hours open) {
        constexpr int kReach = 5;
        int found = 0;
        for (int oz = -kReach; oz <= kReach && found < 3; ++oz) {
            for (int ox = -kReach; ox <= kReach && found < 3; ++ox) {
                const int px = from.x + ox, pz = from.z + oz;
                if (chance(px, from.y, pz, 5) > 0.25 || std::max(std::abs(ox), std::abs(oz)) < 2 || !stands(px, from.y, pz) || s_.under_sky(px, Survey::half_of(from.y), pz)) {
                    continue;
                }
                for (const Dir d : all_dirs) {
                    const std::string& goods = name_at(px + dx(d), from.y, pz + dz(d));
                    static constexpr std::array<std::string_view, 11> kGoods{"barrel", "chest", "bookshelf", "wool", "melon", "pumpkin", "hay_block", "pot", "composter", "kelp", "note_block"};
                    if (std::ranges::any_of(kGoods, [&](std::string_view part) { return goods.contains(part); })) {
                        posts_.browse(px, from.y, pz, d, open);
                        ++found;
                        break;
                    }
                }
            }
        }
    }

    void chair(int x, int y, int z, Dir back) {
        const Dir front = opposite(back), side = turn(front, 1);
        const int fx = x + dx(front), fz = z + dz(front), bx = x + dx(back), bz = z + dz(back);
        // Steps of a staircase, and roofs, are made of the same blocks.
        if (w_.get(x, y + 1, z) != air || stands(bx, y + 1, bz) || at(bx, y + 1, bz) == Thing::chair || at(fx, y - 1, fz) == Thing::chair) {
            return;
        }
        const bool room = stands(fx, y, fz) || stands(x + dx(side), y, z + dz(side)) || stands(x - dx(side), y, z - dz(side));
        if (!room || is_told(x, y, z)) {
            return;
        }
        const std::string& before = name_at(fx, y, fz);
        const bool table = at(fx, y, fz) == Thing::counter || (before.ends_with("_fence") && w_.get(fx, y + 1, fz) != air);
        const bool high = upstairs(x, y, z);
        if (table) {
            const auto board = std::ranges::find_if(boards_, [&](const Vec3& b) { return std::abs(b.y - y) < 3 && std::abs(b.x - x) < 11 && std::abs(b.z - z) < 11; });
            if (board != boards_.end()) {
                posts_.seat(x, y, z, front, Role::pupil);
            } else if (at(fx, y + 1, fz) == Thing::screen || at(fx + dx(side), y + 1, fz + dz(side)) == Thing::screen) {
                posts_.seat(x, y, z, front, Role::office_worker);
            } else {
                Post& guest = posts_.seat(x, y, z, front, high ? Role::resident : Role::visitor);
                guest.hours = high ? Hours{17, 23} : Hours{8, 24};
            }
            return;
        }
        if (stands(fx, y, fz) && !high && chance(x, y, z, 9) < 0.6) {
            posts_.seat(x, y, z, front);
        }
    }

    void blackboard(int x, int y, int z) {
        // Taller than one block, and with a place to teach from on one side.
        if (at(x, y + 1, z) != Thing::blackboard && at(x, y - 1, z) != Thing::blackboard) {
            return;
        }
        for (const Dir d : all_dirs) {
            for (const int below : {1, 2}) {
                const int px = x + dx(d), pz = z + dz(d);
                if (stands(px, y - below, pz) && !s_.under_sky(px, Survey::half_of(y - below), pz)) {
                    if (!enough(Role::teacher, x, y, z, 8)) {
                        posts_.work(px, y - below, pz, d, Role::teacher);
                        boards_.push_back({x, y - below, z});
                    }
                    return;
                }
            }
        }
    }

    void field(int x, int y, int z) {
        constexpr int kEach = 13;
        const int gx = floor_div(x, kEach), gz = floor_div(z, kEach);
        if (chance(x, 0, z, 11) > 0.05 || !stands(x, y + 1, z) || !fields_.insert({gx, gz}).second) {
            return;
        }
        const Dir along = hash_at(t_.seed, gx, 1, gz) % 2 == 0 ? Dir::east : Dir::south;
        Post& farmer = posts_.work(x, y + 1, z, along, Role::farmer);
        for (int reach = 4; reach >= 2; --reach) {
            const int tx = x + dx(along) * reach, tz = z + dz(along) * reach;
            if (stands(tx, y + 1, tz)) {
                farmer.until(tx, tz);
                break;
            }
        }
    }
    static int floor_div(int a, int b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }

    void scaffold(int x, int y, int z) {
        // Builders climb, so nobody asks for a way on foot; settle_posts() knows that.
        if (w_.get(x, y + 1, z) != air || w_.get(x, y + 2, z) != air || enough(Role::builder, x, y, z, 5)) {
            return;
        }
        Dir wall = Dir::north;
        for (const Dir d : all_dirs) {
            if (w_.get(x + dx(d), y + 1, z + dz(d)) != air) {
                wall = d;
            }
        }
        posts_.work(x, y + 1, z, wall, Role::builder);
    }

    int near_level_(int cx, int cz) const { return t_.level(cx, cz); }

    Town& t_;
    const Survey& s_;
    World& w_;
    Posts& posts_;
    std::vector<Thing> things_;
    std::vector<Dir> facings_;
    std::vector<std::string> names_;
    std::set<std::tuple<int, int, int>> explicit_;
    std::map<Role, std::vector<Vec3>> found_;
    std::set<std::pair<int, int>> fields_;
    std::vector<Vec3> boards_;
};

// People out of doors whose place shows in no furniture: those who chat, read, sweep, play music, feed pigeons.
class Outdoors {
public:
    Outdoors(Town& town, const Survey& survey) : t_(town), s_(survey), posts_(town.world.posts()) {}

    void run() {
        struct Candidate {
            std::uint64_t order;
            int x, z;
        };
        std::vector<Candidate> candidates;
        for (int z = 4; z < region_size - 4; ++z) {
            for (int x = 4; x < region_size - 4; ++x) {
                if (t_.busy(x, z) > 0.05F && is_free(x, z)) {
                    const std::uint64_t order = hash_at(t_.seed ^ 0xc4a7, t_.x(x), 3, t_.z(z));
                    if (order % 5 == 0) {
                        candidates.push_back({order, x, z});
                    }
                }
            }
        }
        std::ranges::sort(candidates, {}, &Candidate::order);
        for (const Candidate& c : candidates) {
            const double apart = lerp(26, 5.5, t_.busy(c.x, c.z));
            if (!is_free(c.x, c.z) || near(scenes_, c.x, c.z, apart)) {
                continue;
            }
            Rng rng(mix_bits(c.order));
            posts_.begin_scene();
            if (scene(c.x, c.z, rng)) {
                scenes_.push_back({c.x, 0, c.z});
            }
            posts_.end_scene();
        }
    }

private:
    static bool near(const std::vector<Vec3>& all, int x, int z, double apart) {
        return std::ranges::any_of(all, [&](const Vec3& p) { return std::hypot(p.x - x, p.z - z) < apart; });
    }
    bool is_free(int x, int z) const {
        if (!Map<int>::inside(x, z) || t_.level(x, z) == 0 || t_.lane(x, z) != 0 || t_.road(x, z) != 0 || t_.taken(x, z) == 1) {
            return false;
        }
        return s_.reached(t_.x(x), t_.level(x, z), t_.z(z)) && s_.under_sky(t_.x(x), t_.level(x, z), t_.z(z));
    }
    Post& put(int x, int z, float yaw, Role role) {
        t_.taken(x, z) = 1;
        Post& post = posts_.work(t_.x(x), static_cast<int>(Survey::y_of(t_.level(x, z))), t_.z(z), Dir::south, role);
        post.y = Survey::y_of(t_.level(x, z));
        post.yaw = yaw;
        return post;
    }
    static float yaw_to(double x, double z) { return static_cast<float>(std::atan2(-x, z) * 180 / 3.14159265358979); }

    bool ground_is(int x, int z, std::uint16_t what) const { return s_.is(t_.x(x), bottom_y + (t_.level(x, z) - 1) / 2, t_.z(z), what); }

    bool scene(int x, int z, Rng& rng) {
        if (t_.beach(x, z) != 0) {
            return on_the_beach(x, z, rng);
        }
        const bool city = t_.modern(x, z) != 0, green = ground_is(x, z, Survey::kGreen);
        const double roll = rng.unit();
        if (green && city) {
            return roll < 0.35 ? play(x, z, rng) : roll < 0.5 ? walk(x, z, Role::gardener, rng) : roll < 0.7 ? alone(x, z, Role::reader, rng) : chat(x, z, rng);
        }
        if (roll < 0.07 && !near(buskers_, x, z, 45) && t_.busy(x, z) > 0.4F) {
            return music(x, z, rng);
        }
        if (roll < 0.13) {
            return walk(x, z, Role::sweeper, rng);
        }
        if (roll < 0.2 && !near(watch_, x, z, city ? 55 : 40)) {
            watch_.push_back({x, 0, z});
            return pair(x, z, city ? Role::police : Role::guard, rng);
        }
        if (roll < 0.27 && t_.busy(x, z) > 0.3F && pigeons(x, z, rng)) {
            return true;
        }
        if (roll < 0.35) {
            return walk(x, z, city ? Role::courier : Role::docker, rng);
        }
        if (roll < 0.42) {
            return play(x, z, rng);
        }
        if (roll < 0.5) {
            return pair(x, z, city ? Role::tourist : Role::noble, rng);
        }
        if (roll < 0.62) {
            return alone(x, z, Role::reader, rng);
        }
        return chat(x, z, rng);
    }

    bool on_the_beach(int x, int z, Rng& rng) {
        const double roll = rng.unit();
        if (roll < 0.06 && !near(watch_, x, z, 40)) {
            watch_.push_back({x, 0, z});
            put(x, z, static_cast<float>(rng.pick(0, 7) * 45), Role::lifeguard);
            return true;
        }
        if (roll < 0.25) {
            return play(x, z, rng);
        }
        if (roll < 0.35) {
            return chat(x, z, rng);
        }
        if (roll < 0.42) {
            return alone(x, z, Role::reader, rng);
        }
        // One or two towels side by side, with somebody on each.
        static constexpr std::array<std::string_view, 7> kTowels{"red", "yellow", "light_blue", "pink", "lime", "white", "orange"};
        const Dir head = all_dirs[rng.pick(0, 3)], side = turn(head, 1);
        const int count = rng.chance(0.6) ? 2 : 1;
        for (int i = 0; i < count; ++i) {
            for (int b = 0; b < 2; ++b) {
                const int px = x + dx(side) * 2 * i + dx(head) * b, pz = z + dz(side) * 2 * i + dz(head) * b;
                if (!is_free(px, pz) || t_.level(px, pz) != t_.level(x, z) || t_.level(x, z) % 2 != 0) {
                    return i > 0;
                }
            }
            const std::string towel = std::string(rng.of(kTowels)) + "_carpet";
            const int feet = bottom_y + t_.level(x, z) / 2, px = x + dx(side) * 2 * i, pz = z + dz(side) * 2 * i;
            put(px, pz, yaw_towards(head), Role::bather);
            t_.taken(px + dx(head), pz + dz(head)) = 1;
            t_.world.set(t_.x(px), feet, t_.z(pz), t_.world.id(towel));
            t_.world.set(t_.x(px + dx(head)), feet, t_.z(pz + dz(head)), t_.world.id(towel));
        }
        return true;
    }

    // Two to four who face each other.
    bool chat(int x, int z, Rng& rng) {
        static constexpr std::array<std::pair<int, int>, 4> kRing{{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}};
        const std::size_t size = rng.chance(0.5) ? 2 : rng.chance(0.6) ? 3 : 4, first = rng.chance(0.5) ? 0 : 2;
        std::vector<std::pair<int, int>> places;
        for (std::size_t i = 0; i < 4 && places.size() < size; ++i) {
            const auto [ox, oz] = kRing[(first + i) % 4];
            if (is_free(x + ox, z + oz) && t_.level(x + ox, z + oz) == t_.level(x, z)) {
                places.emplace_back(ox, oz);
            }
        }
        if (places.size() < 2) {
            return false;
        }
        for (const auto& [ox, oz] : places) {
            put(x + ox, z + oz, yaw_to(-ox, -oz), Role::chatter);
        }
        t_.taken(x, z) = 1;
        pet(x + 1, z + 1, rng);
        return true;
    }

    // Some have a dog with them.
    void pet(int x, int z, Rng& rng) {
        if (rng.chance(0.2) && is_free(x, z)) {
            put(x, z, static_cast<float>(rng.pick(0, 7) * 45), Role::pet);
        }
    }

    bool alone(int x, int z, Role role, Rng& rng) {
        put(x, z, static_cast<float>(rng.pick(0, 7) * 45), role);
        pet(x + 1, z, rng);
        return true;
    }

    bool pair(int x, int z, Role role, Rng& rng) {
        const Dir d = all_dirs[rng.pick(0, 3)];
        if (!is_free(x + dx(d), z + dz(d))) {
            return false;
        }
        const float yaw = yaw_towards(turn(d, 1));
        put(x, z, yaw + 20, role);
        put(x + dx(d), z + dz(d), yaw - 20, role);
        return true;
    }

    // To and fro over a few blocks.
    bool walk(int x, int z, Role role, Rng& rng) {
        const int from = rng.pick(0, 3);
        for (int i = 0; i < 4; ++i) {
            const Dir d = turn(all_dirs[from], i);
            int reach = 0;
            while (reach < 8 && is_free(x + dx(d) * (reach + 1), z + dz(d) * (reach + 1)) && t_.level(x + dx(d) * (reach + 1), z + dz(d) * (reach + 1)) == t_.level(x, z)) {
                ++reach;
            }
            if (reach < 3) {
                continue;
            }
            for (int k = 1; k <= reach; ++k) {
                t_.taken(x + dx(d) * k, z + dz(d) * k) = 1;
            }
            put(x, z, yaw_towards(d), role).until(t_.x(x + dx(d) * reach), t_.z(z + dz(d) * reach));
            return true;
        }
        return false;
    }

    bool music(int x, int z, Rng& rng) {
        const Dir out = all_dirs[rng.pick(0, 3)], side = turn(out, 1);
        std::vector<std::pair<int, int>> places;
        static constexpr std::array<std::pair<int, int>, 7> kArc{{{0, 3}, {-1, 3}, {1, 3}, {-2, 2}, {2, 2}, {0, 4}, {-2, 4}}};
        for (const auto& [a, b] : kArc) {
            const int px = x + dx(side) * a + dx(out) * b, pz = z + dz(side) * a + dz(out) * b;
            if (is_free(px, pz)) {
                places.emplace_back(px, pz);
            }
        }
        if (places.size() < 3) {
            return false;
        }
        buskers_.push_back({x, 0, z});
        put(x, z, yaw_towards(out), Role::busker);
        for (const auto& [px, pz] : places) {
            if (rng.chance(0.8)) {
                put(px, pz, yaw_to(x - px, z - pz), Role::listener);
            }
        }
        return true;
    }

    bool room_round(int x, int z, int reach) const {
        for (int b = -reach; b <= reach; ++b) {
            for (int a = -reach; a <= reach; ++a) {
                if (!is_free(x + a, z + b) || t_.level(x + a, z + b) != t_.level(x, z)) {
                    return false;
                }
            }
        }
        return true;
    }

    bool pigeons(int x, int z, Rng& rng) {
        if (!room_round(x, z, 2)) {
            return false;
        }
        put(x, z, 0, Role::bird_feeder);
        for (const auto& [ox, oz] : {std::pair{1, 2}, {-1, 2}, {0, 1}, {2, 1}}) {
            if (rng.chance(0.85)) {
                put(x + ox, z + oz, static_cast<float>(rng.pick(0, 7) * 45), Role::pigeon);
            }
        }
        reserve(x, z, 2);
        return true;
    }

    // Each has a patch of its own to run about in, and they meet at its edges.
    bool play(int x, int z, Rng& rng) {
        if (!room_round(x, z, 3)) {
            return false;
        }
        const int count = rng.pick(2, 4);
        static constexpr std::array<std::pair<int, int>, 4> kPatches{{{-2, -2}, {2, 2}, {2, -2}, {-2, 2}}};
        for (int i = 0; i < count; ++i) {
            const auto [ox, oz] = kPatches[static_cast<std::size_t>(i)];
            put(x + ox, z + oz, static_cast<float>(rng.pick(0, 7) * 45), Role::child);
        }
        reserve(x, z, 3);
        return true;
    }
    void reserve(int x, int z, int reach) {
        for (int b = -reach; b <= reach; ++b) {
            for (int a = -reach; a <= reach; ++a) {
                t_.taken(x + a, z + b) = 1;
            }
        }
    }

    Town& t_;
    const Survey& s_;
    Posts& posts_;
    std::vector<Vec3> scenes_, buskers_, watch_;
};

}  // namespace

void find_work(Town& town, const Survey& survey) { Finder(town, survey).run(); }

void fill_open_ground(Town& town, const Survey& survey) { Outdoors(town, survey).run(); }

void settle_posts(Town& town, const Survey& s) {
    World& w = town.world;
    Posts& posts = w.posts();
    const auto column = [&](double v) { return static_cast<int>(std::floor(v)); };
    std::set<std::tuple<int, int, int>> occupied;  // by column, and by every two blocks of height
    std::set<int> broken;                          // queues with a gap
    std::map<int, int> next_place;
    std::vector<Post> kept;
    for (Post& p : posts.all()) {
        const int x = column(p.x), z = column(p.z);
        const auto drop = [&] { ++posts.dropped; };
        if (!w.inside(x, column(p.y), z)) {
            drop();
            continue;
        }
        if (p.doing == Doing::sits || p.doing == Doing::lies) {
            const int y = column(p.y - 0.01);  // the block one sits on
            int way_in = 0;
            for (const Dir d : all_dirs) {
                way_in = std::max(way_in, s.feet_near(x + dx(d), Survey::half_of(y), z + dz(d), 2));
            }
            const auto solid = static_cast<std::uint16_t>(Survey::kLow | Survey::kHigh);
            if (way_in == 0 || !s.is(x, y, z, solid) || s.is(x, y + 1, z, solid) || (p.doing == Doing::sits && s.is(x, y + 2, z, Survey::kLow))) {
                drop();
                continue;
            }
        } else {
            const bool climbs = p.role == Role::builder && w.state(w.get(x, column(p.y) - 1, z)).contains("scaffolding");
            const int half = s.feet_near(x, Survey::half_of(p.y), z, 2, !climbs);
            if (half == 0 || (s.is(x, bottom_y + (half - 1) / 2, z, Survey::kStair) && p.role != Role::listener)) {
                drop();
                if (p.doing == Doing::queues) {
                    broken.insert(p.scene);
                }
                continue;
            }
            p.y = Survey::y_of(half);
            if (p.doing == Doing::queues && p.scene != 0) {
                if (broken.contains(p.scene)) {
                    drop();
                    continue;
                }
                p.place = next_place[p.scene];
            }
            if (p.doing == Doing::walks) {
                // All the way there, at one height.
                const double length = std::hypot(p.to_x - p.x, p.to_z - p.z);
                for (double t = 0; t <= length && length > 0; t += 0.4) {
                    if (!s.reached(column(p.x + (p.to_x - p.x) * t / length), half, column(p.z + (p.to_z - p.z) * t / length))) {
                        p.doing = Doing::stands;
                        break;
                    }
                }
            }
        }
        if (!occupied.insert({x, z, column(p.y / 2)}).second || occupied.contains({x, z, column(p.y / 2) - 1})) {
            drop();
            if (p.doing == Doing::queues) {
                broken.insert(p.scene);
            }
            continue;
        }
        if (p.doing == Doing::queues && p.scene != 0) {
            ++next_place[p.scene];
        }
        if (p.yaw == kTowardsWork) {
            p.yaw = 0;
            for (const Dir d : all_dirs) {
                // Towards a counter; otherwise away from the wall behind.
                if (s.is(x + dx(d), column(p.y), z + dz(d), Survey::kCounter)) {
                    p.yaw = yaw_towards(d);
                    break;
                }
                if (s.is(x + dx(d), column(p.y), z + dz(d), Survey::kHigh)) {
                    p.yaw = yaw_towards(opposite(d));
                }
            }
        }
        p.sheltered = !s.under_sky(x, Survey::half_of(p.y), z);
        kept.push_back(p);
    }
    posts.all() = std::move(kept);
    std::erase_if(posts.wares(), [&](const Ware& ware) {
        const int x = column(ware.x), y = column(ware.y), z = column(ware.z);
        return !w.inside(x, y, z) || s.is(x, y, z, Survey::kHigh);
    });

    posts.street.assign(static_cast<std::size_t>(region_size) * region_size, 0);
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            if (town.level(x, z) != 0 && town.road(x, z) == 0) {
                constexpr int kFromStreet = 4;
                posts.street[static_cast<std::size_t>(z) * region_size + static_cast<std::size_t>(x)] = static_cast<std::int16_t>(s.feet_near(town.x(x), town.level(x, z), town.z(z), kFromStreet));
            }
        }
    }
}

}  // namespace jobs
