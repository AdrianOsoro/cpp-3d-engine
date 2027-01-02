// What engine_view_model does before anything is drawn: models are read once, shared and given back; a scene shows what it can and names the rest; each kind of wrong
// file ends with one sentence; and its PNG files can be read again.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <print>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/files.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/small_glb.hpp"
#include "engine/tools/convert/gltf.hpp"
#include "engine/tools/convert/picture.hpp"
#include "engine/tools/view_model/options.hpp"
#include "engine/tools/view_model/png.hpp"
#include "engine/tools/view_model/viewed.hpp"

using namespace engine;
using viewer::Viewed;

namespace {

const std::filesystem::path kModels = std::filesystem::path(PROJECT_DIR) / "engine/tests/models";
const std::filesystem::path kFolder = std::filesystem::temp_directory_path() / "engine_viewer_test";

// Keeps nothing but the numbers of what it was given.
class CountingRenderer final : public Renderer {
public:
    std::set<std::uint32_t> meshes, materials, textures;
    int given = 0;
    std::size_t most_corners = 1'000'000;  // of a mesh with bones
    std::vector<SurfaceMaterial> looks;  // of each material that was ever given

    MeshId keep(const Shape& mesh) override {
        if (!mesh.skin.empty() && mesh.corners.size() > most_corners) {
            throw std::invalid_argument("more corners than the card can move");  // as CardRenderer does, see card/skins.cpp
        }
        return static_cast<MeshId>(new_in(meshes));
    }
    MeshId keep(const Shape& mesh, const ShapeLevels&) override { return keep(mesh); }
    void change(MeshId, std::span<const ShapeCorner>) override {}
    void forget(MeshId one) override { CHECK(meshes.erase(static_cast<std::uint32_t>(one)) == 1); }
    MaterialId keep(const SurfaceMaterial& one) override { return looks.push_back(one), static_cast<MaterialId>(new_in(materials)); }
    void change(MaterialId, const SurfaceMaterial&) override {}
    void forget(MaterialId one) override { CHECK(materials.erase(static_cast<std::uint32_t>(one)) == 1); }
    TextureId keep(const Image&) override { return static_cast<TextureId>(new_in(textures)); }
    TextureId keep(const Relief&) override { return static_cast<TextureId>(new_in(textures)); }
    TextureId keep(const NumberImage&) override { return static_cast<TextureId>(new_in(textures)); }
    TextureId keep(const PackedTexture&) override { return static_cast<TextureId>(new_in(textures)); }
    void change(TextureId, const Image&) override {}
    void change(TextureId, const Relief&) override {}
    void change(TextureId, const NumberImage&) override {}
    void change(TextureId, const PackedTexture&) override {}
    void forget(TextureId one) override { CHECK(textures.erase(static_cast<std::uint32_t>(one)) == 1); }
    void use_waters(std::span<const Water>) override {}
    void use_patterns(const Patterns&) override {}
    void draw(const Snapshot&, std::span<const View>) override {}
    void forget_view(ViewId) override {}
    bool is_empty() const { return meshes.empty() && materials.empty() && textures.empty(); }

private:
    std::uint32_t new_in(std::set<std::uint32_t>& all) {
        all.insert(static_cast<std::uint32_t>(++given));
        return static_cast<std::uint32_t>(given);
    }
};

struct Told {
    std::vector<std::string> lines;
    viewer::Tell tell() {
        return [this](const std::string& what) { lines.push_back(what); };
    }
    int naming(std::string_view what) const { return static_cast<int>(std::ranges::count_if(lines, [&](const std::string& line) { return line.contains(what); })); }
};
std::filesystem::path written(const std::string& name, ByteView bytes) {
    write_file(kFolder / name, bytes);
    return kFolder / name;
}
std::filesystem::path written(const std::string& name, std::string_view text) { return written(name, view_of(text)); }

void test_models() {
    CountingRenderer renderer;
    Told told;
    {
        Descriptions kinds;
        kinds.add_engine_kinds();
        Scene scene(kinds);
        viewer::ViewedModels models(scene, renderer, kModels, told.tell());
        std::vector<Thing> lamps;
        for (int i = 0; i < 3; ++i) {
            lamps.push_back(scene.things().make(posed({static_cast<double>(i), 0, 0}, 0)));
            scene.add(lamps.back());
            scene.show(lamps.back(), {.path = "lamp.gltf"});
        }
        const Thing person = scene.things().make(Pose{}), nobody = scene.things().make(Pose{});
        scene.add(person), scene.add(nobody);
        scene.show(person, {.path = "person.glb"}), scene.show(nobody, {.path = "nobody.glb"});
        Snapshot snapshot;
        const auto fill = [&] {
            snapshot.clear();
            scene.fill(snapshot, 1, models);
            models.forget_unused();
        };
        fill();
        const int given = renderer.given;
        const std::size_t shown = snapshot.size();
        for (std::size_t i = 0; i < snapshot.size(); ++i) {
            CHECK(!models.box_of(snapshot.meshes()[i]).empty());
            CHECK(snapshot.bones_of(i).empty() == (snapshot.ids()[i] != static_cast<InstanceId>(scene.id_of(person))));
        }
        fill(), fill();
        CHECK(renderer.given == given && models.kept() == 2 && snapshot.size() == shown);  // read once, and shared
        CHECK(told.lines.size() == 1 && told.naming("nobody.glb") == 1);                    // once, and the rest is there
        // Its bones are those of the movement that is played, and go round with it.
        CHECK(models.movements() == 6 && !models.name_of(5).empty() && models.name_of(6).empty());
        const auto bones = [&](std::size_t movement, double seconds) {
            models.play(movement, seconds);
            fill();
            return std::vector<Placement>(snapshot.bones().begin(), snapshot.bones().end());
        };
        const auto differ = [](const std::vector<Placement>& a, const std::vector<Placement>& b) {
            CHECK(a.size() == b.size() && !a.empty());
            return !std::ranges::equal(a, b, [](const Placement& x, const Placement& y) { return std::bit_cast<std::array<std::uint32_t, 12>>(x) == std::bit_cast<std::array<std::uint32_t, 12>>(y); });
        };
        CHECK(differ(bones(1, 0.1), bones(1, 0.3)) && differ(bones(1, 0.3), bones(2, 0.3)) && !differ(bones(1, 0.3), bones(7, 0.3)));

        // Only what is made of one material.
        scene.show(lamps[0], {.path = "lamp.gltf", .part = "no such thing"});
        fill(), fill();
        CHECK(told.lines.size() == 2 && told.naming("no such thing") == 1);
        const std::string first_part = convert::read_gltf(kModels / "lamp.gltf").model.materials.front().name;
        const std::size_t without = snapshot.size();
        scene.show(lamps[0], {.path = "lamp.gltf", .part = first_part});
        fill();
        CHECK(snapshot.size() == without + 1);

        // Nobody needs the lamp any more: it goes, and the person stays. Wanted again, it is read again.
        for (const Thing lamp : lamps) {
            scene.show(lamp, {});
        }
        fill();
        CHECK(models.kept() == 1);
        const std::size_t left = renderer.meshes.size();
        scene.show(lamps[1], {.path = "lamp.gltf"});
        fill();
        CHECK(models.kept() == 2 && renderer.meshes.size() > left);
    }
    CHECK(renderer.is_empty());
}

constexpr std::string_view kScene = R"(scene 1 last=9
thing 1 name="the one" model="lamp.gltf"
  pose at=2,0,0
  glow reach=6
thing 2 model="gone/away.glb"
  pose
  ways to=@1 by="a # in quotes"
thing 3 model="down/crate.gltf"
  pose at=0,3,0
  size by=2,2,2
  without glow
end
)";

void test_scene() {
    std::filesystem::create_directories(kFolder / "down");
    for (const std::string name : {"lamp.gltf", "crate.gltf"}) {
        std::filesystem::copy_file(kModels / name, kFolder / (name == "lamp.gltf" ? "" : "down") / name, std::filesystem::copy_options::overwrite_existing);
    }
    CountingRenderer renderer;
    {
        Told told;
        Viewed viewed(renderer, written("square.scene", kScene), false, told.tell());  // the models by their places beside it, wherever the program runs
        CHECK(told.lines.size() == 3 && told.naming("away.glb") == 1 && told.naming("'glow'") == 1 && told.naming("'ways'") == 1);
        Snapshot with, without;
        viewed.fill(with);
        CHECK(with.day != nullptr && viewed.models().kept() == 2);
        Viewed(renderer, kFolder / "square.scene", true, told.tell()).fill(without);
        CHECK(with.size() == without.size() + 1);  // the ground
        // All of it fits into the picture, from any side and however high or wide that is.
        int looked_at = 0;
        for (const double yaw : {0.0, 120.0, 250.0}) {
            for (const auto& [width, height] : {std::pair{300, 200}, {200, 300}, {900, 90}}) {
                const Camera camera = viewed.camera({.yaw = yaw, .pitch = 20}, width, height);
                for (std::size_t i = 0; i < with.size(); ++i) {
                    const viewer::Box& box = viewed.models().box_of(with.meshes()[i]);
                    if (box.empty()) {
                        continue;  // the ground goes on and on
                    }
                    ++looked_at;
                    for (const Vec3 corner : {box.low, box.high}) {
                        const Vec3 size = with.sizes()[i];
                        const Vec3 at = with.places()[i] + turned(with.turns()[i], {corner.x * size.x, corner.y * size.y, corner.z * size.z}) - camera.eye;
                        const float ahead = dot(at, camera.forward);
                        CHECK(ahead > camera.nearest && std::abs(dot(at, camera.right)) <= ahead * camera.half_width && std::abs(dot(at, camera.up)) <= ahead * camera.half_height);
                    }
                }
            }
        }
        CHECK(looked_at >= 9 * 4);  // the lamp has three parts, the crate one
        // Yaw 0 stands before its front, which looks to the north, and 90 on its right.
        const Camera front = viewed.camera({.yaw = 0, .pitch = 0, .distance = 5}, 100, 100), right = viewed.camera({.yaw = 90, .pitch = 0, .distance = 5}, 100, 100);
        CHECK(front.forward.z > 0.999F && right.forward.x < -0.999F);
    }
    CHECK(renderer.is_empty());
    {
        Told told;
        Viewed empty(renderer, written("empty.scene", "scene 1\nend\n"), false, told.tell());
        CHECK(told.lines.size() == 1 && told.naming("nothing in it") == 1);
    }
}

// Of a game's own data nothing is left, and for some things that is all they had. Others hang on them or tell of them.
void test_strange_data() {
    CountingRenderer renderer;
    Told told;
    const auto shown = [&](std::string_view text) {
        Viewed viewed(renderer, written("strange.scene", text), true, told.tell());
        Snapshot snapshot;
        viewed.fill(snapshot);
        return snapshot.size();
    };
    const std::size_t alone = shown("scene 1\nthing 2 model=\"lamp.gltf\"\n  pose\nend\n");
    CHECK(alone > 0);
    CHECK(shown("scene 1\nthing 1 name=\"rules\"\n  weather rain=0.5\n  score\nthing 2 model=\"lamp.gltf\"\n  pose\n  without mood\nthing 3 model=\"lamp.gltf\"\n  score by=@1\nend\n") == alone);
    CHECK(told.lines.size() == 3 && told.naming("'weather'") == 1 && told.naming("'score'") == 1 && told.naming("'mood'") == 1);
    // Every line keeps its number, and what had no data from the beginning is a mistake as before.
    Descriptions kinds;
    kinds.add_engine_kinds();
    std::vector<std::string> dropped;
    CHECK(viewer::known_lines("scene 1\nthing 1\n  score\n  mood\nthing 2\n  score\n  pose\nthing 3\nend\n", kinds, dropped) == "scene 1\nthing 1\n\nbefore\nthing 2\n\n  pose\nthing 3\nend\n");
}

// A small thing so far out that floats lie eight metres apart: one looks at its middle, and as close as anywhere else.
void test_far_away() {
    CountingRenderer renderer;
    Told told;
    const auto view = [&](const std::string& at) { return Viewed(renderer, written("far.scene", "scene 1\nthing 1 model=\"lamp.gltf\"\n  pose at=" + at + "\nend\n"), false, told.tell()).camera({.yaw = 30, .pitch = 10}, 300, 200).eye; };
    const Place near = view("0,0,0"), far = view("100000003,0,-100000001");
    const Vec3 apart = (far - Place{100000003, 0, -100000001}) - (near - Place{});
    CHECK(length(apart) < 1e-3F);
    Viewed viewed(renderer, kFolder / "far.scene", false, told.tell());
    Snapshot snapshot;
    viewed.fill(snapshot);
    const Place ground = snapshot.places().back();
    CHECK(std::abs(ground.x - 100000003) < 2 && std::abs(ground.z + 100000001) < 2 && ground.y < 0 && told.lines.empty());
}

// The renderer does not take one of the models: that is told, and the others are there.
void test_too_large() {
    CountingRenderer renderer;
    renderer.most_corners = 10;
    std::filesystem::copy_file(kModels / "person.glb", kFolder / "person.glb", std::filesystem::copy_options::overwrite_existing);
    {
        Told told;
        Viewed viewed(renderer, written("large.scene", "scene 1\nthing 1 model=\"person.glb\"\n  pose\nthing 2 model=\"lamp.gltf\"\n  pose\nend\n"), true, told.tell());
        CHECK(told.lines.size() == 1 && told.naming("person.glb: more corners") == 1 && viewed.models().kept() == 1);
    }
    CHECK(renderer.is_empty() && throws<std::runtime_error>([&] { const Viewed alone(renderer, kFolder / "person.glb", true, [](const std::string&) {}); }));
}

// Exactly one line, which names the file and says `why`.
void refused(const std::filesystem::path& file, std::string_view why) {
    CountingRenderer renderer;
    Told told;
    std::string said;
    try {
        const Viewed viewed(renderer, file, false, told.tell());
    } catch (const std::runtime_error& error) {
        said = error.what();
    }
    if (!said.contains(file.filename().string()) || !said.contains(why) || said.contains('\n') || !told.lines.empty() || !renderer.is_empty()) {
        std::println(stderr, "{} should be refused with '{}', but it says: '{}'", file.string(), why, said);
        CHECK(false);
    }
}
void test_wrong_files() {
    const InputFile lamp(kModels / "lamp.gltf"), person(kModels / "person.glb");
    const Bytes half = person.read(0, person.size() / 2);
    refused(kFolder / "missing.glb", "no such file");
    refused(kFolder / "missing.shape", "no such file");
    refused(kFolder / "missing.scene", "no such file");
    std::filesystem::create_directories(kFolder / "folder.glb");
    std::filesystem::create_directories(kFolder / "folder.scene");
    refused(kFolder / "folder.glb", "");
    refused(kFolder / "folder.scene", "");
    for (const std::string ending : {".glb", ".gltf", ".shape", ".scene"}) {
        refused(written("empty" + ending, ""), "");
        refused(written("words" + ending, "this is no model\n"), ending == ".scene" ? "this is no scene" : "");
        refused(written("half" + ending, half), "");
    }
    refused(written("car.obj", "v 0 0 0\n"), ".glb, .gltf, .shape and .scene");
    refused(written("none", "v 0 0 0\n"), ".glb, .gltf, .shape and .scene");
    const std::string text(reinterpret_cast<const char*>(lamp.read(0, lamp.size()).data()), lamp.size());
    refused(written("needs.gltf", with(text, "{", R"({"extensionsRequired":["ACME_wheels"],"extensionsUsed":["ACME_wheels"],)")), "needs the extension ACME_wheels");
    // A scene: cut off, from a newer program, from a prefab that the viewer has not got, with a mistake in a line that stays.
    refused(written("cut.scene", "scene 1\nthing 1\n  pose\n"), "cut off");
    refused(written("newer.scene", "scene 99\nend\n"), "newer version");
    refused(written("prefab.scene", "scene 1\nthing 1 prefab=post\nend\n"), "prefab");
    refused(written("line.scene", "scene 1\nthing 1\n  glow reach=6\n  pose at=1,2\nend\n"), "line 4");
    refused(written("ring.scene", "scene 1\nthing 1\n  pose\n  hangs on=@1\nend\n"), "");
    // An extension that nobody needs is only told.
    CountingRenderer renderer;
    Told told;
    const Viewed viewed(renderer, written("uses.gltf", with(text, "{", R"({"extensionsUsed":["ACME_wheels"],)")), false, told.tell());
    CHECK(told.lines.size() == 1 && told.naming("uses.gltf") == 1 && told.naming("the extension ACME_wheels") == 1);
}

// What the file says of a material comes to whoever draws, or only the one number, if that is wanted. All that was kept is forgotten again, or the renderer says so.
void test_materials() {
    int seen = 0;
    for (const auto& entry : std::filesystem::directory_iterator(kModels / "materials")) {
        if (entry.path().extension() != ".glb") {
            continue;
        }
        const ShapeModel model = convert::read_gltf(entry.path()).model;
        const std::filesystem::path shape = written("sample.shape", packed(model));
        for (const std::filesystem::path& file : {entry.path(), shape}) {
            for (const viewer::Materials how : {viewer::Materials::point_by_point, viewer::Materials::one_number}) {
                CountingRenderer renderer;
                Told told;
                {
                    const Viewed viewed(renderer, file, true, told.tell(), how);
                    std::size_t with_maps = 0;
                    for (const SurfaceMaterial& one : renderer.looks) {
                        with_maps += one.maps.has_value() ? 1 : 0;
                        if (one.maps) {
                            CHECK(std::ranges::any_of(model.materials, [&](const ShapeMaterial& from) { return from.maps->rough == one.maps->rough && from.maps->metal == one.maps->metal && from.maps->glows == one.maps->glows && from.maps->opacity == one.maps->opacity && from.maps->alpha == one.maps->alpha && from.maps->both_sides == one.maps->both_sides && from.maps->colour.moved == one.maps->colour.moved && from.maps->colour.across == one.maps->colour.across && (from.maps->colour.picture.number != kNoPicture) == (one.maps->colour.picture != TextureId{}); }));
                        }
                    }
                    CHECK(with_maps == (how == viewer::Materials::point_by_point ? model.materials.size() : 0));
                    CHECK(told.lines.empty());
                }
                CHECK(renderer.meshes.empty() && renderer.materials.empty() && renderer.textures.empty());
            }
        }
        ++seen;
    }
    CHECK(seen == 9);
}

void test_options() {
    const auto read = [](std::vector<std::string> words) {
        std::vector<char*> all;
        for (std::string& word : words) {
            all.push_back(word.data());
        }
        return viewer::options_of(all);
    };
    CHECK(!read({}) && !read({"a.glb", "--help"}));
    const viewer::Options all = *read({"--picture", "out.png", "a.glb", "--size", "640x400", "--from", "-30,15,6.5", "--time", "7:45", "--bare", "--whole", "--one-number", "--no-smoothing", "--movement", "2", "--second", "0.5"});
    CHECK(all.file == "a.glb" && all.picture == "out.png" && all.width == 640 && all.height == 400 && all.hour == 7.75 && all.bare && all.whole && !all.smooth && all.movement == 1 && all.second == 0.5);
    CHECK(all.materials == viewer::Materials::one_number && read({"a.glb"})->materials == viewer::Materials::point_by_point);
    CHECK(all.from.yaw == -30 && all.from.pitch == 15 && all.from.distance == 6.5 && read({"a.glb", "--from", "10,20"})->from.distance == 0);
    for (const std::vector<std::string>& wrong : std::vector<std::vector<std::string>>{{"--size", "640"}, {"--size", "0x5"}, {"--size", "9000x5"}, {"--size", "1.5x5"}, {"--size"}, {"--from", "1"}, {"--from", "1,2,-3"},
                                                                                       {"--from", "1,2,nan"}, {"--time", "24:00"}, {"--time", "noon"}, {"--movement", "0"}, {"--second", "-1"}, {"--what", "1"}, {"b.glb"}}) {
        std::vector<std::string> words{"a.glb"};
        words.insert(words.end(), wrong.begin(), wrong.end());
        CHECK(throws<std::invalid_argument>([&] { read(words); }));
    }
    const Vec3 noon = viewer::sun_at(12), morning = viewer::sun_at(8);
    CHECK(noon.z < 0 && std::abs(noon.x) < 1e-6F && std::abs(dot(noon, noon) - 1) < 1e-5F && morning.x > 0.5F && viewer::sun_at(0).y < 0);
}

void test_png() {
    // Also larger than one of its pieces, and with a piece that ends where a row does.
    for (const auto& [width, height] : {std::pair{1, 1}, {7, 5}, {400, 300}, {21845 / 5, 5}}) {
        std::vector<std::uint8_t> rgb;
        for (int i = 0; i < width * height * 3; ++i) {
            rgb.push_back(static_cast<std::uint8_t>(i * 7 + i / 251));
        }
        const Image back = convert::read_picture(viewer::png_of(width, height, rgb));
        CHECK(back.width == width && back.height == height);
        for (std::size_t i = 0; i < rgb.size(); ++i) {
            CHECK(back.rgba[i / 3 * 4 + i % 3] == rgb[i]);
        }
    }
    CHECK(throws<std::invalid_argument>([] { viewer::png_of(2, 2, std::array<std::uint8_t, 3>{}); }));
}

}  // namespace

int main() {
    std::filesystem::remove_all(kFolder);
    std::filesystem::create_directories(kFolder);
    test_models();
    test_scene();
    test_strange_data();
    test_far_away();
    test_too_large();
    test_wrong_files();
    test_materials();
    test_options();
    test_png();
    std::filesystem::remove_all(kFolder);
}
