#include "core/posts.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

#include "core/world.hpp"

namespace jobs {

std::string_view name_of(Role role) {
    static constexpr std::array<std::string_view, 50> kNames{
        "vendor", "grill cook", "barista", "ice cream seller", "florist", "greengrocer", "keeper", "cashier", "baker", "cook", "waiter", "barkeeper", "receptionist", "librarian", "pharmacist",
        "office worker", "teacher", "pupil", "doctor", "nurse", "patient", "priest", "scholar", "police", "firefighter", "guard", "postman", "sweeper", "driver", "attendant", "steward",
        "builder", "farmer", "gardener", "smith", "mechanic", "artisan", "miner", "docker", "fisher", "factory worker", "courier", "sailor", "zookeeper", "lifeguard", "scientist",
        "resident", "chatter", "reader", "busker"};
    static constexpr std::array<std::string_view, 10> kMore{"listener", "child", "bather", "bird feeder", "pigeon", "pet", "noble", "tourist", "commuter", "visitor"};
    const auto index = static_cast<std::size_t>(std::to_underlying(role));
    return index < kNames.size() ? kNames[index] : kMore.at(index - kNames.size());
}

Habit habit_of(Role role) {
    switch (role) {
        case Role::vendor:
        case Role::ice_cream_seller: return {Doing::serves, hours::food};
        case Role::grill_cook: return {Doing::works, hours::food};
        case Role::florist:
        case Role::greengrocer:
        case Role::keeper:
        case Role::cashier:
        case Role::pharmacist: return {Doing::serves, hours::shop};
        case Role::baker: return {Doing::serves, hours::bakery};
        case Role::barista: return {Doing::serves, {6, 18}};
        case Role::pet: return {Doing::stands, {8, 23}};
        case Role::cook: return {Doing::works, hours::food};
        case Role::waiter: return {Doing::stands, hours::food};
        case Role::barkeeper: return {Doing::serves, hours::tavern};
        case Role::receptionist:
        case Role::guard:
        case Role::police:
        case Role::firefighter:
        case Role::attendant: return {Doing::stands, hours::always};
        case Role::nurse:
        case Role::doctor: return {Doing::works, hours::always};
        case Role::patient: return {Doing::lies, hours::always};
        case Role::librarian: return {Doing::serves, hours::office};
        case Role::office_worker: return {Doing::sits, hours::office};
        case Role::teacher: return {Doing::works, hours::school};
        case Role::pupil: return {Doing::sits, hours::school};
        case Role::priest: return {Doing::stands, {6, 21}};
        case Role::scholar: return {Doing::reads, {8, 22}};
        case Role::postman:
        case Role::courier:
        case Role::docker:
        case Role::factory_worker:
        case Role::sailor:
        case Role::builder:
        case Role::farmer:
        case Role::gardener:
        case Role::smith:
        case Role::mechanic:
        case Role::artisan:
        case Role::miner:
        case Role::zookeeper: return {Doing::works, hours::work};
        case Role::scientist: return {Doing::works, hours::office};
        case Role::sweeper: return {Doing::works, {5, 20}};
        case Role::driver:
        case Role::steward: return {Doing::stands, {5, 24}};
        case Role::fisher: return {Doing::stands, {5, 20}};
        case Role::lifeguard: return {Doing::stands, hours::daylight};
        case Role::bather: return {Doing::lies, {9, 18}};
        case Role::resident: return {Doing::stands, {16, 23}};
        case Role::chatter: return {Doing::talks, {8, 23}};
        case Role::reader: return {Doing::reads, {8, 22}};
        case Role::busker: return {Doing::performs, {11, 22}};
        case Role::listener: return {Doing::stands, {11, 22}};
        case Role::child: return {Doing::plays, {9, 19}};
        case Role::bird_feeder: return {Doing::works, hours::daylight};
        case Role::pigeon: return {Doing::plays, hours::daylight};
        case Role::noble:
        case Role::tourist: return {Doing::stands, {9, 21}};
        case Role::commuter: return {Doing::stands, hours::commute};
        case Role::visitor: return {Doing::browses, hours::shop};
    }
    return {Doing::stands, hours::always};
}

float yaw_towards(Dir facing) {
    switch (facing) {
        case Dir::south: return 0;
        case Dir::west: return 90;
        case Dir::north: return 180;
        case Dir::east: return 270;
    }
    return 0;
}

Post& Posts::work(int x, int y, int z, Dir facing, Role role) {
    const Habit habit = habit_of(role);
    Post post;
    post.x = x + 0.5;
    post.y = y;
    post.z = z + 0.5;
    post.yaw = yaw_towards(facing);
    post.role = role;
    post.doing = habit.doing;
    post.hours = habit.hours;
    post.scene = scene_;
    return posts_.emplace_back(post);
}

Post& Posts::browse(int x, int y, int z, Dir facing, Hours open) {
    Post& post = work(x, y, z, facing, Role::visitor);
    post.hours = open;
    return post;
}

Post& Posts::seat(int x, int y, int z, Dir facing, Role role, double height) {
    Post& post = work(x, y, z, facing, role);
    // On the front half of a stair, whose back is behind it.
    constexpr double kForward = 0.12;
    post.x += dx(facing) * kForward;
    post.z += dz(facing) * kForward;
    post.y += height;
    post.doing = Doing::sits;
    if (role == Role::visitor) {
        post.hours = {8, 23};
    }
    return post;
}

void Posts::queue(int x, int y, int z, Dir towards, int length, Hours open) { queue(x, y, z, towards, length, open, opposite(towards)); }

void Posts::queue(int x, int y, int z, Dir towards, int length, Hours open, Dir along) {
    const bool own_scene = scene_ == 0;
    if (own_scene) {
        begin_scene();
    }
    for (int i = 0; i < length; ++i) {
        Post& post = browse(x + dx(along) * i, y, z + dz(along) * i, i == 0 ? towards : opposite(along), open);
        post.doing = Doing::queues;
        post.place = i;
    }
    if (own_scene) {
        end_scene();
    }
}

Ware& Posts::ware(double x, double y, double z, std::string_view item) { return wares_.emplace_back(Ware{x, y, z, std::string(item)}); }

namespace {

struct Known {
    std::string_view part;  // of the name, in small letters
    Role role;
};

// Shops by a word in their name. The first that fits counts.
constexpr std::array<Known, 52> kTrades{{
    {"till", Role::cashier}, {"checkout", Role::cashier}, {"deli", Role::keeper}, {"reception", Role::receptionist}, {"ticket", Role::receptionist}, {"concierge", Role::receptionist},
    {"information", Role::receptionist}, {"bakery", Role::baker}, {"baker", Role::baker}, {"bread", Role::baker}, {"donut", Role::baker}, {"pie", Role::baker},
    {"coffee", Role::barista}, {"cafe", Role::barista}, {"espresso", Role::barista}, {"laneway", Role::barista}, {"gelat", Role::ice_cream_seller}, {"ice cream", Role::ice_cream_seller},
    {"florist", Role::florist}, {"flower", Role::florist}, {"grocer", Role::greengrocer}, {"fruit", Role::greengrocer}, {"pharmacy", Role::pharmacist}, {"chemist", Role::pharmacist},
    {"library", Role::librarian}, {"canteen", Role::cook}, {"kitchen", Role::cook}, {"grill", Role::grill_cook}, {"burger", Role::grill_cook}, {"kebab", Role::grill_cook},
    {"souvlaki", Role::grill_cook}, {"sausage", Role::grill_cook}, {"fish and chip", Role::grill_cook}, {"mcdonald", Role::vendor}, {"kfc", Role::vendor}, {"hungry jack", Role::vendor},
    {"sushi", Role::vendor}, {"noodle", Role::cook}, {"pizza", Role::cook}, {"dumpling", Role::cook}, {"food", Role::vendor}, {"kiosk", Role::vendor}, {"juice", Role::vendor},
    {"milk bar", Role::keeper}, {"market", Role::vendor}, {"stall", Role::vendor}, {"pub", Role::barkeeper}, {"hotel bar", Role::barkeeper}, {"wine", Role::barkeeper}, {"post", Role::postman},
    {"servo", Role::attendant}, {"mechanic", Role::mechanic}}};

// Rooms and yards that say by themselves who is there.
constexpr std::array<Known, 27> kPlaces{{
    {"police yard", Role::police}, {"fire engine hall", Role::firefighter}, {"fire drill tower", Role::firefighter}, {"bus platform", Role::driver}, {"station waiting room", Role::commuter},
    {"tram stop", Role::commuter}, {"building site floor", Role::builder}, {"site office", Role::builder}, {"library reading room", Role::reader}, {"library gallery", Role::reader},
    {"church nave", Role::priest}, {"mosque hall", Role::priest}, {"pagoda", Role::priest}, {"allotments", Role::gardener}, {"orchard", Role::gardener}, {"solar farm", Role::mechanic},
    {"stables", Role::farmer}, {"car wash", Role::attendant}, {"museum", Role::steward}, {"school playground", Role::child}, {"stadium pitch", Role::child}, {"hospital garden", Role::nurse},
    {"jetty", Role::fisher}, {"tower hall", Role::guard}, {"works floor", Role::factory_worker}, {"trolley", Role::attendant}, {"loading dock", Role::docker}}};

}  // namespace

void Posts::named(std::string_view name, int x, int y, int z) {
    kept_free_.push_back({x, y, z});
    std::string small(name);
    std::ranges::transform(small, small.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    const auto role_in = [&](const auto& known) -> std::optional<Role> {
        const auto found = std::ranges::find_if(known, [&](const Known& k) { return small.contains(k.part); });
        return found == known.end() ? std::nullopt : std::optional(found->role);
    };
    constexpr std::string_view kWork = "work: ", kQueue = "queue: ";
    if (small.starts_with(kQueue)) {
        const Role served_by = role_in(kTrades).value_or(Role::keeper);
        Post& post = browse(x, y, z, Dir::north, habit_of(served_by).hours);
        post.doing = Doing::queues;
        post.yaw = kTowardsWork;
        post.trade = name.substr(kQueue.size());
    } else if (small.starts_with(kWork)) {
        Post& post = work(x, y, z, Dir::north, role_in(kTrades).value_or(Role::keeper));
        post.yaw = kTowardsWork;
        post.trade = name.substr(kWork.size());
        // Behind a counter one serves, whatever one does elsewhere.
        post.doing = post.role == Role::grill_cook || post.role == Role::cook || post.role == Role::mechanic ? Doing::works : Doing::serves;
    } else if (const auto role = role_in(kPlaces)) {
        work(x, y, z, Dir::north, *role).yaw = kTowardsWork;
    }
}

}  // namespace jobs
