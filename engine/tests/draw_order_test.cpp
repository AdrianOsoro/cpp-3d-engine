// The order of drawing against a slow simple one, and the same whichever way the things were added.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <print>
#include <tuple>
#include <utility>
#include <vector>

#include "engine/measure/heap_count.hpp"
#include "engine/render/order.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

struct Scene {
    SurfaceMaterials materials;
    std::vector<MaterialId> material;
    std::vector<Instance> things;
    std::array<Placement, 3> bones{placement(Local{{1, 0, 0}, {}}), placement(Local{{2, 0, 0}, {}}), placement(Local{{3, 0, 0}, {}})};
};

constexpr std::uint32_t kGlass = 1, kLeaf = 2;

Scene some_scene(std::uint32_t count, bool large_numbers) {
    Scene scene;
    for (std::uint32_t i = 0; i < 40; ++i) {
        scene.material.push_back(scene.materials.add({.surface = {.clear = i % 5 == kGlass || i % 5 == kLeaf ? 0.9F : 0.0F, .holes = i % 5 == kLeaf ? 0.5F : 0.0F}}));
    }
    scene.materials.remove(scene.material.back());
    scene.material.back() = scene.materials.add({});  // in the same place, so that only the upper bits of its id are others
    scene.material.front() = {};
    Dice dice;
    for (std::uint32_t i = 0; i < count; ++i) {
        Instance thing{.at = {dice.next(8) * 1.0, dice.next(4) * 0.5, dice.next(4) * -1.0}, .size = {1, 1, dice.next(2) == 0 ? 1.0F : 2.0F}, .mesh = MeshId{(dice.next(3) + 1) << 20 | dice.next(6)},
                       .material = scene.material[dice.next(40)]};
        thing.only_shadow = dice.next(8) == 0;
        thing.no_shadow = dice.next(8) == 0;
        thing.surrounds = dice.next(8) == 0;
        thing.shown_to = dice.next(4) == 0 ? static_cast<ViewMask>(1U << dice.next(3)) : kEveryView;
        if (dice.next(2) == 0) {  // ids repeat: fewer of them than things
            thing.id = InstanceId{large_numbers ? std::uint64_t{dice.next(60)} << 57 | dice.next(40) : dice.next(count / 2) + 1};
            thing.part = large_numbers ? dice.next(3) << 30 : dice.next(3);
        }
        if (dice.next(4) == 0) {
            thing.bones = std::span(scene.bones).subspan(0, dice.next(3) + 1);
        } else if (dice.next(2) == 0) {
            thing.stays = dice.next(3) + 1;
        }
        scene.things.push_back(thing);
        if (i % 10 == 0) {  // the same once more, id and all, and sometimes even in the same place
            scene.things.push_back(thing);
            scene.things.back().at.x += dice.next(3) * 1.0;
        }
    }
    return scene;
}

using Said = std::tuple<std::array<std::uint64_t, 3>, std::array<float, 4>, std::array<float, 3>, std::uint64_t, std::vector<float>>;
struct Seen {  // all that there is to know of one
    std::array<bool, 8> needs{};
    ViewMask shown_to = kEveryView;
    std::uint32_t material = 0, mesh = 0;
    std::uint64_t id = 0;
    std::uint32_t part = 0;
    Said rest;
    auto first() const { return std::tuple(needs, shown_to, material, mesh, id, part); }
    friend bool operator==(const Seen&, const Seen&) = default;
};
Seen seen(const Snapshot& s, const SurfaceMaterials& materials, std::uint32_t i) {
    const SurfaceMaterial* const found = materials.find(s.materials()[i]);
    const Surface surface = found == nullptr ? Surface{} : found->surface;
    const bool bent = !s.bones_of(i).empty();
    std::vector<float> bones;
    for (const Placement& bone : s.bones_of(i)) {
        bones.insert(bones.end(), bone.m.begin(), bone.m.end());
    }
    const Snapshot::Flags flags = s.flags()[i];
    return {.needs = {surface.clear > 0 && surface.holes == 0, surface.holes > 0, bent, s.ids()[i] != InstanceId{}, flags.only_shadow, flags.no_shadow, flags.surrounds, s.stays()[i] != 0 && !bent},
            .shown_to = flags.shown_to, .material = static_cast<std::uint32_t>(s.materials()[i]), .mesh = static_cast<std::uint32_t>(s.meshes()[i]), .id = static_cast<std::uint64_t>(s.ids()[i]), .part = s.parts()[i],
            .rest = {std::bit_cast<std::array<std::uint64_t, 3>>(s.places()[i]), std::bit_cast<std::array<float, 4>>(s.turns()[i]), std::bit_cast<std::array<float, 3>>(s.sizes()[i]), s.stays()[i], bones}};
}

std::array<bool, 8> listed(const DrawNeeds& n) { return {n.clear, n.holed, n.bent, n.moves, n.only_shadow, n.no_shadow, n.surrounds, n.stays}; }

// What is drawn, one after another, once everything that order() promises of one list has been looked at.
std::vector<Seen> checked(const Snapshot& snapshot, const SurfaceMaterials& materials, const DrawOrder& drawn) {
    std::vector<Seen> all;
    std::vector<bool> there(snapshot.size());
    for (const std::uint32_t i : drawn.instances) {
        CHECK(i < snapshot.size() && !there[i]);
        there[i] = true;
        all.push_back(seen(snapshot, materials, i));
    }
    CHECK(all.size() == snapshot.size());
    CHECK(std::ranges::is_sorted(all, [](const Seen& a, const Seen& b) { return a.first() < b.first(); }));
    std::uint32_t next = 0;
    for (std::size_t r = 0; r < drawn.runs.size(); ++r) {
        const DrawRun& run = drawn.runs[r];
        CHECK(run.first == next && run.count > 0 && (run.stays != 0) == run.needs.stays);
        next += run.count;
        for (std::uint32_t k = run.first; k < next; ++k) {
            CHECK(all[k].needs == listed(run.needs) && all[k].shown_to == run.needs.shown_to && all[k].material == static_cast<std::uint32_t>(run.material) && all[k].mesh == static_cast<std::uint32_t>(run.mesh));
        }
        CHECK(r == 0 || drawn.runs[r - 1].needs != run.needs || drawn.runs[r - 1].material != run.material || drawn.runs[r - 1].mesh != run.mesh);  // as long as can be
    }
    CHECK(next == snapshot.size());
    return all;
}

void test_any_order_of_adding(std::uint32_t count, bool large_numbers) {
    Scene scene = some_scene(count, large_numbers);
    Dice dice{.state = 99};
    std::vector<Seen> first;
    std::vector<std::uint64_t> first_stays;
    DrawOrder drawn;
    for (int time = 0; time < (kWatched ? 4 : 12); ++time) {
        Snapshot snapshot;
        for (const Instance& thing : scene.things) {
            CHECK(snapshot.add(thing));
        }
        order(snapshot, scene.materials, drawn);
        const std::vector<Seen> now = checked(snapshot, scene.materials, drawn);
        std::vector<std::uint64_t> stays;
        for (const DrawRun& run : drawn.runs) {
            stays.push_back(run.stays);
        }
        if (time == 0) {
            first = now;
            first_stays = stays;
            CHECK(drawn.runs.size() > 20);
            const auto twice = std::ranges::adjacent_find(now, [](const Seen& a, const Seen& b) { return a.id != 0 && a.first() == b.first() && a.rest != b.rest; });
            CHECK(twice != now.end());  // or ids that repeat were not tested
        }
        CHECK(now == first && stays == first_stays);
        for (auto i = static_cast<std::uint32_t>(scene.things.size()); i > 1; --i) {
            std::swap(scene.things[i - 1], scene.things[dice.next(i)]);
        }
    }
}

void test_what_comes_first() {
    SurfaceMaterials materials;
    const MaterialId glass = materials.add({.surface = {.clear = 0.9F}}), leaf = materials.add({.surface = {.clear = 0.5F, .holes = 0.5F}}), stone = materials.add({}), gone = materials.add({.surface = {.clear = 1}});
    materials.remove(gone);
    Snapshot snapshot;
    DrawOrder drawn;
    order(snapshot, materials, drawn);
    CHECK(drawn.instances.empty() && drawn.runs.empty());

    const std::array<Placement, 1> bone{};
    snapshot.add({.at = {}, .mesh = MeshId{1}, .material = glass});                                    // 0
    snapshot.add({.at = {}, .mesh = MeshId{1}, .material = leaf});                                     // 1
    snapshot.add({.at = {}, .mesh = MeshId{2}, .material = stone});                                    // 2
    snapshot.add({.at = {}, .mesh = MeshId{1}, .material = gone});                                     // 3: plain, not glass
    snapshot.add({.at = {}, .mesh = MeshId{1}, .material = stone, .id = InstanceId{9}});               // 4
    snapshot.add({.at = {}, .mesh = MeshId{1}, .material = stone, .id = InstanceId{4}, .part = 1});    // 5
    snapshot.add({.at = {}, .mesh = MeshId{1}, .material = stone, .id = InstanceId{4}});               // 6
    snapshot.add({.at = {}, .mesh = MeshId{1}, .material = stone, .stays = 5, .bones = bone});         // 7: what bends does not stay
    snapshot.add({.at = {}, .mesh = MeshId{1}, .material = stone, .stays = 5});                        // 8
    order(snapshot, materials, drawn);
    checked(snapshot, materials, drawn);
    CHECK((drawn.instances == std::vector<std::uint32_t>{2, 3, 8, 6, 5, 4, 7, 1, 0}));  // the same numbers on every computer
    CHECK(drawn.runs.size() == 7 && drawn.runs[3].count == 3 && drawn.runs.back().needs.clear && drawn.runs[5].needs.holed && !drawn.runs[5].needs.clear);

    snapshot.clear();  // one alone, with nothing to compare it with
    snapshot.add({.at = {}, .mesh = MeshId{1}, .material = glass});
    order(snapshot, materials, drawn);
    CHECK(drawn.instances == std::vector<std::uint32_t>{0} && drawn.runs.size() == 1 && drawn.runs[0].count == 1 && drawn.runs[0].needs.clear);
}

// A material with maps says by them whether all of it is there, and not by what stands beside them for those without.
void test_maps() {
    using Maps = SurfaceMaps<TextureId>;
    struct Case {
        Surface surface;
        Maps maps;
        bool clear, holed;
    };
    Maps solid, cut, whole_cut, mixed;
    cut.alpha = whole_cut.alpha = SurfaceAlpha::cut, whole_cut.cut_at = 0, mixed.alpha = SurfaceAlpha::mixed;
    for (const Case& one : {Case{{}, solid, false, false}, {{.holes = 0.5F}, solid, false, false}, {{}, cut, false, true}, {{}, whole_cut, false, false}, {{.holes = 0.5F}, mixed, true, false}, {{.clear = 0.5F}, solid, true, false},
                            {{.clear = 0.5F}, cut, false, true}}) {
        SurfaceMaterials materials;
        Snapshot snapshot;
        snapshot.add({.at = {}, .mesh = MeshId{1}, .material = materials.add({.surface = one.surface, .colour = {}, .relief = {}, .maps = one.maps})});
        DrawOrder drawn;
        order(snapshot, materials, drawn);
        CHECK(drawn.runs.size() == 1 && drawn.runs[0].needs.clear == one.clear && drawn.runs[0].needs.holed == one.holed);
    }
}

void test_what_stays() {
    const auto number = [](std::vector<Instance> things) {
        Snapshot snapshot;
        for (const Instance& thing : things) {
            snapshot.add(thing);
        }
        DrawOrder drawn;
        order(snapshot, {}, drawn);
        CHECK(drawn.runs.size() == 1);
        return drawn.runs[0].stays;
    };
    for (const std::uint64_t id : {0, 1}) {  // houses that nobody has given an id, and some that have one
        const Instance a{.at = {1, 0, 0}, .mesh = MeshId{1}, .id = InstanceId{id}, .stays = 1}, b{.at = {2, 0, 0}, .mesh = MeshId{1}, .id = InstanceId{2 * id}, .stays = 1}, c{.at = {3, 0, 0}, .mesh = MeshId{1}, .id = InstanceId{3 * id}, .stays = 1};
        Instance changed = b;
        changed.stays = 2;
        const std::uint64_t both = number({a, b});
        CHECK(both != 0 && both == number({a, b}) && both == number({b, a}));
        CHECK(both != number({a}) && both != number({b}) && both != number({a, c}) && both != number({a, b, c}) && both != number({a, changed}));
    }
}

void test_warm() {
    const Scene scene = some_scene(5000, true);
    Snapshot snapshot;
    DrawOrder drawn;
    heap::Meter meter;
    for (int picture = 0; picture < 4; ++picture) {
        snapshot.clear();
        for (const Instance& thing : scene.things) {
            snapshot.add(thing);
        }
        order(snapshot, scene.materials, drawn);
        CHECK(picture == 0 || meter.next_frame().asked == 0);
        meter.next_frame();
    }
}

}  // namespace

int main() {
    test_what_comes_first();
    test_maps();
    test_what_stays();
    for (const std::uint32_t count : {100U, kWatched ? 1000U : 5000U}) {
        test_any_order_of_adding(count, false);
        test_any_order_of_adding(count, true);
    }
    test_warm();
}
