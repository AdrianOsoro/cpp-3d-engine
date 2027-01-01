// What the reader of glTF says of a material point by point: the small models of tests/models/materials, each with what it has to come to, and what goes wrong in others.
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

#include "engine/base/files.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/small_glb.hpp"
#include "engine/tests/small_pictures.hpp"
#include "engine/tools/convert/bumps.hpp"
#include "engine/tools/convert/gltf.hpp"

using namespace engine;

namespace {

const std::filesystem::path kModels = std::filesystem::path(PROJECT_DIR) / "engine/tests/models/materials";
const std::filesystem::path kFolder = std::filesystem::temp_directory_path() / std::format("engine_gltf_maps_test_{}", getpid());

using Maps = SurfaceMaps<ShapePicture>;
using Use = PictureUse<ShapePicture>;
using Place = std::array<float, 2>;

bool near(float a, float b) { return std::abs(a - b) < 1e-5F; }
bool near(Vec3 a, Vec3 b) { return dot(a - b, a - b) < 1e-9F; }
bool near(Place a, Place b) { return near(a[0], b[0]) && near(a[1], b[1]); }

// Nothing is left out, and our own file gives the same model back.
ShapeModel all_of(const char* name) {
    const convert::Read got = convert::read_gltf(kModels / name);
    for (const std::string& what : got.left_out) {
        std::println(stderr, "{}: left out: {}", name, what);
    }
    CHECK(got.left_out.empty());
    const Bytes bytes = packed(got.model);
    const ShapeModel again = unpacked(bytes);
    CHECK(packed(again) == bytes && again.materials == got.model.materials);
    return got.model;
}
std::size_t number_of(const ShapeModel& model, std::string_view name) {
    const auto found = std::ranges::find(model.materials, name, &ShapeMaterial::name);
    CHECK(found != model.materials.end());
    return static_cast<std::size_t>(found - model.materials.begin());
}
const Maps& maps_of(const ShapeModel& model, std::string_view name) { return *model.materials[number_of(model, name)].maps; }
const Shape& shape_of(const ShapeModel& model, std::string_view name) {
    const auto found = std::ranges::find(model.parts, number_of(model, name), &ShapePart::material);
    CHECK(found != model.parts.end());
    return found->shape;
}
// Where a corner lies on a picture, for whoever draws the maps.
Place on_picture(const Shape& shape, std::size_t corner, const Use& use) {
    const Place at = use.set == 0 ? shape.corners[corner].texture : shape.extra[corner].texture;
    const std::array<float, 6>& m = use.moved;
    return {m[0] * at[0] + m[1] * at[1] + m[2], m[3] * at[0] + m[4] * at[1] + m[5]};
}
const Use kAsItIs{};

// Each triangle: `along` and what follows from it are where the numbers of this picture grow.
void check_directions(const Shape& shape, const Use& use) {
    for (std::size_t i = 0; i < shape.triangles.size(); i += 3) {
        const std::array<std::uint32_t, 3> of{shape.triangles[i], shape.triangles[i + 1], shape.triangles[i + 2]};
        const Place a = on_picture(shape, of[0], use), b = on_picture(shape, of[1], use), c = on_picture(shape, of[2], use);
        const Vec3 one = shape.corners[of[1]].at - shape.corners[of[0]].at, two = shape.corners[of[2]].at - shape.corners[of[0]].at;
        const float u1 = b[0] - a[0], v1 = b[1] - a[1], u2 = c[0] - a[0], v2 = c[1] - a[1], whole = u1 * v2 - u2 * v1;
        for (const std::uint32_t corner : of) {
            const ShapeCorner& at = shape.corners[corner];
            const Vec3 along{at.along[0], at.along[1], at.along[2]};
            CHECK(near(unit((one * v2 - two * v1) * (1 / whole)), along) && near(unit((two * u1 - one * u2) * (1 / whole)), cross(at.normal, along) * at.along[3]));
        }
    }
}

void test_rough_metal() {
    const ShapeModel model = all_of("rough_metal.glb");
    CHECK(model.materials.size() == 11 && model.pictures.empty());
    for (int i = 0; i < 10; ++i) {
        const ShapeMaterial& m = model.materials[static_cast<std::size_t>(i)];
        CHECK(m.maps->rough == static_cast<float>(i % 5) / 4 && m.maps->metal == static_cast<float>(i / 5) && m.maps->rough_metal == kAsItIs && m.maps->alpha == SurfaceAlpha::solid);
        CHECK(m.rough == m.maps->rough && m.metal == m.maps->metal && m.maps->ior == 1.5F && m.maps->specular == 1 && !m.maps->both_sides);
    }
    // Rough, metal and shade are in one picture, and that is kept once; the numbers themselves are those of the file.
    const ShapeMaterial& all = model.materials.back();
    CHECK(model.numbers.size() == 1 && model.numbers[0].kind == NumberImage::Kind::shares && model.numbers[0].width == 5 && model.numbers[0].height == 2);
    CHECK(all.maps->rough_metal.picture.number == 0 && all.maps->shade.picture.number == 0 && all.maps->rough_metal.across == PictureEdge::ends && all.maps->shade_strength == 0.5F);
    CHECK(all.maps->rough == 1 && all.maps->metal == 1 && near(all.metal, 0.5F));  // and for whoever has one number for all of it: what it is on average
    CHECK(model.numbers[0].rgba[4 * 7] == 215 && model.numbers[0].rgba[4 * 7 + 1] == 128 && model.numbers[0].rgba[4 * 7 + 2] == 255);
}

void test_normals() {
    const ShapeModel model = all_of("normals.glb");
    CHECK(model.numbers.size() == 1 && model.numbers[0].kind == NumberImage::Kind::normals && model.pictures.empty());
    for (const char* const name : {"plain", "mirrored", "turned", "half as steep", "directions of the file", "two halves"}) {
        const Maps& maps = maps_of(model, name);
        CHECK(maps.normals.picture.number == 0 && maps.normal_scale == (std::string_view(name) == "half as steep" ? 0.5F : 1));
        check_directions(shape_of(model, name), maps.normals);
    }
    const Shape& plain = shape_of(model, "plain");
    CHECK(near(Vec3{plain.corners[0].along[0], plain.corners[0].along[1], plain.corners[0].along[2]}, {-1, 0, 0}));  // ours looks the other way, so right is -x
    // The two corners on the middle line have become four, and each side has its own direction.
    const auto halves = std::ranges::find(model.parts, number_of(model, "two halves"), &ShapePart::material);
    CHECK(halves->shape.corners.size() == 8 && halves->shape.triangles.size() == 12);
    // For whoever draws as before they are what they were: as the mean of both sides, whatever that is.
    const Shape before = convert::read_gltf(kModels / "normals.glb").model.parts[static_cast<std::size_t>(halves - model.parts.begin())].shape;
    CHECK(!halves->before.empty() && halves->before.size() <= 4 && without_maps(*halves).corners.size() == before.corners.size());
    const Shape old = without_maps(*halves);
    for (std::size_t i = 6; i < 8; ++i) {  // both halves of one corner alike
        const auto twin = std::ranges::find_if(old.corners, [&](const ShapeCorner& one) { return near(one.at, old.corners[i].at); });
        CHECK(twin->along == old.corners[i].along);
    }
    CHECK(model.parts[0].before.empty());
}

void test_split() {
    // Two triangles that lie face up, one on its face and one on a line, round the corner 0; the corners 1 and 4 belong to one side only.
    const std::vector<Place> places{{0, 0}, {1, 0}, {1, 1}, {-1, 1}, {0.5F, 0.5F}};
    std::vector<std::uint32_t> triangles{0, 1, 2, 0, 2, 3, 2, 0, 1, 1, 0, 2, 0, 2, 4};
    const std::vector<std::uint32_t> copies = convert::split_mirrored(places, triangles);
    CHECK((copies == std::vector<std::uint32_t>{1, 0, 2}));
    CHECK((triangles == std::vector<std::uint32_t>{0, 1, 2, 0, 2, 3, 2, 0, 1, 5, 6, 7, 0, 2, 4}));
}

void test_transforms() {
    const ShapeModel model = all_of("transforms.glb");
    const std::array<Place, 4> raw{{{0, 1}, {1, 1}, {1, 0}, {0, 0}}}, half{{{0, 0.5F}, {0.5F, 0.5F}, {0.5F, 0}, {0, 0}}};
    const auto lies = [&](std::string_view name, Use Maps::* which, const std::array<Place, 4>& from, Place offset, float turned, float size) {
        const Maps& maps = maps_of(model, name);
        const Shape& shape = shape_of(model, name);
        CHECK((maps.*which).picture.number != kNoPicture);
        for (std::size_t i = 0; i < 4; ++i) {  // as KHR_texture_transform says: larger, then turned, then moved
            const float u = from[i][0] * size, v = from[i][1] * size, c = std::cos(turned), s = std::sin(turned);
            CHECK(near(on_picture(shape, i, maps.*which), {offset[0] + c * u + s * v, offset[1] - s * u + c * v}));
        }
    };
    constexpr float kTurn = 3.14159265F;
    lies("as it is", &Maps::colour, raw, {0, 0}, 0, 1), lies("moved", &Maps::colour, raw, {0.5F, 0.25F}, 0, 1), lies("turned", &Maps::colour, raw, {0, 0}, kTurn / 6, 1);
    lies("half as large", &Maps::colour, raw, {0, 0}, 0, 2), lies("all three", &Maps::colour, raw, {-0.2F, -0.1F}, 0.3F, 1.5F);
    for (const char* const name : {"as it is", "moved", "turned", "half as large", "all three", "two ways"}) {  // the corners have it already, as they always had
        CHECK(maps_of(model, name).colour.moved == kAsItIs.moved);
    }
    lies("two ways", &Maps::colour, raw, {0, 0}, 0, 2), lies("two ways", &Maps::rough_metal, raw, {0.5F, 0}, kTurn / 2, 1);
    lies("second set", &Maps::colour, raw, {0, 0}, 0, 1), lies("second set", &Maps::shade, half, {0, 0}, 0, 1);
    CHECK(maps_of(model, "second set").shade.set == 1 && maps_of(model, "second set").shade_strength == 0.75F);
    lies("second set by the transform", &Maps::colour, half, {0.25F, 0}, 0, 1);
    lies("copied set", &Maps::colour, raw, {0, 0}, 0, 1), lies("copied set", &Maps::rough_metal, half, {0, 0}, 0, 1);
    CHECK(maps_of(model, "copied set").colour.set == 0 && maps_of(model, "copied set").rough_metal.set == 1);
    // Whoever has one way for all pictures gets no picture that lies on another set.
    CHECK(model.materials[number_of(model, "second set by the transform")].picture == kNoPicture && model.materials[number_of(model, "second set")].picture != kNoPicture);
    CHECK(shape_of(model, "as it is").extra.empty() && shape_of(model, "second set").extra.size() == 4);
}

void test_edges() {
    const ShapeModel model = all_of("edges.glb");
    CHECK(model.pictures.size() == 1 && model.materials.size() == 9);
    const std::array<std::pair<const char*, PictureEdge>, 3> ways{{{"repeats", PictureEdge::repeats}, {"mirrored", PictureEdge::mirrored}, {"ends", PictureEdge::ends}}};
    for (const auto& [across, a] : ways) {
        for (const auto& [down, d] : ways) {
            const Use& use = maps_of(model, std::format("{}, {}", across, down)).colour;
            CHECK(use.across == a && use.down == d && use.picture.number == 0);
        }
    }
}

void test_glow() {
    const ShapeModel model = all_of("glow.glb");
    for (const float strength : {1.0F, 2.0F, 4.0F, 8.0F}) {
        const ShapeMaterial& m = model.materials[number_of(model, std::format("strength {}", strength))];
        CHECK((m.maps->glows == std::array{0.2F * strength, 0.6F * strength, strength}) && m.glows == m.maps->glows && m.maps->glow == kAsItIs);
    }
    // A screen glows as bright as it is where it is lit; on average it is 8 by 4 of 16 by 16 points.
    const ShapeMaterial& screen = model.materials[number_of(model, "a small screen")];
    CHECK((screen.maps->glows == std::array{4.0F, 4.0F, 4.0F}) && screen.maps->glow.picture.number == 0 && model.pictures.size() == 1 && near(screen.glows[0], 4.0F / 8) && screen.picture == kNoPicture);
}

void test_alpha() {
    const ShapeModel model = all_of("alpha.glb");
    const auto is = [&](std::string_view name, SurfaceAlpha alpha, float cut_at, float opacity) {
        const Maps& maps = maps_of(model, name);
        CHECK(maps.alpha == alpha && maps.cut_at == cut_at && maps.opacity == opacity && maps.colour.picture.number == 0);
        CHECK(surface_beside_maps(model.materials[number_of(model, name)]).clear == 0);  // little of it is there; that is not glass
    };
    is("solid", SurfaceAlpha::solid, 0.5F, 1), is("cut at a quarter", SurfaceAlpha::cut, 0.25F, 1), is("cut at a half", SurfaceAlpha::cut, 0.5F, 1), is("cut at three quarters", SurfaceAlpha::cut, 0.75F, 1);
    is("mixed", SurfaceAlpha::mixed, 0.5F, 1), is("half mixed", SurfaceAlpha::mixed, 0.5F, 0.5F);
    CHECK(model.materials[number_of(model, "half mixed")].clear == 0.5F && model.materials[number_of(model, "cut at a quarter")].holes == 0.25F);  // as before, for whoever draws as before
}

void test_others() {
    const ShapeModel sides = all_of("sides.glb");
    CHECK(maps_of(sides, "both sides, from behind").both_sides && !maps_of(sides, "one side, from before").both_sides);
    const ShapeModel mirrors = all_of("mirrors.glb");
    CHECK(maps_of(mirrors, "water").ior == 1.33F && maps_of(mirrors, "diamond").ior == 2.42F && maps_of(mirrors, "as most things").ior == 1.5F && maps_of(mirrors, "not at all").specular == 0);
    CHECK((maps_of(mirrors, "in gold").specular_colour == std::array{2.0F, 1.4F, 0.4F}) && maps_of(mirrors, "in gold").specular == 1);
    const ShapeModel colours = all_of("corner_colours.glb");
    using Colour = std::array<std::uint8_t, 4>;
    const auto colour = [&](std::string_view name, std::size_t corner) { return shape_of(colours, name).extra.at(corner).colour; };
    CHECK((colour("three floats", 1) == Colour{0, 255, 0, 255}) && (colour("three floats", 3) == Colour{255, 255, 255, 255}));
    CHECK((colour("four bytes", 2) == Colour{0, 0, 255, 255}) && (colour("four bytes", 3) == Colour{255, 255, 255, 51}) && (colour("four shorts and a picture", 0) == Colour{255, 128, 0, 255}));
}

// A square with a material and pictures that a test writes. Six lists of numbers: places, normals, three sets of places on pictures (the third as the first), colours.
Bytes square(const std::string& material, const std::string& rest = R"("images":[{"uri":"a.png"},{"uri":"b.png"}],"textures":[{"source":0},{"source":1}])", const std::string& attributes = R"("TEXCOORD_1":3)") {
    ByteWriter out;
    for (const float value : {0.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F,  0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F,
                              0.0F, 1.0F, 1.0F, 1.0F, 1.0F, 0.0F, 0.0F, 0.0F,  1.0F, 1.0F, 1.0F, 0.0F, 0.0F, 0.0F, 0.0F, 1.0F,  0.0F, 1.0F, 1.0F, 1.0F, 1.0F, 0.0F, 0.0F, 0.0F,
                              0.0F, 0.1F, 0.2F, 0.3F, 0.4F, 0.5F, 0.6F, 0.7F}) {
        out.number(std::bit_cast<std::uint32_t>(value));
    }
    for (const std::uint16_t corner : std::initializer_list<std::uint16_t>{0, 1, 2, 0, 2, 3}) {
        out.number(corner);
    }
    return glb(std::format(R"({{"asset":{{"version":"2.0"}},"scenes":[{{"nodes":[0]}}],"nodes":[{{"mesh":0}}],"meshes":[{{"primitives":[{{"attributes":{{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2,{}}},"indices":6,"material":0}}]}}],
"materials":[{{"name":"it",{}}}],{},"accessors":[{{"bufferView":0,"componentType":5126,"count":4,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}},{{"bufferView":1,"componentType":5126,"count":4,"type":"VEC3"}},
{{"bufferView":2,"componentType":5126,"count":4,"type":"VEC2"}},{{"bufferView":3,"componentType":5126,"count":4,"type":"VEC2"}},{{"bufferView":4,"componentType":5126,"count":4,"type":"VEC2"}},{{"bufferView":5,"componentType":5126,"count":4,"type":"VEC2"}},
{{"bufferView":6,"componentType":5123,"count":6,"type":"SCALAR"}}],"bufferViews":[{{"buffer":0,"byteLength":48}},{{"buffer":0,"byteOffset":48,"byteLength":48}},{{"buffer":0,"byteOffset":96,"byteLength":32}},{{"buffer":0,"byteOffset":128,"byteLength":32}},
{{"buffer":0,"byteOffset":160,"byteLength":32}},{{"buffer":0,"byteOffset":192,"byteLength":32}},{{"buffer":0,"byteOffset":224,"byteLength":12}}],"buffers":[{{"byteLength":236}}]}})", attributes, material, rest), out.view());
}
convert::Read read(const Bytes& file) {
    write_file(kFolder / "model.glb", file);
    return convert::read_gltf(kFolder / "model.glb");
}

void test_kept_twice() {
    // One image for everything: as colours once, as shares once and as normals once.
    const convert::Read got = read(square(R"("pbrMetallicRoughness":{"baseColorTexture":{"index":0},"metallicRoughnessTexture":{"index":0}},"normalTexture":{"index":0},"occlusionTexture":{"index":0},"emissiveTexture":{"index":0},"emissiveFactor":[1,1,1])"));
    const Maps& maps = *got.model.materials[0].maps;
    CHECK(got.left_out.empty() && got.model.pictures.size() == 1 && got.model.numbers.size() == 2 && maps.colour.picture.number == 0 && maps.glow.picture.number == 0);
    CHECK(maps.rough_metal.picture == maps.shade.picture && maps.normals.picture.number != maps.shade.picture.number && got.model.numbers[maps.normals.picture.number].kind == NumberImage::Kind::normals);
    CHECK(got.model.pictures[0].rgba == got.model.numbers[0].rgba && got.model.pictures[0].rgba == got.model.numbers[1].rgba);
}

void test_directions_of_the_second_set() {
    // The bumps lie on the second set, where the picture is turned, and the colour on the first: the directions are those of the bumps, and the old ones are kept.
    const convert::Read got = read(square(R"("pbrMetallicRoughness":{"baseColorTexture":{"index":0}},"normalTexture":{"index":1,"texCoord":1,"scale":2})"));
    const ShapePart& part = got.model.parts[0];
    const Use& bumps = got.model.materials[0].maps->normals;
    CHECK(got.left_out.empty() && bumps.set == 1 && got.model.materials[0].maps->normal_scale == 2 && part.before.size() == 4);
    check_directions(part.shape, bumps), check_directions(without_maps(part), kAsItIs);
    CHECK(got.model.materials[0].relief == kNoPicture);
    // Turned against the colour by its own transform: the same.
    const convert::Read turned = read(square(R"("pbrMetallicRoughness":{"baseColorTexture":{"index":0}},"normalTexture":{"index":1,"extensions":{"KHR_texture_transform":{"rotation":1,"offset":[3,4],"scale":[2,-2]}}})"));
    check_directions(turned.model.parts[0].shape, turned.model.materials[0].maps->normals), check_directions(without_maps(turned.model.parts[0]), kAsItIs);
}

void test_what_cannot_be_had() {
    const auto tells = [](const convert::Read& got, std::string_view what) {
        for (const std::string& one : got.left_out) {
            std::println("told: {}", one);
        }
        return got.left_out.size() == 1 && got.left_out[0].contains(what);
    };
    // A model can do without its shade: it says so and comes.
    const convert::Read shade = read(square(R"("occlusionTexture":{"index":0,"strength":0.5})", R"("images":[{"uri":"missing.png"}],"textures":[{"source":0}])"));
    CHECK(tells(shade, "shade") && shade.model.materials[0].maps->shade == kAsItIs && shade.model.materials[0].maps->shade_strength == 1);
    const convert::Read foreign = read(square(R"("occlusionTexture":{"index":0})", R"("textures":[{}])"));
    CHECK(tells(foreign, "neither PNG nor JPEG") && foreign.model.materials[0].maps->shade == kAsItIs);
    // Three sets that all differ are one too many, and the third is the one that is left out.
    const convert::Read three = read(square(R"("pbrMetallicRoughness":{"baseColorTexture":{"index":0},"metallicRoughnessTexture":{"index":1,"texCoord":1}},"occlusionTexture":{"index":1,"texCoord":2})", R"("images":[{"uri":"a.png"},{"uri":"b.png"}],"textures":[{"source":0},{"source":1}])", R"("TEXCOORD_1":3,"TEXCOORD_2":5)"));
    CHECK(tells(three, "third set") && three.model.materials[0].maps->shade == kAsItIs && three.model.materials[0].maps->rough_metal.set == 1);
    // All sets may be copies of the first: then there is only the first.
    const convert::Read copies = read(square(R"("pbrMetallicRoughness":{"baseColorTexture":{"index":0,"texCoord":1},"metallicRoughnessTexture":{"index":1,"texCoord":2}})", R"("images":[{"uri":"a.png"},{"uri":"b.png"}],"textures":[{"source":0},{"source":1}])", R"("TEXCOORD_1":4,"TEXCOORD_2":4)"));
    CHECK(copies.left_out.empty() && copies.model.materials[0].maps->colour.set == 0 && copies.model.materials[0].maps->rough_metal.set == 0 && copies.model.parts[0].shape.extra.empty());
    // A second set that no picture lies on is kept all the same.
    const convert::Read idle = read(square(R"("pbrMetallicRoughness":{})"));
    CHECK(idle.left_out.empty() && (idle.model.parts[0].shape.extra[1].texture == Place{1, 0}));
    // The corners lie where the first picture was squeezed to one point; the others cannot be got back from there.
    const convert::Read flat = read(square(R"("pbrMetallicRoughness":{"baseColorTexture":{"index":0,"extensions":{"KHR_texture_transform":{"scale":[0,0]}}}},"occlusionTexture":{"index":1})"));
    CHECK(tells(flat, "squeezed") && flat.model.materials[0].maps->shade == kAsItIs && flat.model.materials[0].maps->colour.picture.number == 0);
}

// Numbers that glTF gives a meaning of their own, or that say nothing.
void test_odd_numbers() {
    const auto ior = [](std::string_view number) { return read(square(std::format(R"("extensions":{{"KHR_materials_ior":{{"ior":{}}}}})", number))).model.materials[0].maps->ior; };
    CHECK(ior("1.2") == 1.2F && ior("0") == 1e6F && ior("0.5") == 1);
    CHECK(read(square(R"("alphaMode":"MASK","alphaCutoff":0)")).model.materials[0].maps->cut_at == 0);
}

// Kept for later, and named as long as nobody draws it.
void test_undrawn() {
    const convert::Read got = read(square(R"("pbrMetallicRoughness":{"baseColorFactor":[0.5,0.25,1,1]},"extensions":{"KHR_materials_clearcoat":{"clearcoatFactor":0.5,"clearcoatTexture":{"index":0},"clearcoatRoughnessTexture":{"index":0},"clearcoatNormalTexture":{"index":1,"scale":0.5}},
"KHR_materials_transmission":{"transmissionFactor":0.25,"transmissionTexture":{"index":1}},"KHR_materials_specular":{"specularTexture":{"index":0},"specularColorTexture":{"index":1,"texCoord":1}}})"));
    const ShapeMaterial& m = got.model.materials[0];
    CHECK(got.left_out.size() == 2 && got.left_out[0].contains("clear or varnished") && got.left_out[1].contains("mirrors"));
    CHECK((m.original->colour == std::array{0.5F, 0.25F, 1.0F}) && m.original->through == 0.25F && m.original->varnish_normal_scale == 0.5F && m.original->specular_colour.set == 1 && m.original->varnish.picture == m.original->varnish_rough.picture);
    CHECK(got.model.pictures.size() == 1 && got.model.numbers.size() == 3 && m.original->varnish_normals.picture.number != m.original->through_where.picture.number);
    const convert::Read lamp = read(square(R"("pbrMetallicRoughness":{})", R"("extensionsRequired":["KHR_lights_punctual"],"extensionsUsed":["KHR_lights_punctual"],"extensions":{"KHR_lights_punctual":{"lights":[{"name":"porch","type":"spot","intensity":40,"range":5,"color":[1,0.5,0.25],"spot":{"innerConeAngle":0.1,"outerConeAngle":0.5}},{"type":"directional","intensity":-1}]}})"));
    CHECK(lamp.left_out.size() == 1 && lamp.left_out[0].contains("its lamps") && lamp.model.lamps.empty());  // no thing of the scene wears them
    std::string text = R"("pbrMetallicRoughness":{})", rest = R"("extensions":{"KHR_lights_punctual":{"lights":[{"name":"porch","type":"spot","intensity":40,"range":5,"color":[1,0.5,0.25],"spot":{"innerConeAngle":0.1,"outerConeAngle":0.5}}]}})";
    Bytes file = square(text, rest);
    const std::string_view plain = R"("nodes":[{"mesh":0}])";  // as long as before, or the lengths in the file are wrong
    std::string all(file.begin(), file.end());
    const std::size_t json = all.find(plain);
    CHECK(json != std::string::npos);
    std::string inner = all.substr(20, all.find("BIN") - 24);
    inner = with(inner, plain, R"("nodes":[{"mesh":0,"translation":[1,2,3],"extensions":{"KHR_lights_punctual":{"light":0}}}])");
    const Bytes data(file.end() - 236, file.end());
    const convert::Read lit = read(glb(inner, data));
    CHECK(lit.model.lamps.size() == 1);
    const ShapeLamp& porch = lit.model.lamps[0];
    CHECK(porch.name == "porch" && porch.kind == ShapeLamp::Kind::spot && porch.strength == 40 && porch.range == 5 && porch.inner == 0.1F && porch.outer == 0.5F && near(porch.at, {-1, 2, -3}) && near(porch.way, {0, 0, 1}));
}

}  // namespace

int main() {
    std::filesystem::create_directories(kFolder);
    write_file(kFolder / "a.png", kSmallPng), write_file(kFolder / "b.png", kScreenPng);
    test_rough_metal();
    test_normals();
    test_split();
    test_transforms();
    test_edges();
    test_glow();
    test_alpha();
    test_others();
    test_kept_twice();
    test_directions_of_the_second_set();
    test_what_cannot_be_had();
    test_odd_numbers();
    test_undrawn();
    std::filesystem::remove_all(kFolder);
}
