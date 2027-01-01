// A snapshot owns what it shows, refuses what cannot be shown, asks the heap for nothing once it is warm, and is exact far from the middle of the world.
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/measure/heap_count.hpp"
#include "engine/render/from_eye.hpp"
#include "engine/render/probe_light.hpp"
#include "engine/render/renderer.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/render/surface_material.hpp"
#include "engine/render/view.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/packed_texture.hpp"

using namespace engine;

namespace {

constexpr float kNone = std::numeric_limits<float>::quiet_NaN(), kEndless = std::numeric_limits<float>::infinity();

Placement bone_of(std::uint32_t i) { return placement(Local{{static_cast<float>(i), 1, 2}, {}}); }
Instance thing_of(std::uint32_t i) {
    return {.at = {i * 0.5, 1, -2.0 * i}, .turn = turn_about({0, 1, 0}, static_cast<float>(i) * 0.1F), .size = {1, 2, 0.5F}, .mesh = MeshId{i % 7 + 1}, .material = MaterialId{i % 5 + 1},
            .id = InstanceId{i + 1}, .part = i % 3, .only_shadow = i % 4 == 0, .no_shadow = i % 4 == 1, .surrounds = i % 4 == 2, .stays = i % 6};
}

void fill(Snapshot& snapshot, std::uint32_t count, std::vector<Placement>& bones) {
    for (std::uint32_t i = 0; i < count; ++i) {
        Instance thing = thing_of(i);
        bones.clear();
        for (std::uint32_t bone = 0; bone < i % 3; ++bone) {
            bones.push_back(bone_of(i + bone));
        }
        thing.bones = bones;
        CHECK(snapshot.add(thing));
    }
    CHECK(snapshot.add(Lamp{.at = {1, 2, 3}, .light = {4, 5, 6}, .reach = 7}));
    CHECK(snapshot.add(Puff{.at = {3, 2, 1}, .size = 2}));
    CHECK(snapshot.add(WaterSurface{.corner = {9, 0, 9}, .along = {0, 0, 5}, .across = {5, 0, 0}, .water = 2}));
    CHECK(snapshot.mirror_around({.from = {0, 1, 0}, .low = {-1, 0, -1}, .high = {1, 2, 1}}));
}

void test_owns_all() {
    constexpr std::uint32_t kCount = 1000;
    Snapshot snapshot;
    {
        auto bones = std::make_unique<std::vector<Placement>>();
        fill(snapshot, kCount, *bones);
        std::vector<Probe> probes(8);
        probes[5].counts = 1;
        snapshot.probes = std::make_shared<const ProbeLight>(LightProbes{.box = {.low = {1, 2, 3}, .counts = {2, 2, 2}, .apart = 3}, .probes = probes});
        Daylight day;
        day.exposure = 3;
        snapshot.day = std::make_shared<const Daylight>(day);
        std::ranges::fill(*bones, Placement{{}});  // and then they are gone
        std::ranges::fill(probes, Probe{});
    }
    CHECK(snapshot.size() == kCount);
    for (std::uint32_t i = 0; i < kCount; ++i) {
        const Instance was = thing_of(i);
        CHECK(snapshot.places()[i] == was.at && snapshot.turns()[i] == was.turn && snapshot.sizes()[i] == was.size);
        CHECK(snapshot.meshes()[i] == was.mesh && snapshot.materials()[i] == was.material && snapshot.ids()[i] == was.id && snapshot.parts()[i] == was.part);
        CHECK((snapshot.flags()[i] == Snapshot::Flags{was.only_shadow, was.no_shadow, was.surrounds}) && snapshot.stays()[i] == was.stays);
        const auto bones = snapshot.bones_of(i);
        CHECK(bones.size() == i % 3);
        for (std::uint32_t bone = 0; bone < bones.size(); ++bone) {
            CHECK(bones[bone] == bone_of(i + bone));
        }
    }
    CHECK(snapshot.lamps().size() == 1 && snapshot.lamps()[0].light == Vec3(4, 5, 6) && snapshot.puffs().size() == 1 && snapshot.puffs()[0].size == 2);
    CHECK(snapshot.waters().size() == 1 && snapshot.waters()[0].water == 2 && snapshot.mirror_box()->high == Place(1, 2, 1));
    CHECK(snapshot.probes->all().probes.size() == 8 && snapshot.probes->all().probes[5].counts == 1 && snapshot.probes->all().box.apart == 3 && snapshot.day->exposure == 3);

    const Snapshot copy = snapshot;  // a picture to draw again later
    snapshot.clear();
    CHECK(snapshot.size() == 0 && snapshot.places().empty() && snapshot.bones().empty() && snapshot.lamps().empty() && snapshot.puffs().empty() && snapshot.waters().empty());
    CHECK(!snapshot.mirror_box() && !snapshot.day && !snapshot.probes);
    CHECK(copy.size() == kCount && copy.places()[7] == thing_of(7).at && copy.bones_of(5).size() == 2);
}

void test_warm_adding() {
    constexpr std::uint32_t kCount = 10'000;
    std::vector<Placement> bones;
    Snapshot snapshot;
    heap::Meter meter;
    fill(snapshot, kCount, bones);
    CHECK(meter.next_frame().asked < 400);  // it grows by doubling, and so not once for each
    for (int picture = 0; picture < 3; ++picture) {
        snapshot.clear();
        fill(snapshot, kCount, bones);
        CHECK(meter.next_frame().asked == 0);
    }
    Snapshot ready;
    ready.reserve(kCount, kCount);
    ready.reserve(5);  // less than there is: nothing happens
    meter.next_frame();
    for (std::uint32_t i = 0; i < kCount; ++i) {
        ready.add(thing_of(i));
    }
    CHECK(meter.next_frame().asked == 0 && ready.size() == kCount);
}

void test_refuses() {
    Snapshot snapshot;
    const auto refused = [&](auto change) {
        Instance thing = thing_of(1);
        change(thing);
        return !snapshot.add(thing);
    };
    for (const float bad : {kNone, kEndless, -kEndless}) {
        CHECK(refused([&](Instance& t) { t.at.x = static_cast<double>(bad); }) && refused([&](Instance& t) { t.at.z = static_cast<double>(bad); }));
        CHECK(refused([&](Instance& t) { t.turn.w = bad; }) && refused([&](Instance& t) { t.size.y = bad; }));
        const std::array<Placement, 2> bones{Placement{}, Placement{{1, 0, 0, 0, 0, 1, 0, bad, 0, 0, 1, 0}}};
        CHECK(refused([&](Instance& t) { t.bones = bones; }));
        CHECK(!snapshot.add(Lamp{.at = {}, .light = {0, bad, 0}}) && !snapshot.add(Lamp{.at = {0, static_cast<double>(bad), 0}, .light = {}}) && !snapshot.add(Lamp{.at = {}, .light = {}, .reach = bad}));
        CHECK(!snapshot.add(Puff{.at = {}, .size = bad}) && !snapshot.add(Puff{.at = {}, .along = {bad, 0, 0}}));
        CHECK(!snapshot.add(WaterSurface{.corner = {}, .along = {bad, 0, 0}, .across = {0, 0, 1}}) && !snapshot.mirror_around({.from = {}, .low = {static_cast<double>(bad), 0, 0}, .high = {}}));
    }
    CHECK(refused([](Instance& t) { t.mesh = {}; }));
    CHECK(refused([](Instance& t) { t.turn = {0, 0, 0, 0}; }) && refused([](Instance& t) { t.turn = {1, 1, 1, 1}; }));
    CHECK(refused([](Instance& t) { t.size.x = 0; }) && refused([](Instance& t) { t.size.x = -1; }));
    CHECK(refused([](Instance& t) { t.at.y = 1.1 * kFarthestPlace; }));
    CHECK(!snapshot.add(WaterSurface{.corner = {}, .along = {1, 0, 0}, .across = {0, 0, 1}, .water = 0}) && !snapshot.add(WaterSurface{.corner = {}, .along = {1, 0, 0}, .across = {0, 0, 1}, .water = kMostWaters + 1}));
    CHECK(snapshot.size() == 0 && snapshot.bones().empty() && snapshot.lamps().empty() && snapshot.puffs().empty() && snapshot.waters().empty() && !snapshot.mirror_box());
    CHECK(!refused([](Instance& t) { t.material = {}; }) && !refused([](Instance& t) { t.at.y = kFarthestPlace; }));
    CHECK(throws<std::length_error>([&] { snapshot.reserve(std::size_t{1} << 32); }) && snapshot.size() == 2);
    CHECK(snapshot.add(thing_of(3)) && snapshot.places()[2] == thing_of(3).at);
}

// Against the same sums in doubles throughout.
void test_far_from_the_middle() {
    Dice dice;
    const auto part = [&] { return dice.next(2'000'001) * 1e-6 - 1; };  // -1 to 1
    double worst = 0;
    for (const double far : {0.0, 1e6}) {
        const Place eye{far + 0.123456789, 1.7, -far - 0.987654321};
        Snapshot snapshot;
        std::vector<std::uint32_t> which;
        for (std::uint32_t i = 0; i < 2000; ++i) {
            const Vec3 axis = unit({static_cast<float>(part()), static_cast<float>(part()), 1.5F});
            which.push_back(i);
            CHECK(snapshot.add({.at = {eye.x + 100 * part(), eye.y + 100 * part(), eye.z + 100 * part()}, .turn = turn_about(axis, static_cast<float>(3 * part())), .size = {0.5F, 1, 2}, .mesh = MeshId{1}}));
        }
        std::vector<Placement> placed(which.size());
        from_eye(snapshot, which, eye, placed);
        for (const std::uint32_t i : which) {
            const Place at = snapshot.places()[i];
            const Quat q = snapshot.turns()[i];
            CHECK(placed[i] == sized(placement(Transform{at, q}, eye), snapshot.sizes()[i]));  // as it is done today
            const double v[3]{1.0 * 0.5, -1.0, 1.0 * 2};  // the corner (1, -1, 1), as large as it is made
            const double x = static_cast<double>(q.x), y = static_cast<double>(q.y), z = static_cast<double>(q.z), w = static_cast<double>(q.w);
            const double turned_x = (1 - 2 * (y * y + z * z)) * v[0] + 2 * (x * y - z * w) * v[1] + 2 * (x * z + y * w) * v[2];
            const double turned_y = 2 * (x * y + z * w) * v[0] + (1 - 2 * (x * x + z * z)) * v[1] + 2 * (y * z - x * w) * v[2];
            const double turned_z = 2 * (x * z - y * w) * v[0] + 2 * (y * z + x * w) * v[1] + (1 - 2 * (x * x + y * y)) * v[2];
            const Vec3 is = placed[i].put({1, -1, 1});
            worst = std::max({worst, std::abs(at.x - eye.x + turned_x - static_cast<double>(is.x)), std::abs(at.y - eye.y + turned_y - static_cast<double>(is.y)),
                              std::abs(at.z - eye.z + turned_z - static_cast<double>(is.z))});
        }
    }
    std::println("1,000 km from the middle, a corner up to 100 m from the eye is off by {:.4f} mm at most", worst * 1000);
    CHECK(worst < 1e-3);
}

// Where a number does not fit, a static_assert would not compile if what happens were not defined.
constexpr bool same_metres(double at, std::int32_t wanted) { return whole_metres({at, -at, 0}, 7) == std::array<std::int32_t, 4>{wanted, static_cast<std::int32_t>(-std::int64_t{wanted}), 0, 7}; }
static_assert(same_metres(0, 0) && same_metres(204800, 204800) && same_metres(2147483647, 2147483647) && same_metres(-2147483647, -2147483647));
static_assert(same_metres(4294967296.0 + 5, 5) && same_metres(3e9, 3'000'000'000 - 4'294'967'296) && same_metres(kFarthestPlace, -727379968));

void test_materials_and_views() {
    SurfaceMaterials materials;
    const MaterialId oak = materials.add({.surface = {.red = 0.5F}, .colour = TextureId{3}});
    CHECK(materials.find(oak)->surface.red == 0.5F && materials.find(oak)->colour == TextureId{3} && materials.find(oak)->relief == TextureId{});
    CHECK(materials.remove(oak) && !materials.remove(oak));
    const MaterialId steel = materials.add({.surface = {.metal = 1}});
    CHECK(steel != oak && materials.find(oak) == nullptr && materials.find(steel) != nullptr && materials.find({}) == nullptr);

    must_fit(SurfaceMaterial{});
    must_fit(SurfaceMaterial{.surface = {.shines = {50, 20, 0}}});
    for (const float bad : {kNone, kEndless, -0.1F}) {
        CHECK(throws<std::invalid_argument>([&] { must_fit(SurfaceMaterial{.surface = {.green = bad}}); }));
        CHECK(throws<std::invalid_argument>([&] { must_fit(SurfaceMaterial{.surface = {.shines = {0, 0, bad}}}); }));
        CHECK(throws<std::invalid_argument>([&] { must_fit(SurfaceMaterial{.surface = {.holes = bad}}); }));
    }
    CHECK(throws<std::invalid_argument>([] { must_fit(SurfaceMaterial{.surface = {.metal = 1.5F}}); }));

    const View good{.id = ViewId{1}, .camera = Camera::looking({0, 2, 0}, {5, 1, 5}, 70, 640, 400), .width = 640, .height = 400, .exposure = EyeRules{}};
    CHECK(can_draw(good));
    const auto refused = [&](auto change) {
        View view = good;
        change(view);
        return !can_draw(view);
    };
    CHECK(refused([](View& v) { v.width = 0; }) && refused([](View& v) { v.height = -1; }) && refused([](View& v) { v.width = kMostTextureEdge + 1; }));
    CHECK(refused([](View& v) { v.camera.eye.x = static_cast<double>(kNone); }) && refused([](View& v) { v.camera.forward = {}; }) && refused([](View& v) { v.camera.up.y = kEndless; }));
    CHECK(refused([](View& v) { v.camera.half_width = 0; }) && refused([](View& v) { v.camera.nearest = kNone; }));
}

// Whether somebody can fulfil it: only what it must have, and keep() and change() are told apart by what they get.
class Counter final : public Renderer {
public:
    MeshId keep(const Shape& mesh) override { must_fit(mesh); return meshes_.add(mesh.corners.size()); }
    void change(MeshId, std::span<const ShapeCorner>) override {}
    void forget(MeshId mesh) override { meshes_.remove(mesh); }
    MaterialId keep(const SurfaceMaterial& material) override { must_fit(material); return materials_.add(material); }
    void change(MaterialId material, const SurfaceMaterial& to) override { *materials_.find(material) = to; }
    void forget(MaterialId material) override { materials_.remove(material); }
    TextureId keep(const Image& colours) override { must_fit(colours); return textures_.add(1); }
    TextureId keep(const Relief& relief) override { must_fit(relief); return textures_.add(2); }
    TextureId keep(const NumberImage& numbers) override { must_fit(numbers); return textures_.add(3); }
    TextureId keep(const PackedTexture& packed) override { must_fit(packed); return textures_.add(4); }
    void change(TextureId, const Image&) override {}
    void change(TextureId, const Relief&) override {}
    void change(TextureId, const NumberImage&) override {}
    void change(TextureId, const PackedTexture&) override {}
    void forget(TextureId texture) override { textures_.remove(texture); }
    void use_waters(std::span<const Water> waters) override { sorts = waters.size(); }
    void use_patterns(const Patterns& patterns) override { sorts += patterns.images.size(); }
    void draw(const Snapshot& snapshot, std::span<const View> views) override {
        seconds = snapshot.seconds;
        for (const MeshId mesh : snapshot.meshes()) {
            drawn += meshes_.find(mesh) == nullptr ? 0 : views.size();
        }
    }
    void forget_view(ViewId) override {}
    std::size_t drawn = 0, sorts = 0;
    double seconds = 0;

private:
    Handles<MeshId, std::size_t> meshes_;
    SurfaceMaterials materials_;
    Handles<TextureId, int> textures_;
};

void test_renderer() {
    Counter counter;
    Renderer& renderer = counter;
    const MeshId round = renderer.keep(ball(8)), gone = renderer.keep(ball(8));
    const TextureId bark = renderer.keep(Image{.width = 1, .height = 1, .rgba = {1, 2, 3, 255}});
    const MaterialId oak = renderer.keep(SurfaceMaterial{.surface = {}, .colour = bark});
    renderer.change(oak, SurfaceMaterial{});
    renderer.forget(gone);
    Snapshot snapshot;
    snapshot.add({.at = {}, .mesh = round, .material = oak});
    snapshot.add({.at = {}, .mesh = gone, .material = oak});
    const std::array<View, 2> views{View{.id = ViewId{1}}, View{.id = ViewId{2}}};
    renderer.use_waters(std::array{Water{}, Water{}});
    renderer.use_patterns({.images = {Image{.width = 1, .height = 1, .rgba = {1, 2, 3, 255}}}, .reliefs = {}});
    snapshot.seconds = 1e6 + 0.25;
    renderer.draw(snapshot, views);
    renderer.forget_view(ViewId{2});
    CHECK(counter.drawn == 2);  // the mesh that is there, in both
    CHECK(counter.sorts == 3 && counter.seconds == 1e6 + 0.25);
    snapshot.clear();
    CHECK(snapshot.seconds == 0);
}

}  // namespace

int main() {
    test_owns_all();
    test_warm_adding();
    test_refuses();
    test_far_from_the_middle();
    test_materials_and_views();
    test_renderer();
}
