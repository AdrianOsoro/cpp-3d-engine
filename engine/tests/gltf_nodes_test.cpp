// The things of a glTF model, kept beside what is drawn: put together again from them, each mesh in the place of each thing that shows it, the model is the same one.
#include <unistd.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <filesystem>
#include <format>
#include <print>
#include <string>
#include <string_view>
#include <vector>

#include "engine/animation/skeleton.hpp"
#include "engine/base/files.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/small_glb.hpp"
#include "engine/tools/convert/gltf.hpp"

using namespace engine;

namespace {

const std::filesystem::path kModels = std::filesystem::path(PROJECT_DIR) / "engine/tests/models";
const std::filesystem::path kFile = std::filesystem::temp_directory_path() / std::format("engine_gltf_nodes_test_{}.glb", getpid());

// What the corners of one model are off those of the other, at most: metres, and how far normals lean.
struct Off {
    float metres = 0, lean = 0;
    float reach = 1;  // how far the model reaches: a float is exact to so much of it
};
Off put_together(const ShapeModel& model) {
    std::vector<Shape> parts(model.parts.size());
    const std::vector<Placement> places = places_of(model);
    for (std::size_t i = 0; i < model.nodes.size(); ++i) {
        if (model.nodes[i].mesh == kNoMesh) {
            continue;
        }
        const ShapeMesh& mesh = model.meshes[model.nodes[i].mesh];
        const Placement at = mesh.stands == kNoNode ? Placement{} : places[i];
        // For normals: its cofactors.
        const std::array<float, 12>& m = at.m;
        const Placement of_normals{{m[5] * m[10] - m[6] * m[9], m[6] * m[8] - m[4] * m[10], m[4] * m[9] - m[5] * m[8], 0, m[2] * m[9] - m[1] * m[10], m[0] * m[10] - m[2] * m[8], m[1] * m[8] - m[0] * m[9], 0, m[1] * m[6] - m[2] * m[5], m[2] * m[4] - m[0] * m[6], m[0] * m[5] - m[1] * m[4], 0}};
        for (const ShapePiece& piece : mesh.pieces) {
            const Shape one = piece_of(model, mesh, piece);
            Shape& to = parts[piece.part];
            const auto first = static_cast<std::uint32_t>(to.corners.size());
            for (ShapeCorner corner : one.corners) {
                corner.at = at.put(corner.at), corner.normal = unit(of_normals.turned(corner.normal));
                to.corners.push_back(corner);
            }
            std::ranges::for_each(one.triangles, [&](std::uint32_t corner) { to.triangles.push_back(first + corner); });
        }
    }
    Off off;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const Shape& was = model.parts[i].shape;
        CHECK(parts[i].triangles == was.triangles && parts[i].corners.size() == was.corners.size());
        for (std::size_t k = 0; k < was.corners.size(); ++k) {
            off.metres = std::max(off.metres, length(parts[i].corners[k].at - was.corners[k].at));
            off.reach = std::max(off.reach, length(was.corners[k].at));
            off.lean = std::max(off.lean, length(parts[i].corners[k].normal - was.corners[k].normal));
            CHECK(parts[i].corners[k].texture == was.corners[k].texture);
        }
    }
    return off;
}

void look_at(const std::filesystem::path& file) {
    const convert::Read got = convert::read_gltf(file);
    const ShapeModel& model = got.model;
    const Off off = put_together(model);
    ShapeModel without = model;
    without.nodes.clear(), without.meshes.clear();
    const auto shows = std::ranges::count_if(model.nodes, [](const ShapeNode& one) { return one.mesh != kNoMesh; }), baked = std::ranges::count_if(model.nodes, &ShapeNode::baked);
    std::println("{}: {} things, of which {} show one of {} meshes and {} are mirrored or lean; {} bytes, without them {}; put together again {:.6f} mm and {:.6f} off", file.filename().string(), model.nodes.size(), shows, model.meshes.size(), baked, packed(model).size(), packed(without).size(), off.metres * 1000, off.lean);
    std::ranges::for_each(got.drawn_otherwise, [](const std::string& one) { std::println("  {}", one); });
    CHECK(off.metres < 1e-6F * off.reach && off.lean < 2e-3F);
    const Bytes bytes = packed(model);
    CHECK(packed(unpacked(bytes)) == bytes);
}

// A wedge of two triangles: places, normals, places on pictures, corners. None of its sides is like another, so that whatever goes wrong is seen.
Bytes wedge() {
    ByteWriter out;
    for (const float value : {0.0F, 0.0F, 0.0F, 2.0F, 0.0F, 0.5F, 2.0F, 1.0F, 0.0F, 0.0F, 3.0F, 1.0F}) {
        out.number(std::bit_cast<std::uint32_t>(value));
    }
    for (const float value : {0.0F, 0.6F, 0.8F, 0.0F, 0.0F, 1.0F, 0.6F, 0.0F, 0.8F, 0.0F, 0.0F, 1.0F, 0.0F, 1.0F, 1.0F, 1.0F, 1.0F, 0.0F, 0.0F, 0.0F}) {
        out.number(std::bit_cast<std::uint32_t>(value));
    }
    for (const std::uint16_t corner : std::initializer_list<std::uint16_t>{0, 1, 2, 0, 2, 3}) {
        out.number(corner);
    }
    for (const float value : {0.0F, 1.0F, 0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F}) {  // two moments, and a turn for each: none, and half round
        out.number(std::bit_cast<std::uint32_t>(value));
    }
    return out.take();
}
// Of its meshes 3 is a good piece, one of a strip with a single corner and one of a triangle that is a line, each of another material; and 4 is the strip alone.
// `meshes`: 0 and 1 have the same numbers in lists of their own, 2 has another material.
convert::Read with_nodes(const std::string& scene, const std::string& nodes, const std::string& more = "") {
    const auto primitive = [](int list, int material) { return std::format(R"({{"attributes":{{"POSITION":{},"NORMAL":1,"TEXCOORD_0":2}},"indices":3,"material":{}}})", list, material); };
    write_file(kFile, glb(std::format(R"({{"asset":{{"version":"2.0"}},{}"scenes":[{{"nodes":[{}]}}],"nodes":[{}],"meshes":[{{"name":"wheel","primitives":[{},{}]}},{{"name":"wheel.001","primitives":[{},{}]}},{{"name":"other","primitives":[{}]}},
{{"name":"half","primitives":[{},{{"attributes":{{"POSITION":0,"NORMAL":1}},"indices":7,"mode":5,"material":1}},{{"attributes":{{"POSITION":0}},"indices":8,"material":2}}]}},{{"name":"none","primitives":[{{"attributes":{{"POSITION":0}},"indices":7,"mode":5,"material":1}}]}}],
"materials":[{{"name":"rubber"}},{{"name":"steel"}},{{"name":"pane","alphaMode":"BLEND","pbrMetallicRoughness":{{"baseColorFactor":[1,1,1,0.5]}}}}],
"accessors":[{{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[0,0,0],"max":[2,3,1]}},{{"bufferView":1,"componentType":5126,"count":4,"type":"VEC3"}},{{"bufferView":2,"componentType":5126,"count":4,"type":"VEC2"}},
{{"bufferView":3,"componentType":5123,"count":6,"type":"SCALAR"}},{{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[0,0,0],"max":[2,3,1]}},
{{"bufferView":4,"componentType":5126,"count":2,"type":"SCALAR","min":[0],"max":[1]}},{{"bufferView":5,"componentType":5126,"count":2,"type":"VEC4"}},
{{"bufferView":3,"componentType":5123,"count":1,"type":"SCALAR"}},{{"bufferView":3,"byteOffset":4,"componentType":5123,"count":3,"type":"SCALAR"}}],
"bufferViews":[{{"buffer":0,"byteLength":48}},{{"buffer":0,"byteOffset":48,"byteLength":48}},{{"buffer":0,"byteOffset":96,"byteLength":32}},{{"buffer":0,"byteOffset":128,"byteLength":12}},
{{"buffer":0,"byteOffset":140,"byteLength":8}},{{"buffer":0,"byteOffset":148,"byteLength":32}}],"buffers":[{{"byteLength":180}}]}})",
                                  more, scene, nodes, primitive(0, 0), primitive(0, 1), primitive(4, 0), primitive(4, 1), primitive(0, 2), primitive(0, 0)), wedge()));
    return convert::read_gltf(kFile);
}
bool near(Vec3 a, Vec3 b) { return length(a - b) < 1e-5F; }

void test_names_and_places() {
    const convert::Read got = with_nodes("0", R"({"name":"car","translation":[1,2,3],"children":[1,2,3,4]},{"name":"left","mesh":0,"translation":[4,0,5]},{"name":"right","mesh":1,"rotation":[0,0.70710678,0,0.70710678],"scale":[1,2,3]},{"mesh":2},{"name":"eye"})");
    const ShapeModel& model = got.model;
    CHECK(model.nodes.size() == 5 && model.nodes[0].name == "car" && model.nodes[0].parent == kNoNode && model.nodes[0].mesh == kNoMesh && near(model.nodes[0].at, {-1, 2, -3}));
    const auto called = [&](std::string_view name) { return *std::ranges::find(model.nodes, name, &ShapeNode::name); };
    CHECK(called("left").parent == 0 && near(called("left").at, {-4, 0, -5}) && near(called("left").size, {1, 1, 1}) && called("left").turn == Quat{} && called("eye").mesh == kNoMesh);
    CHECK(near(called("right").size, {1, 2, 3}) && std::abs(std::abs(dot(called("right").turn, turn_about({0, 1, 0}, 1.5707963F))) - 1) < 1e-6F && !called("right").baked);
    // Two meshes that are alike in all but the name are one; what is of another material is another one.
    CHECK(model.meshes.size() == 2 && called("left").mesh == called("right").mesh && called("").mesh != called("left").mesh && model.meshes[called("left").mesh].pieces.size() == 2);
    const ShapeMesh& wheel = model.meshes[called("left").mesh];
    CHECK(model.materials[model.parts[wheel.pieces[0].part].material].name == "rubber" && model.materials[model.parts[wheel.pieces[1].part].material].name == "steel");
    const Shape alone = piece_of(model, wheel, wheel.pieces[0]);
    CHECK(near(alone.corners[3].at, {0, 3, -1}) && near(alone.corners[1].at, {-2, 0, -0.5F}) && near(alone.corners[0].normal, {0, 0.6F, -0.8F}));  // as it was made, and its front to -z like all of ours
    CHECK(put_together(model).metres < 1e-6F);
    CHECK(got.left_out.empty() && got.drawn_otherwise.size() == 2 && got.drawn_otherwise[0].contains("5 things") && got.drawn_otherwise[1].contains("BLEND") && got.drawn_otherwise[1].contains("glass"));
}

void test_what_cannot_be_said() {
    // Mirrored, as the wheels of the other side: the mirror goes into the corners, of the mesh and of what hangs below, and the two that are mirrored alike share a mesh.
    const ShapeModel mirrored = with_nodes("0", R"({"name":"axle","scale":[-2,2,2],"rotation":[0.5,0.5,0.5,0.5],"mesh":0,"children":[1,2]},{"name":"a","translation":[1,2,3],"mesh":0},{"name":"b","translation":[3,2,3],"mesh":0,"children":[3]},{"name":"back again","scale":[1,-1,1],"mesh":0})").model;
    const auto called = [](const ShapeModel& model, std::string_view name) { return *std::ranges::find(model.nodes, name, &ShapeNode::name); };
    CHECK(called(mirrored, "axle").baked && called(mirrored, "a").baked && !called(mirrored, "back again").baked && near(called(mirrored, "axle").size, {2, 2, 2}));
    CHECK(called(mirrored, "axle").mesh == called(mirrored, "a").mesh && called(mirrored, "a").mesh == called(mirrored, "b").mesh && called(mirrored, "back again").mesh != called(mirrored, "a").mesh && mirrored.meshes.size() == 2);
    CHECK(put_together(mirrored).metres < 2e-6F && put_together(mirrored).lean < 1e-5F);
    // One that leans, and something turned under it; and one that is so because what is above it is stretched is exactly what the numbers say, for they are put one after another.
    const ShapeModel leans = with_nodes("0", R"({"name":"leans","matrix":[1,0,0,0, 0.5,1,0,0, 0.25,-0.5,2,0, 1,2,3,1],"mesh":0,"children":[1]},{"name":"below","rotation":[0,0.6,0,0.8],"translation":[1,0,0],"mesh":0})").model;
    CHECK(called(leans, "leans").baked && called(leans, "below").baked && leans.meshes.size() == 2 && put_together(leans).metres < 2e-6F && put_together(leans).lean < 1e-5F);
    const ShapeModel stretched = with_nodes("0", R"({"name":"wide","scale":[3,1,1],"children":[1]},{"name":"below","rotation":[0,0.6,0,0.8],"mesh":0})").model;
    CHECK(!called(stretched, "below").baked && put_together(stretched).metres < 2e-6F);
    // Squeezed flat: no mesh, and no end of the program.
    const ShapeModel flat = with_nodes("0,2", R"({"name":"flat","scale":[1,0,1],"mesh":0,"children":[1]},{"name":"below","mesh":0},{"name":"good","mesh":0})").model;
    CHECK(called(flat, "flat").mesh == kNoMesh && called(flat, "below").mesh == kNoMesh && called(flat, "good").mesh == 0 && put_together(flat).metres < 1e-6F);
}

// A piece without a triangle is none, whether its material has others or not.
void test_empty_pieces() {
    const ShapeModel alone = with_nodes("0,1", R"({"name":"half","mesh":3},{"name":"none","mesh":4})").model;
    CHECK(alone.parts.size() == 1 && alone.meshes.size() == 1 && alone.meshes[0].pieces.size() == 1 && alone.nodes.size() == 2 && put_together(alone).metres < 1e-6F);
    CHECK(std::ranges::count(alone.nodes, kNoMesh, &ShapeNode::mesh) == 1);
    const ShapeModel more = with_nodes("0,1", R"({"name":"half","mesh":3},{"name":"pane","mesh":2})").model;
    CHECK(more.parts.size() == 2 && more.meshes.size() == 2 && put_together(more).metres < 1e-6F);
    CHECK(std::ranges::all_of(more.meshes, [](const ShapeMesh& one) { return one.pieces.size() == 1 && one.pieces[0].triangles == 6; }));
}

// Squeezed so flat that only rounding keeps it from being nothing: the thing stays, its mesh goes, and that is told. What is merely thin stays.
void test_nearly_flat() {
    for (const std::string& squeezed : std::vector<std::string>{R"("matrix":[0.1,0.2,0.3,0, 0.3,0.6,0.9,0, 0,0,1,0, 0,0,0,1])", R"("rotation":[0.18257419,0.36514837,0.5477226,0.73029674],"scale":[1,1e-12,1])", R"("scale":[1e-30,1e-30,1e-30])"}) {
        const convert::Read got = with_nodes("0,2", "{\"name\":\"flat\"," + squeezed + R"(,"mesh":0,"children":[1]},{"name":"below","rotation":[0.5,0.5,0.5,0.5],"scale":[1,2,3],"mesh":0},{"name":"good","mesh":0})");
        CHECK(std::ranges::count(got.model.nodes, kNoMesh, &ShapeNode::mesh) == 2 && got.model.nodes.size() == 3 && put_together(got.model).metres < 1e-6F);
        CHECK(std::ranges::any_of(got.left_out, [](const std::string& one) { return one.contains("wheel") && one.contains("squeezed flat"); }));
    }
    const convert::Read thin = with_nodes("0", R"({"name":"thin","rotation":[0.5,0.5,0.5,0.5],"scale":[1,1e-5,1],"mesh":0})");
    CHECK(thin.left_out.empty() && thin.model.nodes[0].mesh == 0 && put_together(thin.model).metres < 1e-6F);
}

// What moves has a bone, and where the bone takes the thing its mesh lies as its skin does.
void test_bones() {
    const ShapeModel model = with_nodes("0", R"({"name":"chest","translation":[1,2,3],"children":[1]},{"name":"lid","translation":[0,1,-2],"rotation":[0.6,0,0,0.8],"scale":[2,2,2],"mesh":1,"children":[2]},{"name":"knob","translation":[1,1,0],"scale":[1,2,1],"mesh":2})",
                                        R"("animations":[{"name":"opens","channels":[{"sampler":0,"target":{"node":1,"path":"rotation"}}],"samplers":[{"input":5,"output":6}]}],)").model;
    CHECK(!model.skeleton.bones.empty() && !model.clips.empty());
    const std::vector<Placement> places = places_of(model);
    std::vector<BonePose> stance = model.skeleton.rest(), stood(stance.size()), rest(stance.size());
    stand(model.skeleton, stance, rest);
    model.clips[0].sample(model.clips[0].seconds() * 0.4F, stance);
    stand(model.skeleton, stance, stood);
    std::vector<Placement> skins(stance.size());
    skin(model.skeleton, stood, skins);
    int moved = 0;
    for (std::size_t i = 0; i < model.nodes.size(); ++i) {
        if (model.nodes[i].mesh == kNoMesh || model.meshes[model.nodes[i].mesh].stands == kNoNode) {
            continue;
        }
        std::uint32_t above = static_cast<std::uint32_t>(i);
        while (above != kNoNode && model.nodes[above].bone == kNoBone) {
            above = model.nodes[above].parent;
        }
        const std::uint32_t bone = above != kNoNode ? model.nodes[above].bone : 0;
        const BonePose goes = stood[bone] * inverse(rest[bone]);
        const ShapeMesh& mesh = model.meshes[model.nodes[i].mesh];
        CHECK(mesh.stands == i);  // here nothing is shown twice, so its corners are those of the part
        for (const ShapePiece& piece : mesh.pieces) {
            const Shape one = piece_of(model, mesh, piece);
            const Shape& all = model.parts[piece.part].shape;
            for (std::size_t k = 0; k < one.corners.size(); ++k) {
                const ShapeCorner& drawn = all.corners[piece.corner + k];
                const Vec3 now = skins[all.skin[piece.corner + k].bones[0]].put(drawn.at);
                CHECK(length(goes.put(places[i].put(one.corners[k].at)) - now) < 1e-5F);
                moved += length(now - drawn.at) > 0.01F ? 1 : 0;
            }
        }
    }
    CHECK(moved > 0);
}

}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        look_at(argv[i]);
    }
    if (argc > 1) {
        return 0;
    }
    test_names_and_places();
    test_what_cannot_be_said();
    test_empty_pieces();
    test_nearly_flat();
    test_bones();
    for (const std::string_view file : {"chair.glb", "chest.glb", "crate.gltf", "lamp.gltf", "person.glb", "materials/transforms.glb", "materials/normals.glb"}) {
        look_at(kModels / file);
    }
    std::filesystem::remove(kFile);
}
