#include "life/street_rounds.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>

#include "life/network.hpp"
#include "life/street_looks.hpp"
#include "life/street_models.hpp"
#include "life/traffic.hpp"
#include "life/vehicles.hpp"
#include "life/walkways.hpp"

namespace {

constexpr double kFrom = 26, kTo = 82, kGone = 110;
constexpr double kTurn = 14;        // degrees in one step
constexpr double kPatience = 8;     // seconds before a vehicle that stands in the way
constexpr double kShortest = 8;     // no use to walk up and down a shorter piece

double flat(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

// How many of each there are near a player at this hour.
int wanted(StreetRounds::Sort sort, double hour) {
    using enum StreetRounds::Sort;
    const bool day = hour >= 7 && hour < 19, night = hour < 6 || hour >= 22;
    switch (sort) {
        case dog: return night ? 1 : hour < 9 || (hour >= 16 && hour < 20) ? 4 : 2;
        case police: return night ? 2 : 1;
        case mounted: return hour >= 10 && hour < 17 ? 1 : 0;
        case cleaner: return hour >= 5 && hour < 15 ? 1 : day ? 1 : 0;
    }
    return 0;
}

const Walkway& way_of(const Scene& scene, int id) { return scene.walkways.all()[static_cast<std::size_t>(id)]; }

}  // namespace

int StreetRounds::people() const {
    int count = 0;
    for (const Party& p : parties_) {
        count += p.people;
    }
    return count;
}

int StreetRounds::animals() const {
    return static_cast<int>(std::ranges::count_if(parties_, [](const Party& p) { return p.sort == Sort::dog || p.sort == Sort::mounted; }));
}

void StreetRounds::leave(Scene& scene, const Party& party) const {
    for (auto m = party.members.rbegin(); m != party.members.rend(); ++m) {  // riders before their horse
        scene.orders.remove.push_back(m->id);
    }
}

void StreetRounds::advance(Scene& scene, Party& p) {
    if (p.pause > 0) {
        p.pause -= scene.seconds;
        return;
    }
    const Walkway& way = way_of(scene, p.way);
    const double next = p.along + p.direction * p.pace * scene.seconds;
    const Pose ahead = way.path.at(std::clamp(next + p.direction * 1.6, 0.0, way.path.length()));
    const Body me{ahead.at, ahead.along_x, ahead.along_z, 0, 1, 1};
    const bool blocked = std::ranges::any_of(scene.traffic.vehicles(), [&](const Vehicle& v) {
        const Bodies b = scene.traffic.bodies(v);
        return flat(b.vehicle.middle, me.middle) < 20 && (touch(b.vehicle, me, 0.3) || (b.trailer && touch(*b.trailer, me, 0.3)));
    });
    if (blocked) {
        p.waited += scene.seconds;
        if (p.waited > kPatience) {
            p.direction = -p.direction;
            p.waited = 0;
        }
        return;
    }
    p.waited = 0;
    if (next >= 0 && next <= way.path.length()) {
        p.along = next;
        const double stops = p.sort == Sort::dog ? 0.006 : 0.003;  // to sniff at a post, or to look round
        if (rng_.chance(stops)) {
            p.pause = rng_.range(2, 7);
        }
        return;
    }
    // Round the corner, but never over the road: they keep to their side of it.
    std::vector<Walkway::Link> links;
    for (const Walkway::Link& link : next < 0 ? way.from_start : way.from_end) {
        if (!way_of(scene, link.walkway).crossing) {
            links.push_back(link);
        }
    }
    if (links.empty()) {
        p.direction = -p.direction;
        return;
    }
    const Walkway::Link& link = rng_.of(links);
    const double length = way_of(scene, link.walkway).path.length();
    p.way = link.walkway;
    p.along = link.at;
    p.direction = link.at < 1 ? 1 : link.at > length - 1 ? -1 : rng_.chance(0.5) ? 1 : -1;
}

void StreetRounds::place(Scene& scene, Party& p, bool is_new) const {
    const Walkway& way = way_of(scene, p.way);
    const Pose pose = way.path.at(p.along);
    double heading = yaw_of(pose.along_x * p.direction, pose.along_z * p.direction);
    Spot goal = pose.at;
    if (!is_new) {
        const double away = flat(goal, p.at), most = p.pace * 1.7 * scene.seconds;
        if (away > most) {
            const double t = most / away;
            goal = {lerp(p.at.x, goal.x, t), goal.y, lerp(p.at.z, goal.z, t)};
        }
        const double turn = std::remainder(heading - p.yaw, 360.0);
        constexpr double kSharp = 60, kClose = 0.3, kComes = 0.1;
        const double reach = std::abs(turn) > kSharp ? kClose : 1;
        p.reach += std::clamp(reach - p.reach, -kComes, kComes);
        heading = std::abs(turn) > kSharp && p.reach > kClose + 0.05 && p.members.size() > 1 ? p.yaw : p.yaw + std::clamp(turn, -kTurn, kTurn);
    }
    const bool moved = is_new || flat(goal, p.at) > 0.004 || p.reach < 1 || std::abs(std::remainder(heading - p.yaw, 360.0)) > 0.5;
    p.at = goal;
    p.yaw = std::remainder(heading, 360.0);
    const double turned = p.yaw * std::numbers::pi / 180, c = std::cos(turned), s = std::sin(turned);
    for (Member& m : p.members) {
        if (m.walks) {
            const double left = way.narrow && p.sort != Sort::dog ? 0 : m.left * p.reach, ahead = m.ahead * p.reach;
            m.at = {p.at.x + left * c - ahead * s, p.at.y, p.at.z + left * s + ahead * c};
            scene.obstacle(m.at);
            if (!is_new && moved) {
                scene.orders.steps.push_back({m.id, m.at, static_cast<float>(p.yaw), 0});
            }
        }
    }
}

void StreetRounds::look_for_more(Scene& scene, int room) {
    for (const Viewer& viewer : scene.viewers) {
        for (const Sort sort : {Sort::dog, Sort::police, Sort::mounted, Sort::cleaner}) {
            const auto near = std::ranges::count_if(parties_, [&](const Party& p) { return p.sort == sort && flat(p.at, viewer.at) < kGone; });
            if (near >= wanted(sort, scene.hour) || room < 2) {
                continue;
            }
            std::vector<const Stretch*> choices;
            const RegionKey low = region_of(viewer.at.x - kTo, viewer.at.z - kTo), high = region_of(viewer.at.x + kTo, viewer.at.z + kTo);
            for (int rx = low.first; rx <= high.first; ++rx) {
                for (int rz = low.second; rz <= high.second; ++rz) {
                    for (const Stretch& s : scene.walkways.stretches({rx, rz})) {
                        const double away = flat(s.middle, viewer.at);
                        const Walkway& way = way_of(scene, s.lane);
                        if (away > kFrom && away < kTo && !way.crossing && way.path.length() >= kShortest && (sort != Sort::mounted || !way.narrow)) {
                            choices.push_back(&s);
                        }
                    }
                }
            }
            if (choices.empty()) {
                continue;
            }
            const Stretch& s = *rng_.of(choices);
            Party p;
            p.sort = sort;
            p.way = s.lane;
            p.along = rng_.range(s.from, s.to);
            p.direction = rng_.chance(0.5) ? 1 : -1;
            const Spot at = way_of(scene, p.way).path.at(p.along).at;
            if (!scene.is_built(at.x, at.z) || !scene.may_appear(at) || !scene.room_for_people(at)) {
                continue;
            }
            const auto member = [&](double left, double ahead) { p.members.push_back({scene.take_ids(1), left, ahead, {}}); };
            std::vector<Being> who;
            switch (sort) {
                case Sort::dog:
                    p.pace = rng_.range(1.1, 1.4);
                    who = {dressed_as(Dress::plain, rng_), some_dog(rng_)};
                    member(0, 0), member(kDogLeft, kDogAhead);
                    break;
                case Sort::police:
                    p.pace = 1.0;
                    p.people = 2;
                    who = {dressed_as(Dress::police, rng_), dressed_as(Dress::police, rng_)};
                    member(0.25, 0), member(-0.3, -0.75);
                    break;
                case Sort::mounted:
                    p.pace = 1.3;
                    who = {{"horse", rng_.chance(0.5) ? "variant=brown" : "variant=dark_brown"}, dressed_as(Dress::police, rng_)};
                    member(0, 0), member(0, 0);
                    p.members.back().walks = false;
                    who.back().options += std::format(";ride={}", p.members.front().id);
                    break;
                case Sort::cleaner:
                    p.pace = 0.6;
                    who = {dressed_as(Dress::cleaner, rng_, "brush")};
                    member(0, 0);
                    break;
            }
            place(scene, p, true);
            for (std::size_t i = 0; i < p.members.size(); ++i) {
                const Member& m = p.members[i];
                scene.orders.mobs.push_back({m.id, who[i].type, Mind::none, who[i].options, m.walks ? m.at : p.at, static_cast<float>(p.yaw)});
            }
            if (sort == Sort::dog) {
                member(0, 0);
                p.members.back().at = p.at;
                const auto lead = std::ranges::find(scene.fleet.models, "lead", &Model::name) - scene.fleet.models.begin();
                scene.orders.models.push_back({p.members.back().id, static_cast<std::uint16_t>(lead), p.at, static_cast<float>(p.yaw), 0});
            }
            room -= p.people;
            parties_.push_back(std::move(p));
        }
    }
}

void StreetRounds::step(Scene& scene, int room) {
    for (std::size_t i = parties_.size(); i-- > 0;) {
        Party& p = parties_[i];
        const auto same = std::ranges::count(parties_, p.sort, &Party::sort);
        const bool lost = std::ranges::any_of(p.members, [&](const Member& m) { return scene.lost(m.id); });
        const bool over = same > wanted(p.sort, scene.hour) * static_cast<std::ptrdiff_t>(std::max<std::size_t>(1, scene.viewers.size())) && scene.may_appear(p.at);
        if (lost || over || scene.nearest_viewer(p.at.x, p.at.z) > kGone || !scene.is_built(p.at.x, p.at.z)) {
            leave(scene, p);
            parties_.erase(parties_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        advance(scene, p);
        place(scene, p, false);
    }
    constexpr long kLook = 7;
    if (steps_++ % kLook == 0 && room > 0) {
        look_for_more(scene, room);
    }
}
