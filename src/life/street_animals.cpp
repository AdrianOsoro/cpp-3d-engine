#include "life/street_animals.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>

#include "life/network.hpp"
#include "life/street_looks.hpp"
#include "life/traffic.hpp"
#include "life/vehicles.hpp"

namespace {

constexpr double kShown = 62, kGone = 100;
constexpr int kMostAnimals = 26, kMostModels = 14;
constexpr double kKept = 12;         // so much nearer another flock must be to take the place of one that is here
constexpr double kSpread = 6;         // so far from the middle of its haunt an animal may be
constexpr double kTooNear = 3.2;     // birds fly up
constexpr double kFlight = 5, kHighest = 2.6;

using Sort = Haunt::Sort;
double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }
bool is_bird(Sort sort) { return sort == Sort::pigeons || sort == Sort::gulls || sort == Sort::magpies; }

bool awake(Sort sort, double hour) {
    switch (sort) {
        case Sort::pigeons:
        case Sort::gulls:
        case Sort::magpies: return hour >= 5.5 && hour < 20;
        case Sort::dog: return hour >= 6.5 && hour < 20;
        case Sort::cat: return true;
        case Sort::possum: return hour >= 19.5 || hour < 5.5;
    }
    return false;
}
int how_many(Sort sort, std::uint64_t dice) {
    switch (sort) {
        case Sort::pigeons: return 4 + static_cast<int>(dice % 3);
        case Sort::gulls: return 2 + static_cast<int>(dice % 3);
        case Sort::magpies: return 1 + static_cast<int>(dice % 2);
        default: return 1;
    }
}
double pace_of(Sort sort) { return sort == Sort::dog ? 3.6 : sort == Sort::cat ? 0.9 : sort == Sort::possum ? 0.7 : 0.8; }

}  // namespace

void StreetAnimals::meet(RegionKey region, const WorkPlan& plan) {
    for (std::size_t i = 0; i < plan.haunts.size(); ++i) {
        flocks_.push_back({region, i, plan.haunts[i].sort, plan.haunts[i].at, {}, 0, {}, false});
    }
}

int StreetAnimals::count() const {
    std::size_t all = 0;
    for (const Flock& f : flocks_) {
        all += f.animals.size();
    }
    return static_cast<int>(all);
}
int StreetAnimals::people() const { return static_cast<int>(std::ranges::count_if(flocks_, [](const Flock& f) { return f.owner != 0; })); }

void StreetAnimals::leave(Scene& scene, Flock& f) const {
    for (const Animal& a : f.animals) {
        scene.orders.remove.push_back(a.id);
    }
    if (f.owner != 0) {
        scene.orders.remove.push_back(f.owner);
    }
    f.animals.clear();
    f.owner = 0;
    f.here = false;
}

void StreetAnimals::arrive(Scene& scene, Flock& f, const Haunt& haunt) {
    f.here = true;
    const int count = how_many(f.sort, hash_at(seed_, static_cast<int>(f.at.x), 1, static_cast<int>(f.at.z)));
    const auto model = [&](std::string_view name) { return static_cast<std::uint16_t>(std::ranges::find(scene.fleet.models, name, &Model::name) - scene.fleet.models.begin()); };
    for (int i = 0; i < count; ++i) {
        Animal a;
        a.at = i == 0 && f.sort == Sort::dog ? haunt.at : rng_.of(haunt.cells);
        if (std::ranges::any_of(f.animals, [&](const Animal& b) { return flat(a.at, b.at) < 0.6; })) {
            continue;
        }
        a.id = scene.take_ids(1);
        a.yaw = static_cast<float>(rng_.range(-180, 180));
        a.rest = rng_.range(0.5, 6);
        switch (f.sort) {
            case Sort::pigeons: scene.orders.mobs.push_back({a.id, "parrot", Mind::none, std::format("variant=gray;scale={:.2f}", rng_.range(0.6, 0.72)), a.at, a.yaw}); break;
            case Sort::gulls: scene.orders.models.push_back({a.id, model("gull"), a.at, a.yaw, 0}); break;
            case Sort::magpies: scene.orders.models.push_back({a.id, model("magpie"), a.at, a.yaw, 0}); break;
            case Sort::possum: scene.orders.models.push_back({a.id, model("possum"), a.at, a.yaw, 0}); break;
            case Sort::dog: {
                const Being dog = some_dog(rng_);
                scene.orders.mobs.push_back({a.id, dog.type, Mind::none, dog.options, a.at, a.yaw});
                break;
            }
            case Sort::cat: {
                static constexpr std::array<std::string_view, 9> kCoats{"tabby", "black", "red", "siamese", "british_shorthair", "calico", "ragdoll", "white", "jellie"};
                scene.orders.mobs.push_back({a.id, "cat", Mind::none, std::format("variant={};scale={:.2f}", rng_.of(kCoats), rng_.range(0.85, 1)), a.at, a.yaw});
                break;
            }
        }
        f.animals.push_back(std::move(a));
    }
    if (f.sort == Sort::dog) {
        const auto place = std::ranges::max_element(haunt.cells, {}, [&](const Spot& s) { return std::min(flat(s, haunt.at), 3.0) - flat(s, haunt.at) * 0.01; });
        f.owner = scene.take_ids(1);
        f.owner_at = *place;
        const Being who = dressed_as(Dress::plain, rng_, "stick");
        const double away = std::max(0.1, flat(haunt.at, *place));
        scene.orders.mobs.push_back({f.owner, who.type, Mind::none, who.options, *place, yaw_of((haunt.at.x - place->x) / away, (haunt.at.z - place->z) / away)});
    }
}

void StreetAnimals::choose(Scene& scene, int room) {
    struct Choice {
        double rank;
        std::size_t flock;
    };
    std::vector<Choice> choices;
    for (std::size_t i = 0; i < flocks_.size(); ++i) {
        Flock& f = flocks_[i];
        const double away = scene.nearest_viewer(f.at.x, f.at.z);
        if (away > kGone || !scene.is_built(f.at.x, f.at.z)) {
            if (f.here) {
                leave(scene, f);
            }
        } else if (awake(f.sort, scene.hour) && !(scene.raining && f.sort == Sort::cat) && (f.here || away < kShown)) {
            choices.push_back({away - (f.here ? kKept : 0), i});
        } else if (f.here && out_of_sight(scene, f.at, kSpread)) {
            leave(scene, f);
        }
    }
    std::ranges::sort(choices, [](const Choice& a, const Choice& b) { return a.rank != b.rank ? a.rank < b.rank : a.flock < b.flock; });
    int animals = 0, models = 0;
    std::array<int, 6> of_sort{};
    constexpr std::array<int, 6> kFlocks{2, 3, 3, 2, 3, 2};  // no more of one sort than this
    for (const Choice& c : choices) {
        Flock& f = flocks_[c.flock];
        const int own = how_many(f.sort, hash_at(seed_, static_cast<int>(f.at.x), 1, static_cast<int>(f.at.z)));
        const bool built = f.sort == Sort::gulls || f.sort == Sort::magpies || f.sort == Sort::possum;
        int& same = of_sort[static_cast<std::size_t>(f.sort)];
        const bool fits = animals + own <= kMostAnimals && (!built || models + own <= kMostModels) && same < kFlocks[static_cast<std::size_t>(f.sort)];
        const bool unseen = out_of_sight(scene, f.at, kSpread);
        if (!fits && f.here && unseen) {
            leave(scene, f);
        }
        if (fits && !f.here && unseen && (f.sort != Sort::dog || (room > 0 && scene.room_for_people(f.at)))) {
            arrive(scene, f, scene.network.work(f.region)->haunts[f.index]);
        }
        if (f.here) {
            animals += own;
            models += built ? own : 0;
            ++same;
        }
    }
}

// From one free column to the next, mostly straight on.
void StreetAnimals::wander(const Haunt& haunt, Animal& a, int steps) {
    const auto find = [&](double x, double z) { return std::ranges::find_if(haunt.cells, [&](const Spot& s) { return std::abs(s.x - x) < 0.1 && std::abs(s.z - z) < 0.1; }); };
    Spot at = a.at;
    int ox = rng_.pick(-1, 1), oz = rng_.pick(-1, 1);
    for (int i = 0; i < steps; ++i) {
        if (rng_.chance(0.3) || (ox == 0 && oz == 0)) {
            ox = rng_.pick(-1, 1), oz = rng_.pick(-1, 1);
        }
        const auto next = find(at.x + ox, at.z + oz);
        const bool round_a_corner = ox != 0 && oz != 0 && (find(at.x + ox, at.z) == haunt.cells.end() || find(at.x, at.z + oz) == haunt.cells.end());
        if (next == haunt.cells.end() || round_a_corner || std::abs(next->y - at.y) > 0.6) {
            ox = oz = 0;
            continue;
        }
        at = *next;
        a.way.push_back(at);
    }
}

void StreetAnimals::live(Scene& scene, Flock& f, const Haunt& haunt) {
    for (Animal& a : f.animals) {
        const double pace = a.flies ? kFlight : pace_of(f.sort);
        if (is_bird(f.sort) && !a.flies && scene.nearest_viewer(a.at.x, a.at.z) < kTooNear) {
            const auto refuge = std::ranges::max_element(haunt.cells, {}, [&](const Spot& s) { return std::min(8.0, scene.nearest_viewer(s.x, s.z)) + 2 * unit_at(a.id, static_cast<int>(s.x), 1, static_cast<int>(s.z)); });
            if (flat(*refuge, a.at) > 1.5) {
                a.way = {*refuge};
                a.flies = true;
                a.far = flat(*refuge, a.at);
            }
        }
        if (a.way.empty()) {
            a.rest -= scene.seconds;
            if (a.rest <= 0) {
                wander(haunt, a, f.sort == Sort::dog ? 9 : f.sort == Sort::cat ? 6 : 2);
                a.rest = f.sort == Sort::cat ? rng_.range(8, 30) : f.sort == Sort::dog ? rng_.range(0.5, 4) : rng_.range(1, 5);
            }
            continue;
        }
        const Spot goal = a.way.front();
        const double away = flat(goal, a.at), step = pace * scene.seconds;
        if (away > 1e-6) {
            a.yaw = yaw_of((goal.x - a.at.x) / away, (goal.z - a.at.z) / away);
        }
        if (away <= step) {
            a.at = goal;
            a.way.erase(a.way.begin());
            a.flies = a.flies && !a.way.empty();
        } else {
            a.at.x += (goal.x - a.at.x) / away * step;
            a.at.z += (goal.z - a.at.z) / away * step;
            a.at.y += (goal.y - a.at.y) * step / away;
        }
        a.height = a.flies ? kHighest * std::sin(std::numbers::pi * std::clamp(1 - flat(goal, a.at) / a.far, 0.0, 1.0)) : 0;
        scene.orders.steps.push_back({a.id, {a.at.x, a.at.y + a.height, a.at.z}, a.yaw, 0});
    }
}

void StreetAnimals::step(Scene& scene, int room) {
    for (Flock& f : flocks_) {
        if (!f.here) {
            continue;
        }
        if ((f.owner != 0 && scene.lost(f.owner)) || std::ranges::any_of(f.animals, [&](const Animal& a) { return scene.lost(a.id); })) {
            leave(scene, f);
            continue;
        }
        live(scene, f, scene.network.work(f.region)->haunts[f.index]);
    }
    constexpr long kLook = 5;
    if (steps_++ % kLook == 3) {
        choose(scene, room);
    }
}
