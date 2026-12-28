#include "life/yards.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>

#include "country/dog_beach.hpp"
#include "life/network.hpp"
#include "life/outings.hpp"

namespace pets {

using metro::pets::Kind;

namespace {

constexpr double kOpens = 66, kCloses = 92;   // blocks from a player
constexpr int kCellsInTag = 1024, kCellsAtOnce = 160;
constexpr int kFirstTag = 1 << 21;            // the tags below belong to pets that are out; see pets.cpp
constexpr double kStillInSight = 14;          // indoors nobody sees from further away how they appear
constexpr double kLookAgain = 4;
constexpr double kDogsFrightenCats = 4.5;
constexpr double kThrowSpeed = 9, kRuns = 5.5;
constexpr std::string_view kBall = "pet's ball", kStick = "pet's stick";
constexpr double kNoseHeight = 0.42, kHand = 1.2;

bool walks_freely(Kind kind) { return kind == Kind::dog || kind == Kind::cat || kind == Kind::tortoise || kind == Kind::dog_park; }
bool is_indoors(Kind kind) { return metro::pets::is_for_adoption(kind); }
bool is_fish(Kind kind) { return kind == Kind::fish || kind == Kind::shop_fish; }
Spot spot_of(const metro::pets::Stand& stand) { return {stand.x, stand.y, stand.z}; }

// Dogs on the beach do as in a park. They come and go by the gate.
metro::pets::Place place_of(const Resort& r, const DogBeach& beach) {
    const auto stand = [&](int u, int v) { return metro::pets::Stand{r.wx(u, v) + 0.5, kDogBeachY + 1.0, r.wz(u, v) + 0.5, 0}; };
    const int ax = r.wx(beach.u0, beach.v0), bx = r.wx(beach.u1, beach.v1), az = r.wz(beach.u0, beach.v0), bz = r.wz(beach.u1, beach.v1);
    const int inside = beach.fence > beach.u1 ? beach.u1 : beach.u0;
    return {Kind::dog_park, std::min(ax, bx), std::min(az, bz), std::max(ax, bx), std::max(az, bz), kDogBeachY + 1.0, stand(inside, beach.gate + 2), stand(inside, beach.gate), r.seed};
}

bool is_out(const Scene& scene) { return is_day(scene.hour) && !scene.raining; }

}  // namespace

void add_models(Fleet& fleet) {
    constexpr float kBallSize = 0.18F, kStickLength = 0.55F, kStickWidth = 0.08F;
    fleet.models.push_back({std::string(kBall), {{"lime_concrete", -kBallSize / 2, 0, -kBallSize / 2, kBallSize, kBallSize, kBallSize}}});
    fleet.models.push_back({std::string(kStick), {{"stripped_oak_wood[axis=y]", -kStickLength / 2, 0, -kStickWidth / 2, kStickLength, kStickWidth, kStickWidth}}});
}

int Yards::count() const {
    int all = 0;
    for (const auto& [index, yard] : yards_) {
        all += static_cast<int>(yard.residents.size() + yard.regulars.size());
    }
    return all;
}

int Yards::people() const {
    int all = 0;
    for (const auto& [index, yard] : yards_) {
        all += static_cast<int>(yard.regulars.size());
    }
    return all;
}

const Resident* Yards::for_adoption(ThingId id) const {
    for (const auto& [index, yard] : yards_) {
        if (is_indoors(yard.place.kind) && !is_fish(yard.place.kind)) {
            if (const auto found = std::ranges::find(yard.residents, id, [](const Resident& r) { return r.self.id; }); found != yard.residents.end()) {
                return &*found;
            }
        }
    }
    return nullptr;
}

void Yards::give_away(Scene& scene, ThingId id) {
    for (auto& [index, yard] : yards_) {
        if (std::erase_if(yard.residents, [&](const Resident& r) { return r.self.id == id; }) > 0) {
            scene.orders.remove.push_back(id);
            constexpr double kUntilTheNextComes = 120;
            yard.again = std::max(yard.again, scene.time + kUntilTheNextComes);
        }
    }
}

void Yards::learn(Scene& scene) {
    for (const Viewer& viewer : scene.viewers) {
        for (const double ox : {-kOpens, kOpens}) {
            for (const double oz : {-kOpens, kOpens}) {
                const double x = viewer.at.x + ox, z = viewer.at.z + oz;
                const RegionKey region = region_of(x, z);
                if (known_.contains(region) || !scene.is_built(x, z)) {
                    continue;
                }
                known_.insert(region);
                for (const Resort& resort : find_coast(scene.network.atlas(), region.first, region.second).resorts) {
                    if (const auto beach = dog_beach_in(resort)) {
                        places_.push_back(place_of(resort, *beach));
                    }
                }
                if (const auto site = scene.network.atlas().city(region.first, region.second); site && !Network::is_old_town(region)) {
                    places_.append_range(metro::pets::places(*site, scene.network.atlas().seed()));
                }
            }
        }
    }
}

void Yards::step(Scene& scene, const std::vector<Spot>& dogs, const std::function<bool(const Spot&, int)>& room) {
    learn(scene);
    const auto away = [&](const metro::pets::Place& p) { return scene.nearest_viewer((p.x0 + p.x1 + 1) / 2.0, (p.z0 + p.z1 + 1) / 2.0); };
    for (std::size_t i = 0; i < places_.size(); ++i) {
        const metro::pets::Place& place = places_[i];
        const int index = static_cast<int>(i);
        if (!yards_.contains(index) && away(place) < kOpens && scene.is_built(place.x0, place.z0)) {
            Yard yard;
            yard.place = place;
            if (walks_freely(place.kind)) {
                yard.map.emplace(place.x0, place.z0, place.x1 - place.x0 + 1, place.z1 - place.z0 + 1, static_cast<int>(place.y));
            } else {
                yard.usable = true;
            }
            yards_.emplace(index, std::move(yard));
        }
    }
    for (auto it = yards_.begin(); it != yards_.end();) {
        if (away(it->second.place) > kCloses) {
            empty(scene, it->second);
            it = yards_.erase(it);
        } else {
            ++it;
        }
    }
    look_at_ground(scene);
    for (auto& [index, yard] : yards_) {
        if (!yard.usable) {
            continue;
        }
        for (std::size_t n = yard.residents.size(); n-- > 0;) {
            Resident& who = yard.residents[n];
            const bool home = who.goes_in && who.path.points.empty();
            if (home || scene.lost(who.self.id)) {
                scene.orders.remove.push_back(who.self.id);
                yard.residents.erase(yard.residents.begin() + static_cast<std::ptrdiff_t>(n));
            } else {
                run_resident(scene, yard, who, dogs);
            }
        }
        for (std::size_t n = yard.regulars.size(); n-- > 0;) {
            if (!run_regular(scene, yard, yard.regulars[n])) {
                yard.regulars.erase(yard.regulars.begin() + static_cast<std::ptrdiff_t>(n));
            }
        }
        if (scene.time >= yard.again) {
            yard.again = scene.time + kLookAgain;
            fill(scene, yard, room);
        }
    }
}

// One yard at a time, and not all of it at once.
void Yards::look_at_ground(Scene& scene) {
    for (auto& [index, yard] : yards_) {
        if (!yard.map || yard.usable || scene.time < yard.again) {
            continue;
        }
        const int size = std::min(yard.map->size(), kCellsInTag);
        for (int n = 0; n < kCellsAtOnce && yard.asked < size; ++n, ++yard.asked) {
            scene.ask(yard.map->question(yard.asked), kFirstTag + index * kCellsInTag + yard.asked);
        }
        return;
    }
}

void Yards::heard(int tag, const Ground& ground) {
    const auto found = yards_.find(tag / kCellsInTag);
    if (found == yards_.end() || found->second.usable || tag % kCellsInTag >= found->second.asked) {
        return;
    }
    Yard& yard = found->second;
    yard.map->hear(tag % kCellsInTag, ground, false);
    yard.unloaded = yard.unloaded || ground.kind == GroundKind::not_loaded;
    if (++yard.heard < yard.map->size()) {
        return;
    }
    yard.map->finish();
    yard.usable = !yard.unloaded && !yard.map->open().empty();
    yard.asked = yard.heard = 0;
    if (!yard.usable) {
        constexpr double kTryLater = 20;
        yard.again += kTryLater;
        yard.unloaded = false;
    }
}

Resident Yards::make(Scene& scene, std::string type, std::string options, const Spot& at) {
    Resident r;
    r.type = std::move(type);
    r.options = std::move(options);
    r.self.id = scene.take_ids(1);
    r.self.at = at;
    r.self.yaw = static_cast<float>(rng_.range(-180, 180));
    r.pause = rng_.range(0, 6);
    r.self.appear(r.type, r.options, scene.orders);
    return r;
}

Spot Yards::in_pen(const metro::pets::Place& place) {
    constexpr double kFromGlass = 0.35;
    Spot at{rng_.range(place.x0 + kFromGlass, place.x1 + 1 - kFromGlass), place.y, rng_.range(place.z0 + kFromGlass, place.z1 + 1 - kFromGlass)};
    if (place.kind == Kind::fish) {
        at.y -= rng_.range(0.75, 1.7);
    } else if (place.kind == Kind::shop_fish) {
        at.y += rng_.range(1.1, 1.6);
    }
    return at;
}

std::optional<Spot> Yards::somewhere(const Yard& yard, const Spot& near, double least, double most) {
    for (int tries = 0; tries < 10; ++tries) {
        const Spot at = yard.map->place(rng_.of(yard.map->open()));
        const double away = distance(at, near);
        if (away >= least && away <= most) {
            return at;
        }
    }
    return std::nullopt;
}

void Yards::fill(Scene& scene, Yard& yard, const std::function<bool(const Spot&, int)>& room) {
    const metro::pets::Place& place = yard.place;
    const Spot middle{(place.x0 + place.x1 + 1) / 2.0, place.y, (place.z0 + place.z1 + 1) / 2.0};
    const auto unseen = [&](const Spot& at) { return scene.may_appear(at) || (is_indoors(place.kind) && scene.nearest_viewer(at.x, at.z) > kStillInSight); };
    const auto add = [&](std::string type, std::string options, const Spot& at) -> Resident* {
        if (!room(at, 1) || !unseen(at)) {
            return nullptr;
        }
        yard.residents.push_back(make(scene, std::move(type), std::move(options), at));
        return &yard.residents.back();
    };
    const auto pen = [&](std::size_t count, const std::string& type, auto options) {
        if (yard.residents.size() < count && unseen(middle)) {
            while (yard.residents.size() < count && add(type, options(), in_pen(place)) != nullptr) {
            }
        }
    };
    static constexpr std::array<std::string_view, 5> kFish{"orange", "white", "yellow", "light_blue", "red"};
    static constexpr std::array<std::string_view, 5> kRabbits{"brown", "white", "black", "salt_and_pepper", "gold"};
    switch (place.kind) {
        case Kind::dog:
            if (yard.residents.empty()) {
                const auto at = is_out(scene) ? somewhere(yard, middle, 0, 99) : std::optional(spot_of(place.bed));
                if (Resident* dog = at ? add("wolf", dog_options(rng_.range(0.7, 1.08), false, rng_), *at) : nullptr) {
                    dog->pace = 1.7;
                }
            }
            break;
        case Kind::cat:
            if (yard.residents.empty() && is_out(scene)) {
                const bool on_sill = rng_.chance(0.35);
                const auto at = on_sill ? std::optional(spot_of(place.bed)) : somewhere(yard, middle, 0, 99);
                if (Resident* cat = at ? add("cat", cat_options(false, rng_), *at) : nullptr) {
                    cat->pace = 0.9;
                    if (on_sill) {
                        cat->pause = rng_.range(60, 240);
                        cat->self.yaw = place.bed.yaw;
                        cat->self.hold(rng_.chance(0.5) ? Posture::lie : Posture::sit, 0, scene.orders);
                    }
                }
            }
            break;
        case Kind::tortoise:
            if (yard.residents.empty()) {
                if (const auto at = somewhere(yard, middle, 0, 99)) {
                    if (Resident* tortoise = add("turtle", "scale=0.35", *at)) {
                        tortoise->pace = 0.16;
                    }
                }
            }
            break;
        case Kind::parrot:
        case Kind::shop_parrots:
            if (yard.residents.empty() && (is_out(scene) || is_indoors(place.kind))) {
                if (Resident* parrot = add("parrot", parrot_options(rng_), spot_of(place.bed))) {
                    parrot->self.yaw = place.bed.yaw;
                    parrot->self.hold(Posture::sit, 0, scene.orders);
                }
            }
            break;
        case Kind::rabbits:
        case Kind::shop_rabbits: pen(2, "rabbit", [&] { return std::format("variant={}{}", rng_.of(kRabbits), rng_.chance(0.3) ? ";baby=true" : ""); }); break;
        case Kind::fish: pen(4, "tropical_fish", [&] { return std::format("variant={};scale=0.8", rng_.of(kFish)); }); break;
        case Kind::shop_fish: pen(4, "tropical_fish", [&] { return std::format("variant={};scale=0.6", rng_.of(kFish)); }); break;
        case Kind::puppies: pen(3, "wolf", [&] { return dog_options(1, true, rng_); }); break;
        case Kind::kittens: pen(3, "cat", [&] { return cat_options(true, rng_); }); break;
        case Kind::shelter_dogs: pen(1, "wolf", [&] { return dog_options(rng_.range(0.75, 1.05), false, rng_); }); break;
        case Kind::shelter_cats: pen(2, "cat", [&] { return cat_options(false, rng_); }); break;
        case Kind::dog_park: {
            const std::size_t wanted = !is_out(scene) ? 0 : 3 + place.seed / 2 % 3;
            if (yard.regulars.size() >= wanted) {
                break;
            }
            const auto at = somewhere(yard, middle, 0, 99);
            const auto beside = at ? somewhere(yard, *at, 0.9, 3) : std::nullopt;
            if (!at || !beside || !room(*at, 1) || !scene.room_for_people(*at) || !scene.may_appear(*at)) {
                break;
            }
            yard.again = scene.time + 1;  // the next one soon
            Regular who;
            who.person = make(scene, "mannequin", person_options(rng_.range(0.9, 1.05), rng_), *at);
            who.person.pace = rng_.range(0.9, 1.3);
            who.dog = make(scene, "wolf", dog_options(rng_.range(0.6, 1.08), rng_.chance(0.15), rng_), *beside);
            who.dog.pace = rng_.range(2, 3);
            yard.regulars.push_back(std::move(who));
            break;
        }
        case Kind::none: break;
    }
}

void Yards::empty(Scene& scene, Yard& yard) {
    for (const Resident& r : yard.residents) {
        scene.orders.remove.push_back(r.self.id);
    }
    for (const Regular& r : yard.regulars) {
        for (const ThingId id : {r.toy, r.dog.self.id, r.person.self.id}) {
            if (id != 0) {
                scene.orders.remove.push_back(id);
            }
        }
    }
    yard.residents.clear();
    yard.regulars.clear();
}

bool Yards::send(const Yard& yard, Resident& who, const Spot& to, double pace) {
    const int from = yard.map->cell_at(who.self.at), goal = yard.map->cell_at(to);
    if (from < 0 || goal < 0) {
        return false;
    }
    auto way = yard.map->way(from, goal);
    if (!way) {
        return false;
    }
    who.path = std::move(*way);
    who.along = 0;
    who.pace = pace;
    return true;
}

bool Yards::walk(Scene& scene, Resident& who) {
    if (who.path.points.empty()) {
        return false;
    }
    who.self.hold(Posture::stand, who.self.holder, scene.orders);
    who.along += who.pace * scene.seconds;
    const Pose pose = who.path.at(std::min(who.along, who.path.length()));
    // It may have stood beside the first point of its way, and does not jump there.
    const bool there = who.self.go(pose.at, who.pace * 1.6 * scene.seconds, who.self.yaw, 0, scene.orders);
    if (there && who.along >= who.path.length()) {
        who.path = {};
        return false;
    }
    return true;
}

void Yards::run_resident(Scene& scene, Yard& yard, Resident& who, const std::vector<Spot>& dogs) {
    const metro::pets::Place& place = yard.place;
    const Kind kind = place.kind;
    const bool out = is_out(scene);
    if (kind == Kind::parrot || kind == Kind::shop_parrots) {
        if (kind == Kind::parrot && !out && scene.may_appear(who.self.at)) {
            who.goes_in = true;  // somebody takes it in while nobody looks
        } else if ((who.pause -= scene.seconds) <= 0) {
            who.pause = rng_.range(3, 14);
            who.self.turn_to(place.bed.yaw + static_cast<float>(rng_.range(-50, 50)), 0, scene.orders);
        }
        return;
    }
    if (!yard.map) {  // in a pen or in water: straight from place to place
        if (who.path.points.empty()) {
            if ((who.pause -= scene.seconds) > 0) {
                return;
            }
            who.path.add(who.self.at);
            who.path.add(in_pen(place));
            who.along = 0;
            who.pace = is_fish(kind) ? rng_.range(0.25, 0.9) : rng_.range(0.5, 1.3);
        }
        const Spot goal = who.path.points.back();
        who.self.hold(Posture::stand, 0, scene.orders);
        if (who.self.go(goal, who.pace * scene.seconds, who.self.yaw, 0, scene.orders)) {
            who.path = {};
            who.pause = is_fish(kind) ? rng_.range(0, 2) : rng_.range(3, 15);
            const bool sits = who.type == "wolf" || who.type == "cat";
            who.self.hold(sits && rng_.chance(0.7) ? (who.type == "cat" && rng_.chance(0.4) ? Posture::lie : rng_.chance(0.3) && who.type == "wolf" ? Posture::listen : Posture::sit) : Posture::stand, 0, scene.orders);
        }
        return;
    }
    if (kind == Kind::cat && !who.flees && std::ranges::any_of(dogs, [&](const Spot& dog) { return distance(dog, who.self.at) < kDogsFrightenCats; })) {
        // As far from the dog as the garden allows.
        const auto nearest = std::ranges::min_element(dogs, {}, [&](const Spot& dog) { return distance(dog, who.self.at); });
        std::optional<Spot> best;
        for (int tries = 0; tries < 6; ++tries) {
            const auto at = somewhere(yard, who.self.at, 2, 99);
            if (at && (!best || distance(*at, *nearest) > distance(*best, *nearest))) {
                best = at;
            }
        }
        who.flees = best && distance(*best, *nearest) > distance(who.self.at, *nearest) + 1 && send(yard, who, *best, 4);
        who.next = Posture::stand;
        if (who.flees) {
            who.pause = rng_.range(6, 12);
        }
    }
    if (walk(scene, who)) {
        return;
    }
    const Spot bed = spot_of(place.bed), door = spot_of(place.door);
    const double hour = scene.hour;
    if (who.next != Posture::stand || who.next_pitch != 0) {
        who.self.turn_to(who.self.yaw, who.next_pitch, scene.orders);
        who.self.hold(who.next, 0, scene.orders);
        who.next = Posture::stand;
        who.next_pitch = 0;
    }
    if (!out && kind == Kind::cat) {
        if (yard.map->cell_at(who.self.at) != yard.map->cell_at(door) && !send(yard, who, door, 1.4) && !scene.may_appear(who.self.at)) {
            return;  // on its sill; it goes when nobody looks
        }
        who.goes_in = true;
        return;
    }
    if (!out && kind == Kind::dog) {
        if (distance(who.self.at, bed) > 0.6) {
            if (send(yard, who, bed, 2)) {
                who.next = Posture::sit;
            }
        }
        return;
    }
    if ((who.pause -= scene.seconds) > 0) {
        return;
    }
    who.flees = false;
    const auto to = kind == Kind::dog && rng_.chance(0.2) ? std::optional(bed) : somewhere(yard, who.self.at, 1.5, 9);
    who.pause = rng_.range(4, 16);
    if (!to || !send(yard, who, *to, kind == Kind::dog ? rng_.range(1.4, 2.6) : kind == Kind::cat ? rng_.range(0.7, 1.2) : 0.16)) {
        return;
    }
    if (kind == Kind::dog) {
        who.next = rng_.chance(0.45) ? Posture::sit : Posture::stand;
        who.next_pitch = who.next == Posture::stand && rng_.chance(0.6) ? 38.0F : 0.0F;
    } else if (kind == Kind::cat) {
        const bool sunny = hour > 9.5 && hour < 17;
        who.next = rng_.chance(sunny ? 0.55 : 0.2) ? Posture::lie : rng_.chance(0.7) ? Posture::sit : Posture::stand;
        who.pause = rng_.range(10, who.next == Posture::lie ? 80 : 30);
    }
}

bool Yards::run_regular(Scene& scene, Yard& yard, Regular& who) {
    Resident &person = who.person, &dog = who.dog;
    const auto drop_toy = [&] {
        if (who.toy != 0) {
            scene.orders.remove.push_back(who.toy);
            who.toy = 0;
        }
        who.game = Regular::Game::none;
    };
    const auto go_away = [&] {
        drop_toy();
        scene.orders.remove.push_back(dog.self.id);
        scene.orders.remove.push_back(person.self.id);
        return false;
    };
    if (scene.lost(person.self.id) || scene.lost(dog.self.id) || (who.toy != 0 && scene.lost(who.toy))) {
        return go_away();
    }
    const Spot door = spot_of(yard.place.door);
    if (!who.leaves && !is_out(scene)) {
        who.leaves = true;
        drop_toy();
        person.path = {};
        send(yard, person, door, 1.7);
    }
    if (who.leaves) {
        // The dog comes, and they leave together.
        const bool person_walks = walk(scene, person);
        dog.path = {};
        const double yaw = person.self.yaw * std::numbers::pi / 180;
        const Spot beside{person.self.at.x + std::cos(yaw) * 0.7, person.self.at.y, person.self.at.z + std::sin(yaw) * 0.7};
        const bool dog_there = dog.self.go(beside, kRuns * scene.seconds, person.self.yaw, 0, scene.orders);
        dog.self.hold(Posture::stand, distance(dog.self.at, person.self.at) < 2.5 ? person.self.id : 0, scene.orders);
        return person_walks || !dog_there ? true : go_away();
    }

    const bool person_walks = walk(scene, person);
    const bool dog_walks = walk(scene, dog);
    if (who.game != Regular::Game::none) {
        const float away = static_cast<float>(scene.time - who.since);
        const double t = std::min(1.0, away / who.flight);
        Spot at;
        if (who.game == Regular::Game::thrown) {
            const double arc = 4 * t * (1 - t) * std::min(3.0, who.flight * 2);
            at = {lerp(who.from.x, who.to.x, t), lerp(who.from.y, who.to.y, t) + arc, lerp(who.from.z, who.to.z, t)};
            if (t >= 1 && !dog_walks) {
                who.game = Regular::Game::brings;
                if (!send(yard, dog, person.self.at, kRuns * 0.8)) {
                    drop_toy();
                }
                return true;
            }
        } else {
            const double yaw = dog.self.yaw * std::numbers::pi / 180;
            at = {dog.self.at.x - std::sin(yaw) * 0.55, dog.self.at.y + kNoseHeight, dog.self.at.z + std::cos(yaw) * 0.55};
            if (distance(dog.self.at, person.self.at) < 1.3 || !dog_walks) {
                dog.path = {};
                drop_toy();
                dog.self.hold(Posture::sit, 0, scene.orders);
                dog.pause = 6;
                person.pause = who.throws_left > 0 ? rng_.range(1.2, 2.5) : rng_.range(8, 20);
                return true;
            }
        }
        if (t < 1 || who.game == Regular::Game::brings) {
            scene.orders.steps.push_back({who.toy, at, static_cast<float>(away * 400), 0});
        }
        return true;
    }
    if (!person_walks && (person.pause -= scene.seconds) <= 0) {
        if (who.throws_left == 0 && rng_.chance(0.5)) {
            if (const auto to = somewhere(yard, person.self.at, 2, 7)) {
                send(yard, person, *to, rng_.range(0.9, 1.3));
            }
            person.pause = rng_.range(5, 15);
        } else if (const auto to = somewhere(yard, person.self.at, 5, 14); to && send(yard, dog, *to, kRuns)) {
            who.throws_left = who.throws_left > 0 ? who.throws_left - 1 : rng_.pick(1, 4);
            who.from = {person.self.at.x, person.self.at.y + kHand, person.self.at.z};
            who.to = {to->x, to->y + 0.05, to->z};
            who.since = scene.time;
            who.flight = std::max(0.5, distance(who.from, who.to) / kThrowSpeed);
            const auto model = std::ranges::find(scene.fleet.models, dog.self.id % 2 == 0 ? kBall : kStick, &Model::name);
            who.toy = scene.take_ids(1);
            scene.orders.models.push_back({who.toy, static_cast<std::uint16_t>(model - scene.fleet.models.begin()), who.from, 0, 0});
            person.self.turn_to(yaw_of(who.to.x - who.from.x, who.to.z - who.from.z), 0, scene.orders);
            who.game = Regular::Game::thrown;
            return true;
        } else {
            person.pause = 2;
        }
    }
    if (dog_walks) {
        return true;
    }
    if (dog.next_pitch != 0) {
        dog.self.turn_to(dog.self.yaw, dog.next_pitch, scene.orders);
        dog.next_pitch = 0;
    }
    if ((dog.pause -= scene.seconds) > 0) {
        return true;
    }
    dog.pause = rng_.range(1, 6);
    // It drinks, runs to another dog, or noses about.
    std::optional<Spot> to;
    if (const double roll = rng_.unit(); roll < 0.12) {
        to = somewhere(yard, spot_of(yard.place.bed), 0, 1.3);
    } else if (roll < 0.45 && yard.regulars.size() > 1) {
        to = somewhere(yard, rng_.of(yard.regulars).dog.self.at, 0.8, 2.5);
    } else {
        to = somewhere(yard, dog.self.at, 2, 10);
    }
    if (to && send(yard, dog, *to, rng_.range(1.8, 4))) {
        dog.next_pitch = rng_.chance(0.5) ? 38.0F : 0.0F;
    }
    return true;
}

}  // namespace pets
