// The plays of those who keep the place going: road works, towing, rubbish, post, sweeping, windows, parks, the school
// crossing; and where each play can be performed.
#include <algorithm>
#include <cmath>
#include <numbers>

#include "life/places.hpp"
#include "life/services.hpp"
#include "life/uniforms.hpp"

namespace services {

namespace {

enum Role : int { kFirst = 1, kSecond, kThird, kDriver, kTower, kInspector, kPassenger, kWarden, kChild = 20 };
constexpr double kAtCab = 1.7;

double distance(const Spot& a, const Spot& b) { return std::hypot(a.x - b.x, a.z - b.z); }

// Lengths of what is closed for road works, before and after the truck's front.
constexpr double kTruckLength = 6.6;
double works_ahead(bool wide) { return wide ? 10.5 : 5.5; }
double works_pass(bool wide) { return wide ? -4 : -2.9; }

}  // namespace

// ---- Where ----

bool Services::find_place(const ServiceWorld& world, Incident& i, const Viewer& viewer) {
    constexpr std::uint16_t wide = only(Way::boulevard) | only(Way::freeway), town = only(Way::street) | only(Way::boulevard);
    constexpr std::uint16_t any = wide | town | only(Way::paved);
    const auto lane = [&]() -> const Lane& { return world.network.lanes()[static_cast<std::size_t>(i.lane)]; };
    const auto look_at = [&](double ahead, double right, int size) { survey(i, place_by(world, i, ahead, right), size); };
    // Tries several places, as not each one suits.
    const auto find = [&](std::uint16_t ways, double before, double after, double nearest, double farthest, auto suits_it) {
        for (int tries = 0; tries < 8; ++tries) {
            if (find_halt(world, i, viewer, ways, before, after, nearest, farthest) && suits_it()) {
                return true;
            }
        }
        return false;
    };
    // Whoever stops on a narrow road closes that lane, so there has to be room for it.
    const auto can_stop = [&](double behind, double width) {
        return is_wide(world, i) || world.traffic.can_close(i.lane, i.stop - behind, i.stop + 0.8, pass_for(world, i, width, world.traffic.room_beside(i.lane, width)));
    };
    const auto always = [] { return true; };
    switch (i.what) {
        case Happening::traffic_stop:
            if (!find(any, 28, 14, 14, 52, [&] { return can_stop(15, 2.1); })) {
                return false;
            }
            i.aside = shoulder(world, i, own_.kinds.police);
            look_at(-6, 3, 30);
            return true;
        case Happening::checkpoint:
            if (!find(wide, 30, 12, 14, 55, always)) {
                return false;
            }
            look_at(-8, 3, 32);
            return true;
        case Happening::chase:
            if (!find(wide | only(Way::paved), 28, 12, 14, 55, [&] { return is_wide(world, i); })) {
                return false;
            }
            look_at(-6, 3, 30);
            return true;
        case Happening::speed_check:
            if (!find(wide, 20, 12, 14, 60, always)) {
                return false;
            }
            look_at(-5, 3, 26);
            return true;
        case Happening::fire:
        case Happening::bin_fire:
            if (!find(town, 24, 14, 14, 55, [&] { return can_stop(8, 2.45); })) {
                return false;
            }
            look_at(-4, 9, 38);
            return true;
        case Happening::ambulance_call:
            if (!find(town, 24, 14, 12, 50, [&] { return can_stop(8.8, 2.15); })) {
                return false;
            }
            look_at(-4, 8, 36);
            return true;
        case Happening::accident:
            if (!find(any, 28, 18, 14, 55, [&] { return world.traffic.can_close(i.lane, i.stop - 11, i.stop + 0.9, is_wide(world, i) ? -4 : -2.9); })) {
                return false;
            }
            look_at(-4, 3, 34);
            return true;
        case Happening::road_works:
            if (!find(any, 26, 20, 14, 60, [&] {
                    const bool is = is_wide(world, i);
                    return world.traffic.can_close(i.lane, i.stop - kTruckLength, i.stop + works_ahead(is), works_pass(is));
                })) {
                return false;
            }
            look_at(0, 2, 36);
            return true;
        case Happening::breakdown:
            if (!find(any, 20, 24, 14, 55, [&] {
                    return is_wide(world, i) || world.traffic.can_close(i.lane, i.stop - 6, i.stop + 9.2, pass_for(world, i, 2.35, world.traffic.room_beside(i.lane, 2.35)));
                })) {
                return false;
            }
            look_at(2, 3, 30);
            return true;
        case Happening::broken_light: {
            std::vector<int> choices;
            for (const int id : world.network.junctions_in(region_of(viewer.at.x, viewer.at.z))) {
                const Junction& j = world.network.junctions()[static_cast<std::size_t>(id)];
                const double away = distance(j.at, viewer.at);
                const bool taken = std::ranges::any_of(incidents_, [&](const Incident& other) { return distance(other.at, j.at) < 46; });
                // Nearby the lights must not change while someone looks: they fail, and that may well be seen.
                if (j.signals && (j.boulevard_ns || j.boulevard_ew) && away > 14 && away < 62 && !taken && world.is_built(j.at.x, j.at.z)) {
                    choices.push_back(id);
                }
            }
            if (choices.empty()) {
                return false;
            }
            i.junction = i.rng.of(choices);
            const Junction& j = world.network.junctions()[static_cast<std::size_t>(i.junction)];
            // Where nobody drives, as near to the middle as can be.
            double best = 1e9;
            const double half_x = streets::half_road(j.boulevard_ns), half_z = streets::half_road(j.boulevard_ew);
            for (double x = -half_x; x <= half_x; x += 0.5) {
                for (double z = -half_z; z <= half_z; z += 0.5) {
                    double clear = 1e9;
                    for (const int id : j.turns) {
                        for (const Spot& p : world.network.lanes()[static_cast<std::size_t>(id)].path.points) {
                            clear = std::min(clear, std::hypot(p.x - j.at.x - x, p.z - j.at.z - z));
                        }
                    }
                    const double from_middle = std::hypot(x, z);
                    if (clear > 1.75 && from_middle < best) {
                        best = from_middle;
                        i.spots = {{j.at.x + x, j.at.y, j.at.z + z}};
                    }
                }
            }
            // The car stands beside a wide lane that leads to the crossing or away from it.
            std::vector<std::pair<int, double>> halts;
            for (const int id : j.turns) {
                const Lane& turn = world.network.lanes()[static_cast<std::size_t>(id)];
                const Lane& after = world.network.lanes()[static_cast<std::size_t>(turn.to)];
                if (after.way == Way::boulevard && after.number == 1 && after.end - after.begin > 30) {
                    halts.emplace_back(turn.to, after.begin + 13);
                }
            }
            if (halts.empty() || best > 1e8) {
                return false;
            }
            std::tie(i.lane, i.stop) = halts[static_cast<std::size_t>(i.rng.bits() % halts.size())];
            i.at = j.at;
            i.aside = shoulder(world, i, own_.kinds.police);
            const Spot car = place_by(world, i, -2, 3);
            survey(i, {(j.at.x + car.x) / 2, j.at.y, (j.at.z + car.z) / 2}, 44);
            return true;
        }
        case Happening::foot_patrol: {
            Beat beat;
            if (!find_beat(world, viewer, beat, i.rng)) {
                return false;
            }
            const Path& path = world.walkways.all()[static_cast<std::size_t>(beat.way)].path;
            for (const int role : {kFirst, kSecond}) {
                beat.aside = role == kFirst ? -0.45 : 0.45;
                const Pose pose = path.at(beat.along);
                Actor& a = bring(world, i, role, uniforms::police(i.rng), pose.at, yaw_of(pose.along_x * beat.direction, pose.along_z * beat.direction));
                a.beat = beat;
                a.pace = 1.25;
            }
            i.at = path.at(beat.along).at;
            return true;
        }
        case Happening::broom: {
            Beat beat;
            if (!find_beat(world, viewer, beat, i.rng)) {
                return false;
            }
            const Pose pose = world.walkways.all()[static_cast<std::size_t>(beat.way)].path.at(beat.along);
            beat.aside = 0.3;
            Being who = uniforms::collector(i.rng);
            who.options += ";hand=wooden_shovel";
            Actor& a = bring(world, i, kFirst, std::move(who), pose.at, yaw_of(pose.along_x * beat.direction, pose.along_z * beat.direction));
            a.beat = beat;
            a.pace = 0.9;
            const ThingId id = a.id;
            give(world, i, own_.props.broom_cart, id, {0, 0, 0.95});
            i.at = pose.at;
            return true;
        }
        case Happening::mounted_patrol:
        case Happening::cart_check:
            if (!find(only(Way::old_town), 12, 10, 10, 55, always)) {
                return false;
            }
            if (i.what == Happening::cart_check) {
                look_at(0, 0, 24);
            }
            return true;
        case Happening::drive_past: return find(any, 20, 10, 10, 50, always);
        case Happening::snow_plough: return find(any, 20, 10, 10, 50, always);
        case Happening::road_sweeper: return find(only(Way::boulevard), 20, 10, 10, 50, always);
        case Happening::rubbish_round:
        case Happening::post_round:
            if (!find(only(Way::street), 14, 10, 14, 58, always)) {
                return false;
            }
            i.stop = lane().begin + 14;
            i.at = lane().path.at(i.stop).at;
            i.route = {i.lane};
            look_at(-4, 7, 24);
            return true;
        case Happening::bus_inspection:
            if (!find(only(Way::boulevard), 22, 12, 14, 52, always)) {
                return false;
            }
            look_at(-6, 5, 30);
            return true;
        case Happening::window_cleaning:
            if (!find(town, 10, 10, 16, 85, always)) {
                return false;
            }
            look_at(0, 8, 32);
            return true;
        case Happening::gardening:
            if (!find(town, 20, 10, 12, 60, [&] {
                    const Spot inside = place_by(world, i, -2, 24);
                    const auto park = addresses_.nearest(world.network, Place::park, inside);
                    return park && std::max(std::abs(park->at.x - inside.x), std::abs(park->at.z - inside.z)) < park->reach;
                })) {
                return false;
            }
            look_at(-2, 24, 40);
            return true;
        case Happening::school_crossing: {
            const auto school = addresses_.nearest(world.network, Place::school, viewer.at);
            double best = 1e9;
            const RegionKey region = region_of(viewer.at.x, viewer.at.z);
            const auto& ways = world.walkways.all();
            for (std::size_t n = 0; n < ways.size(); ++n) {
                const Walkway& way = ways[n];
                constexpr double kNarrow = 15;
                if (way.junction < 0 || way.path.length() > kNarrow || way.from_start.empty() || way.from_end.empty()) {
                    continue;
                }
                const Spot middle = way.path.at(way.path.length() / 2).at;
                const double away = distance(middle, viewer.at);
                if (away < 14 || away > 58 || region_of(middle.x, middle.z) != region || !world.is_built(middle.x, middle.z) || !world.may_appear(way.path.points.front())) {
                    continue;
                }
                const double to_school = school ? distance(school->at, middle) : i.rng.range(0, 50);
                if (to_school < best) {
                    best = to_school;
                    i.junction = static_cast<int>(n);  // the crossing itself
                    i.at = middle;
                }
            }
            return best < 1e8;
        }
    }
    return false;
}

void Services::run(const ServiceWorld& world, Incident& i) {
    switch (i.what) {
        case Happening::traffic_stop: return run_traffic_stop(world, i);
        case Happening::checkpoint: return run_checkpoint(world, i);
        case Happening::broken_light: return run_broken_light(world, i);
        case Happening::chase: return run_chase(world, i);
        case Happening::fire:
        case Happening::bin_fire: return run_fire(world, i);
        case Happening::ambulance_call: return run_ambulance(world, i);
        case Happening::accident: return run_accident(world, i);
        case Happening::road_works: return run_road_works(world, i);
        case Happening::breakdown: return run_breakdown(world, i);
        case Happening::foot_patrol: return run_patrol(world, i);
        case Happening::mounted_patrol: return run_mounted(world, i);
        case Happening::cart_check: return run_cart_check(world, i);
        case Happening::speed_check: return run_speed_check(world, i);
        case Happening::drive_past: return run_drive_past(world, i);
        case Happening::rubbish_round:
        case Happening::post_round: return run_round(world, i);
        case Happening::road_sweeper:
        case Happening::snow_plough: return run_machine(world, i);
        case Happening::broom: return run_broom(world, i);
        case Happening::bus_inspection: return run_bus(world, i);
        case Happening::window_cleaning: return run_windows(world, i);
        case Happening::gardening: return run_garden(world, i);
        case Happening::school_crossing: return run_school(world, i);
    }
}

// ---- What ----

// The truck stands first, so that it shelters those who work before it.
void Services::run_road_works(const ServiceWorld& world, Incident& i) {
    const bool wide = is_wide(world, i);
    const double ahead = works_ahead(wide);
    const auto truck = [&] { return i.cars.empty() ? ThingId{0} : i.cars[0].id; };
    // Where the cones go: aslant across the lane behind the truck, then along its left side.
    const auto cones = [&] {
        std::vector<std::pair<double, double>> out{{-kTruckLength - 4.3, 1.2}, {-kTruckLength - 2.9, 0.45}, {-kTruckLength - 1.5, -0.3}};
        for (double at = -kTruckLength; at < ahead; at += 2.3) {
            out.emplace_back(at, wide ? -1.6 : -1.15);
        }
        return out;
    };
    switch (i.stage) {
        case 0:
            if (!surveyed(world, i)) {
                return;
            }
            if (call(world, i, own_.kinds.works_truck, {i.lane, i.stop, 0}, 40) == 0) {
                in_stage(world, i) > 25 ? end(world, i, false) : void();
                return;
            }
            next(world, i);
            break;
        case 1:
            if (!has_come(world, i, truck(), 90)) {
                return;
            }
            light_up(world, i, truck(), true);
            if (!close(world, i, kTruckLength, ahead, works_pass(wide))) {
                end(world, i, false);
                return;
            }
            keep_clear_of_cars(world, i);
            next(world, i);
            break;
        case 2:
            // Nobody gets out before the lane is free.
            if (!is_closed(world, i)) {
                in_stage(world, i) > 60 ? end(world, i, false) : void();
                return;
            }
            for (const auto& [role, tool, at, right] : {std::tuple{kFirst, "", -1.0, 1.7}, std::tuple{kSecond, "iron_shovel", 3.4, 0.4}, std::tuple{kThird, "iron_pickaxe", 4.6, -0.3}}) {
                Actor& a = let_out(world, i, role, uniforms::worker(i.rng, tool), truck(), 1.2 + static_cast<int>(role) * 0.5);
                go(i, a, place_by(world, i, at, right), yaw_to(place_by(world, i, at, right), place_by(world, i, 2.6, 0.2)));
            }
            put(world, i, own_.props.works_sign, place_by(world, i, -kTruckLength - 7, kerb(world, i) + 0.4), heading(world, i) + 180);
            i.count = 0;
            i.next = world.time + 2;
            next(world, i);
            break;
        case 3: {
            const auto places = cones();
            if (world.time < i.next) {
                return;
            }
            i.next = world.time + 1.1;
            if (i.count < static_cast<int>(places.size())) {
                const auto [at, right] = places[static_cast<std::size_t>(i.count++)];
                i.pieces.push_back(put(world, i, own_.props.cone, place_by(world, i, at, right), 0, 0, true));
                return;
            }
            put(world, i, own_.props.barrier, place_by(world, i, ahead - 0.3, 0), heading(world, i), 0, true);
            put(world, i, own_.props.heap, place_by(world, i, 2.3, 0.2), i.rng.range(0, 90));
            if (wide) {
                i.other = static_cast<ThingId>(put(world, i, own_.props.roller, place_by(world, i, 7, 0), heading(world, i)));
            }
            i.next = world.time + i.rng.range(80, 150);
            i.angle = world.time;
            next(world, i);
            break;
        }
        case 4:
            for (const int role : {kSecond, kThird}) {
                if (Actor* a = actor(i, role); a != nullptr && !walks(*a)) {
                    a->busy = true;  // the first one looks on
                }
            }
            if (Thing* roller = thing(i, static_cast<int>(i.other)); roller != nullptr && wide) {
                roller->at = place_by(world, i, 7.2 + 1.3 * std::sin((world.time - i.angle) * 0.45), 0.1);
            }
            if (world.time < i.next) {
                return;
            }
            for (Thing& t : i.things) {
                t.gone = t.gone || t.model == own_.props.roller || t.model == own_.props.heap || t.model == own_.props.barrier || t.model == own_.props.works_sign;
            }
            board_all(world, i, truck(), 2.2);
            i.next = world.time;
            next(world, i);
            break;
        case 5:
            if (!i.pieces.empty()) {
                if (world.time >= i.next) {
                    i.next = world.time + 0.5;
                    take_away(i, i.pieces.back());
                    i.pieces.pop_back();
                }
                return;
            }
            if (still_out(i) > 0 && in_stage(world, i) < 25) {
                return;
            }
            reopen(world, i);
            next(world, i);
            break;
        default:
            if (in_stage(world, i) > 1.5) {
                end(world, i, true);
            }
    }
}

// A car that goes no farther, its driver, and a truck that takes it away on its back.
void Services::run_breakdown(const ServiceWorld& world, Incident& i) {
    static constexpr std::array<std::string_view, 3> kCars{"saloon", "hatchback", "suv"};
    const VehicleKind& tow = world.fleet.kinds[static_cast<std::size_t>(own_.kinds.tow_truck)];
    switch (i.stage) {
        case 0: {
            if (!surveyed(world, i)) {
                return;
            }
            const int kind = std::max(0, kind_named(world.fleet, i.rng.of(kCars)));
            // In line with the truck that will come.
            i.aside = shoulder(world, i, own_.kinds.tow_truck);
            if (call(world, i, kind, {i.lane, i.stop, i.aside}, 35, 0.7) == 0) {
                in_stage(world, i) > 25 ? end(world, i, false) : void();
                return;
            }
            i.other = i.cars[0].id;
            next(world, i);
            break;
        }
        case 1:
            if (!has_come(world, i, i.other, 90)) {
                return;
            }
            if (!is_wide(world, i)) {
                close(world, i, 6, 9.2, pass_for(world, i, 2.35, i.aside));
            }
            keep_clear_of_cars(world, i);
            {
                const Spot hood = place_by(world, i, -0.6, i.aside);
                i.smoke = Smoke{{hood.x, hood.y + 1.1, hood.z}, 0.5, 0, true};
                const Spot aside = place_by(world, i, 0.2, kerb(world, i) + 1.5);
                go(i, let_out(world, i, kDriver, uniforms::citizen(i.rng), i.other, kAtCab), aside, yaw_to(aside, hood));
                put(world, i, own_.props.triangle, place_by(world, i, -8.5, i.aside + 0.3), heading(world, i) + 180, 0, true);
            }
            next(world, i);
            break;
        case 2:
            if (world.traffic.find(i.other) == nullptr || in_stage(world, i) > 110) {
                end(world, i, false);
                return;
            }
            if (in_stage(world, i) > 14) {
                i.smoke.reset();
            }
            if (i.cars.size() < 2) {
                if (in_stage(world, i) > 7) {
                    if (const ThingId truck = call(world, i, own_.kinds.tow_truck, {i.lane, i.stop + tow.length + 1.4, i.aside}, 40)) {
                        light_up(world, i, truck, true);
                        if (!i.closures.empty()) {
                            world.traffic.join_closure(i.closures.front(), truck);
                        }
                    }
                }
                return;
            }
            if (!stands(world, i.cars[1].id)) {
                return;
            }
            keep_clear_of_cars(world, i);
            {
                const Spot talk = place_by(world, i, 1.2, kerb(world, i) + 1.6);
                go(i, let_out(world, i, kTower, uniforms::worker(i.rng, ""), i.cars[1].id, kAtCab), talk, yaw_to(talk, place_by(world, i, 0.2, kerb(world, i) + 1.5)));
            }
            i.next = world.time + 9;
            next(world, i);
            break;
        case 3: {
            if (world.time < i.next) {
                return;
            }
            const Vehicle* car = world.traffic.find(i.other);
            if (car == nullptr || i.cars.size() < 2) {
                end(world, i, false);
                return;
            }
            // From here on the car is a thing that is pulled along.
            const Body body = world.traffic.bodies(*car).vehicle;
            const Body bed = world.traffic.bodies(*world.traffic.find(i.cars[1].id)).vehicle;
            const std::uint16_t look = car->look;
            i.angle = -((bed.middle.x - body.middle.x) * bed.along_x + (bed.middle.z - body.middle.z) * bed.along_z);
            world.drop_vehicle(i.other);
            std::erase_if(i.cars, [&](const Car& c) { return c.id == i.other; });
            i.count = fix_to(world, i, look, i.cars[0].id, {0, 0, i.angle});
            i.other = 0;
            next(world, i);
            break;
        }
        case 4: {
            if (i.cars.empty()) {
                end(world, i, false);
                return;
            }
            // Up the ramp, slowly.
            constexpr double kTakes = 11, kOnBed = -0.95, kBedHeight = 0.98;
            const double t = clamp01(in_stage(world, i) / kTakes);
            if (Thing* load = thing(i, i.count)) {
                load->offset.z = lerp(i.angle, kOnBed, t);
                const double climbed = clamp01((load->offset.z + 6.4) / 3.6);
                load->offset.y = kBedHeight * climbed;
                load->pitch = climbed > 0 && climbed < 1 ? -13 : 0;
            }
            if (t < 1 || in_stage(world, i) < kTakes + 2) {
                return;
            }
            board_all(world, i, i.cars[0].id, kAtCab);
            for (Thing& each : i.things) {
                each.gone = each.gone || each.model == own_.props.triangle;
            }
            next(world, i);
            break;
        }
        case 5:
            if (still_out(i) > 0 && in_stage(world, i) < 25) {
                return;
            }
            reopen(world, i);
            if (!i.cars.empty()) {
                world.traffic.let_go(i.cars[0].id);
            }
            next(world, i);
            break;
        default:
            // The load has to be looked after until nobody sees it any more.
            if (const Vehicle* truck = i.cars.empty() ? nullptr : world.traffic.find(i.cars[0].id)) {
                const Spot at = world.traffic.bodies(*truck).vehicle.middle;
                i.success = true;
                if (world.may_appear(at) && in_stage(world, i) > 3) {
                    const ThingId id = i.cars[0].id;
                    i.cars.clear();
                    for (Thing& t : i.things) {
                        t.gone = true;
                    }
                    world.drop_vehicle(id);
                    end(world, i, true);
                }
            } else {
                end(world, i, true);
            }
    }
}

// From door to door: rubbish or post.
void Services::run_round(const ServiceWorld& world, Incident& i) {
    const bool rubbish = i.what == Happening::rubbish_round;
    const int kind = rubbish ? own_.kinds.rubbish_truck : own_.kinds.post_van;
    const double length = world.fleet.kinds[static_cast<std::size_t>(kind)].length;
    const auto truck = [&] { return i.cars.empty() ? ThingId{0} : i.cars[0].id; };
    constexpr double kNextDoor = 11.5;
    const int most = rubbish ? 6 : 5;
    switch (i.stage) {
        case 0: {
            if (!surveyed(world, i)) {
                return;
            }
            const Halt halt{i.lane, i.stop, shoulder(world, i, kind)};
            if (i.cars.empty()) {
                if (call(world, i, kind, halt, 25) == 0) {
                    in_stage(world, i) > 25 ? end(world, i, false) : void();
                    return;
                }
                i.count = 0;
                if (rubbish) {
                    light_up(world, i, truck(), true);
                }
            } else if (!world.traffic.send(truck(), halt)) {
                end(world, i, i.count >= 2);
                return;
            }
            if (rubbish) {
                // It has been put out in the morning. Only where nobody stands beside it.
                if (const auto spot = free_spot(i, place_by(world, i, -length + 0.6, kerb(world, i) + 2), 2.5); spot && nearest_of_viewers(world, *spot) > 12) {
                    i.pieces = {put(world, i, own_.props.sacks, *spot, i.rng.range(-180, 180))};
                    i.spots = {*spot};
                } else {
                    i.pieces.clear();
                    i.spots = {place_by(world, i, -length + 0.6, kerb(world, i) + 2)};
                }
            } else {
                double deepest = -1;
                for (double ahead = -7; ahead <= 3; ahead += 1) {
                    const double open = open_to(world, i, ahead, kerb(world, i) + 2, kerb(world, i) + 11);
                    if (open > deepest + 0.4) {
                        deepest = open;
                        i.spots = {place_by(world, i, ahead, open - 0.6)};
                    }
                }
            }
            next(world, i);
            break;
        }
        case 1:
            if (!has_come(world, i, truck(), 90)) {
                return;
            }
            keep_clear_of_cars(world, i);
            if (rubbish) {
                go(i, let_out(world, i, kFirst, uniforms::collector(i.rng), truck(), length - 0.4), i.spots.front());
                Actor& second = let_out(world, i, kSecond, uniforms::collector(i.rng), truck(), length - 1.6);
                go(i, second, place_by(world, i, -length - 0.9, 0.5), heading(world, i));
            } else {
                Actor& a = let_out(world, i, kFirst, uniforms::postman(i.rng), truck(), kAtCab);
                go(i, a, i.spots.front());
                a.pace = 1.9;
                const ThingId id = a.id;
                if (i.rng.chance(0.6)) {
                    i.pieces = {give(world, i, own_.props.parcel, id, {0, 0.85, 0.42})};
                }
            }
            next(world, i);
            break;
        case 2: {
            Actor* a = actor(i, kFirst);
            if (a == nullptr) {
                end(world, i, false);
                return;
            }
            if (walks(*a) && in_stage(world, i) < 18) {
                return;
            }
            const ThingId id = a->id;
            for (const int piece : i.pieces) {
                if (rubbish) {
                    if (thing(i, piece) != nullptr) {
                        take_away(i, piece);
                        give(world, i, own_.props.sacks, id, {0, 0.35, 0.5});
                    }
                }
            }
            i.next = world.time + (rubbish ? 1 : i.rng.range(3, 6));
            next(world, i);
            break;
        }
        case 3: {
            if (world.time < i.next) {
                return;
            }
            for (const int piece : i.pieces) {
                take_away(i, piece);  // handed over at the door
            }
            i.pieces.clear();
            if (Actor* a = actor(i, kFirst)) {
                board(world, i, *a, truck(), rubbish ? length + 0.2 : kAtCab);
                a->pace = 1.8;
            }
            next(world, i);
            break;
        }
        case 4:
            if (Actor* a = actor(i, kSecond); a != nullptr && a->boards == 0) {
                a->busy = true;
                if (const Actor* first = actor(i, kFirst); first == nullptr) {
                    board(world, i, *a, truck(), length - 0.4);
                }
            }
            if (!i.actors.empty() && in_stage(world, i) < 20) {
                return;
            }
            // The next door, or round the corner.
            ++i.count;
            if (i.count >= most) {
                next(world, i);
                return;
            }
            {
                const Lane& lane = world.network.lanes()[static_cast<std::size_t>(i.lane)];
                i.stop += kNextDoor;
                if (i.stop > lane.end - 8) {
                    std::vector<int> choices;
                    for (const int turn : lane.turns) {
                        const int to = world.network.lanes()[static_cast<std::size_t>(turn)].to;
                        const Lane& onto = world.network.lanes()[static_cast<std::size_t>(to)];
                        if (onto.way == Way::street && onto.end - onto.begin > 26 && !std::ranges::contains(i.route, to)) {
                            choices.push_back(to);
                        }
                    }
                    if (choices.empty()) {
                        next(world, i);
                        return;
                    }
                    i.lane = i.rng.of(choices);
                    i.route.push_back(i.lane);
                    i.stop = world.network.lanes()[static_cast<std::size_t>(i.lane)].begin + 14;
                }
                i.at = world.network.lanes()[static_cast<std::size_t>(i.lane)].path.at(i.stop).at;
                survey(i, place_by(world, i, -4, 7), 24);
                i.stage = 0;
                i.since = world.time;
            }
            break;
        default: end(world, i, true);
    }
}

// Something slow that cleans or clears the road.
void Services::run_machine(const ServiceWorld& world, Incident& i) {
    const bool sweeps = i.what == Happening::road_sweeper;
    const int kind = sweeps ? own_.kinds.sweeper : own_.kinds.plough;
    const double gutter = sweeps ? std::max(0.0, shoulder(world, i, kind) - 0.4) : 0;
    if (i.stage == 0) {
        const ThingId id = call(world, i, kind, {i.lane, i.stop, gutter}, 40, sweeps ? 0.4 : 0.7);
        if (id == 0) {
            in_stage(world, i) > 25 ? end(world, i, false) : void();
            return;
        }
        world.traffic.keep_beside(id, gutter);
        light_up(world, i, id, true);
        next(world, i);
        return;
    }
    const Vehicle* v = i.cars.empty() ? nullptr : world.traffic.find(i.cars[0].id);
    if (v == nullptr) {
        end(world, i, i.stage > 1);
        return;
    }
    i.at = world.traffic.bodies(*v).vehicle.middle;
    if (i.stage == 1 && v->halt && (v->standing || (v->lanes.back() == v->halt->lane && v->halt->at - v->front < 14))) {
        const ThingId id = i.cars[0].id;
        world.traffic.let_go(id);
        world.traffic.keep_beside(id, gutter);
        next(world, i);
    }
    if (in_stage(world, i) > (i.stage == 1 ? 120 : 70)) {
        end(world, i, i.stage > 1);
    }
}

void Services::run_broom(const ServiceWorld& world, Incident& i) {
    if (i.stage == 0) {
        i.next = world.time + i.rng.range(110, 200);
        next(world, i);
    }
    if (Actor* a = actor(i, kFirst)) {
        i.at = a->at;
        if (a->pause <= 0 && i.rng.chance(0.02)) {
            a->pause = i.rng.range(3, 7);
            a->faces = a->yaw + (i.rng.chance(0.5) ? 70 : -70);
        }
        // Sweeps where it stands, then takes hold of the cart again.
        a->busy = a->pause > 0;
        if (!a->busy) {
            a->faces.reset();
        }
    }
    if (world.time > i.next || i.actors.empty()) {
        end(world, i, true);
    }
}

// Someone with a book waits for a bus, gets on, and asks to see the tickets.
void Services::run_bus(const ServiceWorld& world, Incident& i) {
    const int kind = kind_named(world.fleet, "bus");
    if (kind < 0) {
        end(world, i, false);
        return;
    }
    const auto bus = [&] { return i.cars.empty() ? ThingId{0} : i.cars[0].id; };
    switch (i.stage) {
        case 0: {
            if (!surveyed(world, i)) {
                return;
            }
            const auto spot = free_spot(i, place_by(world, i, -3, kerb(world, i) + 1.6), 3);
            if (!spot) {
                end(world, i, false);
                return;
            }
            if (!world.may_appear(*spot)) {
                in_stage(world, i) > 20 ? end(world, i, false) : void();
                return;
            }
            bring(world, i, kInspector, uniforms::inspector(i.rng), *spot, yaw_to(*spot, place_by(world, i, -3, 0))).pace = 1.3;
            next(world, i);
            break;
        }
        case 1:
            if (i.cars.empty() && call(world, i, kind, {i.lane, i.stop, shoulder(world, i, kind)}, 40) == 0) {
                in_stage(world, i) > 25 ? end(world, i, false) : void();
                return;
            }
            if (!has_come(world, i, bus(), 100)) {
                return;
            }
            keep_clear_of_cars(world, i);
            for (int n = 0; n < i.rng.pick(1, 3); ++n) {
                Actor& a = let_out(world, i, kPassenger + 100 + n, uniforms::citizen(i.rng), bus(), 5.2);
                a.pause = n * 1.2;
                go(i, a, place_by(world, i, i.rng.chance(0.5) ? 7 : -18, kerb(world, i) + 3.2 + n * 0.5));
            }
            i.next = world.time + 4;
            next(world, i);
            break;
        case 2:
            if (world.time < i.next) {
                return;
            }
            if (Actor* a = actor(i, kInspector)) {
                board(world, i, *a, bus(), 1.3);
            }
            next(world, i);
            break;
        default:
            if (still_out(i) == 0 || in_stage(world, i) > 20) {
                end(world, i, true);
            }
    }
}

// A platform on two ropes goes up and down a wall.
void Services::run_windows(const ServiceWorld& world, Incident& i) {
    const double yaw = i.lane < 0 ? 0 : heading(world, i) + 90 * kKerbSide;
    switch (i.stage) {
        case 0: {
            if (!surveyed(world, i)) {
                return;
            }
            i.front_wall = open_to(world, i, 0, kerb(world, i) + 2, kerb(world, i) + 16);
            const Survey* s = survey_of(i);
            // Nothing may stick out above, and the wall has to be as wide as the platform.
            for (const double along : {-1.5, 0.0, 1.5}) {
                const int cell = s->map.cell_at(place_by(world, i, along, i.front_wall - 0.6));
                const double wall = open_to(world, i, along, kerb(world, i) + 2, kerb(world, i) + 16);
                if (cell < 0 || !s->grounds[static_cast<std::size_t>(cell)].open_sky || std::abs(wall - i.front_wall) > 0.1) {
                    end(world, i, false);
                    return;
                }
            }
            const Spot inside = place_by(world, i, 0, i.front_wall + 1);
            i.height = -1e6;
            world.ask({static_cast<int>(std::floor(inside.x)), static_cast<int>(std::floor(inside.y)), static_cast<int>(std::floor(inside.z)), 0}, i.survey * 4096 + 4095);
            next(world, i);
            break;
        }
        case 1: {
            if (i.height < -1e5) {
                in_stage(world, i) > 5 ? end(world, i, false) : void();
                return;
            }
            const Spot foot = place_by(world, i, 0, i.front_wall - 0.55);
            const double storeys = i.height - foot.y;
            constexpr double kHighest = 27;  // the ropes are that long
            if (storeys < 8 || storeys > 90 || !world.may_appear(foot)) {
                storeys < 8 || in_stage(world, i) > 20 ? end(world, i, false) : void();
                return;
            }
            i.height = std::min(storeys - 1.5, kHighest);
            i.angle = i.rng.range(0.3, 0.8) * i.height;
            i.count = put(world, i, own_.props.gondola, {foot.x, foot.y + i.angle, foot.z}, yaw);
            for (const int role : {kFirst, kSecond}) {
                Actor& a = bring(world, i, role, uniforms::cleaner(i.rng), {foot.x, foot.y + i.angle, foot.z}, yaw);
                a.rides_on = i.count;
                a.left = role == kFirst ? -0.65 : 0.55;
                a.faces = yaw;
                a.busy = true;
                a.on_road = false;
            }
            i.at = foot;
            i.next = world.time + i.rng.range(150, 260);
            next(world, i);
            break;
        }
        default: {
            // A piece of wall, then on by a little; up to the top and down again.
            Thing* platform = thing(i, i.count);
            if (platform == nullptr) {
                end(world, i, false);
                return;
            }
            constexpr double kRound = 14, kMoves = 4, kSpeed = 0.55;
            if (std::fmod(world.time, kRound) < kMoves) {
                const double foot = place_by(world, i, 0, i.front_wall - 0.55).y;
                const double y = platform->at.y - foot + (i.junction == 1 ? -1 : 1) * kSpeed * world.seconds;
                if (y > i.height) {
                    i.junction = 1;
                } else if (y < 1.2) {
                    i.junction = 0;
                }
                platform->at.y = foot + std::clamp(y, 0.5, i.height);
            }
            if (world.time > i.next && world.may_appear(i.at)) {
                for (Actor& a : i.actors) {
                    a.gone = true;  // not one after the other: nobody shall be left standing in the air
                }
                platform->gone = true;
                end(world, i, true);
            }
        }
    }
}

// People at work on the grass of a park.
void Services::run_garden(const ServiceWorld& world, Incident& i) {
    Survey* s = survey_of(i);
    const auto grass = [&](const Spot& near, double reach) -> std::optional<Spot> {
        for (int tries = 0; tries < 30; ++tries) {
            const int cell = i.rng.of(s->map.open());
            const Spot at = s->map.place(cell);
            if (s->grass[static_cast<std::size_t>(cell)] != 0 && distance(at, near) < reach) {
                return at;
            }
        }
        return std::nullopt;
    };
    switch (i.stage) {
        case 0: {
            if (!surveyed(world, i)) {
                return;
            }
            const auto green = std::ranges::count_if(s->map.open(), [&](int cell) { return s->grass[static_cast<std::size_t>(cell)] != 0; });
            if (green < s->cells / 5) {
                end(world, i, false);
                return;
            }
            const auto first = grass(place_by(world, i, -2, 24), 14);
            if (!first || !world.may_appear(*first)) {
                in_stage(world, i) > 15 ? end(world, i, false) : void();
                return;
            }
            for (const auto& [role, tool] : {std::pair{kFirst, "iron_hoe"}, std::pair{kSecond, "shears"}, std::pair{kThird, "wooden_shovel"}}) {
                const auto spot = grass(*first, 7);
                if (spot && world.may_appear(*spot)) {
                    Actor& a = bring(world, i, role, uniforms::gardener(i.rng, tool), *spot, i.rng.range(-180, 180));
                    const ThingId id = a.id;
                    a.pace = 1.1;
                    if (role == kThird) {
                        give(world, i, own_.props.barrow, id, {0, 0, 1.25});
                    }
                }
            }
            if (i.actors.empty()) {
                end(world, i, false);
                return;
            }
            i.at = *first;
            i.next = world.time + i.rng.range(130, 220);
            next(world, i);
            break;
        }
        default:
            for (Actor& a : i.actors) {
                if (walks(a) || a.leaves) {
                    continue;
                }
                a.busy = a.role != kThird;
                a.pause -= world.seconds;
                if (a.pause <= 0) {
                    if (const auto spot = grass(a.at, a.role == kThird ? 14 : 5)) {
                        go(i, a, *spot);
                        a.pause = 0;
                    }
                    if (!walks(a)) {
                        a.pause = 2;
                    }
                } else if (!a.faces) {
                    a.faces = a.yaw;
                }
                // The time it will work when it gets there.
                if (walks(a)) {
                    a.turned = world.time;
                    a.distance = i.rng.range(6, 14);
                } else if (a.distance > 0) {
                    a.pause = a.distance;
                    a.distance = 0;
                }
            }
            if (world.time > i.next || i.actors.empty()) {
                end(world, i, true);
            }
    }
}

// Children wait at the kerb; someone with a board stops the traffic for them once the lights have.
void Services::run_school(const ServiceWorld& world, Incident& i) {
    const Walkway& zebra = world.walkways.all()[static_cast<std::size_t>(i.junction)];
    const double length = zebra.path.length();
    const auto across = [&](double along, double aside) {
        const Pose pose = zebra.path.at(along);
        return Spot{pose.at.x - pose.along_z * aside, pose.at.y, pose.at.z + pose.along_x * aside};
    };
    // Along the pavement that leads to the start of the crossing, or on from its end.
    const auto pavement = [&](bool at_start, double far, double aside) -> std::optional<Spot> {
        for (const Walkway::Link& link : at_start ? zebra.from_start : zebra.from_end) {
            const Walkway& way = world.walkways.all()[static_cast<std::size_t>(link.walkway)];
            if (way.junction < 0) {
                const Pose pose = way.path.at(link.at < 1 ? far : way.path.length() - far);
                return Spot{pose.at.x - pose.along_z * aside, pose.at.y, pose.at.z + pose.along_x * aside};
            }
        }
        return std::nullopt;
    };
    const auto straight = [](Actor& a, std::initializer_list<Spot> through) {
        a.way = {};
        a.way.add(a.at);
        for (const Spot& p : through) {
            a.way.add(p);
        }
        if (a.way.points.size() < 2) {
            a.way = {};
        }
        a.along = 0;
    };
    const Pose start = zebra.path.at(0);
    const double facing = yaw_of(start.along_x, start.along_z);
    switch (i.stage) {
        case 0: {
            const Spot kerbside = across(0.7, 1.3);
            if (!world.may_appear(kerbside)) {
                in_stage(world, i) > 25 ? end(world, i, false) : void();
                return;
            }
            Actor& a = bring(world, i, kWarden, uniforms::warden(i.rng), kerbside, facing);
            const ThingId id = a.id;
            a.pace = 1.7;
            give(world, i, own_.props.stop_board, id, {-0.42, -0.55, 0.12});
            next(world, i);
            break;
        }
        case 1: {
            // A few children come along the pavement.
            const int most = i.rng.pick(3, 5);
            for (int n = 0; n < most; ++n) {
                const auto from = pavement(true, 13 + n * 1.1, n % 2 == 0 ? -0.4 : 0.4);
                if (!from || !world.may_appear(*from)) {
                    continue;
                }
                const bool villager = i.rng.chance(0.5);
                Being who = villager ? Being{"villager", "baby=true"} : uniforms::citizen(i.rng);
                if (!villager) {
                    who.options += ";scale=0.68";
                }
                Actor& child = bring(world, i, kChild + n, std::move(who), *from, facing);
                child.pace = 1.5;
                straight(child, {across(0.3 - n / 2 * 0.8, n % 2 == 0 ? -0.35 : 0.45)});
                child.faces = facing;
            }
            if (i.actors.size() > 1) {
                next(world, i);
            } else if (in_stage(world, i) > 30) {
                end(world, i, i.count > 0);
            }
            break;
        }
        case 2: {
            const bool here = std::ranges::none_of(i.actors, [](const Actor& a) { return a.role >= kChild && walks(a); });
            const Junction& j = world.network.junctions()[static_cast<std::size_t>(zebra.junction)];
            const int phase = j.phase(world.time);
            const bool stopped = lamp_for(phase, zebra.crosses_north_south) == Lamp::red && lamp_for(phase, !zebra.crosses_north_south) == Lamp::green;
            constexpr double kEnough = 9;
            if (!here || !stopped || j.left_in_phase(world.time) < kEnough) {
                in_stage(world, i) > 90 ? end(world, i, i.count > 0) : void();
                return;
            }
            if (Actor* warden = actor(i, kWarden)) {
                straight(*warden, {across(length / 2, 1.5)});
                warden->faces = facing + 90;
            }
            for (Actor& a : i.actors) {
                if (a.role < kChild) {
                    continue;
                }
                a.pace = 2.3;
                a.pause = 1.0 + (a.role - kChild) / 2 * 0.3;
                const double aside = (a.role - kChild) % 2 == 0 ? -0.35 : 0.45;
                a.faces.reset();
                if (const auto to = pavement(false, 16 + (a.role - kChild) * 1.1, aside)) {
                    straight(a, {across(length, aside), *to});
                }
            }
            next(world, i);
            break;
        }
        default: {
            const bool across_yet = std::ranges::none_of(i.actors, [&](const Actor& a) { return a.role >= kChild && a.along < length + 1 && walks(a); });
            if (!across_yet && in_stage(world, i) < 20) {
                return;
            }
            if (Actor* warden = actor(i, kWarden); warden != nullptr && i.stage == 3) {
                straight(*warden, {across(0.7, 1.3)});
                warden->faces = facing;
                ++i.stage;
                return;
            }
            for (Actor& a : i.actors) {
                if (a.role >= kChild && !walks(a)) {
                    leave(world, a);
                }
            }
            if (std::ranges::any_of(i.actors, [](const Actor& a) { return a.role >= kChild; }) && in_stage(world, i) < 60) {
                return;
            }
            constexpr int kGroups = 3;
            if (++i.count >= kGroups || i.actors.empty()) {
                end(world, i, true);
            } else {
                i.stage = 1;
                i.since = world.time;
            }
        }
    }
}

}  // namespace services
