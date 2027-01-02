// The viewer's pictures against those of the old way, a ShownModel drawn by a CardPainter as in the lab: a model from a file, with the same light and camera and nothing else
// there, is the same to the last byte, whether smoothed over time or not. And a scene that was saved and loaded gives the picture that it gave before.
#include <array>
#include <filesystem>
#include <print>
#include <string>
#include <vector>

#include "engine/animation/skeleton.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/render/snapshot.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/things/family.hpp"
#include "engine/tools/convert/gltf.hpp"
#include "engine/tools/view_model/drawing.hpp"
#include "engine/tools/view_model/viewed.hpp"
#include "engine/view/shown_model.hpp"

using namespace engine;
using Picture = std::vector<std::uint8_t>;

namespace {

constexpr int kWidth = 480, kHeight = 300;
constexpr double kHour = 15.5;
const std::filesystem::path kModels = std::filesystem::path(PROJECT_DIR) / "engine/tests/models";

void nothing_to_tell(const std::string& what) {
    std::println(stderr, "told: {}", what);
    CHECK(false);
}

// `stays`: whether the card is told that it stands still, which decides in which of its maps the shadow lies.
Picture old_way(Card& card, const std::filesystem::path& file, const Camera& camera, std::size_t movement, float second, bool smooth, bool stays) {
    const ShapeModel model = convert::read_gltf(file).model;
    CardPainter painter(card, kWidth, kHeight, 4, daylight_at(viewer::sun_at(kHour)));
    painter.smooth_over_time(smooth);
    painter.draw_shadows(viewer::kLook.shadows);
    painter.draw_occlusion(viewer::kLook.occlusion);
    painter.draw_mirrors(viewer::kLook.mirrors);
    painter.draw_glow(viewer::kLook.glow);
    ShownModel shown(painter, model);
    std::vector<Placement> bones(model.skeleton.bones.size());
    if (!bones.empty()) {
        std::vector<BonePose> stance = model.skeleton.rest(), stood = stance;
        model.clips.at(movement).sample(second, stance);
        stand(model.skeleton, stance, stood);
        skin(model.skeleton, stood, bones);
    }
    const Placement at = placement(Transform{}, camera.eye);
    constexpr std::uint64_t kWho = 1;
    for (int i = 0; i < (smooth ? viewer::kSettled : 1); ++i) {
        std::vector<ShapeGroup> groups;
        shown.show({&at, 1}, groups, {&kWho, 1}, bones);
        for (ShapeGroup& group : groups) {
            group.stays = stays ? 1 : 0;
        }
        painter.place_shapes(groups);
        painter.draw(camera, {});
    }
    const Picture out = painter.rgb();
    painter.place_shapes({});
    return out;
}

std::size_t pixels_apart(const Picture& a, const Picture& b) {
    CHECK(a.size() == b.size());
    std::size_t out = 0;
    for (std::size_t i = 0; i < a.size(); i += 3) {
        out += a[i] != b[i] || a[i + 1] != b[i + 1] || a[i + 2] != b[i + 2] ? 1 : 0;
    }
    return out;
}

// Still missing: Materials::point_by_point, what the viewer does by itself, is compared with no picture here. That belongs here as soon as the card draws SurfaceMaterial::maps.
void test_models(Card& card) {
    for (const std::string name : {"lamp.gltf", "chair.glb", "person.glb"}) {
        const bool has_bones = name == "person.glb";
        for (const bool smooth : {true, false}) {
            CardRenderer renderer(card);
            viewer::Viewed viewed(renderer, kModels / name, true, nothing_to_tell, viewer::Materials::one_number);
            viewed.set_hour(kHour);
            viewed.play(1, 0.4);
            const Camera camera = viewed.camera({.yaw = -30, .pitch = 15}, kWidth, kHeight);
            Snapshot snapshot;
            viewed.fill(snapshot);
            const Picture now = viewer::settled_picture(renderer, snapshot, {.camera = camera, .width = kWidth, .height = kHeight}, smooth);
            const Picture old = old_way(card, kModels / name, camera, 1, 0.4F, smooth, !has_bones);
            snapshot.clear();
            snapshot.day = std::make_shared<const Daylight>(daylight_at(viewer::sun_at(kHour)));
            CardRenderer other(card);
            const Picture empty = viewer::settled_picture(other, snapshot, {.camera = camera, .width = kWidth, .height = kHeight}, smooth);
            const std::size_t apart = pixels_apart(now, old), seen = pixels_apart(now, empty);
            std::println("{}{}: {} pixels are not as the old way draws them; the model covers {}", name, smooth ? "" : ", not smoothed", apart, seen);
            CHECK(apart == 0 && seen > kWidth * kHeight / 50);
        }
    }
}

void test_scene(Card& card) {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "engine_view_model_test";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    for (const std::string name : {"lamp.gltf", "chair.glb", "person.glb"}) {
        std::filesystem::copy_file(kModels / name, folder / name);
    }
    Descriptions kinds;
    kinds.add_engine_kinds();
    const View view{.camera = Camera::looking({2.5, 2, -4}, {0.5, 0.7, 0}, 50, kWidth, kHeight), .width = kWidth, .height = kHeight};
    const auto picture_of = [&](Scene& scene) {
        CardRenderer renderer(card);
        viewer::ViewedModels models(scene, renderer, folder, nothing_to_tell);
        models.play(1, 0.4);
        Snapshot snapshot;
        scene.fill(snapshot, 1, models);
        return viewer::settled_picture(renderer, snapshot, view, true);
    };
    Scene made(kinds);
    Things& things = made.things();
    const Thing chair = things.make(posed({0.3, 0, 0.1}, 0.7F), Sized{{1.3F, 1.3F, 1.3F}}), lamp = things.make(Pose{}), person = things.make(posed({1.4, 0, 0.3}, -0.3F)), other = things.make(posed({-0.9, 0, 0.5}, 2));
    made.add(lamp), made.add(chair), made.add(person), made.add(other);
    made.show(lamp, {.path = "lamp.gltf"}), made.show(chair, {.path = "chair.glb"}), made.show(person, {.path = "person.glb"}), made.show(other, {.path = "chair.glb"});
    CHECK(hang(things, lamp, chair, {{0, 0.5F, 0}, turn_about({0, 1, 0}, 0.4F)}));
    made.call(lamp, "die Lampe auf dem Stuhl");
    const Picture before = picture_of(made);
    made.save(folder / "room.scene");
    Scene loaded(kinds);
    loaded.load(folder / "room.scene");
    CHECK(loaded.write() == made.write());
    const Picture after = picture_of(loaded);
    std::println("the scene: {} pixels are another after saving and loading", pixels_apart(before, after));
    CHECK(before == after);
    loaded.things().set(loaded.find("die Lampe auf dem Stuhl"), Hangs{loaded.find(made.id_of(chair)), {{0, 0.6F, 0}, {}}});  // and it would be seen
    loaded.save(folder / "moved.scene");
    loaded.load(folder / "moved.scene");
    CHECK(pixels_apart(before, picture_of(loaded)) > 100);
    std::filesystem::remove_all(folder);
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println("skipped: {}", why);
        return 77;
    }
    keep_driver_loaded();
    test_models(*card);
    test_scene(*card);
}
