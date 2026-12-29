#include "life/street_life.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <format>
#include <numbers>
#include <set>
#include <stdexcept>

#include "life/limits.hpp"
#include "life/network.hpp"
#include "life/street_looks.hpp"
#include "life/street_models.hpp"
#include "life/traffic.hpp"
#include "life/vehicles.hpp"

namespace {

constexpr double kShown = 85, kGone = 110;      // blocks from a player
constexpr double kShopShown = 76, kShopGone = 92;  // people indoors are seen through a window only
constexpr int kMostPeople = 80, kMostThings = 30, kMostOnRounds = 12;
constexpr std::size_t kMostDisplays = 180;       // of what they put up; birds have some of their own
constexpr double kKeptOpen = 14;                // so much nearer something else must be to take its place
constexpr double kBehind = 45;                  // so much farther counts what everybody has at their back: it makes room for what they come to
constexpr double kStays = 280;                  // seconds until somebody else may have come
constexpr double kInsidePace = 1.0, kQueuePace = 1.1;
constexpr int kSeatsInside = 4;

double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

// Rises from 0 to 1 between two hours and falls again between two others.
double bell(double hour, double from, double full, double less, double to) { return std::min(clamp01((hour - from) / (full - from)), clamp01((to - hour) / (to - less))); }

double vendor_full(const Vendor& vendor, double hour) {
    const double h = hour < vendor.closes - 24 ? hour + 24 : hour;
    if (h < vendor.opens || h >= vendor.closes) {
        return 0;
    }
    return std::max({0.3, bell(h, 6.5, 7.5, 9, 10) * (vendor.opens < 8 ? 1 : 0), bell(h, 11, 12.2, 13.8, 15), 0.9 * bell(h, 17, 18.5, 21.5, 24)});
}

bool lies_ahead(const Scene& scene, const Spot& at) {
    return std::ranges::any_of(scene.viewers, [&](const Viewer& v) {
        const double yaw = v.yaw * std::numbers::pi / 180, dx = at.x - v.at.x, dz = at.z - v.at.z;
        return std::hypot(dx, dz) < kGone && -std::sin(yaw) * dx + std::cos(yaw) * dz > -4;
    });
}

int cell(double v) { return static_cast<int>(std::floor(v)); }

}  // namespace

double how_full(Trade trade, double h) {
    switch (trade) {
        case Trade::cafe: return h < 6.5 || h >= 17 ? 0 : std::max({0.35, bell(h, 6, 7.5, 9.2, 10.5), 0.95 * bell(h, 11, 12.3, 13.8, 15)});
        case Trade::restaurant: return h < 11 || h >= 23 ? 0 : std::max({0.25, 0.85 * bell(h, 11, 12.3, 13.8, 15), bell(h, 17, 18.5, 21, 23)});
        case Trade::bar: {
            const double late = h < 12 ? h + 24 : h;
            return late < 12 || late >= 25 ? 0 : std::max(0.25, bell(late, 15, 18, 23.5, 25.5));
        }
        case Trade::shop: {
            constexpr double kSettingUp = 0.12;  // from half past seven those who work there fill the shelves, before the doors open at nine
            return h < 7.5 || h >= 18.5 ? 0 : h < 9 ? kSettingUp : std::max(0.45, bell(h, 10, 12, 14.5, 17));
        }
        case Trade::supermarket: return h < 6 || h >= 24 ? 0 : std::max(0.3, bell(h, 15, 17, 19, 21));
    }
    return 0;
}

double how_full_outside(double h) { return h < 6 || h >= 23.5 ? 0 : std::max({0.12, 0.5 * bell(h, 7, 8, 9, 10), bell(h, 10.5, 12.3, 14, 17), 0.5 * bell(h, 16, 18, 21.5, 23)}); }

std::uint16_t StreetLife::model(const Scene& scene, std::string_view name) {
    if (const auto known = models_.find(name); known != models_.end()) {
        return known->second;
    }
    const auto found = std::ranges::find(scene.fleet.models, name, &Model::name);
    if (found == scene.fleet.models.end()) {
        throw std::logic_error("no model called " + std::string(name));
    }
    return models_[std::string(name)] = static_cast<std::uint16_t>(found - scene.fleet.models.begin());
}

ThingId StreetLife::put(Scene& scene, std::string_view name, const Spot& at, float yaw) {
    const ThingId id = scene.take_ids(1);
    scene.orders.models.push_back({id, model(scene, name), at, yaw, 0});
    return id;
}

double StreetLife::fullness(const Venue& v, double hour) const {
    double full = 0;
    switch (v.sort) {
        case Sort::shop:
        case Sort::table: full = how_full(static_cast<Trade>(v.what), hour); break;
        case Sort::pitch: full = vendor_full(kVendors[v.what], hour); break;
        case Sort::music: return hour < 10 || hour >= 22.5 ? 0 : how_full_outside(hour);
        case Sort::bench: full = how_full_outside(hour); break;
    }
    return full * lerp(0.45, 1, v.busy);
}

void StreetLife::meet(RegionKey region, const WorkPlan& plan) {
    const auto add = [&](Sort sort, std::size_t index, const Spot& at, std::size_t what) { venues_.push_back({region, sort, index, at, plan.busy_at(at.x, at.z), what, {}, {}, false}); };
    for (std::size_t i = 0; i < plan.shops.size(); ++i) {
        add(Sort::shop, i, plan.shops[i].before.at, static_cast<std::size_t>(plan.shops[i].trade));
    }
    for (std::size_t i = 0; i < plan.tables.size(); ++i) {
        add(Sort::table, i, plan.tables[i].at.at, static_cast<std::size_t>(plan.tables[i].trade));
    }
    for (std::size_t i = 0; i < plan.pitches.size(); ++i) {
        add(Sort::pitch, i, plan.pitches[i].at.at, static_cast<std::size_t>(plan.pitches[i].kind));
    }
    for (std::size_t i = 0; i < plan.music.size(); ++i) {
        add(Sort::music, i, plan.music[i].at.at, 0);
    }
    for (std::size_t i = 0; i < plan.benches.size(); ++i) {
        add(Sort::bench, i, plan.benches[i].at, 0);
    }
}

void StreetLife::leave(Scene& scene, const Person& p) {
    scene.orders.remove.push_back(p.id);
    if (p.seat != 0) {
        scene.orders.remove.push_back(p.seat);
    }
}

void StreetLife::close(Scene& scene, Venue& v) {
    for (const Person& p : v.people) {
        leave(scene, p);
    }
    scene.orders.remove.insert(scene.orders.remove.end(), v.things.begin(), v.things.end());
    v.people.clear();
    v.things.clear();
    v.open = false;
}

void StreetLife::open(Scene& scene, Venue& v) {
    v.open = true;
    const WorkPlan& p = plan(scene, v);
    switch (v.sort) {
        case Sort::table: {
            const WorkPlan::Table& t = p.tables[v.index];
            static constexpr std::array<std::string_view, 3> kParasols{"red parasol table", "green parasol table", "white parasol table"};
            // Every cafe has its own colour; neighbours belong together.
            const auto colour = hash_at(seed_, cell(v.at.x / 12), 7, cell(v.at.z / 12)) % kParasols.size();
            v.things.push_back(put(scene, t.parasol ? kParasols[colour] : "table", t.at.at, t.at.yaw));
            const double turned = t.at.yaw * std::numbers::pi / 180, reach = 0.82;
            for (const double way : {-1.0, 1.0}) {
                const Spot at{t.at.at.x - std::sin(turned) * reach * way, t.at.at.y + kChairSeat, t.at.at.z + std::cos(turned) * reach * way};
                v.things.push_back(put(scene, colour % 2 == 0 ? "chair" : "light chair", at, static_cast<float>(std::remainder(t.at.yaw + (way > 0 ? 180 : 0), 360.0))));
            }
            break;
        }
        case Sort::pitch: v.things.push_back(put(scene, kVendors[static_cast<std::size_t>(p.pitches[v.index].kind)].model, v.at, p.pitches[v.index].at.yaw)); break;
        case Sort::music: v.things.push_back(put(scene, "music things", v.at, p.music[v.index].at.yaw)); break;
        case Sort::shop:
        case Sort::bench: break;
    }
}

// The nearest places that are open at this hour, as many as there may be.
void StreetLife::choose(Scene& scene) {
    struct Choice {
        double rank, away;
        std::size_t venue;
    };
    // A shop is larger than the place at its till.
    const auto hidden = [&](const Venue& v) { return out_of_sight(scene, v.at, 1.5) && std::ranges::all_of(v.people, [&](const Person& p) { return scene.may_appear(p.at); }); };
    std::vector<Choice> choices;
    for (std::size_t i = 0; i < venues_.size(); ++i) {
        Venue& v = venues_[i];
        const double away = scene.nearest_viewer(v.at.x, v.at.z);
        const bool shop = v.sort == Sort::shop;
        if (away > (shop ? kShopGone : kGone) || !scene.is_built(v.at.x, v.at.z)) {
            if (v.open) {
                close(scene, v);
            }
            continue;
        }
        if (away < (v.open ? (shop ? kShopGone : kGone) : shop ? kShopShown : kShown) && fullness(v, scene.hour) > 0) {
            choices.push_back({away + (lies_ahead(scene, v.at) ? 0 : kBehind) - (v.open ? kKeptOpen : 0), away, i});
        } else if (v.open && hidden(v)) {
            close(scene, v);
        }
    }
    std::ranges::sort(choices, [](const Choice& a, const Choice& b) { return a.rank != b.rank ? a.rank < b.rank : a.venue < b.venue; });
    int things = 0;
    std::size_t displays = 0;
    double people = 0;
    for (const Choice& c : choices) {
        Venue& v = venues_[c.venue];
        const WorkPlan& p = plan(scene, v);
        const double full = fullness(v, scene.hour);
        int own_things = 0;
        std::size_t own_displays = 0;
        double own_people = 0;
        switch (v.sort) {
            case Sort::table: own_things = 3, own_displays = 6 + 2 * 6 + (p.tables[v.index].parasol ? 3 : 0), own_people = 2 * full; break;
            case Sort::pitch: own_things = 1, own_displays = scene.fleet.models[model(scene, kVendors[static_cast<std::size_t>(p.pitches[v.index].kind)].model)].parts.size(), own_people = 1 + 6 * full; break;
            case Sort::music: own_things = 1, own_displays = 9, own_people = 1 + 3 * full; break;
            case Sort::shop: own_people = 2 + 3 * full; break;
            case Sort::bench: own_people = full; break;
        }
        const bool fits = things + own_things <= kMostThings && displays + own_displays <= kMostDisplays && people + own_people <= kMostPeople - kMostOnRounds;
        if (!fits) {
            if (v.open && hidden(v)) {
                close(scene, v);
            }
            if (!v.open) {
                continue;
            }
        }
        things += own_things;
        displays += own_displays;
        people += own_people;
        if (!v.open && out_of_sight(scene, v.at, 1.5)) {
            open(scene, v);
        }
    }
}

void StreetLife::come(Scene& scene, Venue& v, Job job, int slot, const Stand& stand, const char* chair) {
    if (!scene.may_appear(stand.at) || among_vehicles(scene, stand.at) || people() >= std::min(kMostPeople, scene.limits.people / 3) || !scene.room_for_people(stand.at)) {
        return;
    }
    Person p;
    p.job = job;
    p.slot = slot;
    p.at = stand.at;
    p.yaw = p.then = stand.yaw;
    p.rest = rng_.range(1, 14);
    Being who;
    const Trade trade = v.sort == Sort::shop || v.sort == Sort::table ? static_cast<Trade>(v.what) : Trade::shop;
    switch (job) {
        case Job::keeper: who = dressed_as(trade == Trade::cafe ? Dress::barista : trade == Trade::restaurant ? Dress::cook : Dress::keeper, rng_); break;
        case Job::waiter: who = dressed_as(Dress::waiter, rng_, "glass_bottle"); break;
        case Job::seller: who = dressed_as(slot % 2 == 0 ? Dress::cook : Dress::keeper, rng_); break;
        case Job::busker: who = dressed_as(Dress::busker, rng_, "goat_horn"); break;
        case Job::shopper: who = dressed_as(Dress::plain, rng_, rng_.chance(0.3) ? "bundle" : ""); break;
        case Job::queuer: who = dressed_as(Dress::plain, rng_, rng_.chance(0.5) ? kVendors[v.what].sells : ""); break;
        case Job::sitter: who = dressed_as(Dress::plain, rng_, rng_.chance(0.25) ? "book" : ""); break;
        case Job::listener: who = dressed_as(Dress::plain, rng_); break;
    }
    if (job == Job::sitter) {
        ThingId on = 0;
        if (chair != nullptr) {
            on = p.seat = put(scene, chair, stand.at, stand.yaw);
        } else {
            on = v.things.at(1 + static_cast<std::size_t>(slot));
        }
        who.options += std::format(";ride={}", on);
    }
    p.id = scene.take_ids(1);
    scene.orders.mobs.push_back({p.id, who.type, Mind::none, who.options, p.at, p.yaw});
    v.people.push_back(std::move(p));
}

// Those who should be there come, and those whose time is over go, when nobody looks.
void StreetLife::fill(Scene& scene, Venue& v) {
    const WorkPlan& p = plan(scene, v);
    const double full = fullness(v, scene.hour);
    const auto wanted = [&](Job job, int slot) {
        const std::uint64_t own = hash_at(seed_ ^ static_cast<std::uint64_t>(job), cell(v.at.x * 2), slot, cell(v.at.z * 2));
        const int turn = static_cast<int>(scene.time / kStays + unit_at(own, 1, 0, 0));
        return unit_at(own, turn, 1, 0) < full;
    };
    const auto is_there = [&](Job job, int slot) { return std::ranges::any_of(v.people, [&](const Person& q) { return q.job == job && q.slot == slot; }); };
    const auto see_to = [&](Job job, int slot, bool want, const Stand& stand, const char* chair) {
        if (want == is_there(job, slot)) {
            return;
        }
        if (want) {
            come(scene, v, job, slot, stand, chair);
            return;
        }
        const auto who = std::ranges::find_if(v.people, [&](const Person& q) { return q.job == job && q.slot == slot; });
        if (scene.may_appear(who->at)) {
            leave(scene, *who);
            v.people.erase(who);
        }
    };
    switch (v.sort) {
        case Sort::shop: {
            const WorkPlan::Shop& s = p.shops[v.index];
            see_to(Job::keeper, 0, full > 0, s.till, nullptr);
            const auto place = [&](int slot) {
                const auto& [x, z] = s.floor[hash_at(seed_, cell(v.at.x), slot, cell(v.at.z)) % s.floor.size()];
                return Stand{{x + 0.5, s.y, z + 0.5}, 0};
            };
            const bool food = s.trade == Trade::cafe || s.trade == Trade::restaurant || s.trade == Trade::bar;
            if (food && s.seats.size() >= 4 && s.floor.size() > 12) {
                see_to(Job::waiter, 0, full > 0.2, place(90), nullptr);
            }
            const int most = std::clamp(static_cast<int>(s.floor.size()) / 18, 1, food ? 2 : 5);
            for (int i = 0; i < most; ++i) {
                see_to(Job::shopper, i, wanted(Job::shopper, i), i == 0 ? s.before : place(i), nullptr);
            }
            for (std::size_t i = 0; i < std::min<std::size_t>(s.seats.size(), kSeatsInside); ++i) {
                see_to(Job::sitter, static_cast<int>(i), wanted(Job::sitter, static_cast<int>(i)), s.seats[i], "seat");
            }
            break;
        }
        case Sort::table: {
            const WorkPlan::Table& t = p.tables[v.index];
            for (const int i : {0, 1}) {
                const double turned = t.at.yaw * std::numbers::pi / 180, reach = i == 0 ? -0.82 : 0.82;
                see_to(Job::sitter, i, wanted(Job::sitter, i), {{v.at.x - std::sin(turned) * reach, v.at.y + kChairSeat, v.at.z + std::cos(turned) * reach}, static_cast<float>(std::remainder(t.at.yaw + (i == 0 ? 0 : 180), 360.0))}, nullptr);
            }
            break;
        }
        case Sort::pitch: {
            const WorkPlan::Pitch& pitch = p.pitches[v.index];
            const Vendor& vendor = kVendors[static_cast<std::size_t>(pitch.kind)];
            const double turned = pitch.at.yaw * std::numbers::pi / 180;
            see_to(Job::seller, 0, full > 0, {{v.at.x - std::sin(turned) * vendor.seller_z, v.at.y + vendor.seller_y, v.at.z + std::cos(turned) * vendor.seller_z}, pitch.at.yaw}, nullptr);
            const auto most = static_cast<std::size_t>(std::lround(full * static_cast<double>(pitch.line.size())));
            std::vector<std::size_t> buyers;
            for (std::size_t i = 0; i < v.people.size(); ++i) {
                if (v.people[i].job == Job::queuer) {
                    buyers.push_back(i);
                }
            }
            const auto in_line = std::ranges::count_if(buyers, [&](std::size_t i) { return v.people[i].eats < 0; });
            if (buyers.size() < most) {
                come(scene, v, Job::queuer, static_cast<int>(in_line), pitch.line[static_cast<std::size_t>(in_line)], nullptr);
            } else if (buyers.size() > most && v.people[buyers.back()].way.empty() && scene.may_appear(v.people[buyers.back()].at)) {
                leave(scene, v.people[buyers.back()]);
                v.people.erase(v.people.begin() + static_cast<std::ptrdiff_t>(buyers.back()));
            }
            break;
        }
        case Sort::music: {
            const WorkPlan::Music& m = p.music[v.index];
            see_to(Job::busker, 0, full > 0, m.at, nullptr);
            for (std::size_t i = 0; i < m.listeners.size(); ++i) {
                see_to(Job::listener, static_cast<int>(i), wanted(Job::listener, static_cast<int>(i)), m.listeners[i], nullptr);
            }
            break;
        }
        case Sort::bench: see_to(Job::sitter, 0, wanted(Job::sitter, 0), p.benches[v.index], "seat"); break;
    }
}

// Goes on along the way; true once it is at the end.
bool StreetLife::walk(Scene& scene, Person& p, double pace) const {
    if (p.way.empty()) {
        return true;
    }
    double left = pace * scene.seconds;
    float yaw = p.yaw;
    while (left > 0 && !p.way.empty()) {
        const Spot goal = p.way.front();
        const double away = flat(p.at, goal);
        if (away > 1e-6) {
            yaw = yaw_of((goal.x - p.at.x) / away, (goal.z - p.at.z) / away);
        }
        if (away <= left) {
            p.at = goal;
            p.way.erase(p.way.begin());
        } else {
            p.at.x += (goal.x - p.at.x) / away * left;
            p.at.z += (goal.z - p.at.z) / away * left;
        }
        left -= away;
    }
    p.yaw = p.way.empty() ? p.then : yaw;
    scene.orders.steps.push_back({p.id, p.at, p.yaw, 0});
    return p.way.empty();
}

// To the counter, or to look at something else in the room.
void StreetLife::stroll_inside(const WorkPlan::Shop& shop, Venue& v, Person& p) {
    const auto on_floor = [&](int x, int z) { return std::ranges::binary_search(shop.floor, std::pair{x, z}); };
    const auto is_free = [&](const Spot& at) {
        return std::ranges::none_of(v.people, [&](const Person& q) { return &q != &p && (flat(q.at, at) < 0.9 || (!q.way.empty() && flat(q.way.back(), at) < 0.9)); });
    };
    Stand goal = shop.before;
    if (p.job == Job::waiter || !rng_.chance(0.35) || !is_free(goal.at)) {
        const auto& [x, z] = shop.floor[static_cast<std::size_t>(rng_.pick(0, static_cast<int>(shop.floor.size()) - 1))];
        goal = {{x + 0.5, shop.y, z + 0.5}, static_cast<float>(rng_.range(-180, 180))};
        for (const Dir d : all_dirs) {
            if (!on_floor(x + dx(d), z + dz(d))) {
                goal.yaw = yaw_of(dx(d), dz(d));  // towards the shelf
            }
        }
    }
    const std::pair start{cell(p.at.x), cell(p.at.z)}, end{cell(goal.at.x), cell(goal.at.z)};
    if (start == end || !is_free(goal.at)) {
        return;
    }
    std::map<std::pair<int, int>, std::pair<int, int>> came{{end, end}};
    std::deque<std::pair<int, int>> queue{end};
    while (!queue.empty() && !came.contains(start)) {
        const auto [x, z] = queue.front();
        queue.pop_front();
        for (int ox = -1; ox <= 1; ++ox) {
            for (int oz = -1; oz <= 1; ++oz) {
                if (on_floor(x + ox, z + oz) && (ox == 0 || oz == 0 || (on_floor(x + ox, z) && on_floor(x, z + oz))) && came.try_emplace({x + ox, z + oz}, x, z).second) {
                    queue.emplace_back(x + ox, z + oz);
                }
            }
        }
    }
    if (!came.contains(start)) {
        return;
    }
    p.way.clear();
    for (auto at = start; at != end;) {
        at = came.at(at);
        p.way.push_back({at.first + 0.5, shop.y, at.second + 0.5});
    }
    p.then = goal.yaw;
}

void StreetLife::live(Scene& scene, Venue& v) {
    const WorkPlan& plan_here = plan(scene, v);
    const auto look = [&](Person& p, double yaw) {
        p.yaw = static_cast<float>(std::remainder(yaw, 360.0));
        scene.orders.steps.push_back({p.id, p.at, p.yaw, 0});
    };
    for (std::size_t i = 0; i < v.people.size(); ++i) {
        Person& p = v.people[i];
        if (p.job == Job::queuer) {
            const WorkPlan::Pitch& pitch = plan_here.pitches[v.index];
            const auto place_in_line = static_cast<std::size_t>(std::count_if(v.people.begin(), v.people.begin() + static_cast<std::ptrdiff_t>(i), [](const Person& q) { return q.job == Job::queuer && q.eats < 0; }));
            if (p.eats < 0) {
                const Stand& mine = pitch.line[std::min(place_in_line, pitch.line.size() - 1)];
                if (p.way.empty() && flat(p.at, mine.at) > 0.05) {
                    p.way = {mine.at};
                } else if (!p.way.empty()) {
                    p.way.back() = mine.at;
                }
                p.then = mine.yaw;
            }
            if (!walk(scene, p, kQueuePace)) {
                continue;
            }
            p.rest -= p.eats >= 0 || place_in_line == 0 ? scene.seconds : 0;
            if (p.rest > 0) {
                continue;
            }
            if (p.eats >= 0) {  // still hungry: back to the end of the line
                p.eats = -1;
                p.rest = rng_.range(9, 20);
                Person again = std::move(p);
                v.people.erase(v.people.begin() + static_cast<std::ptrdiff_t>(i));
                v.people.push_back(std::move(again));
                --i;
                continue;
            }
            p.rest = rng_.range(4, 8);
            for (std::size_t k = 0; k < pitch.eating.size(); ++k) {
                const auto place = (k + static_cast<std::size_t>(p.id)) % pitch.eating.size();
                if (std::ranges::none_of(v.people, [&](const Person& q) { return q.eats == static_cast<int>(place); })) {
                    p.eats = static_cast<int>(place);
                    p.way = {pitch.eating[place].at};
                    p.then = pitch.eating[place].yaw;
                    p.rest = rng_.range(15, 40);
                    break;
                }
            }
            continue;
        }
        if (!walk(scene, p, kInsidePace)) {
            continue;
        }
        p.rest -= scene.seconds;
        if (p.rest > 0) {
            continue;
        }
        switch (p.job) {
            case Job::keeper:
            case Job::seller:
            case Job::listener:
                look(p, p.then + rng_.range(-32, 32));
                p.rest = rng_.range(2, 8);
                break;
            case Job::busker:
                look(p, p.then + 14 * std::sin(scene.time * 1.9));
                p.rest = 0.3;
                break;
            case Job::shopper:
            case Job::waiter:
                stroll_inside(plan_here.shops[v.index], v, p);
                p.rest = p.job == Job::waiter ? rng_.range(2, 6) : rng_.range(5, 18);
                break;
            case Job::sitter:
            case Job::queuer: p.rest = 1e9; break;
        }
    }
}

bool StreetLife::drop_lost(Scene& scene, Venue& v) {
    if (std::ranges::any_of(v.things, [&](ThingId id) { return scene.lost(id); })) {
        close(scene, v);
        return true;
    }
    for (std::size_t i = v.people.size(); i-- > 0;) {
        if (scene.lost(v.people[i].id) || (v.people[i].seat != 0 && scene.lost(v.people[i].seat))) {
            leave(scene, v.people[i]);
            v.people.erase(v.people.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    return false;
}

void StreetLife::step(Scene& scene) {
    if (!scene.network.is_real()) {
        return;
    }
    for (Venue& v : venues_) {
        if (v.open && !drop_lost(scene, v)) {
            live(scene, v);
            if (v.sort != Sort::shop) {
                for (const Person& p : v.people) {
                    scene.obstacle(p.at);
                }
            }
        }
    }
    constexpr long kChoose = 5;
    if (steps_ % kChoose == 0) {
        for (const Viewer& viewer : scene.viewers) {
            for (const double ox : {-kGone, kGone}) {
                for (const double oz : {-kGone, kGone}) {
                    const RegionKey region = region_of(viewer.at.x + ox, viewer.at.z + oz);
                    if (const WorkPlan* found = scene.network.work(region); found != nullptr && known_.emplace(region, true).second) {
                        meet(region, *found);
                        animals_.meet(region, *found);
                    }
                }
            }
        }
        choose(scene);
    } else if (steps_ % kChoose == 1) {
        for (Venue& v : venues_) {
            if (v.open) {
                fill(scene, v);
            }
        }
    }
    int here = 0;
    for (const Venue& v : venues_) {
        here += static_cast<int>(v.people.size());
    }
    rounds_.step(scene, std::min(kMostOnRounds, kMostPeople - here) - rounds_.people());
    animals_.step(scene, kMostPeople - people());
    alarm_.step(scene);
    kerb_.step(scene);
    // Who has just gone may have taken a step a moment ago.
    if (!scene.orders.remove.empty()) {
        const std::set<ThingId> gone(scene.orders.remove.begin(), scene.orders.remove.end());
        std::erase_if(scene.orders.steps, [&](const Step& s) { return gone.contains(s.id); });
    }
    ++steps_;
}

int StreetLife::people() const {
    int count = rounds_.people() + animals_.people();
    for (const Venue& v : venues_) {
        count += static_cast<int>(v.people.size());
    }
    return count;
}

std::string StreetLife::summary() const {
    std::map<Sort, int> open, people;
    for (const Venue& v : venues_) {
        open[v.sort] += v.open ? 1 : 0;
        people[v.sort] += static_cast<int>(v.people.size());
    }
    if (venues_.empty()) {
        return {};
    }
    return std::format("{} shops open with {} people, {} tables outside with {}, {} vans and stalls with {}, {} musicians with {}, {} on benches, {} on rounds with {} animals, {} other animals{}", open[Sort::shop], people[Sort::shop], open[Sort::table], people[Sort::table],
                       open[Sort::pitch], people[Sort::pitch], open[Sort::music], people[Sort::music], people[Sort::bench], rounds_.people(), rounds_.animals(), animals_.count(),
                       alarm_.vehicle() != 0 ? ", one hurries through" : "");
}
