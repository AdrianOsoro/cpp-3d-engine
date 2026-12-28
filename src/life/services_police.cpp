// The plays of the police, and of the guards who do their work in the old capital.
#include <algorithm>
#include <cmath>

#include "life/places.hpp"
#include "life/services.hpp"
#include "life/uniforms.hpp"

namespace services {

namespace {

enum Role : int { kOfficer = 1, kPartner, kDriver };
constexpr double kAtWindow = 1.75, kAtBoot = 5.4;  // blocks behind a car's front

double distance(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

int ordinary_car(const Fleet& fleet, Rng& rng) {
    static constexpr std::array<std::string_view, 5> kCars{"saloon", "hatchback", "suv", "van", "pickup"};
    const int kind = kind_named(fleet, rng.of(kCars));
    return std::max(0, kind);
}

}  // namespace

// A car is told to stop at the roadside; an officer has a word with its driver, and both drive on.
void Services::run_traffic_stop(const ServiceWorld& world, Incident& i) {
    const auto length = [&](ThingId car) { return world.fleet.kinds[static_cast<std::size_t>(world.traffic.find(car)->kind)].length; };
    switch (i.stage) {
        case 0: {
            if (!surveyed(world, i)) {
                return;
            }
            const int kind = ordinary_car(world.fleet, i.rng);
            i.other = call(world, i, kind, {i.lane, i.stop, shoulder(world, i, kind)}, 35);
            if (i.other == 0) {
                in_stage(world, i) > 25 ? end(world, i, false) : void();
                return;
            }
            next(world, i);
            break;
        }
        case 1:
            // The police follow as soon as they find a place on the road.
            if (i.cars.size() < 2) {
                const double behind = i.stop - length(i.other) - 3.2;
                if (const ThingId police = call(world, i, own_.kinds.police, {i.lane, behind, shoulder(world, i, own_.kinds.police)}, 45, 1.15)) {
                    light_up(world, i, police);
                }
            }
            if (!has_come(world, i, i.other, 80) || i.cars.size() < 2 || !stands(world, i.cars[1].id)) {
                return;
            }
            if (!is_wide(world, i)) {
                const double both = length(i.other) + 3.2 + length(i.cars[1].id);
                close(world, i, both + 1, 0.8, pass_for(world, i, 2.1, i.aside));
            }
            keep_clear_of_cars(world, i);
            i.next = world.time + i.rng.range(2, 4);
            next(world, i);
            break;
        case 2:
            if (world.time < i.next || i.cars.size() < 2) {
                i.cars.size() < 2 ? end(world, i, false) : void();
                return;
            }
            {
                Actor& officer = let_out(world, i, kOfficer, uniforms::police(i.rng), i.cars[1].id, kAtWindow);
                const Spot window = door(world, i.other, true, kAtWindow);
                go(i, officer, window, yaw_of(-(window.x - place_by(world, i, -kAtWindow, 0).x), -(window.z - place_by(world, i, -kAtWindow, 0).z)) + 180);
            }
            if (i.rng.chance(0.5)) {
                Actor& partner = let_out(world, i, kPartner, uniforms::police(i.rng), i.cars[1].id, 2.6);
                const Spot boot = door(world, i.other, true, kAtBoot);
                go(i, partner, boot, yaw_to(boot, place_by(world, i, -2, 0)));
            }
            i.next = world.time + i.rng.range(18, 32);
            next(world, i);
            break;
        case 3:
            if (Actor* officer = actor(i, kOfficer); officer != nullptr && !walks(*officer)) {
                officer->faces = yaw_to(officer->at, place_by(world, i, -kAtWindow, 0));
                officer->busy = true;
            }
            if (world.time < i.next) {
                return;
            }
            board_all(world, i, i.cars.size() > 1 ? i.cars[1].id : 0, kAtWindow);
            next(world, i);
            break;
        case 4:
            if (still_out(i) > 0 && in_stage(world, i) < 25) {
                return;
            }
            reopen(world, i);
            dismiss(world, i, i.other);
            next(world, i);
            break;
        default:
            if (in_stage(world, i) > 4) {
                end(world, i, true);
            }
    }
}

// Everyone on this lane has to stop for a moment.
void Services::run_checkpoint(const ServiceWorld& world, Incident& i) {
    const double strip = shoulder(world, i, own_.kinds.police);
    switch (i.stage) {
        case 0:
            if (!surveyed(world, i)) {
                return;
            }
            if (call(world, i, own_.kinds.police, {i.lane, i.stop, strip}, 40) == 0) {
                in_stage(world, i) > 25 ? end(world, i, false) : void();
                return;
            }
            next(world, i);
            break;
        case 1:
            if (!has_come(world, i, i.cars.empty() ? 0 : i.cars[0].id, 80)) {
                return;
            }
            keep_clear_of_cars(world, i);
            light_up(world, i, i.cars[0].id);
            {
                Actor& first = let_out(world, i, kOfficer, uniforms::police(i.rng), i.cars[0].id, kAtWindow);
                go(i, first, place_by(world, i, -8.5, 1.75), heading(world, i) - 90 * kKerbSide);
                Actor& second = let_out(world, i, kPartner, uniforms::police(i.rng), i.cars[0].id, 2.8);
                go(i, second, place_by(world, i, -13, 1.8), heading(world, i) + 180);
            }
            next(world, i);
            break;
        case 2: {
            if (in_stage(world, i) < 9) {
                return;
            }
            // Cones along the lane's edge, and a board that says stop.
            for (const double back : {-18.0, -15.5, -11.0, -6.0}) {
                put(world, i, own_.props.cone, place_by(world, i, back, 1.55), 0, 0, true);
            }
            if (const Actor* officer = actor(i, kOfficer)) {
                give(world, i, own_.props.stop_board, officer->id, {0.45, -0.6, 0.1}, 0);
            }
            if (const auto gate = world.traffic.set_gate(i.lane, i.stop - 6.5, 3.2)) {
                i.gates.push_back(*gate);
            }
            i.next = world.time + i.rng.range(65, 95);
            next(world, i);
            break;
        }
        case 3:
            for (const int role : {kOfficer, kPartner}) {
                if (Actor* a = actor(i, role); a != nullptr && !walks(*a)) {
                    a->busy = true;
                }
            }
            if (world.time < i.next) {
                return;
            }
            for (const int gate : i.gates) {
                world.traffic.remove_gate(gate);
            }
            i.gates.clear();
            for (Thing& t : i.things) {
                t.gone = t.gone || !t.lamp;
            }
            board_all(world, i, i.cars.empty() ? 0 : i.cars[0].id, kAtWindow);
            next(world, i);
            break;
        default:
            if (still_out(i) == 0 || in_stage(world, i) > 25) {
                end(world, i, true);
            }
    }
}

// The lights have failed. An officer stands in the crossing and does their work, in the same rhythm.
void Services::run_broken_light(const ServiceWorld& world, Incident& i) {
    const Junction& j = world.network.junctions()[static_cast<std::size_t>(i.junction)];
    switch (i.stage) {
        case 0:
            if (!surveyed(world, i)) {
                return;
            }
            put(world, i, own_.props.dark_signals[j.boulevard_ns][j.boulevard_ew], {j.at.x, j.at.y - 1, j.at.z}, 0);
            i.count = 0;
            next(world, i);
            break;
        case 1:
            if (i.cars.empty() && call(world, i, own_.kinds.police, {i.lane, i.stop, i.aside}, 35) == 0) {
                in_stage(world, i) > 25 ? end(world, i, false) : void();
                return;
            }
            if (!has_come(world, i, i.cars.empty() ? 0 : i.cars[0].id, 90)) {
                return;
            }
            light_up(world, i, i.cars[0].id);
            keep_clear_of_cars(world, i);
            go(i, let_out(world, i, kOfficer, uniforms::police(i.rng), i.cars[0].id, kAtWindow), i.spots.front());
            next(world, i);
            break;
        case 2: {
            Actor* officer = actor(i, kOfficer);
            if (officer == nullptr) {
                end(world, i, false);
                return;
            }
            if (walks(*officer)) {
                return;
            }
            if (distance(officer->at, i.spots.front()) > 1.6) {
                end(world, i, false);  // no way there
                return;
            }
            officer->on_road = false;  // everyone passes round this place
            i.next = world.time + i.rng.range(70, 110);
            next(world, i);
            break;
        }
        case 3:
            if (Actor* officer = actor(i, kOfficer)) {
                // Turned sideways to those who may go, facing those who wait.
                const int phase = j.phase(world.time);
                officer->faces = phase < kSignalPhases / 2 ? 90 : 0;
                officer->busy = true;
            }
            if (world.time < i.next) {
                return;
            }
            if (Actor* officer = actor(i, kOfficer)) {
                officer->on_road = true;
                i.cars.empty() ? leave(world, *officer) : board(world, i, *officer, i.cars[0].id, kAtWindow);
            }
            next(world, i);
            break;
        default:
            if (still_out(i) == 0 || in_stage(world, i) > 30) {
                end(world, i, true);
            }
    }
}

// Someone does not want to stop, but does in the end. Then they have to go along.
void Services::run_chase(const ServiceWorld& world, Incident& i) {
    switch (i.stage) {
        case 0: {
            if (!surveyed(world, i)) {
                return;
            }
            const int sports = kind_named(world.fleet, "sports car"), kind = sports >= 0 ? sports : ordinary_car(world.fleet, i.rng);
            i.other = call(world, i, kind, {i.lane, i.stop, shoulder(world, i, kind)}, 70, 1.6);
            if (i.other == 0) {
                in_stage(world, i) > 25 ? end(world, i, false) : void();
                return;
            }
            next(world, i);
            break;
        }
        case 1:
            if (i.cars.size() < 2) {
                if (const ThingId police = call(world, i, own_.kinds.police, {i.lane, i.stop - 7.6, shoulder(world, i, own_.kinds.police)}, 80, 1.5)) {
                    light_up(world, i, police);
                    world.traffic.hurry(police, true, 1.5);
                    world.traffic.hurry(i.other, true, 1.6);  // people get out of its way too
                } else if (in_stage(world, i) > 6) {
                    end(world, i, false);
                    return;
                }
            }
            if (!has_come(world, i, i.other, 80) || i.cars.size() < 2) {
                return;
            }
            i.attracts = true;
            if (!has_come(world, i, i.cars[1].id, 80)) {
                return;
            }
            world.traffic.hurry(i.other, false, 1);
            world.traffic.hurry(i.cars[1].id, false, 1);
            keep_clear_of_cars(world, i);
            {
                Actor& driver = let_out(world, i, kDriver, uniforms::citizen(i.rng), i.other, kAtWindow);
                go(i, driver, door(world, i.other, true, 3.2), heading(world, i) + 90 * kKerbSide);
                Actor& first = let_out(world, i, kOfficer, uniforms::police(i.rng), i.cars[1].id, kAtWindow);
                go(i, first, door(world, i.other, true, 5), heading(world, i));
                Actor& second = let_out(world, i, kPartner, uniforms::police(i.rng), i.cars[1].id, 2.8);
                go(i, second, place_by(world, i, -0.8, kerb(world, i) + 1.2), heading(world, i) + 180);
            }
            i.next = world.time + i.rng.range(18, 26);
            next(world, i);
            break;
        case 2:
            if (world.time < i.next || i.cars.size() < 2) {
                return;
            }
            // The driver goes along with the police; an officer takes the car.
            for (const int role : {kDriver, kOfficer}) {
                if (Actor* a = actor(i, role)) {
                    board(world, i, *a, i.cars[1].id, role == kDriver ? 2.8 : kAtWindow);
                }
            }
            if (Actor* a = actor(i, kPartner)) {
                board(world, i, *a, i.other, kAtWindow);
            }
            next(world, i);
            break;
        default:
            if (still_out(i) == 0 || in_stage(world, i) > 25) {
                end(world, i, true);
            }
    }
}

// Two officers walk round the block.
void Services::run_patrol(const ServiceWorld& world, Incident& i) {
    if (i.stage == 0) {
        i.next = world.time + i.rng.range(120, 220);
        next(world, i);
        return;
    }
    if (const Actor* a = actor(i, kOfficer)) {
        i.at = a->at;
        // They stop for a chat now and then, both at the same time.
        if (a->pause <= 0 && i.rng.chance(0.004)) {
            const double pause = i.rng.range(4, 10);
            for (Actor& each : i.actors) {
                each.pause = pause;
            }
        }
    }
    if (world.time > i.next || i.actors.empty()) {
        end(world, i, true);
    }
}

void Services::run_mounted(const ServiceWorld& world, Incident& i) {
    switch (i.stage) {
        case 0:
        case 1:
            if (call(world, i, own_.kinds.guard, {i.lane, i.stop, 0}, 12) != 0) {
                next(world, i);
            } else if (in_stage(world, i) > 25) {
                end(world, i, i.stage > 0);
            }
            break;
        case 2:
            if (i.cars.empty()) {
                end(world, i, true);
                return;
            }
            for (const Car& car : i.cars) {
                const Vehicle* v = world.traffic.find(car.id);
                if (v != nullptr && v->halt && (v->standing || (v->lanes.back() == v->halt->lane && v->halt->at - v->front < 6))) {
                    world.traffic.let_go(car.id);  // they only came to be seen
                }
            }
            if (const Vehicle* v = world.traffic.find(i.cars.front().id)) {
                i.at = world.traffic.bodies(*v).vehicle.middle;
            }
            if (in_stage(world, i) > 150) {
                end(world, i, true);
            }
            break;
        default: end(world, i, true);
    }
}

// Guards look into the carts that pass.
void Services::run_cart_check(const ServiceWorld& world, Incident& i) {
    switch (i.stage) {
        case 0: {
            if (!surveyed(world, i)) {
                return;
            }
            for (const auto& [role, right] : {std::pair{kOfficer, 2.0}, std::pair{kPartner, -4.6}}) {
                const Spot wish = place_by(world, i, 0.5, right);
                const auto spot = free_spot(i, wish, 2);
                if (spot && world.may_appear(*spot)) {
                    Actor& guard = bring(world, i, role, uniforms::guard(i.rng), *spot, yaw_to(*spot, place_by(world, i, 0.5, right > 0 ? 0 : -2)));
                    guard.faces = guard.yaw;
                    guard.on_road = false;
                }
            }
            if (i.actors.empty()) {
                end(world, i, false);
                return;
            }
            if (const auto gate = world.traffic.set_gate(i.lane, i.stop, 5)) {
                i.gates.push_back(*gate);
            }
            i.next = world.time + i.rng.range(80, 130);
            next(world, i);
            break;
        }
        default:
            for (Actor& a : i.actors) {
                a.busy = !world.traffic.gates().empty() && std::ranges::any_of(world.traffic.gates(), [&](const Gate& g) { return std::ranges::contains(i.gates, g.id) && g.waits != 0; });
            }
            if (world.time > i.next) {
                end(world, i, true);
            }
    }
}

// At the roadside, with a spyglass.
void Services::run_speed_check(const ServiceWorld& world, Incident& i) {
    switch (i.stage) {
        case 0:
            if (!surveyed(world, i)) {
                return;
            }
            if (call(world, i, own_.kinds.police, {i.lane, i.stop, shoulder(world, i, own_.kinds.police)}, 40) == 0) {
                in_stage(world, i) > 25 ? end(world, i, false) : void();
                return;
            }
            next(world, i);
            break;
        case 1:
            if (!has_come(world, i, i.cars.empty() ? 0 : i.cars[0].id, 80)) {
                return;
            }
            keep_clear_of_cars(world, i);
            {
                Being who = uniforms::police(i.rng);
                who.options += ";hand=spyglass";
                Actor& officer = let_out(world, i, kOfficer, std::move(who), i.cars[0].id, kAtWindow);
                go(i, officer, place_by(world, i, -6.5, kerb(world, i) - 0.7), heading(world, i) + 180);
            }
            i.next = world.time + i.rng.range(60, 100);
            next(world, i);
            break;
        case 2:
            if (world.time > i.next) {
                board_all(world, i, i.cars.empty() ? 0 : i.cars[0].id, kAtWindow);
                next(world, i);
            }
            break;
        default:
            if (still_out(i) == 0 || in_stage(world, i) > 25) {
                end(world, i, true);
            }
    }
}

}  // namespace services
