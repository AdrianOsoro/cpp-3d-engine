#include "life/street_rounds.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>

#include "life/network.hpp"
#include "life/street_looks.hpp"
#include "life/street_models.hpp"
#include "life/street_places.hpp"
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

// Does a footpath lead over a corner of the road near here?
bool grazes(const Scene& scene, const Spot& at, double reach) {
    const WorkPlan* plan = scene.network.work(region_of(at.x, at.z));
    return plan != nullptr && std::ranges::any_of(plan->grazes, [&](const Spot& s) { return flat(s, at) < reach && std::abs(s.y - at.y) < 3; });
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
    if (party.lead != 0) {
        scene.orders.remove.push_back(party.lead);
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
    // Before a corner of the road they turn round.
    if (grazes(scene, ahead.at, 1)) {
        p.direction = -p.direction;
        p.pause = 1;
        return;
    }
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
        const Walkway& other = way_of(scene, link.walkway);
        constexpr double kMeets = 0.8;  // farther apart, the straight line between them may lead over a corner of the road
        if (!other.crossing && flat(other.path.at(link.at).at, way.path.at(next < 0 ? 0 : way.path.length()).at) < kMeets && !grazes(scene, other.path.at(link.at).at, 3)) {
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

// The first one follows the way, and the others walk where that one walked: a dog before its owner, a colleague behind.
void StreetRounds::place(Scene& scene, Party& p, bool is_new) const {
    const Walkway& way = way_of(scene, p.way);
    const Pose pose = way.path.at(p.along);
    Spot goal = pose.at;
    if (is_new) {
        p.yaw = yaw_of(pose.along_x * p.direction, pose.along_z * p.direction);
        // As if they had walked here for a while.
        for (double back = 2; back > 0; back -= 0.2) {
            p.trail.push_back(way.path.at(std::clamp(p.along - p.direction * back, 0.0, way.path.length())).at);
        }
    } else if (const double away = flat(goal, p.at), most = p.pace * 1.7 * scene.seconds; away > most) {
        const double t = most / away;
        goal = {lerp(p.at.x, goal.x, t), goal.y, lerp(p.at.z, goal.z, t)};
    }
    // Whoever comes behind is still beside the post when the first is past it.
    constexpr double kStillNarrow = 0.8;
    p.roomy = way.narrow ? 0 : is_new ? p.roomy : p.roomy + flat(p.at, goal);
    p.at = goal;
    constexpr double kMoved = 0.01;
    if (p.trail.empty() || flat(p.trail.back(), goal) > kMoved) {
        p.trail.push_back(goal);
    }
    std::size_t oldest = p.trail.size() - 1;
    for (Member& m : p.members) {
        if (!m.walks) {
            continue;
        }
        double left_to_go = m.behind;
        std::size_t k = p.trail.size() - 1;
        Spot at = p.trail[k];
        while (k > 0 && left_to_go > 0) {
            const double piece = flat(p.trail[k], p.trail[k - 1]), t = piece < 1e-9 ? 1 : std::min(1.0, left_to_go / piece);
            at = {lerp(p.trail[k].x, p.trail[k - 1].x, t), t < 0.5 ? p.trail[k].y : p.trail[k - 1].y, lerp(p.trail[k].z, p.trail[k - 1].z, t)};
            left_to_go -= piece;
            --k;
        }
        oldest = std::min(oldest, k);
        // Where it goes from there.
        const std::size_t from = std::min(k, p.trail.size() - 2);
        const double dx = p.trail[from + 1].x - p.trail[from].x, dz = p.trail[from + 1].z - p.trail[from].z;
        const double heading = std::hypot(dx, dz) < 1e-6 ? m.yaw : yaw_of(dx, dz);
        const double was = is_new ? heading : m.yaw;
        m.yaw = std::remainder(was + std::clamp(std::remainder(heading - was, 360.0), -kTurn, kTurn), 360.0);
        const double turned = m.yaw * std::numbers::pi / 180, left = way.narrow || p.roomy < m.behind + kStillNarrow ? 0 : m.left;
        at.x += left * std::cos(turned);
        at.z += left * std::sin(turned);
        if (!is_new) {  // nobody jumps to the other side where the way becomes narrow
            const double away = flat(at, m.at), most = p.pace * 1.9 * scene.seconds;
            if (away > most) {
                at = {lerp(m.at.x, at.x, most / away), at.y, lerp(m.at.z, at.z, most / away)};
            }
        }
        const bool moved = is_new || flat(at, m.at) > 0.004 || std::abs(std::remainder(m.yaw - was, 360.0)) > 0.5;
        m.at = at;
        scene.obstacle(at);
        if (!is_new && moved) {
            scene.orders.steps.push_back({m.id, at, static_cast<float>(m.yaw), 0});
        }
    }
    if (p.sort == Sort::dog) {
        const Member &owner = p.members[0], &dog = p.members[1];
        const double before = p.lead_yaw, away = flat(owner.at, dog.at);
        const double wish = away > 0.3 ? yaw_of((dog.at.x - owner.at.x) / away, (dog.at.z - owner.at.z) / away) : p.lead_yaw;
        p.lead_yaw = is_new ? wish : std::remainder(before + std::clamp(std::remainder(wish - before, 360.0), -kTurn * 2, kTurn * 2), 360.0);
        if (!is_new) {
            scene.orders.steps.push_back({p.lead, owner.at, static_cast<float>(p.lead_yaw), 0});
        }
    }
    if (oldest > 40) {
        p.trail.erase(p.trail.begin(), p.trail.begin() + static_cast<std::ptrdiff_t>(oldest - 10));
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
            if (!scene.is_built(at.x, at.z) || !out_of_sight(scene, at, 2) || among_vehicles(scene, at) || grazes(scene, at, 4) || !scene.room_for_people(at)) {
                continue;
            }
            const auto member = [&](double left, double behind) { p.members.push_back({scene.take_ids(1), left, behind, {}}); };
            std::vector<Being> who;
            switch (sort) {
                case Sort::dog:
                    p.pace = rng_.range(1.1, 1.4);
                    who = {dressed_as(Dress::plain, rng_), some_dog(rng_)};
                    member(0, kDogAhead), member(0, 0);
                    break;
                case Sort::police:
                    p.pace = 1.0;
                    p.people = 2;
                    who = {dressed_as(Dress::police, rng_), dressed_as(Dress::police, rng_)};
                    member(0.25, 0), member(-0.3, 0.75);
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
                scene.orders.mobs.push_back({m.id, who[i].type, Mind::none, who[i].options, m.walks ? m.at : p.at, static_cast<float>(m.walks ? m.yaw : p.yaw)});
            }
            if (sort == Sort::dog) {
                p.lead = scene.take_ids(1);
                const auto lead = std::ranges::find(scene.fleet.models, "lead", &Model::name) - scene.fleet.models.begin();
                scene.orders.models.push_back({p.lead, static_cast<std::uint16_t>(lead), p.members.front().at, static_cast<float>(p.lead_yaw), 0});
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
        const bool lost = std::ranges::any_of(p.members, [&](const Member& m) { return scene.lost(m.id); }) || (p.lead != 0 && scene.lost(p.lead));
        const bool over = same > wanted(p.sort, scene.hour) * static_cast<std::ptrdiff_t>(std::max<std::size_t>(1, scene.viewers.size())) && out_of_sight(scene, p.at, 2);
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
