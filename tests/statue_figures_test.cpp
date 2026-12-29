// The figures of statues come when somebody is near, stay, go when nobody is, and come again after the server lost one.
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <print>
#include <set>

#include "check.hpp"
#include "life/life.hpp"
#include "life/real_roads.hpp"
#include "life/statue_figures.hpp"
#include "life/statues.hpp"

namespace {

// No roads and flat ground: nothing but the statues matters here.
struct Run {
    Life life{1, {}, std::make_shared<const RealRoads>("/no/tiles/here")};
    std::map<ThingId, SpawnModel> there;
    std::set<ThingId> lose;  // these are reported as gone
    bool refuse = false;     // the server cannot make them
    int pieces = 0;
    Answers answers;

    bool is_statue(const SpawnModel& m) const { return life.fleet().models[m.model].name.starts_with("statue:"); }
    void step(double x, double z, int steps = 1) {
        for (; steps > 0; --steps) {
            answers.viewers = {{"Visitor", {x, 12, z}, 0, 0}};
            const Orders orders = life.step(answers);
            answers = {};
            for (const ThingId id : orders.remove) {
                there.erase(id);
            }
            for (const SpawnModel& m : orders.models) {
                answers.models.push_back(!refuse || !is_statue(m));
                if (is_statue(m) && !refuse) {
                    CHECK(there.emplace(m.id, m).second);
                }
            }
            answers.mobs.assign(orders.mobs.size(), true);
            answers.steps.assign(orders.steps.size(), true);
            answers.walks.assign(orders.walks.size(), true);
            answers.places.assign(orders.where.size(), {});
            for (const GroundQuestion& q : orders.questions) {
                answers.grounds.push_back({GroundKind::ground, static_cast<float>(q.y), 0, true, "stone"});
            }
        }
    }
};

}  // namespace

int main() {
    const std::vector<Model> models = statue_models();
    std::size_t at = 0;
    for (const StatueFigure& f : statue_figures()) {
        std::size_t pieces = 0;
        for (int n = 1; n <= f.models; ++n, ++at) {
            CHECK(at < models.size() && models[at].name == std::string(f.model) + " " + std::to_string(n));
            CHECK(!models[at].parts.empty() && models[at].parts.size() <= 64);
            pieces += models[at].parts.size();
            for (const ModelPart& p : models[at].parts) {
                CHECK(p.width > 0 && p.height > 0 && p.length > 0 && std::isfinite(p.x + p.y + p.z));
                CHECK(std::abs(p.qx * p.qx + p.qy * p.qy + p.qz * p.qz + p.qw * p.qw - 1) < 1e-3);
            }
        }
        std::println("{}: {} pieces in {} models", f.name, pieces, f.models);
        CHECK(static_cast<int>(pieces) <= Statues::kMostPieces);
    }
    CHECK(at == models.size());

    Run run;
    run.step(-71, -239, 100);
    CHECK(run.there.size() == 2);  // Burke, and Wills
    const Spot place = run.there.begin()->second.at;
    CHECK(std::hypot(place.x + 71, place.z + 239) < 6);
    const auto first = run.there.begin()->first;
    run.step(-71, -239 - 78, 20);
    CHECK(run.there.size() == 2 && run.there.begin()->first == first);  // stays a little longer than it comes
    run.step(-71, -239 - 95, 20);
    CHECK(run.there.empty());
    run.step(-71, -239 - 78, 20);
    CHECK(run.there.empty());
    run.refuse = true;
    run.step(-71, -239, 20);
    CHECK(run.there.empty());
    run.refuse = false;
    run.step(-71, -239, 80);
    CHECK(run.there.size() == 2);
    run.step(15, -102, 60);
    CHECK(run.there.size() == 4);  // Flinders, his boat, two seamen
    std::println("statue figures: good");
    return 0;
}
