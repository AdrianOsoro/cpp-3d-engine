// Bones and movements from glTF: a small model written here by hand, whose corners are then moved twice, by the engine and by a sum that the test does itself.
#include <unistd.h>

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <initializer_list>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/files.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/small_glb.hpp"
#include "engine/tools/convert/gltf.hpp"

using namespace engine;

namespace {

const std::filesystem::path kFile = std::filesystem::temp_directory_path() / std::format("engine_gltf_bones_test_{}.glb", getpid());

// A mast of two bones, 1 long each, in an armature that stands 1 to the right and is twice as large. A skin of three corners: one follows the lower bone,
// one the upper, one both by halves. On the upper bone hangs a flag, a mesh without a skin. The upper bone turns about z by 90 degrees in one second.
Bytes data() {
    ByteWriter out;
    const auto put = [&](std::initializer_list<float> values) {
        for (const float value : values) {
            out.number(std::bit_cast<std::uint32_t>(value));
        }
    };
    put({0, 0.5F, 0, 0, 2, 0, 0.1F, 1, 0});                          // places, from 0
    put({0, 0, 1, 0, 0, 1, 0, 0, 1});                                // normals, from 36
    out.bytes(Bytes{0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0});            // joints, from 72
    put({1, 0, 0, 0, 1, 0, 0, 0, 0.5F, 0.5F, 0, 0});                 // shares, from 84
    put({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});           // from the mesh to the lower bone, from 132
    put({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1, 0, 1});          // and to the upper, from 196
    put({0.5F, 1, 1.5F});                                            // moments, from 260
    const float half = std::sqrt(0.5F), eighth = std::sin(0.39269908F), rest = std::cos(0.39269908F);
    put({0, 0, 0, 1, 0, 0, -eighth, -rest, 0, 0, half, half});       // turns, from 272. The second has the other sign: the same turn
    put({0, 1, 0, 0, 2, 0, 0, 1, 0});                                // places of the upper bone, from 320
    put({0, 0, 0, 0, 1, 0, 0, 3, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0});     // for a curve with two moments, from 356
    return out.take();
}
constexpr std::string_view kText = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
"nodes":[{"name":"mast","translation":[1,0,0],"scale":[2,2,2],"children":[1,3]},{"name":"lower","children":[2]},{"name":"upper","translation":[0,1,0],"children":[4]},
{"name":"skin","mesh":0,"skin":0},{"name":"flag","translation":[0,0.5,0],"mesh":1}],
"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"JOINTS_0":2,"WEIGHTS_0":3}}]},{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1}}]}],
"skins":[{"joints":[1,2],"inverseBindMatrices":4}],
"animations":[{"name":"bows","channels":[{"sampler":0,"target":{"node":2,"path":"rotation"}}],"samplers":[{"input":5,"output":6}]}],
"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0.5,0],"max":[0.1,2,0]},{"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},
{"bufferView":2,"componentType":5121,"count":3,"type":"VEC4"},{"bufferView":3,"componentType":5126,"count":3,"type":"VEC4"},{"bufferView":4,"componentType":5126,"count":2,"type":"MAT4"},
{"bufferView":5,"componentType":5126,"count":3,"type":"SCALAR","min":[0.5],"max":[1.5]},{"bufferView":6,"componentType":5126,"count":3,"type":"VEC4"},{"bufferView":7,"componentType":5126,"count":3,"type":"VEC3"},
{"bufferView":8,"componentType":5126,"count":6,"type":"VEC3"},{"bufferView":5,"componentType":5126,"count":2,"type":"SCALAR","min":[0.5],"max":[1]}],
"bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36},{"buffer":0,"byteOffset":72,"byteLength":12},{"buffer":0,"byteOffset":84,"byteLength":48},{"buffer":0,"byteOffset":132,"byteLength":128},
{"buffer":0,"byteOffset":260,"byteLength":12},{"buffer":0,"byteOffset":272,"byteLength":48},{"buffer":0,"byteOffset":320,"byteLength":36},{"buffer":0,"byteOffset":356,"byteLength":72}],
"buffers":[{"byteLength":428}]})";

convert::Read read(const std::string& text, const Bytes& numbers = data()) {
    write_file(kFile, glb(text, numbers));
    return convert::read_gltf(kFile);
}

bool near(Vec3 a, Vec3 b) { return length(a - b) < 2e-3F; }  // a clip may be a millimetre off

// All corners of the model where the bones put them.
std::vector<Vec3> corners_at(const ShapeModel& model, std::span<const BonePose> stance) {
    std::vector<BonePose> stood(stance.size());
    stand(model.skeleton, stance, stood);
    std::vector<Placement> moves(stance.size());
    skin(model.skeleton, stood, moves);
    std::vector<Vec3> out;
    for (const ShapePart& part : model.parts) {
        for (std::size_t i = 0; i < part.shape.corners.size(); ++i) {
            Vec3 at;
            for (std::size_t k = 0; k < 4; ++k) {
                at = at + moves[part.shape.skin[i].bones[k]].put(part.shape.corners[i].at) * (static_cast<float>(part.shape.skin[i].shares[k]) / 255);
            }
            out.push_back(at);
        }
    }
    return out;
}
std::vector<Vec3> corners_at(const ShapeModel& model, float seconds) {
    std::vector<BonePose> stance(model.skeleton.bones.size());
    model.clips.at(0).sample(seconds, stance);
    return corners_at(model, stance);
}
// Where a point that the upper bone holds is, seen from the armature; and that, as the engine has it: twice as large, 1 to the right, and turned half round.
Vec3 bowed(Vec3 from_upper, float degrees, float high = 1) { return Vec3{0, high, 0} + turned(turn_about({0, 0, 1}, degrees / 57.29578F), from_upper); }
Vec3 shown(Vec3 in_armature) { return {-(in_armature.x * 2 + 1), in_armature.y * 2, -in_armature.z * 2}; }

void test_movement() {
    const convert::Read got = read(std::string(kText));
    const ShapeModel& model = got.model;
    CHECK(got.left_out.empty() && model.clips.size() == 1 && model.clips[0].name() == "bows" && std::abs(model.clips[0].seconds() - 1) < 1e-5F);
    CHECK(model.skeleton.find("mast") && model.skeleton.bones[model.skeleton.bone("upper")].parent == model.skeleton.bone("lower") && !model.skeleton.find("flag"));
    // At rest everything lies where a program without bones would show it.
    const std::vector<Vec3> rest = corners_at(model, model.skeleton.rest());
    CHECK(rest.size() == 6);
    std::size_t i = 0;
    for (const ShapePart& part : model.parts) {
        for (const ShapeCorner& corner : part.shape.corners) {
            CHECK(length(rest[i++] - corner.at) < 1e-5F);
        }
    }
    CHECK(near(rest[0], shown({0, 0.5F, 0})) && near(rest[1], shown({0, 2, 0})) && near(rest[4], shown({0, 3.5F, 0})));
    // It begins with the first moment of the file, which is at 0.5 s; and the second turn is the shorter way, whatever its sign.
    for (const auto& [seconds, degrees] : {std::pair{0.0F, 0.0F}, {0.25F, 22.5F}, {0.5F, 45.0F}, {0.75F, 67.5F}, {1.0F, 90.0F}}) {
        const std::vector<Vec3> now = corners_at(model, seconds);
        CHECK(near(now[0], shown({0, 0.5F, 0})));
        CHECK(near(now[1], shown(bowed({0, 1, 0}, degrees))));
        CHECK(near(now[2], (shown({0.1F, 1, 0}) + shown(bowed({0.1F, 0, 0}, degrees))) * 0.5F));
        CHECK(near(now[4], shown(bowed({0, 2.5F, 0}, degrees))));  // the flag
    }
    // The file keeps all of it.
    const Bytes bytes = packed(model);
    const ShapeModel again = unpacked(bytes);
    CHECK(packed(again) == bytes && again.skeleton == model.skeleton && again.parts[0].shape.skin == model.parts[0].shape.skin);
    CHECK(corners_at(again, 0.6F) == corners_at(model, 0.6F));
    ShapeModel wrong = model;
    wrong.parts[0].shape.skin[0].bones[0] = 200;
    CHECK(throws<std::invalid_argument>([&] { must_fit(wrong); }));
    wrong = model, wrong.parts[0].shape.skin[0].shares[0] = 100;
    CHECK(throws<std::invalid_argument>([&] { must_fit(wrong); }));
    wrong = model, wrong.parts[0].shape.skin.clear();
    CHECK(throws<std::invalid_argument>([&] { must_fit(wrong); }));
    wrong = model, wrong.skeleton.bones.pop_back();
    CHECK(throws<std::invalid_argument>([&] { must_fit(wrong); }));
}

void test_other_ways() {
    const std::string text(kText);
    const auto height = [](const std::string& model, float seconds) { return corners_at(read(model).model, seconds)[1].y / 2 - 1; };  // of the upper bone
    const std::string places = with(with(text, R"("path":"rotation")", R"("path":"translation")"), R"("output":6)", R"("output":7)");
    CHECK(std::abs(height(places, 0.25F) - 1.5F) < 2e-3F && std::abs(height(places, 0.5F) - 2) < 2e-3F);
    const std::string steps = with(places, R"("output":7)", R"("output":7,"interpolation":"STEP")");
    CHECK(std::abs(height(steps, 0.4F) - 1) < 2e-3F && std::abs(height(steps, 0.6F) - 2) < 2e-3F);
    // A curve from 1 that leaves upwards with 3 a second, to 2 where it comes in level, within half a second: h(1/2) = (1 + 2) / 2 + 3 * 0.5 / 8.
    const std::string curve = with(places, R"("input":5,"output":7)", R"("input":9,"output":8,"interpolation":"CUBICSPLINE")");
    CHECK(std::abs(height(curve, 0.25F) - (1.5F + 1.5F / 8)) < 3e-3F && std::abs(height(curve, 0.5F) - 2) < 2e-3F);
    // Larger bones.
    const std::string sizes = with(with(text, R"("path":"rotation")", R"("path":"scale")"), R"("output":6)", R"("output":1)");
    CHECK(throws<std::runtime_error>([&] { read(sizes); }));  // to nothing: 0 0 1 has no volume
    // A skin without matrices, and one that was laid while the bones stood elsewhere: at rest it is then not where it was modelled.
    CHECK(near(corners_at(read(with(text, R"(,"inverseBindMatrices":4)", "")).model, 0.0F)[1], shown({0, 3, 0})));
    // Without bones or movements nothing has a skin; with a movement alone it is a door.
    const std::string door = with(with(text, R"(,"skin":0)", ""), R"("skins":[{"joints":[1,2],"inverseBindMatrices":4}],)", "");
    const std::vector<Vec3> turned_door = corners_at(read(door).model, 1.0F);
    CHECK(near(turned_door[1], shown({0, 2, 0})) && near(turned_door[4], shown(bowed({0, 2.5F, 0}, 90))));
    const std::size_t from = door.find(R"("animations")"), to = door.find(R"("accessors")");
    const convert::Read stiff = read(std::string(door).erase(from, to - from));
    CHECK(stiff.model.skeleton.bones.empty() && stiff.model.parts[0].shape.skin.empty() && stiff.model.clips.empty());
}

void test_traps() {
    const std::string text(kText);
    const auto refused = [&](std::string_view why, const std::string& wrong, const Bytes& numbers = data()) {
        std::string told;
        try {
            read(wrong, numbers);
        } catch (const std::runtime_error& error) {
            told = error.what();
        }
        if (told.empty() || !told.contains(why)) {
            std::println(stderr, "wanted '{}', got '{}'", why, told);
        }
        CHECK(!told.empty() && told.contains(why));
    };
    refused("the scene does not have", with(text, R"("joints":[1,2])", R"("joints":[1,4])").replace(text.find(R"("children":[4])"), 14, R"("children":[ ])"));
    refused("does not fit", with(text, R"("joints":[1,2])", R"("joints":[1])"));
    refused("mirrored", with(text, R"("scale":[2,2,2])", R"("scale":[2,-2,2])"));
    refused("which bones", with(text, R"(,"JOINTS_0":2,"WEIGHTS_0":3)", ""));
    refused("no valid glTF", with(text, R"("input":5)", R"("input":9)"));
    refused("", with(text, R"("output":6)", R"("output":7)"));
    refused("", with(text, R"("output":6)", R"("output":77)"));
    Bytes numbers = data();
    numbers[72] = 2;  // a third joint
    refused("follows a bone that is not there", text, numbers);
    const auto put = [&](std::size_t at, float value) {
        numbers = data();
        const auto bits = std::bit_cast<std::uint32_t>(value);
        for (std::size_t i = 0; i < 4; ++i) {
            numbers[at + i] = static_cast<std::uint8_t>(bits >> (8 * i));
        }
    };
    put(84, -1), refused("less than not at all", text, numbers);
    put(264, 0.25F), refused("do not follow each other", text, numbers);
    put(268, 1e9F), refused("takes longer", text, numbers);
    put(268, std::nanf("")), refused("do not follow each other", text, numbers);
    put(284, 0), refused("a turn that is none", text, numbers);
}

// Random damage: to the file, and to our own with a right checksum over it, which sample() must then survive too.
void test_damage() {
    Dice dice;
    const Bytes good = glb(std::string(kText), data());
    int well = 0, refused = 0;
    const auto use = [&](const ShapeModel& model) {
        for (const Clip& clip : model.clips) {
            std::vector<BonePose> stance(clip.bones());
            clip.sample(clip.seconds() * 0.37F, stance), clip.sample(clip.seconds(), stance);
        }
        ++well;
    };
    for (int i = 0; i < 6000; ++i) {
        Bytes bad = good;
        for (std::uint32_t k = dice.next(3) + 1; k > 0; --k) {
            bad[dice.next(static_cast<std::uint32_t>(bad.size()))] = i % 2 == 0 ? static_cast<std::uint8_t>(dice.next(256)) : static_cast<std::uint8_t>('0' + dice.next(10));
        }
        write_file(kFile, bad);
        try {
            use(convert::read_gltf(kFile).model);
        } catch (const std::runtime_error&) {
            ++refused;
        }
    }
    CHECK(well > 300 && refused > 1000);
    std::println("of 6000 damaged models with bones {} could still be read and {} were refused", well, refused);
    const Bytes ours = packed(convert::read_gltf((write_file(kFile, good), kFile)).model);
    well = refused = 0;
    for (int i = 0; i < 20'000; ++i) {
        Bytes bad = ours;
        for (std::uint32_t k = dice.next(2) + 1; k > 0; --k) {
            bad[16 + dice.next(static_cast<std::uint32_t>(bad.size() - 16))] = static_cast<std::uint8_t>(dice.next(256));
        }
        const std::uint64_t sum = checksum(ByteView(bad).subspan(16));
        for (std::size_t k = 0; k < 8; ++k) {
            bad[8 + k] = static_cast<std::uint8_t>(sum >> (8 * k));
        }
        try {
            std::vector<std::string> unknown;  // or the log is full of names
            use(unpacked(bad, &unknown));
        } catch (const std::runtime_error&) {
            ++refused;
        }
    }
    CHECK(well > 1000 && refused > 1000);
    std::println("and of 20000 of our own {} and {}", well, refused);
}

}  // namespace

int main() {
    test_movement();
    test_other_ways();
    test_traps();
    test_damage();
    std::filesystem::remove(kFile);
}
