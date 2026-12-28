#include "life/vehicles.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <iterator>
#include <set>
#include <utility>
#include <string_view>
#include <utility>

#include "life/places.hpp"
#include "life/sightings.hpp"
#include "life/vehicle_shape.hpp"

namespace {

// Slightly larger lamps, laid over those that the metro built; see street_furniture() there.
Model signal(bool boulevard_ns, bool boulevard_ew, int phase) {
    Shape s(std::format("signals {}{}{}", boulevard_ns ? 1 : 0, boulevard_ew ? 1 : 0, phase));
    const double a = streets::half_road(boulevard_ns) + 1, b = streets::half_road(boulevard_ew) + 1;
    for (const int sx : {-1, 1}) {
        for (const int sz : {-1, 1}) {
            const bool north_south = sx == sz;
            const Lamp shown = lamp_for(phase, north_south);
            const Lamp built = north_south ? Lamp::green : Lamp::red;
            if (shown == built) {
                continue;
            }
            // From the model's place in the crossing's middle to the post's lowest corner.
            const double x = sx * a - 0.5, z = sz * b - 0.5;
            const auto lamp = [&](std::string_view block, int height) { s.box(block, x - 0.02, x + 1.02, height - 1.02, height + 0.02, z - 0.02, z + 1.02); };
            lamp("black_concrete", built == Lamp::green ? 4 : 6);
            shown == Lamp::green ? lamp("lime_concrete", 4) : shown == Lamp::amber ? lamp("orange_concrete", 5) : lamp("red_concrete", 6);
        }
    }
    return s.done();
}

void add_signals(Fleet& fleet, Depot& depot) {
    for (const bool ns : {false, true}) {
        for (const bool ew : {false, true}) {
            for (int phase = 0; phase < kSignalPhases; ++phase) {
                fleet.signals.models[ns][ew][phase] = phase == 0 ? kNoModel : depot.add(signal(ns, ew, phase));  // the metro built phase 0
            }
        }
    }
}

// Turns left and right about in every vehicle of the roads: its driver, doors and hatches change sides.
void mirror_vehicles(Fleet& fleet) {
    std::set<std::uint16_t> mirrored;
    const auto mirror = [&](std::uint16_t look) {
        if (look == kNoModel || !mirrored.insert(look).second) {
            return;
        }
        for (ModelPart& p : fleet.models[look].parts) {
            // The mirror image of a turned box is a box turned the other way, whose lowest corner is the image of another one.
            const float edge_x = 1 - 2 * (p.qy * p.qy + p.qz * p.qz), edge_y = 2 * (p.qx * p.qy + p.qz * p.qw), edge_z = 2 * (p.qx * p.qz - p.qy * p.qw);
            p.x = -(p.x + p.width * edge_x);
            p.y += p.width * edge_y;
            p.z += p.width * edge_z;
            p.qy = -p.qy;
            p.qz = -p.qz;
        }
    };
    for (VehicleKind& kind : fleet.kinds) {
        // Ships keep to no side, and excavators have their cabin on the left everywhere.
        if (kind.uses(Way::sea) || kind.name.starts_with("excavator")) {
            continue;
        }
        for (const auto* looks : {&kind.looks, &kind.trailer_looks, &kind.open_doors}) {
            std::ranges::for_each(*looks, mirror);
        }
        for (Shows* shows : {&kind.shows, &kind.trailer_shows}) {
            std::ranges::for_each(shows->models, mirror);
            std::swap((*shows)[Show::left_signal], (*shows)[Show::right_signal]);
            std::swap((*shows)[Show::wheels_left], (*shows)[Show::wheels_right]);
        }
        kind.seat_x = -kind.seat_x;
        for (VehicleSeat& seat : kind.seats) {
            seat.x = -seat.x;
        }
    }
}

// Leaves out models that nothing refers to any more, and numbers the others anew.
void drop_unused(Fleet& fleet) {
    std::vector<std::uint16_t*> uses;
    const auto all = [&](std::vector<std::uint16_t>& looks) { std::ranges::transform(looks, std::back_inserter(uses), [](std::uint16_t& look) { return &look; }); };
    for (VehicleKind& kind : fleet.kinds) {
        all(kind.looks);
        all(kind.trailer_looks);
        all(kind.open_doors);
        for (Shows* shows : {&kind.shows, &kind.trailer_shows}) {
            std::ranges::transform(shows->models, std::back_inserter(uses), [](std::uint16_t& look) { return &look; });
        }
    }
    for (auto& by_ns : fleet.signals.models) {
        for (auto& by_ew : by_ns) {
            std::ranges::transform(by_ew, std::back_inserter(uses), [](std::uint16_t& look) { return &look; });
        }
    }
    std::vector<std::uint16_t> number(fleet.models.size(), kNoModel);
    std::vector<Model> kept;
    for (std::uint16_t* look : uses) {
        if (*look == kNoModel) {
            continue;
        }
        if (number[*look] == kNoModel) {
            number[*look] = static_cast<std::uint16_t>(kept.size());
            kept.push_back(std::move(fleet.models[*look]));
        }
        *look = number[*look];
    }
    fleet.models = std::move(kept);
}

}  // namespace

std::vector<std::string> dressed(std::string_view with) {
    static constexpr std::array<std::string_view, 7> kPeople{"wide/kai", "slim/zuri", "wide/steve", "slim/makena", "wide/efe", "slim/noor", "wide/ari"};
    std::vector<std::string> out;
    for (const std::string_view person : kPeople) {
        out.push_back(std::format("mannequin|variant={}{}{}", person, with.empty() ? "" : ";", with));
    }
    return out;
}

Fleet make_fleet() {
    Fleet fleet;
    Depot depot(fleet);
    add_cars(depot);
    add_vans(depot);
    add_services(depot);
    add_buses(depot);
    add_trucks(depot);
    add_two_wheelers(depot);
    add_machines(depot);
    add_farm_vehicles(depot);
    add_carts(depot);
    add_boats(depot);
    add_australians(depot);
    if (kTrafficOnTheLeft) {
        mirror_vehicles(fleet);
    }
    depot.lift_what_is_laid_over();
    add_signals(fleet, depot);
    drop_unused(fleet);
    for (VehicleKind& kind : fleet.kinds) {
        kind.weight = usual_share(kind.name);
    }
    fleet.parks = parked_kinds(fleet);
    return fleet;
}

const VehicleKind* Fleet::find(std::string_view name) const {
    const auto found = std::ranges::find(kinds, name, &VehicleKind::name);
    return found == kinds.end() ? nullptr : &*found;
}

namespace {

// A part looks as large as its two longer sides make it.
double apparent_size(const ModelPart& part) {
    std::array<double, 3> sides{part.width, part.height, part.length};
    std::ranges::sort(sides);
    return std::sqrt(sides[1] * sides[2]);
}

}  // namespace

double seen_from(const ModelPart& part, const Model& of) {
    constexpr double kBlocksAway = 150, kNearest = 32, kFurthest = 128, kWholeThing = 110;
    double largest = 0;
    for (const ModelPart& other : of.parts) {
        largest = std::max(largest, apparent_size(other));
    }
    // Something small, such as a bicycle, must not vanish from under its rider: its largest parts stay.
    const double size = apparent_size(part);
    return std::clamp(std::max(size * kBlocksAway, size / largest * kWholeThing), kNearest, kFurthest);
}

Model simplified(const Model& model, double distance) {
    Model out;
    out.name = model.name;
    std::ranges::copy_if(model.parts, std::back_inserter(out.parts), [&](const ModelPart& part) { return seen_from(part, model) >= distance; });
    return out;
}
