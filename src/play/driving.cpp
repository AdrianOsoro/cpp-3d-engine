#include "play/driving.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "core/noise.hpp"

namespace play {

namespace {

constexpr double kGravity = 22;
constexpr double kRolling = 1.6, kHandbrake = 16;    // blocks/s^2
constexpr double kLongestMove = 0.35;                // blocks between two checks for walls
constexpr double kSampleEvery = 0.75;                // less than a block, so no wall fits between two
constexpr double kPerson = 0.3;                      // half as wide as a player
constexpr double kEyesAboveSeat = 1.02;              // of a player who sits
constexpr double kFasterThan = 4;                    // a bump that is worth a sound

struct Under {
    bool hit = false;
    double height = 0;
};

// What a point of the outline meets. `level` is the ground that this part of the vehicle stands on.
Under meet(const Terrain& terrain, const Handling& h, double x, double z, double level) {
    const Terrain::Cell cell = terrain.at(x, z, level);
    if (h.medium == Medium::water) {
        return {cell.kind != Terrain::Kind::water || std::abs(cell.height - level) > 0.6, level};
    }
    switch (cell.kind) {
        case Terrain::Kind::unknown:
        case Terrain::Kind::blocked: return {true, level};
        case Terrain::Kind::water: {
            constexpr int kWade = 1;
            return {cell.depth > kWade || std::abs(cell.height - 1 - level) > h.climb, cell.height - 1};
        }
        case Terrain::Kind::ground: return {cell.height - level > h.climb, cell.height};
    }
    return {true, level};
}

// The ground under an axle: the higher of its wheels carries it.
double ground_under(const Terrain& terrain, const Handling& h, const Ride& r, const VehicleKind& kind, double ahead, double y) {
    const double ax = along_x(r), az = along_z(r);
    double best = -1e9;
    for (const double side : {-0.38, 0.38}) {
        const double x = r.x + ax * ahead + az * kind.width * side, z = r.z + az * ahead - ax * kind.width * side;
        const Terrain::Cell cell = terrain.at(x, z, y);
        if (cell.kind == Terrain::Kind::ground && cell.height - y <= h.climb + 0.6) {
            best = std::max(best, cell.height);
        } else if (cell.kind == Terrain::Kind::water) {
            best = std::max(best, h.medium == Medium::water ? cell.height : cell.height - 1);
        }
    }
    return best > -1e8 ? best : y;
}

void settle(double& y, double& fall, double ground, double speed, double seconds) {
    const double glide = std::max(3.0, std::abs(speed) * 1.3) * seconds;
    if (ground >= y) {
        y = std::min(ground, y + glide);
        fall = 0;
    } else if (y - ground < 1.1 && fall < 3) {
        y = std::max(ground, y - glide);
        fall = 0;
    } else {
        fall += kGravity * seconds;
        y = std::max(ground, y - fall * seconds);
        fall = y <= ground ? 0 : fall;
    }
}

double toward(double value, double goal, double step) { return value < goal ? std::min(goal, value + step) : std::max(goal, value - step); }

}  // namespace

double along_x(const Ride& r) { return -std::sin(r.yaw); }
double along_z(const Ride& r) { return std::cos(r.yaw); }

Handling handling_of(const VehicleKind& kind) {
    Handling h;
    h.top_speed = kind.top_speed;
    const auto named = [&](std::string_view part) { return kind.name.contains(part); };
    const bool walks = std::ranges::any_of(kind.crew, [](const Crew& c) { return c.role == Crew::Role::walks_ahead; });
    const bool ridden = kind.seat_y > 0;  // the model's own place is a saddle
    if (kind.ways == only(Way::sea)) {
        h.medium = Medium::water;
        h.top_speed = std::max(7.0, kind.top_speed * 1.6);
        h.speed_up = 2.2;
        h.brake = 3;
        h.reverse = 2;
        h.sharpest = 0.5;
        const double deck = std::min(1.1, kind.height * 0.2);
        h.seats = {{0, deck + 0.4, -kind.length * 0.28}, {0.6, deck + 0.4, 0}, {-0.6, deck + 0.4, 0}};
    } else if (kind.looks.empty()) {
        h.medium = Medium::hooves;  // a horse
        h.top_speed = 9;
        h.off_road = 0.95;
        h.speed_up = 6;
        h.reverse = 1.5;
        h.sharpest = 0.9;
        h.seats = {{0, 1.35, -0.1}};
    } else if (walks) {
        h.medium = Medium::hooves;  // a cart
        h.top_speed = std::max(4.0, kind.top_speed);
        h.off_road = 0.8;
        h.speed_up = 2;
        h.reverse = 1;
        h.seats = {{0, kind.seat_y, kind.seat_z - kind.middle}};
    } else if (ridden) {
        const bool tractor = named("tractor"), motor = kind.top_speed > 10;
        h.top_speed = motor ? kind.top_speed * 1.1 : tractor ? 7 : 8;
        h.off_road = tractor ? 1 : motor ? 0.6 : 0.75;
        h.speed_up = motor ? 8 : tractor ? 2.5 : 3;
        h.reverse = tractor ? 3 : 1.5;
        h.sharpest = tractor ? 0.75 : 0.65;
        h.seats = {{0, kind.seat_y, kind.seat_z - kind.middle}};
        if (motor) {
            h.seats.push_back({0, kind.seat_y + 0.05, kind.seat_z - kind.middle - 0.6});
        }
    } else {
        const bool rough = kind.uses(Way::dirt);
        h.off_road = rough ? 0.85 : 0.5;
        h.speed_up = kind.top_speed > 17.5 ? 7.5 : kind.length > 7 ? 2.6 : 5;
        h.sharpest = kind.length > 7 ? 0.75 : 0.62;
        // Eyes just under the roof, so that one looks out over the bonnet; the dark glass is only seen from outside.
        const double up = std::clamp(kind.height - 0.24, 1.0, 2.6) - kEyesAboveSeat;
        const double side = kind.width * 0.21 * kKerbSide;  // the driver sits away from the kerb
        const bool van = kind.height > 2.1;
        const double front = van ? kind.length * 0.26 : -0.02 * kind.length;
        h.seats = {{side, up, front}, {-side, up, front}};
        if (!van && !named("pickup") && !named("sports")) {
            h.seats.push_back({side, up, front - 1.0});
            h.seats.push_back({-side, up, front - 1.0});
        }
    }
    return h;
}

Body body_of(const Ride& r, const VehicleKind& kind) {
    Body b;
    b.middle = {r.x, (r.front_y + r.rear_y) / 2, r.z};
    b.along_x = along_x(r);
    b.along_z = along_z(r);
    b.pitch = -std::atan2(r.front_y - r.rear_y, kind.wheelbase) * 180 / std::numbers::pi;
    b.length = kind.length;
    b.width = kind.width;
    return b;
}

Spot model_place_of(const VehicleKind& kind, const Body& b) {
    const double ahead = kind.seat_z - kind.middle;
    const double climb = -std::tan(b.pitch * std::numbers::pi / 180);
    return {b.middle.x + b.along_x * ahead, b.middle.y + kind.seat_y + climb * ahead, b.middle.z + b.along_z * ahead};
}

Spot seat_place(const Handling::SeatAt& seat, const Body& b) {
    const double climb = -std::tan(b.pitch * std::numbers::pi / 180);
    return {b.middle.x + b.along_x * seat.ahead + b.along_z * seat.left, b.middle.y + seat.up + climb * seat.ahead, b.middle.z + b.along_z * seat.ahead - b.along_x * seat.left};
}

int hits(const Ride& r, const VehicleKind& kind, const Handling& h, const Terrain& terrain, std::span<const Body> others) {
    const double ax = along_x(r), az = along_z(r);
    const double half = kind.wheelbase / 2;
    const double front = ground_under(terrain, h, r, kind, half, r.front_y), rear = ground_under(terrain, h, r, kind, -half, r.rear_y);
    int count = 0;
    const int along = std::max(1, static_cast<int>(std::ceil(kind.length / kSampleEvery))), across = std::max(1, static_cast<int>(std::ceil(kind.width / kSampleEvery)));
    for (int i = 0; i <= along; ++i) {
        for (int k = 0; k <= across; ++k) {
            if (i != 0 && i != along && k != 0 && k != across) {
                continue;  // only the outline
            }
            const double ahead = kind.length * (static_cast<double>(i) / along - 0.5), side = kind.width * (static_cast<double>(k) / across - 0.5);
            const double level = lerp(rear, front, std::clamp(ahead / kind.wheelbase + 0.5, 0.0, 1.0));
            count += meet(terrain, h, r.x + ax * ahead + az * side, r.z + az * ahead - ax * side, level).hit ? 1 : 0;
        }
    }
    const Body mine = body_of(r, kind);
    count += static_cast<int>(std::ranges::count_if(others, [&](const Body& other) { return touch(mine, other); }));
    return count;
}

void drive(Ride& r, const VehicleKind& kind, const Handling& h, const Keys& keys, double seconds, const Terrain& terrain, std::span<const Body> others) {
    r.bump = 0;
    const double y = (r.front_y + r.rear_y) / 2;
    const bool smooth = h.medium != Medium::road || terrain.at(r.x, r.z, y).asphalt;
    const double top = h.top_speed * (smooth ? 1 : h.off_road) * (h.medium == Medium::hooves && !keys.sprint ? 0.6 : 1);
    const bool flies = r.front_fall > 3 && r.rear_fall > 3;
    if (!flies) {
        if (keys.jump) {
            r.speed = toward(r.speed, 0, std::max(kHandbrake, h.brake) * seconds);
        } else if (keys.forward && !keys.back) {
            r.speed = r.speed < 0 ? toward(r.speed, 0, h.brake * seconds) : r.speed > top ? toward(r.speed, top, 6 * seconds) : r.speed + h.speed_up * (1.05 - r.speed / top) * seconds;
        } else if (keys.back && !keys.forward) {
            r.speed = r.speed > 0.2 ? toward(r.speed, 0, h.brake * seconds) : toward(r.speed, -h.reverse, h.speed_up * 0.6 * seconds);
        } else {
            r.speed = toward(r.speed, 0, (kRolling + (smooth ? 0 : 2)) * seconds);
        }
    }
    const double wish = (keys.right ? 1 : 0) - (keys.left ? 1 : 0);
    r.steer = toward(r.steer, wish, (wish == 0 ? 5 : 3.2) * seconds);
    // The faster, the less the wheels turn, so that it neither spins nor needs a gentle finger.
    const double grip = 1 / (1 + std::pow(std::abs(r.speed) / 7.5, 2));
    const double angle = r.steer * h.sharpest * std::max(0.12, grip);
    const double turning = h.medium == Medium::hooves && kind.looks.empty() && std::abs(r.speed) < 1 ? r.steer * 1.8 : r.speed * std::tan(angle) / kind.wheelbase;

    const double distance = std::abs(r.speed) * seconds;
    const int moves = std::max(1, static_cast<int>(std::ceil(distance / kLongestMove)));
    const double part = seconds / moves;
    for (int i = 0; i < moves; ++i) {
        const int before = hits(r, kind, h, terrain, others);
        const auto may = [&](const Ride& next) {
            const int after = hits(next, kind, h, terrain, others);
            // What is stuck already may work itself free, slowly.
            return after == 0 || after < before || (after == before && std::abs(r.speed) < 1.5);
        };
        Ride next = r;
        next.yaw += turning * part;
        const double dx = along_x(next) * r.speed * part, dz = along_z(next) * r.speed * part;
        next.x += dx;
        next.z += dz;
        if (!may(next)) {
            Ride straight = r;
            straight.x += dx;
            straight.z += dz;
            Ride slide_x = r, slide_z = r;
            slide_x.x += dx;
            slide_z.z += dz;
            Ride turned = r;
            turned.yaw = next.yaw;
            const double was = std::abs(r.speed);
            if (may(straight)) {
                next = straight;
            } else {
                // Along the wall, if it was only touched at a slant.
                const bool more_x = std::abs(dx) > std::abs(dz);
                const Ride& first = more_x ? slide_x : slide_z;
                const double share = std::max(std::abs(dx), std::abs(dz)) / std::max(1e-9, std::hypot(dx, dz));
                if (share > 0.8 && share < 0.9999 && may(first)) {
                    next = first;
                    next.speed *= 1 - 2.5 * part;
                } else {
                    next = may(turned) && was < 2 ? turned : r;
                    next.speed = 0;
                    r.bump = was;
                }
            }
            next.bump = r.bump > kFasterThan ? r.bump : 0;
        }
        const double bump = std::max(r.bump, next.bump);
        r = next;
        r.bump = bump;
        settle(r.front_y, r.front_fall, ground_under(terrain, h, r, kind, kind.wheelbase / 2, r.front_y), r.speed, part);
        settle(r.rear_y, r.rear_fall, ground_under(terrain, h, r, kind, -kind.wheelbase / 2, r.rear_y), r.speed, part);
        if (r.speed == 0 && distance > 0) {
            break;
        }
    }
    r.yaw = std::remainder(r.yaw, 2 * std::numbers::pi);
}

std::optional<double> standing_room(double x, double z, double near_y, const Terrain& terrain) {
    const Terrain::Cell here = terrain.at(x, z, near_y);
    if (here.kind != Terrain::Kind::ground) {
        return std::nullopt;
    }
    for (const double ox : {-kPerson, kPerson}) {
        for (const double oz : {-kPerson, kPerson}) {
            const Terrain::Cell cell = terrain.at(x + ox, z + oz, near_y);
            // A lower neighbour is fine; a higher one would be in the way of the feet.
            const bool open = cell.kind == Terrain::Kind::ground ? cell.height <= here.height + 0.01 : cell.kind == Terrain::Kind::water && cell.height <= here.height + 0.01;
            if (!open) {
                return std::nullopt;
            }
        }
    }
    return here.height;
}

WayOut way_out(const Body& b, double from_left, const Terrain& terrain, std::span<const Body> others) {
    constexpr double kFurthest = 7, kHighest = 1.6;
    const float yaw = yaw_of(b.along_x, b.along_z);
    const double side = from_left < 0 ? -1 : 1;
    const auto try_at = [&](double ahead, double left) -> std::optional<Spot> {
        const double x = b.middle.x + b.along_x * ahead + b.along_z * left, z = b.middle.z + b.along_z * ahead - b.along_x * left;
        const auto height = standing_room(x, z, b.middle.y, terrain);
        const Body me{{x, b.middle.y, z}, 0, 1, 0, 2 * kPerson, 2 * kPerson};
        if (!height || std::abs(*height - b.middle.y) > kHighest || std::ranges::any_of(others, [&](const Body& other) { return touch(other, me, 0.1); })) {
            return std::nullopt;
        }
        return Spot{x, *height, z};
    };
    const double beside = b.width / 2 + 0.55;
    for (const auto& [ahead, left] : {std::pair{0.1, beside * side}, std::pair{-0.8, beside * side}, std::pair{0.9, beside * side}, std::pair{0.1, -beside * side}, std::pair{-0.8, -beside * side},
                                      std::pair{-b.length / 2 - 0.6, 0.0}, std::pair{b.length / 2 + 0.6, 0.0}}) {
        if (const auto spot = try_at(ahead, left)) {
            return {*spot, yaw};
        }
    }
    for (double away = beside + 0.5; away < std::max(kFurthest, b.length / 2 + 4); away += 0.7) {
        for (int turn = 0; turn < 16; ++turn) {
            const double angle = turn * std::numbers::pi / 8;
            if (const auto spot = try_at(std::sin(angle) * away, std::cos(angle) * away * side)) {
                return {*spot, yaw};
            }
        }
    }
    // Nothing near is free: where it stands itself there is room, for it is not solid.
    return {b.middle, yaw};
}

}  // namespace play
