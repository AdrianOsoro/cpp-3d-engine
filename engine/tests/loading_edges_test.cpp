// What loading does where nothing is: regions that are let go beyond the edge of the world, and patterns that do not fit together.
#include <algorithm>
#include <cstdlib>
#include <print>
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

// Flat stone without an end.
class Plain : public Nothing {
public:
    std::optional<Region> load(int x, int z) override {
        Region region;
        region.low = {x * 512, -32, z * 512};
        region.high = {x * 512 + 512, 32, z * 512 + 512};
        region.names = {"nothing", "stone"};
        Cells stone;
        stone.fill(1);
        const Box3 box = region.box();
        for (std::size_t i = 0; i < box.size(); ++i) {
            region.sections.push_back(box.place(i).y < 0 ? PackedSection::pack(stone) : PackedSection());
        }
        return region;
    }
    std::vector<Look> looks_of(std::span<const std::string> names) override {
        std::vector<Look> looks(names.size());
        for (std::size_t i = 0; i < names.size(); ++i) {
            looks[i].empty = names[i] == "nothing";
        }
        return looks;
    }
};

class Blind : public Painter {
public:
    std::vector<Patterns> patterns;
    std::size_t bytes = 0;  // of all meshes that came
    void use_materials(std::span<const Material>) override {}
    void use_patterns(const Patterns& now) override { patterns.push_back(now); }
    MeshHandle keep(const Mesh& mesh) override {
        bytes += mesh.vertices.size() * sizeof(Vertex) + mesh.shading.words().size_bytes() + sizeof(Mesh);  // as the loader counts them
        return {};
    }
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

// The most that the painter gets in one frame: at first, and then on the way to somewhere else.
std::pair<std::size_t, std::size_t> most_in_a_frame(std::size_t upload) {
    Plain world;
    Blind painter;
    Errands errands(0);
    LoadRules rules = small_rules();
    rules.upload_a_frame = upload;
    rules.errands = 32;
    WorldLoader loader(world, painter, errands, rules);
    std::vector<DrawItem> seen;
    const auto most = [&](Place eye) {
        std::size_t out = 0;
        for (int quiet = 0; quiet < 50;) {
            const std::size_t before = painter.bytes;
            loader.update(eye, {});
            out = std::max(out, painter.bytes - before);
            loader.choose(Camera::looking(eye, {eye.x + 100, 25, eye.z}, 80, 160, 90), seen);  // this also finds out what is missing
            bool worked = false;
            while (errands.run_one()) {
                worked = true;
            }
            quiet = worked || !loader.state().all_there() ? 0 : quiet + 1;
        }
        return out;
    };
    const std::size_t at_first = most({100, 30, 100});
    return {at_first, most({3000, 30, 100})};
}

// Until everything has been there once the painter gets more at once, and never again after that.
void test_more_at_start() {
    const auto [column, later_column] = most_in_a_frame(1);  // one at a time
    CHECK(column > 0);
    const std::size_t upload = 3 * std::max(column, later_column);
    const auto [at_first, later] = most_in_a_frame(upload);
    std::println("columns of {} and {} bytes; with {} a frame up to {} came at first and {} later", column, later_column, upload, at_first, later);
    CHECK(later > later_column && later <= upload && at_first > 2 * later && at_first <= 4 * upload);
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
    test_more_at_start();
    test_patterns_that_do_not_fit();
    test_largest_only();
}
