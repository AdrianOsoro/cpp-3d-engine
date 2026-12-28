#include "life/vehicles.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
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
    add_signals(fleet, depot);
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

double seen_from(const ModelPart& part) {
    // A part looks as large as its two longer sides make it.
    std::array<double, 3> sides{part.width, part.height, part.length};
    std::ranges::sort(sides);
    constexpr double kBlocksAway = 110, kNearest = 32, kFurthest = 128;
    return std::clamp(std::sqrt(sides[1] * sides[2]) * kBlocksAway, kNearest, kFurthest);
}

Model simplified(const Model& model, double distance) {
    Model out;
    out.name = model.name;
    std::ranges::copy_if(model.parts, std::back_inserter(out.parts), [&](const ModelPart& part) { return seen_from(part) >= distance; });
    return out;
}
