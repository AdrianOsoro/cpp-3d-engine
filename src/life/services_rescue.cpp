// The plays of the fire brigade and the ambulance.
#include <algorithm>
#include <cmath>
#include <numbers>

#include "life/places.hpp"
#include "life/services.hpp"
#include "life/uniforms.hpp"

namespace services {

namespace {

enum Role : int { kNozzle = 1, kHelper, kPump, kChief, kDriver, kOtherDriver, kMedic, kSecondMedic };
constexpr double kAtCab = 1.7;
constexpr double kNozzleHeight = 1.15;

double distance(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

}  // namespace

// Smoke, never flames: from a building's roof or window, or from a bin on the pavement.
void Services::run_fire(const ServiceWorld& world, Incident& i) {
    ServiceProps& props = own_.props;
    const double ahead = -4;
    const auto engine = [&] { return i.cars.empty() ? ThingId{0} : i.cars[0].id; };
    const bool bin = i.what == Happening::bin_fire;
    switch (i.stage) {
        case 0:
            if (!surveyed(world, i)) {
                return;
            }
            i.front_wall = open_to(world, i, ahead, kerb(world, i) + 2, kerb(world, i) + 17);
            i.height = -1e6;
            if (!bin) {
                const Spot inside = place_by(world, i, ahead, i.front_wall + 3);
                world.ask({static_cast<int>(std::floor(inside.x)), static_cast<int>(std::floor(inside.y)), static_cast<int>(std::floor(inside.z)), 0}, i.survey * 4096 + 4095);
            }
            next(world, i);
            break;
        case 1: {
            if (!bin && i.height < -1e5) {
                in_stage(world, i) > 5 ? end(world, i, false) : void();
                return;
            }
            const double ground = place_by(world, i, ahead, i.front_wall - 1).y, storeys = i.height - ground;
            if (bin) {
                const auto spot = free_spot(i, place_by(world, i, ahead, kerb(world, i) + 2.6), 3);
                if (!spot) {
                    end(world, i, false);
                    return;
                }
                put(world, i, props.burning_bin, *spot, heading(world, i));
                i.smoke = Smoke{{spot->x, spot->y + 1.1, spot->z}, 0.7, 0, true};
            } else if (storeys < 3) {
                end(world, i, false);  // no building here
                return;
            } else if (storeys <= 13) {
                const Spot roof = place_by(world, i, ahead, i.front_wall + 3);
                i.smoke = Smoke{{roof.x, i.height + 0.5, roof.z}, 1.0, 0, false};
            } else {
                const Spot wall = place_by(world, i, ahead, i.front_wall - 0.45);
                i.smoke = Smoke{{wall.x, ground + 7.5, wall.z}, 1.0, 0, true};
            }
            i.spots = {i.smoke->at};
            i.at = place_by(world, i, ahead, bin ? kerb(world, i) + 2.6 : i.front_wall);
            i.attracts = true;
            i.next = world.time + i.rng.range(4, 9);
            next(world, i);
            break;
        }
        case 2:
            if (world.time < i.next) {
                return;
            }
            if (const ThingId id = call(world, i, own_.kinds.fire_engine, {i.lane, i.stop, shoulder(world, i, own_.kinds.fire_engine)}, 50, 1.3, Place::fire_station)) {
                light_up(world, i, id);
                world.traffic.hurry(id, true, 1.3);
                next(world, i);
            } else if (in_stage(world, i) > 30) {
                end(world, i, false);
            }
            break;
        case 3:
            if (!has_come(world, i, engine(), 90)) {
                return;
            }
            world.traffic.hurry(engine(), false, 1);
            if (!is_wide(world, i)) {
                close(world, i, 8, 0.8, pass_for(world, i, 2.45, shoulder(world, i, own_.kinds.fire_engine)));
            }
            keep_clear_of_cars(world, i);
            {
                const double back = bin ? kerb(world, i) + 2.2 : i.front_wall - 3.4;
                const double at = bin ? ahead + 3.2 : ahead;
                const Spot stand = place_by(world, i, at, std::max(kerb(world, i) + 1.2, back));
                go(i, let_out(world, i, kNozzle, uniforms::firefighter(i.rng), engine(), kAtCab), stand, yaw_to(stand, i.smoke->at));
                const Spot pump = door(world, engine(), true, 4.6);
                go(i, let_out(world, i, kPump, uniforms::firefighter(i.rng), engine(), 2.6), pump, heading(world, i) - 90 * kKerbSide);
                if (!bin) {
                    const Spot behind = place_by(world, i, ahead + 1.2, std::max(kerb(world, i) + 0.8, i.front_wall - 4.6));
                    go(i, let_out(world, i, kHelper, uniforms::firefighter(i.rng), engine(), 2.2), behind, yaw_to(behind, i.smoke->at));
                    const Spot chief = place_by(world, i, 0.5, kerb(world, i) + 1.6);
                    go(i, let_out(world, i, kChief, uniforms::firefighter(i.rng), engine(), 1.2), chief, yaw_to(chief, i.smoke->at));
                }
            }
            next(world, i);
            break;
        case 4: {
            Actor* nozzle = actor(i, kNozzle);
            if (nozzle == nullptr) {
                end(world, i, false);
                return;
            }
            if (walks(*nozzle) && in_stage(world, i) < 20) {
                return;
            }
            nozzle->faces = nozzle->yaw = yaw_to(nozzle->at, i.smoke->at);
            // The hose lies in a line from the pump to the nozzle, a piece at a time.
            const Spot pump = door(world, engine(), true, 4.2);
            const double length = distance(pump, nozzle->at) - 0.4;
            constexpr int kMostPieces = 14;
            for (int n = 0; n < std::min(kMostPieces, static_cast<int>(length)); ++n) {
                const double t = n / std::max(1.0, length);
                const Spot wish{lerp(pump.x, nozzle->at.x, t), nozzle->at.y, lerp(pump.z, nozzle->at.z, t)};
                i.pieces.push_back(put(world, i, props.hose, wish, yaw_to(pump, nozzle->at)));
            }
            i.next = world.time + 2.5;
            next(world, i);
            break;
        }
        case 5: {
            Actor* nozzle = actor(i, kNozzle);
            if (nozzle == nullptr) {
                end(world, i, false);
                return;
            }
            if (world.time < i.next) {
                return;
            }
            if (i.count != -1) {
                i.count = -1;
                const int jet = put(world, i, props.jet, {nozzle->at.x, nozzle->at.y + kNozzleHeight, nozzle->at.z}, yaw_to(nozzle->at, i.smoke->at));
                i.pieces.push_back(jet);
                if (i.smoke->at.y - nozzle->at.y > 5) {
                    i.things.back().pitch = -30;
                }
                i.angle = 0;
                if (!bin && is_wide(world, i)) {
                    i.junction = -2;  // the ladder goes up as well
                    fix_to(world, i, props.long_ladder, engine(), {0, 2.62, -2.7});
                    fix_to(world, i, props.ladder, engine(), {0, 2.7, -2.7});
                }
            }
            // First up a little, then round to the building, then all the way.
            for (Thing& t : i.things) {
                if (t.model == props.long_ladder || t.model == props.ladder) {
                    const double at = in_stage(world, i) - 2.5, turned = clamp01((at - 2) / 4), raised = clamp01((at - 6) / 4), out = clamp01((at - 10) / 4);
                    t.turn = 90 * kKerbSide * turned;
                    t.pitch = -10 * clamp01(at / 2) - 48 * raised;
                    if (t.model == props.ladder) {
                        const double angle = -t.pitch * std::numbers::pi / 180;
                        t.offset = {-std::cos(angle) * out * 5.2 * kKerbSide, 2.7 + std::sin(angle) * out * 5.2, -2.7};
                    }
                }
            }
            for (const int role : {kHelper, kPump, kChief}) {
                if (Actor* a = actor(i, role); a != nullptr && !walks(*a)) {
                    a->busy = true;
                }
            }
            const double lasts = bin ? 13 : 26;
            if (i.smoke) {
                i.smoke->strength = (bin ? 0.7 : 1.0) * clamp01(1.15 - in_stage(world, i) / lasts);
            }
            if (in_stage(world, i) > lasts + 6) {
                i.smoke.reset();
                next(world, i);
                i.next = world.time;
            }
            break;
        }
        case 6: {
            i.attracts = false;
            // Roll up the hose, and the ladder comes down the way it went up.
            if (!i.pieces.empty() && world.time >= i.next) {
                i.next = world.time + 0.35;
                take_away(i, i.pieces.back());
                i.pieces.pop_back();
            }
            const double at = in_stage(world, i);
            for (Thing& t : i.things) {
                if (t.model == props.long_ladder || t.model == props.ladder) {
                    const double out = 1 - clamp01(at / 3), raised = 1 - clamp01((at - 3) / 3), turned = 1 - clamp01((at - 6) / 3);
                    t.turn = 90 * kKerbSide * turned;
                    t.pitch = -10 * turned - 48 * raised;
                    if (t.model == props.ladder) {
                        const double angle = -t.pitch * std::numbers::pi / 180;
                        t.offset = {-std::cos(angle) * out * 5.2 * kKerbSide, 2.7 + std::sin(angle) * out * 5.2, -2.7};
                    }
                }
            }
            if (i.pieces.empty() && (i.junction != -2 || at > 9.5)) {
                for (Thing& t : i.things) {
                    t.gone = t.gone || t.model == props.long_ladder || t.model == props.ladder;
                }
                board_all(world, i, engine(), kAtCab);
                next(world, i);
            }
            break;
        }
        case 7:
            if (still_out(i) > 0 && in_stage(world, i) < 25) {
                return;
            }
            reopen(world, i);
            send_home(world, engine(), Place::fire_station, i.at);
            next(world, i);
            break;
        default:
            if (in_stage(world, i) > 2) {
                end(world, i, true);
            }
    }
}

// Two people with a stretcher go to a door and come back with someone on it.
void Services::run_ambulance(const ServiceWorld& world, Incident& i) {
    const auto car = [&] { return i.cars.empty() ? ThingId{0} : i.cars[0].id; };
    const double length = world.fleet.kinds[static_cast<std::size_t>(own_.kinds.ambulance)].length;
    switch (i.stage) {
        case 0: {
            if (!surveyed(world, i)) {
                return;
            }
            // The deepest way in along this front is as good as a door.
            double deepest = -1;
            for (double ahead = -8; ahead <= 4; ahead += 1) {
                const double open = open_to(world, i, ahead, kerb(world, i) + 2, kerb(world, i) + 15);
                if (open > deepest + 0.4) {
                    deepest = open;
                    i.spots = {place_by(world, i, ahead, open - 0.7)};
                }
            }
            if (call(world, i, own_.kinds.ambulance, {i.lane, i.stop, shoulder(world, i, own_.kinds.ambulance)}, 50, 1.3, Place::hospital) == 0) {
                in_stage(world, i) > 25 ? end(world, i, false) : void();
                return;
            }
            light_up(world, i, car());
            world.traffic.hurry(car(), true, 1.3);
            next(world, i);
            break;
        }
        case 1:
            if (!has_come(world, i, car(), 90)) {
                return;
            }
            world.traffic.hurry(car(), false, 1);
            if (!is_wide(world, i)) {
                close(world, i, length + 3.6, 0.8, pass_for(world, i, 2.15, shoulder(world, i, own_.kinds.ambulance)));
            }
            keep_clear_of_cars(world, i);
            i.attracts = true;
            {
                go(i, let_out(world, i, kMedic, uniforms::paramedic(i.rng), car(), kAtCab), i.spots.front());
                const ThingId first = i.actors.back().id;
                Actor& second = let_out(world, i, kSecondMedic, uniforms::paramedic(i.rng), car(), length - 0.5);
                second.follows = first;
                second.distance = 2.4;
                give(world, i, own_.props.stretcher, first, {}, 0, second.id);
            }
            next(world, i);
            break;
        case 2: {
            const Actor* medic = actor(i, kMedic);
            if (medic == nullptr) {
                end(world, i, false);
                return;
            }
            if (walks(*medic)) {
                return;
            }
            i.next = world.time + i.rng.range(9, 15);
            next(world, i);
            break;
        }
        case 3: {
            for (const int role : {kMedic, kSecondMedic}) {
                if (Actor* a = actor(i, role)) {
                    a->busy = a->follows == 0;
                }
            }
            if (world.time < i.next) {
                return;
            }
            Actor *first = actor(i, kMedic), *second = actor(i, kSecondMedic);
            if (first == nullptr || second == nullptr) {
                end(world, i, false);
                return;
            }
            for (Thing& t : i.things) {
                t.gone = t.gone || t.model == own_.props.stretcher;
            }
            // The one who came last goes first now.
            second->follows = 0;
            go(i, *second, door(world, car(), true, length + 0.6));
            second->boards = car();
            first->busy = false;
            first->follows = second->id;
            first->distance = 2.4;
            first->boards = car();
            second->trail.clear();
            give(world, i, own_.props.patient, second->id, {}, 0, first->id);
            if (!walks(*second)) {
                second->gone = first->gone = true;
            }
            next(world, i);
            break;
        }
        case 4:
            if (still_out(i) > 0 && in_stage(world, i) < 35) {
                return;
            }
            reopen(world, i);
            i.attracts = false;
            world.traffic.let_go(car());
            send_home(world, car(), Place::hospital, i.at);
            world.traffic.hurry(car(), true, 1.2);
            next(world, i);
            break;
        default:
            // On to the hospital, with lights for as long as anyone looks.
            if (in_stage(world, i) > 22) {
                end(world, i, true);
            }
    }
}

// Two cars have touched. Nobody is hurt; there is a lot to talk about.
void Services::run_accident(const ServiceWorld& world, Incident& i) {
    static constexpr std::array<std::string_view, 3> kCars{"saloon", "hatchback", "suv"};
    const auto length = [&](std::size_t n) { return world.fleet.kinds[static_cast<std::size_t>(i.cars[n].kind)].length; };
    constexpr double kTouches = 0.32;
    switch (i.stage) {
        case 0:
            if (!surveyed(world, i)) {
                return;
            }
            if (call(world, i, std::max(0, kind_named(world.fleet, i.rng.of(kCars))), {i.lane, i.stop, 0}, 30) == 0) {
                in_stage(world, i) > 25 ? end(world, i, false) : void();
                return;
            }
            next(world, i);
            break;
        case 1:
            if (!has_come(world, i, i.cars.empty() ? 0 : i.cars[0].id, 80)) {
                return;
            }
            if (i.closures.empty() && !close(world, i, 11, 0.9, is_wide(world, i) ? -4 : -2.9)) {
                end(world, i, false);
                return;
            }
            next(world, i);
            break;
        case 2:
            if (i.cars.empty() || in_stage(world, i) > 60) {
                end(world, i, false);
                return;
            }
            if (i.cars.size() < 2) {
                const Halt halt{i.lane, i.stop - length(0) - kTouches, 0, kTouches - 0.05};
                if (const ThingId second = call(world, i, std::max(0, kind_named(world.fleet, i.rng.of(kCars))), halt, 25, 1.1)) {
                    // It belongs to what the lane is closed for.
                    world.traffic.join_closure(i.closures.front(), second);
                }
                return;
            }
            if (!stands(world, i.cars[1].id)) {
                return;
            }
            keep_clear_of_cars(world, i);
            i.attracts = true;
            {
                put(world, i, own_.props.triangle, place_by(world, i, -length(0) - length(1) - 2.2, 0.6), heading(world, i) + 180, 0, true);
                const Spot one = place_by(world, i, -length(0) + 0.8, kerb(world, i) + 1.7), two = place_by(world, i, -length(0) - 0.7, kerb(world, i) + 1.7);
                go(i, let_out(world, i, kDriver, uniforms::citizen(i.rng), i.cars[0].id, kAtCab), one, yaw_to(one, two));
                go(i, let_out(world, i, kOtherDriver, uniforms::citizen(i.rng), i.cars[1].id, kAtCab), two, yaw_to(two, one));
            }
            i.next = world.time + i.rng.range(25, 40);
            i.count = 0;
            next(world, i);
            break;
        case 3: {
            // On a wide road there is room for help beside them.
            if (is_wide(world, i) && i.cars.size() == 2 && i.count == 0 && in_stage(world, i) > 3) {
                const bool medics = i.rng.chance(0.6);
                const int kind = medics ? own_.kinds.ambulance : own_.kinds.police;
                if (const ThingId help = call(world, i, kind, {i.lane, i.stop + 8.5, shoulder(world, i, kind)}, 50, 1.3)) {
                    light_up(world, i, help);
                    world.traffic.hurry(help, true, 1.3);
                    i.count = medics ? 1 : 2;
                    i.next = world.time + 75;
                }
            }
            if (i.cars.size() > 2 && i.count < 3 && stands(world, i.cars[2].id)) {
                world.traffic.hurry(i.cars[2].id, false, 1);
                Actor& help = let_out(world, i, kMedic, i.count == 1 ? uniforms::paramedic(i.rng) : uniforms::police(i.rng), i.cars[2].id, kAtCab);
                const Spot spot = place_by(world, i, -length(0) + 0.1, kerb(world, i) + 2.9);
                go(i, help, spot, heading(world, i) - 90 * kKerbSide);
                i.count = 3;
                i.next = world.time + i.rng.range(24, 34);
            }
            for (const int role : {kDriver, kOtherDriver, kMedic}) {
                if (Actor* a = actor(i, role); a != nullptr && !walks(*a)) {
                    a->busy = true;
                }
            }
            if (world.time < i.next) {
                return;
            }
            for (const auto& [role, n] : {std::pair{kDriver, std::size_t{0}}, std::pair{kOtherDriver, std::size_t{1}}, std::pair{kMedic, std::size_t{2}}}) {
                if (Actor* a = actor(i, role)) {
                    n < i.cars.size() ? board(world, i, *a, i.cars[n].id, kAtCab) : leave(world, *a);
                }
            }
            next(world, i);
            break;
        }
        case 4:
            if (still_out(i) > 0 && in_stage(world, i) < 25) {
                return;
            }
            i.attracts = false;
            for (Thing& t : i.things) {
                t.gone = t.gone || !t.lamp;
            }
            reopen(world, i);
            next(world, i);
            break;
        default:
            // The front one first.
            if (in_stage(world, i) > 2 && i.cars.size() > 1) {
                dismiss(world, i, i.cars.front().id);
            }
            if (in_stage(world, i) > 5) {
                end(world, i, true);
            }
    }
}

// Blue lights pass through, on the way to somewhere else.
void Services::run_drive_past(const ServiceWorld& world, Incident& i) {
    const auto car = [&] { return i.cars.empty() ? ThingId{0} : i.cars[0].id; };
    switch (i.stage) {
        case 0: {
            const int kind = i.rng.of(std::array{own_.kinds.police, own_.kinds.ambulance, own_.kinds.fire_engine});
            if (call(world, i, kind, {i.lane, i.stop, 0}, 60, 1.35) == 0) {
                in_stage(world, i) > 25 ? end(world, i, false) : void();
                return;
            }
            light_up(world, i, car());
            world.traffic.hurry(car(), true, 1.35);
            next(world, i);
            break;
        }
        case 1: {
            const Vehicle* v = world.traffic.find(car());
            if (v == nullptr || in_stage(world, i) > 80) {
                end(world, i, false);
                return;
            }
            i.at = world.traffic.bodies(*v).vehicle.middle;
            if (v->standing || (v->halt && v->lanes.back() == v->halt->lane && v->halt->at - v->front < 24)) {
                world.traffic.let_go(car());
                next(world, i);
            }
            break;
        }
        default:
            if (const Vehicle* v = world.traffic.find(car())) {
                i.at = world.traffic.bodies(*v).vehicle.middle;
            }
            if (i.cars.empty() || in_stage(world, i) > 18) {
                end(world, i, true);
            }
    }
}

}  // namespace services
