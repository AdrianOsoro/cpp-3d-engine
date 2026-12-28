// People at their posts, in regions as the generator makes them, with a stand-in for the server that knows every block.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <memory>
#include <numbers>
#include <print>
#include <set>
#include <string>

#include "check.hpp"
#include "country/region.hpp"
#include "detail/survey.hpp"
#include "life/life.hpp"

namespace {

using namespace jobs;

constexpr int kSeed = 1;

struct Town {
    RegionKey region;
    std::unique_ptr<World> world;
    std::shared_ptr<const Posts> posts;
    std::unique_ptr<Survey> survey;
};

Town make_town(int region_x, int region_z) {
    Town town{{region_x, region_z}, std::make_unique<World>(region_x, region_z), nullptr, nullptr};
    generate_region(*town.world, Atlas(kSeed), kSeed);
    town.posts = std::make_shared<const Posts>(town.world->posts());
    town.survey = std::make_unique<Survey>(*town.world);
    return town;
}

class Server {
public:
    explicit Server(const Town& town) : town_(town) {}

    Answers carry_out(const Orders& orders, const Viewer& viewer, double hour) {
        Answers answers;
        answers.viewers = {viewer};
        answers.hour = hour;
        for (const GroundQuestion& q : orders.questions) {
            answers.grounds.push_back(ground(q));
        }
        for (const ThingId id : orders.remove) {
            CHECK(things.erase(id) == 1);
        }
        const auto add = [&](ThingId id, const Spot& at) { CHECK(things.emplace(id, at).second); };
        for (const SpawnModel& m : orders.models) {
            add(m.id, m.at);
        }
        for (const SpawnMob& m : orders.mobs) {
            if (const auto ride = m.options.find("ride="); ride != std::string::npos) {
                CHECK(things.contains(static_cast<ThingId>(std::stoul(m.options.substr(ride + 5)))));
            }
            add(m.id, m.at);
        }
        for (const SpawnItem& i : orders.items) {
            add(i.id, i.at);
        }
        for (const Step& s : orders.steps) {
            CHECK(things.contains(s.id));
            if (s.id >= Staff::kFirstId) {
                longest_step = std::max(longest_step, std::hypot(things[s.id].x - s.to.x, things[s.id].z - s.to.z));
                ++staff_steps;
            }
            things[s.id] = s.to;
        }
        for (const Act& a : orders.acts) {
            CHECK(things.contains(a.id));
        }
        for (const Walk& w : orders.walks) {
            things[w.id] = w.to;
        }
        for (const ThingId id : orders.where) {
            answers.places.push_back({things.contains(id) ? Presence::there : Presence::gone, things.contains(id) ? things[id] : Spot{}});
        }
        answers.models.assign(orders.models.size(), true);
        answers.mobs.assign(orders.mobs.size(), true);
        answers.steps.assign(orders.steps.size(), true);
        answers.walks.assign(orders.walks.size(), true);
        answers.items.assign(orders.items.size(), true);
        return answers;
    }

    std::map<ThingId, Spot> things;
    double longest_step = 0;
    long staff_steps = 0;

private:
    // As the plugin finds it: the first block near y that carries, with two free ones above.
    Ground ground(const GroundQuestion& q) const {
        const World& w = *town_.world;
        if (!w.inside(q.x, bottom_y, q.z)) {
            return {GroundKind::not_loaded, 0, 0, false, ""};
        }
        const auto solid = [&](int y) { return town_.survey->is(q.x, y, q.z, Survey::kLow | Survey::kHigh); };
        if (q.reach == 0) {
            int y = top_y - 3;
            while (y > bottom_y && !solid(y)) {
                --y;
            }
            return {GroundKind::ground, static_cast<float>(y + 1), 0, true, "stone"};
        }
        for (int away = 0; away <= q.reach; ++away) {
            for (const int y : {q.y + away - 1, q.y - away - 1}) {
                if (y > bottom_y && y < top_y - 3 && solid(y) && !solid(y + 1) && !solid(y + 2)) {
                    const bool half = !town_.survey->is(q.x, y, q.z, Survey::kHigh) && !town_.survey->is(q.x, y, q.z, Survey::kStair);
                    return {GroundKind::ground, static_cast<float>(half ? y + 0.5 : y + 1), 0, true, "stone"};
                }
            }
        }
        return {GroundKind::none, 0, 0, false, ""};
    }

    const Town& town_;
};

struct Visit {
    const char* name;
    double x, z;  // in the region
    double hour;
    int least, most;  // staff round the player in the end
};

void town_is_at_work(const Town& town, const Visit& visit) {
    Life life(kSeed), twin(kSeed);
    life.learn(town.region, town.posts);
    twin.learn(town.region, town.posts);
    Server server(town), other(town);
    const double x = town.world->x0() + visit.x, z = town.world->z0() + visit.z;
    const double y = life.network().atlas().ground(x, z) + 1;
    Answers answers, twin_answers;
    int popped = 0, together = 0, in_walls = 0, on_road = 0, most = 0, walking = 0;
    long samples = 0;
    std::set<ThingId> known;
    std::map<ThingId, std::pair<Spot, float>> before;
    const auto start = std::chrono::steady_clock::now();
    constexpr int kSteps = 2400;
    double slowest = 0;
    for (int i = 0; i < kSteps; ++i) {
        // The player looks round slowly.
        const Viewer viewer{"walker", {x, y, z}, static_cast<float>(i / 1200.0 * 360), 0};
        const auto begin = std::chrono::steady_clock::now();
        const Orders orders = life.step(answers);
        slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count());
        const Orders same = twin.step(twin_answers);
        CHECK(orders.mobs.size() == same.mobs.size() && orders.steps.size() == same.steps.size() && orders.acts.size() == same.acts.size());
        answers = server.carry_out(orders, viewer, visit.hour);
        twin_answers = other.carry_out(same, viewer, visit.hour);
        const auto& people = life.staff().everyone();
        if (i < 60 && i % 10 == 2) std::println("DBG {} people {} questions {} first {} unknown {}", i, people.size(), orders.questions.size(), orders.questions.empty() ? 0 : orders.questions.back().y, life.staff().unknown().size());
        most = std::max(most, life.staff().people_near(viewer.at, 80));
        constexpr int kSettled = 100;
        for (const Staff::Person& p : people) {
            const bool is_new = known.insert(p.id).second;
            if (is_new && i > kSettled) {
                const double away = std::hypot(p.at.x - x, p.at.z - z), yaw = viewer.yaw * std::numbers::pi / 180;
                const double facing = (-std::sin(yaw) * (p.at.x - x) + std::cos(yaw) * (p.at.z - z)) / away;
                popped += away < 55 && facing > 0.4 ? 1 : 0;
            }
        }
        if (i % 10 != 0) {
            continue;
        }
        for (std::size_t a = 0; a < people.size(); ++a) {
            const Staff::Person& p = people[a];
            ++samples;
            walking += p.path.points.empty() ? 0 : 1;
            const int bx = static_cast<int>(std::floor(p.at.x)), bz = static_cast<int>(std::floor(p.at.z));
            if (!p.seated && !town.survey->can_stand(bx, Survey::half_of(p.at.y), bz) && town.survey->feet_near(bx, Survey::half_of(p.at.y), bz, 2, false) == 0) {
                const Post* post = life.staff().post_of(p);
                if (++in_walls <= 5 && post != nullptr) {
                    std::println("  {} in a wall at {:.1f} {:.1f} {:.1f}, state {}", name_of(post->role), p.at.x, p.at.y, p.at.z, static_cast<int>(p.state));
                }
            }
            for (std::size_t b = a + 1; b < people.size(); ++b) {
                together += people[b].path.points.empty() && p.path.points.empty() && std::abs(people[b].at.y - p.at.y) < 1.5 && std::hypot(people[b].at.x - p.at.x, people[b].at.z - p.at.z) < 0.6 ? 1 : 0;
            }
        }
    }
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const int staff = life.staff().people_near({x, y, z}, 80), others = life.people_near({x, y, z}, 80);
    std::println("{} at {}: {} at their posts and {} others within 80 blocks (at most {} at posts), {:.0f}% of them walking, {} popped up in view, {} together, {} in walls, longest step {:.2f}, {:.1f} moves a step, slowest step {:.1f} ms, both runs {:.1f} s",
                 visit.name, visit.hour, staff, others, most, samples == 0 ? 0.0 : 100.0 * walking / static_cast<double>(samples), popped, together, in_walls, server.longest_step,
                 static_cast<double>(server.staff_steps) / kSteps, slowest, seconds);
    std::print("  ");
    for (const auto& [role, count] : life.staff().roles_near({x, y, z}, 80)) {
        std::print("{} {}, ", count, role);
    }
    std::println("");
    CHECK(staff >= visit.least && staff <= visit.most);
    CHECK(staff + others <= life.limits().people + 12);
    CHECK(popped == 0);
    CHECK(together == 0);
    CHECK(in_walls == 0);
    CHECK(server.longest_step < 0.6);
    static_cast<void>(on_road);
}

void rhythm() {
    for (int hour = 0; hour < 24; ++hour) {
        CHECK(day_rhythm(hour) > 0 && day_rhythm(hour) <= 1);
    }
    CHECK(day_rhythm(3) < 0.2 && day_rhythm(13) == 1);
}

}  // namespace

int main() {
    rhythm();
    const Town city = make_town(2, 0);
    town_is_at_work(city, {"city street", 243, 270, 12.5, 90, 131});
    town_is_at_work(city, {"city street", 198, 262, 19, 80, 131});
    town_is_at_work(city, {"city street", 243, 270, 3, 0, 16});
    const Town capital = make_town(0, 0);
    town_is_at_work(capital, {"market", 240, 330, 12.5, 60, 80});
    town_is_at_work(capital, {"market", 240, 330, 0.2, 0, 26});
}
