// What the processor does for one picture of many things, with the old calls of CardPainter and with a snapshot: engine_renderer_bench [COUNT]
//
// The old way is that of a game which knows beforehand what goes together: a list for each mesh with each picture, filled anew for each picture. All things
// move. The card is waited for between the pictures, outside of what is measured, so its own work does not count.
#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <print>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "engine/base/profiler.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/card/card_renderer.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tools/arguments.hpp"

using namespace engine;

namespace {

constexpr int kPictures = 140, kWarm = 20;
constexpr std::uint32_t kMeshes = 300, kMaterials = 80, kTextures = 8;
constexpr int kWidth = 640, kHeight = 400;

struct Placed {
    Place at;
    std::uint32_t mesh, material;
};
Surface surface_of(std::uint32_t material) { return {.red = 0.1F + 0.01F * static_cast<float>(material), .green = 0.5F, .blue = 0.4F, .rough = 0.5F, .clear = material % 20 == 0 ? 0.9F : 0.0F, .holes = material % 20 == 1 ? 0.5F : 0.0F}; }
constexpr std::uint32_t texture_of(std::uint32_t material) { return material % kTextures; }
constexpr std::uint32_t kKinds = 3;  // clear, with holes, and solid: they may not share a group
constexpr std::uint32_t kind_of(std::uint32_t material) { return std::min(material % 20, kKinds - 1); }

struct Times {
    std::vector<double> telling, drawing;
    void say(const char* name, std::size_t calls) {
        std::ranges::sort(telling), std::ranges::sort(drawing);
        const auto middle = [](const std::vector<double>& all) { return all[all.size() / 2]; };
        std::println("{:<22} telling {:5.2f} ms, draw() {:5.2f} ms (a tenth take more than {:5.2f}), {} calls to the card", name, middle(telling), middle(drawing), drawing[drawing.size() * 9 / 10], calls);
    }
};

Camera camera() { return Camera::looking({0, 30, 90}, {0, 0, 0}, 60, kWidth, kHeight); }
Vec3 moved(int n) { return {0.01F * static_cast<float>(n), 0, 0}; }
Shape mesh(std::uint32_t number) { return ball(static_cast<int>(8 + number % 3 * 2)); }
Image picture(std::uint32_t number) { return {4, 4, std::vector<std::uint8_t>(64, static_cast<std::uint8_t>(180 + number * 8))}; }

void old_way(Card& card, std::span<const Placed> things, ShadowQuality shadows) {
    CardPainter painter(card, kWidth, kHeight);
    painter.smooth_over_time(true);
    painter.draw_shadows(shadows);
    std::vector<ShapeHandle> shapes;
    std::vector<TextureHandle> textures;
    shapes.reserve(kMeshes), textures.reserve(kTextures);
    for (std::uint32_t i = 0; i < kMeshes; ++i) {
        shapes.push_back(painter.keep_shape(mesh(i)));
    }
    for (std::uint32_t i = 0; i < kTextures; ++i) {
        textures.push_back(painter.keep_textures(std::array{picture(i)}));
    }
    struct List {
        std::vector<ShapeThing> things;
        std::vector<std::uint64_t> who;
    };
    std::vector<List> lists(std::size_t{kMeshes} * kTextures * kKinds);
    std::vector<ShapeGroup> groups;
    Times times;
    for (int n = 0; n < kPictures; ++n) {
        const Stopwatch telling;
        const Camera eye = camera();
        for (List& list : lists) {
            list.things.clear(), list.who.clear();
        }
        for (std::size_t i = 0; i < things.size(); ++i) {
            const Placed& thing = things[i];
            List& list = lists[(std::size_t{thing.mesh} * kTextures + texture_of(thing.material)) * kKinds + kind_of(thing.material)];
            list.things.push_back({placement(Transform{thing.at + moved(n), {}}, eye.eye), surface_of(thing.material)});
            list.who.push_back(i + 1);
        }
        groups.clear();
        for (std::size_t i = 0; i < lists.size(); ++i) {
            if (!lists[i].things.empty()) {
                groups.push_back({.shape = shapes[i / kTextures / kKinds], .things = lists[i].things, .textures = textures[i / kKinds % kTextures], .who = lists[i].who});
            }
        }
        painter.place_shapes(groups);
        const double told = telling.milliseconds();
        const Stopwatch drawing;
        painter.draw(eye, {});
        const double drawn = drawing.milliseconds();
        static_cast<void>(painter.rgb());  // waits for the card
        if (n >= kWarm) {
            times.telling.push_back(told), times.drawing.push_back(drawn);
        }
    }
    times.say("old calls", painter.numbers().calls);
}

void new_way(Card& card, std::span<const Placed> things, ShadowQuality shadows) {
    CardRenderer renderer(card);
    renderer.smooth_over_time(true);
    renderer.look(ViewId{}, {.shadows = shadows});
    std::vector<MeshId> meshes;
    std::vector<TextureId> textures;
    std::vector<MaterialId> materials;
    meshes.reserve(kMeshes), textures.reserve(kTextures), materials.reserve(kMaterials);
    for (std::uint32_t i = 0; i < kMeshes; ++i) {
        meshes.push_back(renderer.keep(mesh(i)));
    }
    for (std::uint32_t i = 0; i < kTextures; ++i) {
        textures.push_back(renderer.keep(picture(i)));
    }
    for (std::uint32_t i = 0; i < kMaterials; ++i) {
        materials.push_back(renderer.keep(SurfaceMaterial{.surface = surface_of(i), .colour = textures[texture_of(i)]}));
    }
    Snapshot snapshot;
    Times times;
    for (int n = 0; n < kPictures; ++n) {
        const Stopwatch telling;
        snapshot.clear();
        for (std::size_t i = 0; i < things.size(); ++i) {
            const Placed& thing = things[i];
            snapshot.add({.at = thing.at + moved(n), .mesh = meshes[thing.mesh], .material = materials[thing.material], .id = InstanceId{i + 1}});
        }
        const double told = telling.milliseconds();
        const Stopwatch drawing;
        renderer.draw(snapshot, std::array{View{.camera = camera(), .width = kWidth, .height = kHeight}});
        const double drawn = drawing.milliseconds();
        static_cast<void>(renderer.rgb(ViewId{}));
        if (n >= kWarm) {
            times.telling.push_back(told), times.drawing.push_back(drawn);
        }
    }
    times.say("snapshot", renderer.numbers(ViewId{}).calls);
}

}  // namespace

int main(int argc, char** argv) {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("{}", why);
        return 1;
    }
    const auto count = static_cast<std::size_t>(argc > 1 ? std::max(1.0, tools::numbers(argv[1]).at(0)) : 10'000);
    Dice dice;
    std::vector<Placed> things;
    things.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const auto metres = [&](std::uint32_t wide) { return (dice.next(wide * 1000) - wide * 500.0) * 0.001; };
        things.push_back({.at = {metres(120), metres(20), metres(120)}, .mesh = dice.next(kMeshes), .material = dice.next(kMaterials)});
    }
    for (const auto& [name, shadows] : {std::pair{"without shadows", ShadowQuality::off}, {"with the sun's shadows", ShadowQuality::normal}}) {
        std::println("{} things, {} meshes, {} materials, {}:", count, kMeshes, kMaterials, name);
        for (int round = 0; round < 2; ++round) {
            old_way(*card, things, shadows);
            new_way(*card, things, shadows);
        }
    }
}
