// What loading does where nothing is: regions that are let go beyond the edge of the world, and patterns that do not fit together.
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/view/world_loader.hpp"

using namespace engine;

namespace {

// A world without land, whose patterns a test may choose.
class Nothing : public WorldSource {
public:
    Patterns given;
    std::optional<Region> load(int, int) override { return std::nullopt; }
    std::string name_of_empty() override { return "nothing"; }
    std::vector<Look> looks_of(std::span<const std::string> names) override { return std::vector<Look>(names.size()); }
    std::vector<Material> materials() override { return std::vector<Material>(1); }
    Patterns patterns(Jobs&) override { return given; }
};

class Blind : public Painter {
public:
    std::vector<Patterns> patterns;
    void use_materials(std::span<const Material>) override {}
    void use_patterns(const Patterns& now) override { patterns.push_back(now); }
    MeshHandle keep(const Mesh&) override { return {}; }
    void forget(MeshHandle) override {}
    void draw(const Camera&, std::span<const DrawItem>) override {}
};

LoadRules small_rules() {
    LoadRules rules;
    rules.full_detail = 64;
    rules.view = 700;
    return rules;
}

void stay(WorldLoader& loader, Errands& errands, Place eye) {
    for (int i = 0; i < 100; ++i) {
        loader.update(eye, {});
        while (errands.run_one()) {
        }
    }
}

// As long as one knows that there is no land, none is waited for. Once that is forgotten, it is again.
void test_region_let_go() {
    Nothing world;
    Blind painter;
    Errands errands(0);
    WorldLoader loader(world, painter, errands, small_rules());
    constexpr Place kHere{100, 30, 100}, kFarAway{50'000, 30, 100};
    const Camera camera = Camera::looking(kHere, {200, 25, 100}, 80, 160, 90);
    std::vector<DrawItem> items;
    stay(loader, errands, kHere);
    loader.choose(camera, items);
    CHECK(items.empty() && loader.state().gaps == 0);
    loader.update(kFarAway, {});  // once: whatever arrives there later would have it looked at anew as well
    loader.choose(camera, items);
    CHECK(items.empty() && loader.state().gaps > 0);
}

Image grey() { return {2, 2, std::vector<std::uint8_t>(16, 128)}; }
Relief flat() { return {2, 2, std::vector<std::uint8_t>(16, 128)}; }

// Patterns that do not fit together are named as a problem, and the land is drawn in plain colours.
void test_patterns_that_do_not_fit() {
    for (const auto& [images, reliefs] : {std::pair{0, 1}, {1, 2}, {2, 1}, {0, 0}, {1, 0}, {2, 2}}) {
        Nothing world;
        world.given = {std::vector<Image>(static_cast<std::size_t>(images), grey()), std::vector<Relief>(static_cast<std::size_t>(reliefs), flat())};
        Blind painter;
        Errands errands(0);
        WorldLoader loader(world, painter, errands, small_rules());
        stay(loader, errands, {100, 30, 100});
        const bool fits = reliefs == 0 || reliefs == images;
        const auto& problems = loader.state().problems;
        CHECK(std::ranges::any_of(problems, [](const std::string& problem) { return problem.contains("a relief each"); }) == !fits);
        CHECK(painter.patterns.size() == 1 && painter.patterns[0].images.size() == static_cast<std::size_t>(fits ? images : 0));
    }
}

// A painter that has no use for the smaller ones gets the largest of each.
void test_largest_only() {
    Jobs alone(1);
    Blind painter;
    Image other = grey();
    other.rgba[5] = 7;
    Relief steep = flat();
    steep.points[6] = 9;
    PatternLevels all = with_smaller_ones(Patterns{{grey(), other}, {flat(), steep}}, alone);
    CHECK(all.images[0].size() == 2);
    painter.use_ready_patterns(all);
    CHECK(painter.patterns.size() == 1 && painter.patterns[0].images.size() == 2 && painter.patterns[0].reliefs.size() == 2);
    CHECK(painter.patterns[0].images[1].rgba == other.rgba && painter.patterns[0].reliefs[1].points == steep.points);
    all.reliefs[1].clear();
    CHECK(throws<std::invalid_argument>([&] { painter.use_ready_patterns(all); }));
    all.images[0].clear();
    CHECK(throws<std::invalid_argument>([&] { painter.use_ready_patterns(all); }));
    CHECK(painter.patterns.size() == 1);
}

}  // namespace

int main() {
    test_region_let_go();
    test_patterns_that_do_not_fit();
    test_largest_only();
}
