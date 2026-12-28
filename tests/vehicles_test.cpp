// The models of vehicles: known blocks, honest sizes, seats inside, wheels on the ground, and nothing that flickers.
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <map>
#include <print>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "life/sightings.hpp"
#include "life/vehicles.hpp"

namespace {

struct V {
    double x = 0, y = 0, z = 0;
    friend V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend V operator*(V a, double f) { return {a.x * f, a.y * f, a.z * f}; }
};
double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

struct Solid {
    V corner;
    std::array<V, 3> edge;
    std::array<double, 3> size;
    std::string block;

    explicit Solid(const ModelPart& p) : corner{p.x, p.y, p.z}, size{p.width, p.height, p.length}, block(p.block) {
        const V q{p.qx, p.qy, p.qz};
        const auto turn = [&](V v) {
            const V t = cross(q, v) * 2;
            return v + t * p.qw + cross(q, t);
        };
        edge = {turn({1, 0, 0}), turn({0, 1, 0}), turn({0, 0, 1})};
    }
    std::array<V, 8> corners() const {
        std::array<V, 8> out;
        for (std::size_t i = 0; i < 8; ++i) {
            out[i] = corner;
            for (std::size_t k = 0; k < 3; ++k) {
                out[i] = out[i] + edge[k] * ((i >> k & 1) != 0 ? size[k] : 0);
            }
        }
        return out;
    }
    bool holds(V at) const {
        for (std::size_t k = 0; k < 3; ++k) {
            const double along = dot(at - corner, edge[k]);
            if (along < 0 || along > size[k]) {
                return false;
            }
        }
        return true;
    }
    bool is_clear() const { return block.contains("stained_glass"); }
};

std::vector<Solid> solids_of(const Model& m) { return {m.parts.begin(), m.parts.end()}; }

struct Bounds {
    V low{1e9, 1e9, 1e9}, high{-1e9, -1e9, -1e9};
};
Bounds bounds_of(const std::vector<Solid>& solids) {
    Bounds b;
    for (const Solid& s : solids) {
        for (const V& v : s.corners()) {
            b.low = {std::min(b.low.x, v.x), std::min(b.low.y, v.y), std::min(b.low.z, v.z)};
            b.high = {std::max(b.high.x, v.x), std::max(b.high.y, v.y), std::max(b.high.z, v.z)};
        }
    }
    return b;
}

// Two faces of different blocks that look the same way from (nearly) the same plane fight for each pixel. That is only
// seen where no third part covers them.
constexpr double kApart = 0.0045;
std::string flicker(const std::vector<Solid>& solids) {
    for (std::size_t i = 0; i < solids.size(); ++i) {
        for (std::size_t j = 0; j < solids.size(); ++j) {
            const Solid &a = solids[i], &b = solids[j];
            if (i == j || a.block == b.block) {
                continue;
            }
            for (std::size_t k = 0; k < 6; ++k) {
                const std::size_t axis = k / 2;
                const V normal = a.edge[axis] * (k % 2 == 0 ? -1.0 : 1.0), origin = a.corner + a.edge[axis] * (k % 2 == 0 ? 0 : a.size[axis]);
                bool same_plane = false;
                for (std::size_t n = 0; n < 6 && !same_plane; ++n) {
                    const V other = b.edge[n / 2] * (n % 2 == 0 ? -1.0 : 1.0), there = b.corner + b.edge[n / 2] * (n % 2 == 0 ? 0 : b.size[n / 2]);
                    same_plane = dot(normal, other) > 0.99999 && std::abs(dot(there - origin, normal)) < kApart;
                }
                if (!same_plane) {
                    continue;
                }
                const std::size_t u = (axis + 1) % 3, v = (axis + 2) % 3;
                constexpr int kSamples = 24;
                int seen = 0;
                for (int s = 0; s < kSamples; ++s) {
                    for (int t = 0; t < kSamples; ++t) {
                        const V at = origin + a.edge[u] * (a.size[u] * (s + 0.5) / kSamples) + a.edge[v] * (a.size[v] * (t + 0.5) / kSamples);
                        // Just inside both, and free just outside.
                        if (!b.holds(at - normal * (kApart * 1.01))) {
                            continue;
                        }
                        const V outside = at + normal * (kApart * 1.01);
                        seen += std::ranges::none_of(solids, [&](const Solid& third) { return !third.is_clear() && third.holds(outside); }) ? 1 : 0;
                    }
                }
                if (seen > 0) {
                    return std::format("{} and {} at y {:.2f} z {:.2f}, facing {:.1f} {:.1f} {:.1f}", a.block, b.block, origin.y, origin.z, normal.x, normal.y, normal.z);
                }
            }
        }
    }
    return {};
}

int failures = 0;
void expect(bool good, const std::string& what) {
    if (!good) {
        std::println(stderr, "{}", what);
        ++failures;
    }
}

void blocks_are_known(const Fleet& fleet) {
    std::set<std::string> known;
    std::ifstream file(std::string(PROJECT_DIR) + "/config/block_colours.txt");
    for (std::string line; std::getline(file, line);) {
        known.insert(line.substr(0, line.find(' ')));
    }
    CHECK(known.size() > 1000);
    for (const Model& m : fleet.models) {
        for (const ModelPart& p : m.parts) {
            expect(known.contains(p.block.substr(0, p.block.find('['))), std::format("{}: no block is called {}", m.name, p.block));
        }
    }
}

void models_are_cheap(const Fleet& fleet) {
    // The plugin knows 1024 models; others need numbers too.
    expect(fleet.models.size() <= 700, std::format("{} models", fleet.models.size()));
    double parts = 0, far = 0, weights = 0;
    for (const VehicleKind& k : fleet.kinds) {
        for (const auto* looks : {&k.looks, &k.trailer_looks}) {
            for (const std::uint16_t look : *looks) {
                const std::size_t n = fleet.models[look].parts.size();
                expect(n >= 3 && n <= 64, std::format("{} has {} parts", k.name, n));
            }
        }
        for (const Shows* shows : {&k.shows, &k.trailer_shows}) {
            for (const std::uint16_t look : shows->models) {
                expect(look == kNoModel || fleet.models[look].parts.size() <= 6, std::format("{} needs too many parts to change a lamp", k.name));
            }
        }
        if (!k.looks.empty() && !k.uses(Way::sea)) {
            const Model& m = fleet.models[k.looks.front()];
            const double s = share(k.name, Area::centre, 12);
            parts += s * static_cast<double>(m.parts.size());
            far += s * static_cast<double>(simplified(m, 90).parts.size());
            weights += s;
            expect(!simplified(m, 100).parts.empty() && simplified(m, 100).parts.size() < m.parts.size(), k.name + " does not get simpler far away");
        }
    }
    std::println("{} kinds, {} models; {:.1f} parts for the average vehicle in a city's centre, {:.1f} of them seen from 90 blocks", fleet.kinds.size(), fleet.models.size(), parts / weights, far / weights);
    expect(parts / weights <= 28 && far / weights <= 20, "the usual vehicles have too many parts");
}

void sizes_are_honest(const Fleet& fleet) {
    for (const VehicleKind& k : fleet.kinds) {
        const bool floats = k.uses(Way::sea);
        expect(k.wheelbase < k.length && (floats ? k.width <= 7.6 : k.width <= 2.7 || k.ways == 0), k.name + " is too wide for its roads");
        for (const std::uint16_t look : k.looks) {
            const Bounds b = bounds_of(solids_of(fleet.models[look]));
            const double left = b.high.x + k.seat_x, right = -b.low.x - k.seat_x, low = b.low.y + k.seat_y, high = b.high.y + k.seat_y;
            const double front = b.high.z + k.seat_z - k.middle, back = -(b.low.z + k.seat_z - k.middle);
            // Mirrors reach a little further than a vehicle counts for, and so do its lamps. A cart's shafts lie beside the animal.
            constexpr double kMirrors = 0.27, kLamps = 0.12;
            const std::string size = std::format("{} ({}): left {:.2f} right {:.2f} front {:.2f} back {:.2f} low {:.2f} high {:.2f}, said {} x {} x {}", k.name, fleet.models[look].name, left, right, front, back, low, high, k.length, k.width, k.height);
            const double beams = k.name == "rowing boat" ? 2 : 0;  // its oars
            expect(std::max(left, right) <= k.width / 2 + kMirrors + beams && std::max(front, back) <= k.length / 2 + kLamps, "larger than it says: " + size);
            const bool drawn = std::ranges::any_of(k.crew, [](const Crew& c) { return c.role == Crew::Role::walks_ahead; });
            expect(front + back >= k.length * (drawn ? 0.5 : 0.93) && left + right >= k.width * 0.8, "smaller than it says: " + size);
            expect(high <= k.height + 0.1, "higher than it says: " + size);
            if (floats) {
                expect(low < -0.1, "does not reach into the water: " + size);
            } else {
                expect(std::abs(low) < 0.05, "does not stand on the ground: " + size);
            }
        }
        for (const std::uint16_t look : k.trailer_looks) {
            const Bounds b = bounds_of(solids_of(fleet.models[look]));
            expect(std::abs(b.low.y) < 0.05 && b.high.y < 4.4, k.name + ": its trailer does not stand on the ground");
            // What couples it may reach ahead over the gap.
            expect(-b.low.z <= k.trailer_length / 2 + 0.12 && b.high.z <= k.trailer_length / 2 + VehicleKind::kHitchGap + 0.3 + k.trailer_over && b.high.x <= k.width / 2 + 0.05, k.name + ": its trailer is larger than it says");
        }
    }
}

void seats_are_inside(const Fleet& fleet) {
    constexpr double kHead = 1.2;
    for (const VehicleKind& k : fleet.kinds) {
        if (k.looks.empty()) {
            continue;
        }
        const std::vector<Solid> body = solids_of(fleet.models[k.looks.front()]);
        for (const VehicleSeat& s : k.seats) {
            const std::string text = std::format("{}: the seat at {:.2f} {:.2f} {:.2f}", k.name, s.x, s.y, s.z);
            expect(std::abs(s.x) < k.width / 2 - 0.1 && std::abs(s.z - k.middle) < k.length / 2 - 0.1, text + " is outside");
            expect(s.y > 0.05 && s.y < k.height, text + " is too high or too low");
            // Under a roof there is room for a head.
            const V hip{s.x - k.seat_x, s.y - k.seat_y + 0.02, s.z - k.seat_z};
            double roof = -1e9;
            for (double up = 0; up < 4; up += 0.02) {
                if (std::ranges::any_of(body, [&](const Solid& part) { return !part.is_clear() && part.holds(hip + V{0, up, 0}); })) {
                    roof = up;
                }
            }
            expect(roof < 0.35 || roof > kHead - 0.02 || k.uses(Way::sea), std::format("{} has its roof at {:.2f}", text, roof));
        }
        if (!k.crew.empty() && !k.seats.empty()) {
            expect(k.seats[0].x == k.seat_x && k.seats[0].y == k.seat_y && k.seats[0].z == k.seat_z, k.name + ": its driver sits elsewhere than the first seat");
        }
        expect(k.name == "rider" || !k.seats.empty() || k.ways == 0, k.name + " has no seats");
    }
}

void nothing_flickers(const Fleet& fleet) {
    for (const Model& m : fleet.models) {
        const std::string where = flicker(solids_of(m));
        expect(where.empty(), std::format("{} flickers: {}", m.name, where));
    }
    // Nor does what is laid over a vehicle.
    for (const VehicleKind& k : fleet.kinds) {
        const auto laid_over = [&](std::uint16_t base, std::uint16_t over, const char* what) {
            if (base == kNoModel || over == kNoModel) {
                return;
            }
            std::vector<Solid> all = solids_of(fleet.models[base]);
            const std::vector<Solid> more = solids_of(fleet.models[over]);
            all.insert(all.end(), more.begin(), more.end());
            const std::string where = flicker(all);
            expect(where.empty(), std::format("{} flickers with {}: {}", k.name, what, where));
        };
        for (std::size_t i = 0; i < kShows; ++i) {
            if (!k.looks.empty()) {
                laid_over(k.looks.front(), k.shows.models[i], "a show");
            }
            if (!k.trailer_looks.empty()) {
                laid_over(k.trailer_looks.front(), k.trailer_shows.models[i], "a show on its trailer");
            }
        }
        expect(k.open_doors.empty() || k.open_doors.size() == k.looks.size(), k.name + " lacks doors for some of its looks");
        for (std::size_t i = 0; i < k.open_doors.size(); ++i) {
            laid_over(k.looks[i], k.open_doors[i], "open doors");
        }
    }
}

void lamps_shine(const Fleet& fleet) {
    for (const VehicleKind& k : fleet.kinds) {
        if (k.ways == 0 || k.uses(Way::sea) || k.uses(Way::old_town)) {
            continue;
        }
        for (const Show show : {Show::night_lights, Show::brake_lights, Show::left_signal, Show::right_signal}) {
            CHECK(k.shows[show] != kNoModel);
            CHECK(std::ranges::all_of(fleet.models[k.shows[show]].parts, &ModelPart::shines));
        }
        expect(k.trailer_looks.empty() || k.trailer_shows[Show::brake_lights] != kNoModel || k.name == "tractor with plough", k.name + ": its trailer has no lamps");
        // The left signal is on the left.
        const Bounds left = bounds_of(solids_of(fleet.models[k.shows[Show::left_signal]])), right = bounds_of(solids_of(fleet.models[k.shows[Show::right_signal]]));
        expect(left.low.x + k.seat_x >= -1e-6 && right.high.x + k.seat_x <= 1e-6,
               std::format("{}: its left signal begins at {:.3f} and its right one ends at {:.3f}", k.name, left.low.x + k.seat_x, right.high.x + k.seat_x));
    }
    for (const char* name : {"police car", "police van", "police motorcycle", "ambulance", "box ambulance", "doctor's car", "fire engine", "ladder engine", "fire chief's car", "country fire tanker"}) {
        const VehicleKind* k = fleet.find(name);
        CHECK(k != nullptr && k->shows[Show::flash_a] != kNoModel && k->shows[Show::flash_b] != kNoModel);
    }
    // Where traffic keeps left the driver sits on the right, and doors and hatches open to the footpath on the left.
    const double kerb = kTrafficOnTheLeft ? 1 : -1;
    for (const char* name : {"bus", "coach", "minibus", "school bus", "coffee van", "food truck", "ice cream van", "council rubbish truck", "saloon"}) {
        const VehicleKind* k = fleet.find(name);
        CHECK(k != nullptr && !k->open_doors.empty() && k->seats[0].x * kerb < -0.1);
        const Bounds doors = bounds_of(solids_of(fleet.models[k->open_doors.front()]));
        expect((doors.low.x + doors.high.x) * kerb > 0.5, k->name + std::string(" opens towards the traffic"));
    }
}

void every_kind_is_seen_somewhere(const Fleet& fleet) {
    std::set<std::string> names;
    for (const VehicleKind& k : fleet.kinds) {
        expect(names.insert(k.name).second, "two kinds are called " + k.name);
        expect(k.weight > 0, k.name + " is not in the table of sightings");
    }
    for (const std::string_view name : kinds_in_the_table()) {
        expect(fleet.find(name) != nullptr, std::string(name) + " is in the table of sightings but does not exist");
    }
    // Every road has traffic at every hour.
    for (const Way way : {Way::freeway, Way::paved, Way::dirt, Way::street, Way::boulevard, Way::old_town, Way::sea}) {
        for (int hour = 0; hour < 24; ++hour) {
            double total = 0;
            for (const VehicleKind& k : fleet.kinds) {
                total += k.uses(way) ? share(k.name, area_of(way, 50), hour) : 0;
            }
            expect(total > 0.3, std::format("nothing drives on way {} at {}", static_cast<int>(way), hour));
        }
    }
    CHECK(share("school bus", Area::suburb, 7) > share("school bus", Area::suburb, 12) && share("school bus", Area::suburb, 2) == 0);
    CHECK(share("tractor", Area::centre, 12) == 0 && share("container lorry", Area::port, 12) > share("saloon", Area::port, 12));
    CHECK(share("no such thing", Area::centre, 12) == 0);
    CHECK(fleet.parks.size() > 50);
    for (const int kind : fleet.parks) {
        const VehicleKind& k = fleet.kinds[static_cast<std::size_t>(kind)];
        expect(k.length <= 5.6 && k.width <= 2.3 && k.trailer_looks.empty() && k.crew.empty(), k.name + " does not fit a parking bay");
    }
}

}  // namespace

int main() {
    const Fleet fleet = make_fleet();
    blocks_are_known(fleet);
    models_are_cheap(fleet);
    sizes_are_honest(fleet);
    seats_are_inside(fleet);
    nothing_flickers(fleet);
    lamps_shine(fleet);
    every_kind_is_seen_somewhere(fleet);
    if (failures > 0) {
        std::println(stderr, "{} things are wrong", failures);
        return 1;
    }
    return 0;
}
