#include "life/walked_pets.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <tuple>

#include "life/life.hpp"

namespace pets {

namespace {

constexpr double kLongestLead = 3;                    // no pet is ever meant to be further from its owner
constexpr std::array kAhead{0.85, 1.35, 1.0}, kBeside{0.8, 0.42, -0.1};  // where a dog trots, by its number
constexpr double kSitsAfter = 1.4;                    // seconds
constexpr double kNearSmell = 1.5;
constexpr double kSmellForgotten = 9;
constexpr double kMeets = 3.4;                        // between two owners
constexpr double kNose = 0.45;                        // from each dog to the middle when they meet
constexpr double kLed = 2.1;                          // a horse behind the one who leads it
constexpr float kNoseDown = 38;

bool is_crossing(const Scene& scene, const Passerby& w) { return w.waits_for < 0 && scene.walkways.all()[static_cast<std::size_t>(w.way)].junction >= 0; }
bool is_free(const Scene& scene, const Passerby& w) { return w.setting == Setting::city && w.waits_for < 0 && !is_crossing(scene, w); }

}  // namespace

int WalkedPets::count() const {
    int all = 0;
    for (const auto& [owner, party] : parties_) {
        all += static_cast<int>(party.pets.size());
    }
    return all;
}

int WalkedPets::riders() const {
    int all = 0;
    for (const auto& [owner, party] : parties_) {
        all += static_cast<int>(std::ranges::count_if(party.pets, [](const Walked& pet) { return pet.rider != 0; }));
    }
    return all;
}

void WalkedPets::step(Scene& scene, const std::function<bool(const Spot&, int)>& room) {
    std::map<ThingId, const Passerby*> owners;
    for (const Passerby& w : scene.walkers()) {
        if (!w.stroller.pets.empty()) {
            owners.emplace(w.id, &w);
        }
    }
    std::erase_if(alone_, [&](ThingId id) { return !owners.contains(id); });
    std::erase_if(smells_, [&](const auto& entry) { return !parties_.contains(entry.second.owner); });
    for (auto it = parties_.begin(); it != parties_.end();) {
        Party& party = it->second;
        const bool lost = std::ranges::any_of(party.pets, [&](const Walked& pet) { return scene.lost(pet.self.id) || (pet.rider != 0 && scene.lost(pet.rider)); });
        if (lost || !owners.contains(it->first)) {
            leave(scene, party);
            if (owners.contains(it->first)) {
                alone_.insert(it->first);
            }
            it = parties_.erase(it);
        } else {
            ++it;
        }
    }
    for (const auto& [id, owner] : owners) {
        if (const auto party = parties_.find(id); party != parties_.end()) {
            follow(scene, *owner, party->second);
        } else if (!alone_.contains(id)) {
            if (room(owner->pose.at, static_cast<int>(owner->stroller.pets.size()))) {
                join(scene, *owner);
            } else {
                alone_.insert(id);
            }
        }
    }
    meet(scene, owners);
}

void WalkedPets::join(Scene& scene, const Passerby& owner) {
    Party party;
    party.owner_was = owner.pose.at;
    party.urge = rng_.range(6, 30);
    for (const Companion& what : owner.stroller.pets) {
        Walked pet;
        pet.what = what;
        pet.self.id = scene.take_ids(what.rider.empty() ? 1 : 2);
        party.pets.push_back(std::move(pet));
    }
    for (std::size_t n = 0; n < party.pets.size(); ++n) {
        Walked& pet = party.pets[n];
        pet.self.at = place_beside(scene, owner, party, n);
        pet.self.yaw = yaw_of(owner.pose.along_x, owner.pose.along_z);
        pet.self.appear(pet.what.type, pet.what.options, scene.orders);
        if (!pet.what.rider.empty()) {
            pet.rider = pet.self.id + 1;
            scene.orders.mobs.push_back({pet.rider, "mannequin", Mind::none, pet.what.rider + ";ride=" + std::to_string(pet.self.id), pet.self.at, pet.self.yaw});
        }
        pet.self.hold(pet.what.manner == Manner::shoulder ? Posture::sit : Posture::stand, pet.what.manner == Manner::shoulder ? 0 : owner.id, scene.orders);
    }
    parties_.emplace(owner.id, std::move(party));
}

void WalkedPets::leave(Scene& scene, Party& party) {
    for (const Walked& pet : party.pets) {
        if (pet.rider != 0) {
            scene.orders.remove.push_back(pet.rider);
        }
        scene.orders.remove.push_back(pet.self.id);
    }
}

Spot WalkedPets::place_beside(Scene& scene, const Passerby& w, Party& party, std::size_t number) const {
    const Pose& pose = w.pose;
    const double right_x = -pose.along_z, right_z = pose.along_x;
    const auto beside = [&](double ahead, double aside) { return Spot{pose.at.x + pose.along_x * ahead + right_x * aside, pose.at.y, pose.at.z + pose.along_z * ahead + right_z * aside}; };
    const Companion& what = party.pets[number].what;
    if (what.manner == Manner::shoulder) {
        Spot at = beside(-0.05, 0.36);
        at.y += what.shoulder;
        return at;
    }
    if (w.setting != Setting::city) {
        // Paths and verges are narrow: one before the other, on the very line that people walk.
        const Path& path = scene.walkways.all()[static_cast<std::size_t>(w.way)].path;
        const double off = what.manner == Manner::led ? -kLed : number == 0 ? 1.2 : -0.9 * static_cast<double>(number);
        const Spot at = path.at(std::clamp(w.along + w.direction * off, 0.0, path.length())).at;
        return distance(at, pose.at) > kLongestLead ? pose.at : at;
    }
    if (party.way != w.way || party.side == 0) {
        // On the side of the road if there is room for a dog, otherwise on the other: lamps and trees line the houses' side.
        constexpr double kRoomBesideRoad = 1.2;
        party.way = w.way;
        party.side = 0;
        for (double off = kRoomBesideRoad; off < 14 && party.side == 0; off += 1) {
            for (const int side : {1, -1}) {
                const Spot there = beside(0, side * off);
                if (scene.on_roadway(there.x, there.z)) {
                    party.side = off == kRoomBesideRoad ? -side : side;
                    break;
                }
            }
        }
        party.side = party.side == 0 ? 1 : party.side;
    }
    const std::size_t place = std::min(number, kAhead.size() - 1);
    const Spot at = beside(kAhead[place], party.side * kBeside[place]);
    if (is_crossing(scene, w) || !scene.on_roadway(at.x, at.z)) {
        return at;
    }
    const Spot closer = beside(0.1, party.side * kBeside[place]);
    return scene.on_roadway(closer.x, closer.z) ? pose.at : closer;
}

void WalkedPets::follow(Scene& scene, const Passerby& w, Party& party) {
    party.still = distance(w.pose.at, party.owner_was) < 0.01 ? party.still + scene.seconds : 0;
    party.owner_was = w.pose.at;
    if (party.doing != Party::Doing::walks && (scene.time >= party.until || !is_free(scene, w) || distance(party.goal, w.pose.at) > kLongestLead)) {
        party.doing = Party::Doing::walks;
    }
    if (party.doing == Party::Doing::walks) {
        look_for_smells(scene, w, party);
    }
    const float ahead = yaw_of(w.pose.along_x, w.pose.along_z);
    const double most = (w.stroller.pace * 2.3 + 0.5) * scene.seconds;
    for (std::size_t n = 0; n < party.pets.size(); ++n) {
        Walked& pet = party.pets[n];
        const Spot place = place_beside(scene, w, party, n);
        if (pet.what.manner == Manner::shoulder) {
            pet.self.go(place, 1, ahead, 0, scene.orders);
            if (std::abs(std::remainder(pet.self.yaw - ahead, 360.0F)) > 1) {
                pet.self.yaw = ahead;  // it sits: it turns with its owner, not after them
            }
            continue;
        }
        const bool busy = n == 0 && party.doing != Party::Doing::walks;
        // Whoever is left behind runs; a lead does not stretch.
        const double haste = distance(pet.self.at, w.pose.at) > 2.2 ? 1.6 : 1;
        const bool there = busy ? pet.self.go(party.goal, most, party.goal_yaw, party.doing == Party::Doing::sniffs ? kNoseDown : 0, scene.orders)
                                : pet.self.go(place, most * haste, ahead, 0, scene.orders);
        const bool sits = !busy && there && party.still > kSitsAfter && pet.what.type == "wolf";
        // Now and then one looks up with its head on one side instead.
        const bool wonders = pet.self.id % 4 == 0 && std::fmod(party.still, 9) > 6;
        pet.self.hold(!sits ? Posture::stand : wonders ? Posture::listen : Posture::sit, w.id, scene.orders);
    }
}

// Asks what stands ahead. Lamp posts, trees and walls are all worth a sniff.
void WalkedPets::look_for_smells(Scene& scene, const Passerby& w, Party& party) {
    if (party.pets.front().what.type != "wolf" || !is_free(scene, w)) {
        return;
    }
    if (party.has_smell) {
        const double away = distance(party.smell, w.pose.at);
        if (away > kSmellForgotten) {
            party.has_smell = false;
        } else if (away < kNearSmell) {
            party.has_smell = false;
            party.doing = Party::Doing::sniffs;
            party.goal = party.smell;
            party.goal_yaw = party.smell_yaw;
            const double seconds = rng_.range(2.5, 5.5);
            party.until = scene.time + seconds;
            scene.hold_walker(w.id, seconds);
        }
        return;
    }
    party.urge -= scene.seconds;
    if (party.urge > 0 || w.stroller.pace > 2) {  // joggers do not wait
        return;
    }
    party.urge = rng_.range(18, 45);
    const double right_x = -w.pose.along_z, right_z = w.pose.along_x;
    for (int ahead = 2; ahead <= 6; ++ahead) {
        const Spot line{w.pose.at.x + w.pose.along_x * ahead, w.pose.at.y, w.pose.at.z + w.pose.along_z * ahead};
        for (const double side : {-1.4, 1.4}) {
            const Spot at{line.x + right_x * side, line.y, line.z + right_z * side};
            if (scene.on_roadway(at.x, at.z)) {
                continue;
            }
            const int tag = next_tag_;
            next_tag_ = (next_tag_ + 1) % (1 << 20);
            smells_[tag] = {w.id, line};
            scene.ask({static_cast<int>(std::floor(at.x)), static_cast<int>(std::lround(at.y)), static_cast<int>(std::floor(at.z)), 1}, tag);
        }
    }
}

void WalkedPets::heard(int tag, const GroundQuestion& question, const Ground& ground, Scene& scene) {
    const auto found = smells_.find(tag);
    if (found == smells_.end()) {
        return;
    }
    const Smell smell = found->second;
    smells_.erase(found);
    const auto party = parties_.find(smell.owner);
    const bool stands_up = ground.kind == GroundKind::none || (ground.kind == GroundKind::ground && ground.height > question.y + 0.4);
    if (!stands_up || party == parties_.end() || party->second.has_smell) {
        return;
    }
    const Spot post{question.x + 0.5, smell.line.y, question.z + 0.5};
    const double away = distance(post, smell.line);
    if (away < 0.5) {
        return;
    }
    constexpr double kFromPost = 0.95;
    const double dx = (post.x - smell.line.x) / away, dz = (post.z - smell.line.z) / away;
    const Spot stand{post.x - dx * kFromPost, smell.line.y, post.z - dz * kFromPost};
    if (!scene.on_roadway(stand.x, stand.z)) {
        party->second.has_smell = true;
        party->second.smell = stand;
        party->second.smell_yaw = yaw_of(dx, dz);
    }
}

// Two dogs whose owners pass each other stop, nose to nose.
void WalkedPets::meet(Scene& scene, const std::map<ThingId, const Passerby*>& owners) {
    const auto ready = [&](ThingId id, const Party& party) {
        return party.doing == Party::Doing::walks && scene.time >= party.shy && party.pets.front().what.type == "wolf" && is_free(scene, *owners.at(id)) && owners.at(id)->stroller.pace < 2;
    };
    for (auto a = parties_.begin(); a != parties_.end(); ++a) {
        if (!ready(a->first, a->second)) {
            continue;
        }
        for (auto b = std::next(a); b != parties_.end(); ++b) {
            const Passerby &one = *owners.at(a->first), &other = *owners.at(b->first);
            const double apart = distance(one.pose.at, other.pose.at);
            if (apart > kMeets || apart < 0.8 || !ready(b->first, b->second)) {
                continue;
            }
            if (!rng_.chance(0.6)) {
                a->second.shy = b->second.shy = scene.time + 12;
                break;
            }
            // On the side of the pavement where dogs have room.
            const double aside = a->second.side * 0.6;
            const Spot middle{(one.pose.at.x + other.pose.at.x) / 2 - one.pose.along_z * aside, one.pose.at.y, (one.pose.at.z + other.pose.at.z) / 2 + one.pose.along_x * aside};
            const double dx = (other.pose.at.x - one.pose.at.x) / apart, dz = (other.pose.at.z - one.pose.at.z) / apart;
            if (scene.on_roadway(middle.x - dx * kNose, middle.z - dz * kNose) || scene.on_roadway(middle.x + dx * kNose, middle.z + dz * kNose)) {
                continue;
            }
            const double seconds = rng_.range(2.5, 5);
            for (const auto& [party, id, sign] : {std::tuple{&a->second, a->first, 1.0}, std::tuple{&b->second, b->first, -1.0}}) {
                party->doing = Party::Doing::meets;
                party->goal = {middle.x - dx * kNose * sign, middle.y, middle.z - dz * kNose * sign};
                party->goal_yaw = yaw_of(dx * sign, dz * sign);
                party->until = scene.time + seconds;
                party->shy = scene.time + 60;
                party->has_smell = false;
                scene.hold_walker(id, seconds);
            }
            break;
        }
    }
}

}  // namespace pets
