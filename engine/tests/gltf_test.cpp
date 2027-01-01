// The converter: models written here by hand, read, saved in our own file and loaded again. Then the same models damaged in every way that a
// stranger, or a broken disk, might think of: each has to be refused in words, and none may read what it should not.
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
#include <tuple>
#include <vector>

#include "engine/base/files.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tests/small_glb.hpp"
#include "engine/tests/small_pictures.hpp"
#include "engine/tools/convert/gltf.hpp"
#include "engine/tools/convert/holes.hpp"
#include "engine/tools/convert/picture.hpp"

using namespace engine;

namespace {

const std::filesystem::path kFolder = std::filesystem::temp_directory_path() / std::format("engine_gltf_test_{}", getpid());  // two builds may test at once

// One square, 2 wide (x) and 1 high (y), that looks to +z, which is the front in glTF. The picture's right is +x, its down is -y.
Bytes square_data() {
    ByteWriter out;
    const auto put = [&](std::initializer_list<float> values) {
        for (const float value : values) {
            out.number(std::bit_cast<std::uint32_t>(value));
        }
    };
    put({0, 0, 0, 2, 0, 0, 2, 1, 0, 0, 1, 0});                    // places, from 0
    put({0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1});                    // normals, from 48
    put({1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1});        // tangents, from 96
    put({0, 1, 1, 1, 1, 0, 0, 0});                                // places on the picture, from 160
    for (const std::uint16_t corner : std::initializer_list<std::uint16_t>{0, 1, 2, 0, 2, 3}) {  // from 192, 12 bytes
        out.number(corner);
    }
    return out.take();
}
constexpr std::string_view kSquare = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
"nodes":[{"name":"top","translation":[10,0,0],"children":[1]},{"mesh":0,"scale":[1,3,1]}],
"meshes":[{"name":"square","primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TANGENT":2,"TEXCOORD_0":3},"indices":4,"material":0}]}],
"materials":[{"name":"copper","pbrMetallicRoughness":{"baseColorFactor":[0.9,0.5,0.3,1],"metallicFactor":1,"roughnessFactor":0.25},"emissiveFactor":[0,0.5,0],"extensions":{"KHR_materials_emissive_strength":{"emissiveStrength":4}}}],
"accessors":[{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[0,0,0],"max":[2,1,0]},{"bufferView":1,"componentType":5126,"count":4,"type":"VEC3"},
{"bufferView":2,"componentType":5126,"count":4,"type":"VEC4"},{"bufferView":3,"componentType":5126,"count":4,"type":"VEC2"},{"bufferView":4,"componentType":5123,"count":6,"type":"SCALAR"}],
"bufferViews":[{"buffer":0,"byteLength":48},{"buffer":0,"byteOffset":48,"byteLength":48},{"buffer":0,"byteOffset":96,"byteLength":64},{"buffer":0,"byteOffset":160,"byteLength":32},{"buffer":0,"byteOffset":192,"byteLength":12}],
"buffers":[{"byteLength":204}],"extensionsUsed":["KHR_materials_emissive_strength"]})";

convert::Read read(ByteView file, const char* name = "model.glb") {
    write_file(kFolder / name, file);
    return convert::read_gltf(kFolder / name);
}
bool near(Vec3 a, Vec3 b) { return dot(a - b, a - b) < 1e-10F; }

// Each triangle looks where its normals look, and `along` and what follows from it are where the picture's numbers grow.
void check_sides(const Shape& shape) {
    CHECK(!shape.triangles.empty());
    for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
        const ShapeCorner a = shape.corners[shape.triangles[i]], b = shape.corners[shape.triangles[i + 1]], c = shape.corners[shape.triangles[i + 2]];
        const Vec3 one = b.at - a.at, two = c.at - a.at;
        CHECK(near(unit(cross(one, two)), a.normal));
        const float u1 = b.texture[0] - a.texture[0], v1 = b.texture[1] - a.texture[1], u2 = c.texture[0] - a.texture[0], v2 = c.texture[1] - a.texture[1], whole = u1 * v2 - u2 * v1;
        const Vec3 along{a.along[0], a.along[1], a.along[2]};
        CHECK(near(unit((one * v2 - two * v1) * (1 / whole)), along) && near(unit((two * u1 - one * u2) * (1 / whole)), cross(a.normal, along) * a.along[3]));
    }
}

void test_square() {
    const convert::Read got = read(glb(std::string(kSquare), square_data()));
    CHECK(got.left_out.empty() && got.model.parts.size() == 1 && got.model.materials.size() == 1);
    ShapeMaterial copper{.name = "copper", .colour = {0.9F, 0.5F, 0.3F}, .metal = 1, .rough = 0.25F, .glows = {0, 2, 0}};
    copper.maps.emplace().rough = 0.25F, copper.maps->glows = {0, 2, 0};
    copper.original.emplace().colour = copper.colour;
    CHECK(got.model.materials[0] == copper);
    const Shape& shape = got.model.parts[0].shape;
    CHECK(shape.corners.size() == 4 && shape.triangles.size() == 6);
    // It stood 10 to the right as seen from behind, three times as high; its front looked to +z, and ours looks to -z.
    CHECK(near(shape.corners[0].at, {-10, 0, 0}) && near(shape.corners[2].at, {-12, 3, 0}) && near(shape.corners[0].normal, {0, 0, -1}));
    check_sides(shape);
    // Mirrored: still seen from outside, and its picture is mirrored with it.
    const Shape mirrored = read(glb(with(std::string(kSquare), "[1,3,1]", "[-1,3,1]"), square_data())).model.parts[0].shape;
    CHECK(near(mirrored.corners[2].at, {-8, 3, 0}) && near(mirrored.corners[0].normal, {0, 0, -1}));
    check_sides(mirrored);
    // Our own file gives back the same bytes, and so the same model.
    const Bytes bytes = packed(got.model);
    CHECK(packed(unpacked(bytes)) == bytes);
    save_shape_model(kFolder / "model.shape", got.model);
    CHECK(packed(load_shape_model(kFolder / "model.shape")) == bytes);
}

void test_other_ways() {
    const std::string text(kSquare);
    // Without normals each triangle is flat, and none shares a corner.
    const Shape flat = read(glb(with(text, R"("NORMAL":1,"TANGENT":2,)", ""), square_data())).model.parts[0].shape;
    CHECK(flat.corners.size() == 6 && near(flat.corners[5].normal, {0, 0, -1}));
    // A strip and a fan of the same four corners.
    Bytes data = square_data();
    for (const std::string_view mode : {R"("mode":6,)", R"("mode":5,)"}) {
        Bytes own = data;
        if (mode == R"("mode":5,)") {  // the strip goes 0 1 3 2
            for (const auto& [from, each] : {std::pair{0U, 12U}, {48U, 12U}, {96U, 16U}, {160U, 8U}}) {
                std::swap_ranges(own.begin() + from + 2 * each, own.begin() + from + 3 * each, own.begin() + from + 3 * each);
            }
        }
        const Shape shape = read(glb(with(text, R"("indices":4,)", mode), own)).model.parts[0].shape;
        CHECK(shape.triangles.size() == 6);
        check_sides(shape);
    }
    // The data in a file beside it, and one that is named but lies elsewhere.
    write_file(kFolder / "a b.bin", data);
    const std::string beside = with(text, R"({"byteLength":204})", R"({"byteLength":204,"uri":"a%20b.bin"})");
    check_sides(read(view_of(beside), "model.gltf").model.parts[0].shape);
    for (const std::string_view uri : {"../a.bin", "%2e%2e/a.bin", "/etc/passwd", "%2Fetc/passwd", "file:///etc/passwd", "x/../../a.bin", "..\\\\a.bin", ""}) {
        CHECK(throws<std::runtime_error>([&] { read(view_of(with(beside, "a%20b.bin", uri)), "model.gltf"); }));
    }
    CHECK(throws<std::runtime_error>([&] { read(view_of(with(beside, "a%20b.bin", "missing.bin")), "model.gltf"); }));
    // What is left out is told.
    const convert::Read told = read(glb(with(text, R"("material":0)", R"("material":0,"targets":[{"POSITION":0}])"), data));
    CHECK(told.left_out.size() == 1 && told.left_out[0] == "its shape keys");
}

void refused(std::string_view why, const std::string& text) {
    std::string told;
    try {
        read(glb(text, square_data()));
    } catch (const std::runtime_error& error) {
        told = error.what();
    }
    if (!told.contains(why)) {
        std::println(stderr, "wanted '{}', got '{}'", why, told);
    }
    CHECK(told.contains(why) && told.contains("model.glb"));
}

void test_traps() {
    const std::string text(kSquare);
    constexpr std::string_view kHuge = "18446744073709551615";  // one less than nothing, for a program that adds without care
    refused("no valid glTF", with(text, R"("scale":[1,3,1])", R"("scale":[1,3,1],"children":[0])"));
    refused("", with(text, R"("children":[1])", R"("children":[1,1])"));
    refused("", with(text, R"("count":6)", R"("count":7)"));
    refused("", with(text, R"("count":6)", std::format(R"("count":{})", kHuge)));
    refused("", with(text, R"("byteOffset":192)", std::format(R"("byteOffset":{})", kHuge)));
    refused("", with(text, R"("bufferView":4,)", std::format(R"("bufferView":4,"byteOffset":{},)", kHuge)));
    refused("", with(text, R"("byteOffset":48,)", R"("byteOffset":48,"byteStride":4611686018427387904,)"));
    refused("", with(text, R"("buffers":[{"byteLength":204}])", R"("buffers":[{"byteLength":4000000000}])"));
    refused("", with(text, R"("material":0)", R"("material":7)"));
    refused("", with(text, R"("mesh":0)", R"("mesh":-5)"));
    refused("", with(text, R"("bufferView":1,)", ""));
    refused("between two numbers", with(text, R"("byteOffset":48,"byteLength":48)", R"("byteOffset":49,"byteLength":48)"));
    refused("between two numbers", with(text, R"("byteOffset":48,"byteLength":48)", R"("byteOffset":48,"byteStride":13,"byteLength":60)"));
    refused("sparse", with(text, R"("count":6,)", R"("count":6,"sparse":{"count":1,"indices":{"bufferView":4,"componentType":5123},"values":{"bufferView":4}},)"));
    refused("KHR_draco", with(text, R"("extensionsUsed")", R"("extensionsRequired":["KHR_draco_mesh_compression"],"extensionsUsed")"));
    refused("bounds", with(text, R"("roughnessFactor":0.25)", R"("roughnessFactor":-3)"));
    refused("no triangles", with(text, "[1,3,1]", "[1,0,1]"));
    refused("1.0", with(text, R"("version":"2.0")", R"("version":"1.0")"));
    Bytes data = square_data();
    data[192] = 9;  // a corner that is not there
    CHECK(throws<std::runtime_error>([&] { read(glb(text, data)); }));
    data = square_data();
    data[2] = 0xc0, data[3] = 0x7f;  // no number
    CHECK(throws<std::runtime_error>([&] { read(glb(text, data)); }));
}

// The square with a picture of its colour. `image`: where the picture is to be found.
std::string pictured(std::string_view image) {
    const std::string text = with(std::string(kSquare), R"("metallicFactor":1)", R"("baseColorTexture":{"index":0},"metallicFactor":1)");
    return with(text, R"("buffers":)", std::format(R"("textures":[{{"source":0}}],"images":[{}],"buffers":)", image));
}
std::string in_text(std::string_view letters) { return pictured(std::format(R"({{"uri":"data:image/png;base64,{}"}})", letters)); }
// The same with the picture behind the other data.
Bytes with_picture_inside(ByteView picture) {
    Bytes data = square_data();
    std::string text = pictured(R"({"bufferView":5,"mimeType":"image/png"})");
    text = with(text, R"("byteOffset":192,"byteLength":12})", std::format(R"("byteOffset":192,"byteLength":12}},{{"buffer":0,"byteOffset":204,"byteLength":{}}})", picture.size()));
    text = with(text, R"({"byteLength":204})", std::format(R"({{"byteLength":{}}})", 204 + picture.size()));
    data.insert(data.end(), picture.begin(), picture.end());
    data.resize((data.size() + 3) / 4 * 4);
    return glb(text, data);
}

// Each extension that we do not read is named: what the file cannot do without is refused, and the rest left out.
void test_extensions() {
    const std::string text(kSquare), used = R"("extensionsUsed":["KHR_materials_emissive_strength"])";
    const auto uses = [&](const std::string& names) { return with(text, used, R"("extensionsUsed":["KHR_materials_emissive_strength",)" + names + "]"); };
    const auto needs = [&](const std::string& names) { return with(text, used, R"("extensionsRequired":[)" + names + R"(],"extensionsUsed":["KHR_materials_emissive_strength",)" + names + "]"); };
    const convert::Read one = read(glb(uses(R"("KHR_materials_iridescence")"), square_data()));
    CHECK(one.left_out.size() == 1 && one.left_out[0] == "the extension KHR_materials_iridescence, which we do not know");
    const convert::Read three = read(glb(uses(R"("KHR_materials_iridescence","ACME_wheels","KHR_materials_clearcoat","KHR_materials_sheen","ACME_wheels")"), square_data()));
    CHECK(three.left_out.size() == 1 && three.left_out[0] == "the extensions ACME_wheels, KHR_materials_iridescence and KHR_materials_sheen, which we do not know");
    refused("it needs the extension ACME_wheels, which we do not know", needs(R"("ACME_wheels")"));
    refused("it needs the extensions ACME_doors and ACME_wheels, which we do not know", needs(R"("ACME_wheels","ACME_doors")"));
    // What we do read may also be needed.
    CHECK(read(glb(needs(R"("KHR_materials_transmission","KHR_materials_clearcoat","KHR_texture_transform","KHR_materials_ior","KHR_materials_specular","KHR_lights_punctual")"), square_data())).left_out.empty());
    std::string many = R"("A_0")";
    for (int i = 1; i < 1000; ++i) {
        many += std::format(R"(,"A_{}")", i);
    }
    const convert::Read long_list = read(glb(uses(many), square_data()));
    CHECK(long_list.left_out.size() == 1 && long_list.left_out[0].ends_with("and 980 more, which we do not know") && long_list.left_out[0].size() < 1000);
    // Where a surface is clear or varnished may stand in a picture, and that we do not read.
    const std::string varnished = with(text, R"("extensions":{"KHR_materials_emissive_strength":{"emissiveStrength":4}})", R"("extensions":{"KHR_materials_clearcoat":{"clearcoatFactor":1,"clearcoatTexture":{"index":0}}})");
    const convert::Read spots = read(glb(with(varnished, R"("buffers":)", R"("images":[{"uri":"a.png"}],"textures":[{"source":0}],"buffers":)"), square_data()));
    CHECK(spots.left_out.size() == 1 && spots.left_out[0].contains("varnished"));
}

void test_pictures() {
    const auto right = [](const convert::Read& got) {
        CHECK(got.left_out.empty() && got.model.pictures.size() == 1 && got.model.materials[0].picture == 0);
        const Image& picture = got.model.pictures[0];
        CHECK(picture.width == 4 && picture.height == 2 && picture.rgba.size() == 32);
        CHECK((Bytes(picture.rgba.begin(), picture.rgba.begin() + 8) == Bytes{255, 0, 0, 255, 0, 255, 0, 255}));  // from the upper left
        CHECK((Bytes(picture.rgba.end() - 4, picture.rgba.end()) == Bytes{100, 110, 120, 255}));
    };
    // In the data, in the text, and in a file beside it.
    const convert::Read inside = read(with_picture_inside(kSmallPng));
    right(inside);
    right(read(glb(in_text(kSmallPngText), square_data())));
    write_file(kFolder / "a b.png", kSmallPng);
    right(read(glb(pictured(R"({"uri":"a%20b.png"})"), square_data())));
    // Our own file keeps it, and refuses a material that wants another one.
    const Bytes bytes = packed(inside.model);
    const ShapeModel again = unpacked(bytes);
    CHECK(packed(again) == bytes && again.pictures.size() == 1 && again.pictures[0].rgba == inside.model.pictures[0].rgba && again.materials == inside.model.materials);
    ShapeModel wrong = inside.model;
    wrong.materials[0].picture = 1;
    CHECK(throws<std::invalid_argument>([&] { packed(wrong); }));
    // Two materials with the same picture share it.
    const std::string twice = with(in_text(kSmallPngText), R"("materials":[)", R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}},)");
    CHECK(read(glb(twice, square_data())).model.pictures.size() == 1);
    // A JPEG is never exact.
    const Image jpeg = convert::read_picture(kSmallJpeg);
    CHECK(jpeg.width == 16 && jpeg.height == 16 && std::abs(jpeg.rgba[0] - 200) < 12 && std::abs(jpeg.rgba[2] - 30) < 12 && std::abs(jpeg.rgba[4 * 15 + 2] - 200) < 12);

    for (const std::string_view uri : {"../a.png", "/etc/passwd", "file:///etc/passwd", "missing.png", "a.bin/../../x.png"}) {
        CHECK(throws<std::runtime_error>([&] { read(glb(pictured(std::format(R"({{"uri":"{}"}})", uri)), square_data())); }));
    }
    CHECK(throws<std::runtime_error>([&] { read(with_picture_inside(kWidePng)); }));
    CHECK(throws<std::runtime_error>([] { convert::read_picture({}); }) && throws<std::runtime_error>([] { convert::read_picture(ByteView(kSmallPng).first(20)); }));
    refused("damaged", in_text("iVBOR*w0KGgo="));
    refused("damaged", in_text(""));
    refused("base64", pictured(R"({"uri":"data:image/png,abc"})"));
    refused("no data", pictured(R"({})"));
    // What we cannot do yet is told, and the model still comes.
    const auto tells = [](const std::string& text, std::string_view what, bool worn) {
        const convert::Read got = read(glb(text, square_data()));
        CHECK(got.left_out.size() == 1 && got.left_out[0].contains(what) && (got.model.materials[0].picture == 0) == worn && got.model.pictures.size() == (worn ? 1 : 0));
    };
    const std::string text = in_text(kSmallPngText);
    tells(with(text, R"({"source":0})", R"({})"), "neither PNG nor JPEG", false);
    // What is taken point by point, and not by whoever has one way for all pictures, is not told: a second set of places, and where a picture ends.
    const convert::Read second = read(glb(with(text, R"("baseColorTexture":{"index":0})", R"("baseColorTexture":{"index":0,"texCoord":1})"), square_data()));
    CHECK(second.left_out.empty() && second.model.materials[0].picture == kNoPicture && second.model.materials[0].maps->colour.picture.number == 0 && second.model.materials[0].maps->colour.set == 1);
    const convert::Read ends = read(glb(with(text, R"({"source":0}])", R"({"source":0,"sampler":0}],"samplers":[{"wrapS":33071}])"), square_data()));
    CHECK(ends.left_out.empty() && ends.model.materials[0].picture == 0 && ends.model.materials[0].maps->colour.across == PictureEdge::ends && ends.model.materials[0].maps->colour.down == PictureEdge::repeats);
    // The example in the text of KHR_texture_transform: only the lower left quarter of the picture, turned.
    const std::string moved = with(text, R"("baseColorTexture":{"index":0})", R"("baseColorTexture":{"index":0,"extensions":{"KHR_texture_transform":{"offset":[0,1],"rotation":1.57079632679,"scale":[0.5,0.5]}}})");
    const convert::Read quarter = read(glb(with(moved, R"("extensionsUsed")", R"("extensionsRequired":["KHR_texture_transform"],"extensionsUsed")"), square_data()));
    CHECK(quarter.left_out.empty());
    const Shape& plain = inside.model.parts[0].shape;
    for (std::size_t i = 0; i < 4; ++i) {
        const auto [u, v] = plain.corners[i].texture;
        const auto [right_of, below] = quarter.model.parts[0].shape.corners[i].texture;
        CHECK(std::abs(right_of - 0.5F * v) < 1e-5F && std::abs(below - (1 - 0.5F * u)) < 1e-5F);
    }
    check_sides(quarter.model.parts[0].shape);
    const convert::Read glows = read(glb(with(text, R"("emissiveFactor")", R"("emissiveTexture":{"index":0},"emissiveFactor")"), square_data()));
    CHECK(glows.left_out.empty() && glows.model.pictures.size() == 1 && glows.model.materials[0].maps->glow.picture.number == 0 && (glows.model.materials[0].maps->glows == std::array<float, 3>{0, 2, 0}));
}

// Pictures of bumps and of roughness and metal become one relief. The first point of the picture is red, 255 0 0; the last one 100 110 120.
void test_reliefs() {
    const std::string bumpy = with(in_text(kSmallPngText), R"("emissiveFactor")", R"("normalTexture":{"index":0,"scale":0.5},"emissiveFactor")");
    const convert::Read got = read(glb(bumpy, square_data()));
    CHECK(got.left_out.empty() && got.model.pictures.size() == 1 && got.model.reliefs.size() == 1 && got.model.materials[0].relief == 0);
    CHECK(got.model.reliefs[0].width == 4 && got.model.reliefs[0].height == 2 && got.model.reliefs[0].points[0] == 1 && got.model.reliefs[0].points[3] == 255);
    const std::string all = with(bumpy, R"("metallicFactor":1)", R"("metallicRoughnessTexture":{"index":0},"metallicFactor":1)");
    const convert::Read rough = read(glb(all, square_data()));
    CHECK(rough.left_out.empty() && rough.model.reliefs.size() == 1 && rough.model.materials[0].maps->metal == 1 && rough.model.materials[0].maps->rough_metal.picture.number != kNoPicture);
    CHECK(rough.model.reliefs[0].points[3] == 0 && rough.model.reliefs[0].points.back() == 110);
    CHECK(rough.model.materials[0].metal < 0.9F && rough.model.materials[0].metal > 0.1F && rough.model.materials[0].rough == 0.25F);
    // Our own file keeps it, and refuses a material that wants another one.
    const Bytes bytes = packed(rough.model);
    const ShapeModel again = unpacked(bytes);
    CHECK(packed(again) == bytes && again.reliefs[0].points == rough.model.reliefs[0].points && again.materials == rough.model.materials);
    ShapeModel wrong = rough.model;
    wrong.materials[0].relief = 1;
    CHECK(throws<std::invalid_argument>([&] { packed(wrong); }));
    refused("no number", with(bumpy, R"("scale":0.5)", R"("scale":1e99)"));
    // Without tangents the directions come out the same, also for what is flat because it has no normals, and for what is mirrored.
    for (const std::string_view scale : {"[1,3,1]", "[-1,3,1]"}) {
        for (const std::string_view gone : {R"("TANGENT":2,)", R"("NORMAL":1,"TANGENT":2,)"}) {
            check_sides(read(glb(with(with(bumpy, "[1,3,1]", scale), gone, ""), square_data())).model.parts[0].shape);
        }
    }
}

// Under a hole lies the colour of what is beside it, and what is there stays as it is.
void test_colour_of_holes() {
    Image leaf{8, 8, {}};
    for (int i = 0; i < 64; ++i) {
        const bool there = i % 8 == 2;
        leaf.rgba.insert(leaf.rgba.end(), {0, static_cast<std::uint8_t>(there ? 200 : 0), static_cast<std::uint8_t>(there ? 0 : 90), static_cast<std::uint8_t>(there ? 255 : 0)});
    }
    Image filled = leaf;
    convert::colour_holes(filled);
    for (std::size_t i = 0; i < filled.rgba.size(); i += 4) {
        CHECK(filled.rgba[i] == 0 && filled.rgba[i + 1] == 200 && filled.rgba[i + 2] == 0 && filled.rgba[i + 3] == leaf.rgba[i + 3]);
    }
    Image nothing{4, 4, std::vector<std::uint8_t>(64)}, whole{1, 1, {9, 8, 7, 255}};
    const Image before = nothing, same = whole;
    convert::colour_holes(nothing), convert::colour_holes(whole);
    CHECK(nothing.rgba == before.rgba && whole.rgba == same.rgba);
}

// What light passes through, and varnish.
void test_layers() {
    const std::string text(kSquare), extensions = R"("extensions":{"KHR_materials_emissive_strength":{"emissiveStrength":4}})";
    const auto got = [](const std::string& now) { return read(glb(now, square_data())).model.materials[0]; };
    CHECK(got(text).clear == 0 && got(text).varnish == 0);
    const auto near_to = [](float a, float b) { return std::abs(a - b) < 1e-5F; };
    const std::string thin = with(text, "[0.9,0.5,0.3,1]", "[0.9,0.5,0.3,0.25]");
    CHECK(got(thin).clear == 0);  // the fourth number counts only where the material says so
    const ShapeMaterial pane = got(with(thin, R"("name":"copper",)", R"("name":"copper","alphaMode":"BLEND",)"));
    CHECK(near_to(pane.clear, 0.75F));
    const ShapeMaterial glass = got(with(text, extensions, R"("extensions":{"KHR_materials_transmission":{"transmissionFactor":0.6},"KHR_materials_clearcoat":{"clearcoatFactor":0.8,"clearcoatRoughnessFactor":0.1}})"));
    CHECK(near_to(glass.clear, 0.6F * (0.9F + 0.5F + 0.3F) / 3) && near_to(glass.varnish, 0.8F) && near_to(glass.varnish_rough, 0.1F));
    // The painter throws colour * (1 - clear) back. That must be the 40 % that did not go through, in the colour of the glass, and not what it swallowed.
    CHECK(near_to(glass.colour[0] * (1 - glass.clear), 0.4F * 0.9F) && near_to(glass.colour[2] * (1 - glass.clear), 0.4F * 0.3F));
    // The colour alone is whole here, so without a picture there are no holes; and a surface with holes is seen from both sides, so nothing is lost.
    const auto cut = [](const std::string& from) { return with(from, R"("name":"copper",)", R"("name":"copper","alphaMode":"MASK","alphaCutoff":0.4,"doubleSided":true,)"); };
    CHECK(got(cut(text)).holes == 0 && read(glb(cut(text), square_data())).left_out.empty() && got(cut(text)).maps->both_sides);
    const convert::Read leaf = read(glb(cut(in_text(kSmallPngText)), square_data()));
    CHECK(near_to(leaf.model.materials[0].holes, 0.4F) && leaf.model.materials[0].clear == 0 && leaf.left_out.empty());
    ShapeModel model = read(glb(text, square_data())).model;
    model.materials[0].clear = 0.5F, model.materials[0].varnish = 1, model.materials[0].varnish_rough = 0.2F;
    model.materials[0].holes = 0.4F;
    CHECK(unpacked(packed(model)).materials == model.materials);
    for (float ShapeMaterial::* const part : {&ShapeMaterial::clear, &ShapeMaterial::varnish, &ShapeMaterial::varnish_rough, &ShapeMaterial::holes}) {
        ShapeModel wrong = model;
        wrong.materials[0].*part = 1.5F;
        CHECK(throws<std::invalid_argument>([&] { packed(wrong); }));
    }
}

// The alpha mode MASK as glTF 2.0 says: the alpha is the colour's times the picture's; below the cutoff there is nothing, at it and above it is whole.
void test_masks() {
    const auto two = [](const std::string& from, float alpha, std::string_view mask) {  // two squares, of which the second has no material, and so it is always there
        const std::string both = with(from, R"("material":0}])", R"("material":0},{"attributes":{"POSITION":0,"NORMAL":1,"TANGENT":2,"TEXCOORD_0":3},"indices":4}])");
        return read(glb(with(with(both, "[0.9,0.5,0.3,1]", std::format("[0.9,0.5,0.3,{}]", alpha)), R"("name":"copper",)", std::format(R"("name":"copper",{})", mask)), square_data()));
    };
    constexpr std::string_view kMask = R"("alphaMode":"MASK","alphaCutoff":0.4,)", kUsual = R"("alphaMode":"MASK",)";
    const std::string plain(kSquare), leaf = in_text(kSmallPngText);
    for (const std::string& text : {plain, leaf}) {
        for (const auto& [alpha, mask, there] : {std::tuple{0.0F, kMask, false}, {0.39F, kMask, false}, {0.4F, kMask, true}, {0.41F, kMask, true}, {1.0F, kMask, true}, {0.49F, kUsual, false}, {0.5F, kUsual, true},
                                                 {0.0F, std::string_view(R"("alphaMode":"MASK","alphaCutoff":0,)"), true}, {1.0F, std::string_view(R"("alphaMode":"MASK","alphaCutoff":1.5,)"), false}, {0.0F, std::string_view(R"("alphaMode":"OPAQUE",)"), true}}) {
            const convert::Read got = two(text, alpha, mask);
            CHECK(got.model.parts.size() == (there ? 2 : 1) && got.model.parts.back().material == 1 && got.model.materials[0].clear == 0);
        }
        CHECK(two(text, 0.4F, kMask).model.materials[0].holes == (text == plain ? 0 : 254.5F / 255));  // only the picture's whole points are left. At 1 itself the painter would keep half of each
    }
    // Half of the colour's alpha is gone already, so the picture's has to be twice the cutoff.
    CHECK(std::abs(two(leaf, 0.5F, R"("alphaMode":"MASK","alphaCutoff":0.2,)").model.materials[0].holes - 0.4F) < 1e-5F);
    refused("no triangles", with(with(plain, "[0.9,0.5,0.3,1]", "[0.9,0.5,0.3,0]"), R"("name":"copper",)", std::format(R"("name":"copper",{})", kMask)));
}

// A PNG of 8192 by 8192 black points, as large as a picture may be, in some 50 kilobytes: one point, and then always "the same 258 times more".
Bytes large_png() {
    constexpr std::uint32_t kEdge = 8192, kBytes = kEdge * (1 + kEdge / 8), kAtOnce = 258;  // a row is the number of its filter and a bit for each point
    Bytes packed{0x78, 0x01};
    std::uint32_t waiting = 0, many = 0;
    const auto bits = [&](std::uint32_t value, std::uint32_t count) {  // the lowest first
        for (waiting |= value << many, many += count; many >= 8; waiting >>= 8, many -= 8) {
            packed.push_back(static_cast<std::uint8_t>(waiting));
        }
    };
    bits(0b011, 3);          // the last block, with the codes that the format itself names
    std::uint32_t left = kBytes;
    for (; left % kAtOnce != 0 || left == kBytes; --left) {
        bits(0b00001100, 8);  // a zero
    }
    for (; left > 0; left -= kAtOnce) {
        bits(0b10100011, 8), bits(0, 5);  // 258 more of what was one before
    }
    bits(0, 7), bits(0, 7);  // the end, and the last byte filled up
    packed.insert(packed.end(), 4, 0);  // a sum that the reader does not look at, like those below
    Bytes out{0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    const auto number = [&](std::uint32_t value) {
        for (const int shift : {24, 16, 8, 0}) {
            out.push_back(static_cast<std::uint8_t>(value >> shift));
        }
    };
    const auto piece = [&](std::string_view name, ByteView data) {
        number(static_cast<std::uint32_t>(data.size()));
        out.insert(out.end(), name.begin(), name.end()), out.insert(out.end(), data.begin(), data.end());
        number(0);
    };
    piece("IHDR", Bytes{0, 0, kEdge >> 8, 0, 0, 0, kEdge >> 8, 0, 1, 0, 0, 0, 0});
    piece("IDAT", packed), piece("IEND", {});
    return out;
}

// A picture of light of its own. Our materials glow all alike, so each colour glows as its picture does on average, in light and not in the numbers of a screen.
void test_glowing_pictures() {
    const auto got = [](const std::string& text) { return read(glb(text, square_data())); };
    const auto glowing = [](std::string_view picture, std::string_view how = R"("index":0)") {  // the square glows with 0, 2, 0 without a picture
        return with(with(std::string(kSquare), R"("buffers")", std::format(R"("textures":[{{"source":0}}],"images":[{{"uri":"{}"}}],"buffers")", picture)), R"("emissiveFactor":[0,0.5,0])", std::format(R"("emissiveTexture":{{{}}},"emissiveFactor":[0.25,0.5,0])", how));
    };
    write_file(kFolder / "black.png", kBlackPng), write_file(kFolder / "white.png", kWhitePng), write_file(kFolder / "screen.png", kScreenPng), write_file(kFolder / "grey.png", kGreyPng);
    // All dark, and all bright: nothing is lost, so nothing is said.
    const convert::Read black = got(glowing("black.png")), white = got(glowing("white.png"));
    CHECK((black.model.materials[0].glows == std::array<float, 3>{}) && black.left_out.empty());
    CHECK((white.model.materials[0].glows == std::array<float, 3>{1, 2, 0}) && white.left_out.empty());
    const convert::Read grey = got(glowing("grey.png"));  // 128 of 255 on a screen is 0.2159 of the light
    CHECK(std::abs(grey.model.materials[0].glows[1] - 2 * 0.21586F) < 1e-4F && grey.left_out.empty());
    // One of its eight points is lit: an eighth of the light, and the converter says what became of it.
    for (const std::string_view how : {R"("index":0)", R"("index":0,"texCoord":1)"}) {  // where it lies does not matter to the mean
        const convert::Read screen = got(glowing("screen.png", how));
        CHECK(std::abs(screen.model.materials[0].glows[0] - 1.0F / 8) < 1e-6F && std::abs(screen.model.materials[0].glows[1] - 2.0F / 8) < 1e-6F && screen.model.materials[0].glows[2] == 0);
        const SurfaceMaps<ShapePicture>& maps = *screen.model.materials[0].maps;  // and point by point it is the picture itself
        CHECK(screen.left_out.empty() && screen.model.pictures.size() == 1 && maps.glow.picture.number == 0 && (maps.glows == std::array<float, 3>{1, 2, 0}));
    }
    // One that cannot be read must not become a glow all over.
    const convert::Read unknown = got(with(glowing("black.png"), R"({"source":0})", "{}"));
    CHECK((unknown.model.materials[0].glows == std::array<float, 3>{}) && unknown.left_out.size() == 1 && unknown.left_out[0].contains("neither PNG nor JPEG"));
    // Nor does one that is missing, damaged, too large or elsewhere cost the whole model: it is only averaged.
    write_file(kFolder / "wide.png", kWidePng), write_file(kFolder / "half.png", ByteView(kScreenPng).first(50));
    for (const std::string_view bad : {"missing.png", "half.png", "wide.png", "../a.png", "data:image/png;base64,iVBOR*w0KGgo="}) {
        const convert::Read dark = got(glowing(bad));
        CHECK((dark.model.materials[0].glows == std::array<float, 3>{}) && dark.model.parts.size() == 1 && dark.left_out.size() == 1 && dark.left_out[0].contains("light of its own"));
    }
    // Five of the largest are more than a model may keep, but none of them is kept.
    write_file(kFolder / "large.png", large_png());
    std::string many = glowing("large.png");
    for (int i = 1; i < 5; ++i) {
        many = with(many, R"("textures":[)", std::format(R"("textures":[{{"source":{}}},)", i));
        many = with(many, R"("images":[)", R"("images":[{"uri":"large.png"},)");
        many = with(many, R"("materials":[)", std::format(R"("materials":[{{"emissiveTexture":{{"index":{}}},"emissiveFactor":[1,1,1]}},)", i));
    }
    const convert::Read five = got(many);
    CHECK(five.model.materials.size() == 5 && five.left_out.empty() && five.model.pictures.empty());
    for (const ShapeMaterial& material : five.model.materials) {
        CHECK((material.glows == std::array<float, 3>{}));
    }
    const convert::Read shade = got(with(std::string(kSquare), R"("emissiveFactor")", R"("occlusionTexture":{"index":0},"emissiveFactor")").replace(0, 1, R"({"textures":[{}],)"));
    CHECK(shade.left_out.size() == 1 && shade.left_out[0].contains("neither PNG nor JPEG") && !shade.left_out[0].contains("light"));
}

// Bytes changed at random and files cut off. The build with sanitizers sees every step outside of the memory.
void test_damage() {
    Dice dice;
    const Bytes plain = glb(std::string(kSquare), square_data()), with_png = with_picture_inside(kSmallPng), ours = packed(read(with_png).model);
    int read_well = 0, turned_away = 0;
    for (int i = 0; i < 4000; ++i) {
        Bytes bad = i % 4 < 2 ? plain : with_png;
        for (std::uint32_t k = dice.next(4) + 1; k > 0; --k) {
            bad[dice.next(static_cast<std::uint32_t>(bad.size()))] = i % 2 == 0 ? static_cast<std::uint8_t>(dice.next(256)) : static_cast<std::uint8_t>('0' + dice.next(10));
        }
        if (i % 5 == 0) {
            bad.resize(dice.next(static_cast<std::uint32_t>(bad.size())));
        }
        try {
            must_fit(read(bad).model);
            ++read_well;
        } catch (const std::runtime_error&) {
            ++turned_away;
        }
    }
    CHECK(read_well > 100 && turned_away > 1000);
    for (std::size_t i = 0; i < ours.size(); ++i) {  // our own has a checksum: no change goes unseen
        Bytes bad = ours;
        bad[i] ^= 0x10;
        CHECK(throws<std::runtime_error>([&] { unpacked(bad); }) && throws<std::runtime_error>([&] { unpacked(ByteView(ours).first(i)); }));
        if (i >= 16) {  // and with a right checksum over wrong numbers it is still no crash
            const std::uint64_t sum = checksum(ByteView(bad).subspan(16));
            for (std::size_t k = 0; k < 8; ++k) {
                bad[8 + k] = static_cast<std::uint8_t>(sum >> (8 * k));
            }
            try {
                std::vector<std::string> unknown;  // or the log is full of names
                must_fit(unpacked(bad, &unknown));
            } catch (const std::runtime_error&) {
            }
        }
    }
    // The pictures alone, or nearly all damage would hit something else.
    int shown = 0;
    for (int i = 0; i < 20'000; ++i) {
        Bytes bad = i % 2 == 0 ? Bytes(std::begin(kSmallPng), std::end(kSmallPng)) : Bytes(std::begin(kSmallJpeg), std::end(kSmallJpeg));
        for (std::uint32_t k = dice.next(3) + 1; k > 0; --k) {
            bad[dice.next(static_cast<std::uint32_t>(bad.size()))] = static_cast<std::uint8_t>(dice.next(256));
        }
        if (i % 7 == 0) {
            bad.resize(dice.next(static_cast<std::uint32_t>(bad.size())));
        }
        try {
            must_fit(convert::read_picture(bad));
            ++shown;
        } catch (const std::runtime_error&) {
        }
    }
    CHECK(shown > 500 && shown < 19'500);
    std::println("of 20000 damaged pictures {} could still be read", shown);
    std::println("of 4000 damaged models {} could still be read and {} were refused", read_well, turned_away);
}

}  // namespace

int main() {
    std::filesystem::create_directories(kFolder);
    test_square();
    test_other_ways();
    test_traps();
    test_extensions();
    test_pictures();
    test_reliefs();
    test_layers();
    test_masks();
    test_glowing_pictures();
    test_colour_of_holes();
    test_damage();
    std::filesystem::remove_all(kFolder);
}
