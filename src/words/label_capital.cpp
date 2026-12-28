#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "words/labels.hpp"
#include "words/letters.hpp"
#include "words/signs.hpp"
#include "words/stories.hpp"

namespace {

constexpr int kPlateHeight = 4;         // of a street's name above the ground
constexpr std::size_t kPlateEvery = 130;  // samples, so about 65 blocks
constexpr int kReach = 4;               // from a road's edge to the wall that carries its name

std::string_view name_of(District district) {
    switch (district) {
        case District::castle: return "Castle Mount";
        case District::cathedral: return "Minster Close";
        case District::nobles: return "Noble Hill";
        case District::market: return "Market Quarter";
        case District::crafts: return "Craft Quarter";
        case District::slums: return "Low Town";
        case District::docks: return "The Docks";
    }
    return "";
}

class CapitalLabels {
public:
    CapitalLabels(World& world, const CityPlan& plan, std::uint64_t seed) : w_(world), plan_(plan), seed_(seed), name_(names::city(seed, 0, 0)) {}

    void run() {
        for (std::size_t r = 0; r < plan_.roads.size(); ++r) {
            street(plan_.roads[r], names::lane(seed_, static_cast<int>(r)));
        }
        for (const int g : plan_.gates) {
            gate(plan_.roads[static_cast<std::size_t>(g)]);
        }
        market();
        fill_blanks(w_, seed_, name_);
    }

private:
    // The name on house walls on both sides, now and then.
    void street(const Road& road, const std::string& name) {
        for (std::size_t i = kPlateEvery / 5; i < road.samples.size(); i += kPlateEvery) {
            for (const int side : {-1, 1}) {
                // A few steps on, if there is no wall just here.
                for (std::size_t on = 0; on < kPlateEvery / 2 && i + on < road.samples.size(); on += 4) {
                    if (plate(road, road.samples[i + on], side, name)) {
                        break;
                    }
                }
            }
        }
    }

    bool plate(const Road& road, const RoadSample& s, int side, const std::string& name) {
        const double nx = -s.along_z * side, nz = s.along_x * side;
        const Dir faces = direction_to(0, 0, -nx, -nz);
        for (int out = road.width / 2; out <= road.width / 2 + kReach; ++out) {
            const int x = static_cast<int>(s.x + nx * out), z = static_cast<int>(s.z + nz * out);
            const std::string_view district = name_of(district_at(plan_, x, z));
            Lines lines = wrapped(name);
            lines.emplace_back(district);
            // Only on walls of houses: trees and lamps are no place for a name.
            const int wall_x = x - dx(faces), wall_z = z - dz(faces);
            if (Map<int>::inside(wall_x, wall_z) && plan_.use(wall_x, wall_z) == Use::lot && hang_sign(w_, x, plan_.ground(x, z) + kPlateHeight, z, faces, lines, {"dark_oak", Dye::white, true})) {
                return true;
            }
        }
        return false;
    }

    void gate(const Road& road) {
        const auto distance = [&](const RoadSample& s) {
            const int x = static_cast<int>(s.x), z = static_cast<int>(s.z);
            return Map<int>::inside(x, z) ? plan_.wall_distance(x, z) : 1e6f;
        };
        const auto at = std::ranges::min_element(road.samples, {}, distance);
        if (at == road.samples.end() || distance(*at) > 3) {
            return;
        }
        const double from_x = at->x - 256, from_z = at->z - 300;  // the middle of the walled town
        const Dir out = direction_to(0, 0, from_x, from_z);
        constexpr std::array<std::string_view, 4> kNames{"North Gate", "East Gate", "South Gate", "West Gate"};
        const std::string gate_name(kNames[static_cast<std::size_t>(out)]);
        const Crest arms = crest(names::at(seed_, 0, 0, 0));
        const int ground = plan_.ground(static_cast<int>(at->x), static_cast<int>(at->z));
        const Dir along = turn(out, 1);
        for (const int side : {-1, 1}) {
            for (const Dir faces : {out, opposite(out)}) {
                // From far outside towards the wall: the first cell with a wall behind it.
                bool done = false;
                for (int away = 14; away >= 0 && !done; --away) {
                    for (int off = road.width / 2 + 2; off <= road.width / 2 + 5 && !done; ++off) {
                        const int x = static_cast<int>(at->x) + dx(faces) * away + dx(along) * side * off, z = static_cast<int>(at->z) + dz(faces) * away + dz(along) * side * off;
                        done = Map<int>::inside(x, z) && plan_.wall_distance(x, z) < 12 && hang_banner(w_, x, ground + 6, z, faces, arms.cloth, arms.patterns);
                    }
                }
            }
        }
        // Greetings on a post beside the road, before the gate and behind it.
        for (const Dir faces : {out, opposite(out)}) {
            const bool arriving = faces == out;
            for (int away = 9; away <= 26; ++away) {
                const int off = road.width / 2 + 2;
                const int x = static_cast<int>(at->x) + dx(faces) * away + dx(right_of_reader(faces)) * kKerbSide * off, z = static_cast<int>(at->z) + dz(faces) * away + dz(right_of_reader(faces)) * kKerbSide * off;
                if (!Map<int>::inside(x, z) || plan_.use(x, z) == Use::lot) {
                    continue;
                }
                if (stand_sign(w_, x, plan_.ground(x, z) + 1, z, faces, arriving ? Lines{"Welcome to", name_, gate_name, "Leave carts here"} : Lines{gate_name, "Safe travels!", "Shut the gate", "behind you"},
                               {"dark_oak", Dye::white, true})) {
                    break;
                }
            }
        }
    }

    void market() {
        const auto middle = [](const Rect& r) { return Point{(r.x0 + r.x1) / 2.0, (r.z0 + r.z1) / 2.0}; };
        const Point m = plan_.market, castle = middle(plan_.castle), minster = middle(plan_.cathedral);
        constexpr Point kHarbour{256, 430};
        std::vector<Direction> directions;
        const auto add = [&](std::string text, Point to) { directions.push_back({direction_to(m.x, m.z, to.x, to.z), std::move(text), static_cast<int>(std::hypot(to.x - m.x, to.z - m.z))}); };
        add("Castle", castle);
        add("Minster", minster);
        add("Harbour", kHarbour);
        for (const int g : plan_.gates) {
            const auto& samples = plan_.roads[static_cast<std::size_t>(g)].samples;
            const auto at = std::ranges::min_element(samples, {}, [&](const RoadSample& s) {
                const int x = static_cast<int>(s.x), z = static_cast<int>(s.z);
                return Map<int>::inside(x, z) ? plan_.wall_distance(x, z) : 1e6f;
            });
            if (at == samples.end()) {
                continue;
            }
            const Dir way = direction_to(256, 300, at->x, at->z);
            constexpr std::array<std::string_view, 4> kNames{"North Gate", "East Gate", "South Gate", "West Gate"};
            const std::string text(kNames[static_cast<std::size_t>(way)]);
            if (std::ranges::none_of(directions, [&](const Direction& d) { return d.text == text; }) && directions.size() < 8) {
                add(text, {at->x, at->z});
            }
        }
        const int y = plan_.ground(static_cast<int>(m.x), static_cast<int>(m.z)) + 1;
        const std::uint64_t place = names::at(seed_, 0, 1, 0);
        bool post = false, history = false;
        for (int ring = 10; ring <= 30 && !(post && history); ++ring) {
            for (int step = 0; step < 24; ++step) {
                const double angle = step * 0.2618;
                const int x = static_cast<int>(m.x + std::cos(angle) * ring), z = static_cast<int>(m.z + std::sin(angle) * ring);
                if (!Map<int>::inside(x, z) || plan_.use(x, z) != Use::plaza) {
                    continue;
                }
                if (!post) {
                    post = finger_post(w_, x, y, z, directions);
                } else if (!history && step % 6 == 3) {
                    history = book(w_, x, y, z, direction_to(x, z, m.x, m.z), town_history(place, name_));
                }
            }
        }
    }

    World& w_;
    const CityPlan& plan_;
    std::uint64_t seed_;
    std::string name_;
};

}  // namespace

void label_capital(World& world, const CityPlan& plan, std::uint64_t world_seed) { CapitalLabels(world, plan, names::seed_of(world_seed)).run(); }
