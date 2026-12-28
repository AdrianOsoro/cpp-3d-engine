// The simulation against the blocks that are really built: does everyone walk on the ground, or through lamps and walls?
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <string>
#include <tuple>

#include "check.hpp"
#include "country/region.hpp"
#include "life/life.hpp"
#include "life/pets.hpp"
#include "validate/validate.hpp"

namespace {

// Answers questions about the ground from a generated region, and does as it is told otherwise.
class BuiltServer {
public:
    explicit BuiltServer(const World& world) : world_(world), walker_(world) {}

    // Half blocks above the bottom, or -1.
    int standing(double x, double y, double z, int reach_halves) const {
        const int bx = static_cast<int>(std::floor(x)), bz = static_cast<int>(std::floor(z)), at = static_cast<int>(std::lround(2 * (y - bottom_y)));
        for (int away = 0; away <= reach_halves; ++away) {
            for (const int half : {at + away, at - away}) {
                if (walker_.can_stand(bx, half, bz)) {
                    return half;
                }
            }
        }
        return -1;
    }

    Ground ground(const GroundQuestion& q) const {
        if (region_of(q.x, q.z) != region_of(world_.x0(), world_.z0())) {
            return {GroundKind::not_loaded, 0, 0, false, ""};
        }
        const int half = standing(q.x, q.y, q.z, 2 * (q.reach == 0 ? 60 : q.reach));
        if (half < 0) {
            return {};
        }
        const auto name = [&](int y) {
            const std::string& state = world_.state(world_.get(q.x, y, q.z));
            const auto colon = state.find(':');
            return state.substr(colon + 1, state.find('[') - colon - 1);
        };
        Ground g{GroundKind::ground, static_cast<float>(bottom_y + half / 2.0), 0, true, name(bottom_y + (half - 1) / 2)};
        for (int y = bottom_y + half / 2 + 2; y < top_y && g.open_sky; ++y) {
            g.open_sky = world_.get(q.x, y, q.z) == air;
        }
        return g;
    }

    Answers carry_out(const Orders& orders, const Viewer& viewer) {
        Answers answers;
        answers.viewers = {viewer};
        for (const GroundQuestion& q : orders.questions) {
            answers.grounds.push_back(ground(q));
        }
        answers.models.assign(orders.models.size(), true);
        answers.mobs.assign(orders.mobs.size(), true);
        answers.steps.assign(orders.steps.size(), true);
        for (const SpawnMob& mob : orders.mobs) {
            places_[mob.id] = mob.at;
        }
        for (const Walk& walk : orders.walks) {
            places_[walk.id] = walk.to;
            answers.walks.push_back(true);
        }
        for (const ThingId id : orders.where) {
            answers.places.push_back({Presence::there, places_[id]});
        }
        return answers;
    }

    std::string blocks_at(const Spot& p) const {
        std::string out;
        for (int dy = -1; dy <= 1; ++dy) {
            out += world_.state(world_.get(static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)) + dy, static_cast<int>(std::floor(p.z)))).substr(10) + " ";
        }
        return out;
    }

private:
    const World& world_;
    Walker walker_;
    std::map<ThingId, Spot> places_;
};

void feet_are_on_the_ground(const char* name, int region_x, int region_z, double x, double z, int least_people) {
    constexpr std::uint64_t kSeed = 1;
    const Atlas atlas(kSeed);
    World world(region_x, region_z);
    generate_region(world, atlas, kSeed);
    BuiltServer server(world);
    Life life(kSeed);
    Answers answers;
    const Viewer viewer{"someone", {x, atlas.ground(x, z) + 1, z}, 0, 0};
    answers.viewers = {viewer};
    struct Count {
        long steps = 0, wrong = 0;
    } strollers, idlers, dogs;
    std::map<std::tuple<std::string, int, int>, std::pair<int, Spot>> worst;
    const auto look = [&](Count& count, const char* who, const Spot& p) {
        if (region_of(p.x, p.z) != RegionKey{region_x, region_z}) {
            return;
        }
        ++count.steps;
        if (server.standing(p.x, p.y, p.z, 1) < 0) {
            ++count.wrong;
            auto& [times, where] = worst[{who, static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.z))}];
            ++times;
            where = p;
        }
    };
    for (int i = 0; i < 1500; ++i) {
        answers = server.carry_out(life.step(answers), viewer);
        for (const Passerby& w : life.walkers()) {
            look(strollers, "stroller", w.pose.at);
        }
        for (const Idler& w : life.idlers()) {
            look(idlers, "idler", w.at);
        }
        for (const auto& [owner, party] : dynamic_cast<const pets::Pets&>(*life.parts().front()).walked().parties()) {
            for (const pets::Walked& pet : party.pets) {
                if (pet.what.manner != pets::Manner::shoulder) {
                    look(dogs, "dog", pet.self.at);
                }
            }
        }
    }
    const auto share = [](const Count& c) { return c.steps == 0 ? 0 : 100.0 * static_cast<double>(c.wrong) / static_cast<double>(c.steps); };
    std::println("{}: {}", name, life.summary());
    std::println("    not on free ground: strollers {:.2f}% of {} steps, people in squares {:.2f}% of {}", share(strollers), strollers.steps, share(idlers), idlers.steps);
    std::println("    not on free ground: pets {:.2f}% of {}", share(dogs), dogs.steps);
    if (std::getenv("WHY") != nullptr) {
        std::vector<std::tuple<int, std::string, Spot>> list;
        for (const auto& [key, value] : worst) {
            list.emplace_back(value.first, std::get<0>(key), value.second);
        }
        std::ranges::sort(list, std::greater<>{}, [](const auto& entry) { return std::get<0>(entry); });
        for (std::size_t i = 0; i < std::min<std::size_t>(12, list.size()); ++i) {
            const auto& [times, who, p] = list[i];
            std::println("      {} times {} at {:.1f} {:.1f} {:.1f}: {}", times, who, p.x, p.y, p.z, server.blocks_at(p));
        }
    }
    CHECK(share(strollers) < 2);
    CHECK(share(idlers) < 1);
    CHECK(share(dogs) < 2);
    CHECK(life.people_near(viewer.at, 90) >= least_people);
}

}  // namespace

int main() {
    const Atlas atlas(1);
    const CitySite city = *atlas.city(2, 0);
    feet_are_on_the_ground("city centre", 2, 0, city.x + 10, city.z + 6, 200);
    feet_are_on_the_ground("city's edge", 2, 0, city.x + 180, city.z + 100, 60);
    feet_are_on_the_ground("the capital's market", 0, 0, 240, 322, 100);
}
