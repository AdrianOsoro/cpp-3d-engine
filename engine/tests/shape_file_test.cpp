// Models in our own file: all that a model can say comes back to the last bit; sections from later are skipped and named; files from before, cut off or wrong are refused.
#include "engine/view/shape_file.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <print>
#include <string>
#include <string_view>
#include <utility>

#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"

using namespace engine;

namespace {

constexpr std::size_t kHead = 16;  // "SHPE", the version and the checksum

NumberImage numbers(NumberImage::Kind kind, int width, int height) {
    NumberImage out{width, height, {}, kind};
    for (int i = 0; i < 4 * width * height; ++i) {
        out.rgba.push_back(static_cast<std::uint8_t>(7 * i + 3));
    }
    return out;
}

// One of everything, and no number as it is when nobody says anything.
ShapeModel whole() {
    ShapeModel out;
    out.pictures = {{2, 1, {1, 2, 3, 4, 5, 6, 7, 8}}, {1, 1, {9, 9, 9, 255}}};
    out.reliefs = {{1, 2, {128, 128, 0, 255, 1, 255, 0, 9}}};
    out.numbers = {numbers(NumberImage::Kind::shares, 3, 2), numbers(NumberImage::Kind::normals, 1, 4)};
    out.materials.resize(3);
    out.materials[0] = {.name = "plain"};
    ShapeMaterial& paint = out.materials[1];
    paint = {.name = "paint", .colour = {0.1F, 0.2F, 0.3F}, .metal = 0.4F, .rough = 0.5F, .glows = {6, 7, 8}, .clear = 0.9F, .varnish = 0.11F, .varnish_rough = 0.12F, .holes = 0.13F, .picture = 0, .relief = 0};
    SurfaceMaps<ShapePicture>& maps = paint.maps.emplace();
    maps.colour = {.picture = {1}, .set = 1, .moved = {0.5F, 0.25F, 3, -0.25F, 2, 4}, .across = PictureEdge::mirrored, .down = PictureEdge::ends};
    maps.normals = {.picture = {1}}, maps.rough_metal = {.picture = {0}}, maps.shade = {.picture = {0}, .set = 1}, maps.glow = {.picture = {0}, .down = PictureEdge::mirrored};
    maps.rough = 0.21F, maps.metal = 0.22F, maps.glows = {23, 24, 25}, maps.normal_scale = -2.6F, maps.shade_strength = 0.27F;
    maps.alpha = SurfaceAlpha::mixed, maps.opacity = 0.28F, maps.cut_at = 0.29F, maps.both_sides = true;
    maps.ior = 1.31F, maps.specular = 0.32F, maps.specular_colour = {0.33F, 3.4F, 0.35F};
    ShapeOriginal& original = paint.original.emplace();
    original = {.colour = {0.41F, 0.42F, 0.43F}, .through = 0.44F, .through_where = {.picture = {0}}, .varnish = {.picture = {0}, .set = 1}, .varnish_rough = {.picture = {0}}, .varnish_normals = {.picture = {1}}, .varnish_normal_scale = 0.45F, .specular = {.picture = {0}}, .specular_colour = {.picture = {1}}};
    out.materials[2] = {.name = "only maps", .maps = SurfaceMaps<ShapePicture>{}};
    out.parts.push_back({.shape = ball(8), .material = 1});
    out.parts.push_back({.shape = ball(4), .material = 2});
    out.parts.push_back({.shape = ball(4), .material = 0});
    for (std::size_t i = 0; i < out.parts[1].shape.corners.size(); ++i) {
        const auto byte = static_cast<std::uint8_t>(i);
        out.parts[1].shape.extra.push_back({.texture = {static_cast<float>(i) * 0.1F, -2}, .colour = {byte, 1, 2, 3}});
    }
    out.parts[0].before = {{2, {1, 0, 0, -1}}, {5, {0, 1, 0, 1}}};
    out.lamps = {{.name = "sun", .kind = ShapeLamp::Kind::sun, .colour = {1, 0.5F, 0.25F}, .strength = 90'000, .at = {1, 2, 3}, .way = {0, -1, 0}}, {.name = "spot", .kind = ShapeLamp::Kind::spot, .range = 4, .inner = 0.1F, .outer = 0.2F}};
    const auto triangles = static_cast<std::uint32_t>(out.parts[1].shape.triangles.size()), corners = static_cast<std::uint32_t>(out.parts[1].shape.corners.size());
    out.nodes = {{.name = "car"}, {.name = "door", .parent = 0, .at = {1, 2, 3}, .turn = {0, 1, 0, 0}, .size = {1, 2, 3}, .mesh = 0, .baked = true}, {.name = "", .parent = 1, .mesh = 0}};
    out.meshes = {{.name = "a door", .stands = 1, .pieces = {{.part = 1, .corners = corners, .triangles = triangles}}}, {.name = "nothing"}};
    return out;
}

// The same model with bones.
ShapeModel bent() {
    ShapeModel out = whole();
    out.skeleton.bones.resize(2);
    out.skeleton.bones[0].name = "root", out.skeleton.bones[1].name = "lid", out.skeleton.bones[1].parent = 0;
    out.nodes[1].bone = 1;
    for (ShapePart& part : out.parts) {
        part.shape.skin.assign(part.shape.corners.size(), {.bones = {1, 0, 0, 0}, .shares = {200, 55, 0, 0}});
    }
    return out;
}

// What a file of ours holds: its sections, each with its name.
using Sections = std::vector<std::pair<std::string, Bytes>>;
Sections sections_of(ByteView file) {
    ByteReader from(file.subspan(kHead));
    Sections out;
    while (from.left() > 0) {
        const ByteView tag = from.bytes(4);
        const ByteView all = from.bytes(static_cast<std::size_t>(from.number<std::uint64_t>()));
        out.emplace_back(std::string(tag.begin(), tag.end()), Bytes(all.begin(), all.end()));
    }
    return out;
}
Bytes file_with(ByteView rest, std::uint32_t version = 8) {
    ByteWriter out;
    for (const char c : std::string_view("SHPE")) {
        out.number(static_cast<std::uint8_t>(c));
    }
    out.number(version), out.number(checksum(rest)), out.bytes(rest);
    return out.take();
}
Bytes file_of(const Sections& sections) {
    ByteWriter out;
    for (const auto& [tag, all] : sections) {
        for (const char c : tag) {
            out.number(static_cast<std::uint8_t>(c));
        }
        out.number(static_cast<std::uint64_t>(all.size())), out.bytes(all);
    }
    return file_with(out.view());
}
std::string why_not(ByteView file) {
    try {
        unpacked(file);
    } catch (const std::runtime_error& error) {
        return error.what();
    }
    return "it was read";
}

// Of whole(), larger: so that it pays to pack all of its pictures.
ShapeModel with_packed_pictures() {
    ShapeModel out = whole();
    Dice dice{5};
    const auto points = [&](int width, int height) {
        std::vector<std::uint8_t> all(static_cast<std::size_t>(4 * width * height));
        std::ranges::generate(all, [&] { return static_cast<std::uint8_t>(dice.next(256)); });
        return all;
    };
    out.pictures[0] = {16, 8, points(16, 8)}, out.reliefs[0] = {13, 9, points(13, 9)};
    out.numbers[0] = {8, 8, points(8, 8), NumberImage::Kind::shares}, out.numbers[1] = {32, 4, points(32, 4), NumberImage::Kind::normals};
    out.numbers.push_back({8, 16, points(8, 16), NumberImage::Kind::shares});
    out.materials[2].maps->shade.picture = {2};
    Jobs one(1);
    pack_pictures(out, one);
    return out;
}

void check_same(const ShapeModel& a, const ShapeModel& b) {
    for (const auto& [x, y] : {std::pair{&a.packed_pictures, &b.packed_pictures}, {&a.packed_reliefs, &b.packed_reliefs}, {&a.packed_numbers, &b.packed_numbers}}) {
        for (std::size_t i = 0; i < std::max(x->size(), y->size()); ++i) {
            const PackedTexture none, &of_a = i < x->size() ? (*x)[i] : none, &of_b = i < y->size() ? (*y)[i] : none;
            CHECK(of_a.kind == of_b.kind && of_a.layers.size() == of_b.layers.size() && of_a.bytes() == of_b.bytes());
            for (std::size_t layer = 0; layer < of_a.layers.size(); ++layer) {
                CHECK(of_a.layers[layer].packing == of_b.layers[layer].packing && std::ranges::equal(of_a.layers[layer].sizes, of_b.layers[layer].sizes, [](const PackedSize& p, const PackedSize& q) { return p.width == q.width && p.height == q.height && p.blocks == q.blocks; }));
            }
        }
    }
    CHECK(a.nodes == b.nodes && a.meshes == b.meshes);
    CHECK(a.materials == b.materials && a.pictures.size() == b.pictures.size() && a.reliefs.size() == b.reliefs.size() && a.numbers.size() == b.numbers.size());
    for (std::size_t i = 0; i < a.numbers.size(); ++i) {
        CHECK(a.numbers[i].kind == b.numbers[i].kind && a.numbers[i].width == b.numbers[i].width && a.numbers[i].height == b.numbers[i].height && a.numbers[i].rgba == b.numbers[i].rgba);
    }
    for (std::size_t i = 0; i < a.pictures.size(); ++i) {
        CHECK(a.pictures[i].width == b.pictures[i].width && a.pictures[i].rgba == b.pictures[i].rgba);
    }
    for (std::size_t i = 0; i < a.reliefs.size(); ++i) {
        CHECK(a.reliefs[i].width == b.reliefs[i].width && a.reliefs[i].points == b.reliefs[i].points);
    }
    CHECK(a.parts.size() == b.parts.size() && a.lamps.size() == b.lamps.size() && a.skeleton.bones.size() == b.skeleton.bones.size());
    for (std::size_t i = 0; i < a.parts.size(); ++i) {
        const Shape &one = a.parts[i].shape, &other = b.parts[i].shape;
        CHECK(a.parts[i].material == b.parts[i].material && one.triangles == other.triangles && one.extra == other.extra && a.parts[i].before == b.parts[i].before && one.skin == other.skin && one.corners.size() == other.corners.size());
        CHECK(std::ranges::equal(one.corners, other.corners, [](const ShapeCorner& x, const ShapeCorner& y) { return x.at.x == y.at.x && x.normal.z == y.normal.z && x.texture == y.texture && x.along == y.along; }));
    }
    for (std::size_t i = 0; i < a.lamps.size(); ++i) {
        const ShapeLamp &one = a.lamps[i], &other = b.lamps[i];
        CHECK(one.name == other.name && one.kind == other.kind && one.colour == other.colour && one.strength == other.strength && one.range == other.range && one.inner == other.inner && one.outer == other.outer);
        CHECK(one.at.x == other.at.x && one.at.y == other.at.y && one.at.z == other.at.z && one.way.x == other.way.x && one.way.y == other.way.y && one.way.z == other.way.z);
    }
}

void test_all_comes_back() {
    for (const ShapeModel& model : {whole(), bent(), ShapeModel{}}) {
        const Bytes bytes = packed(model);
        std::vector<std::string> unknown;
        const ShapeModel again = unpacked(bytes, &unknown);
        check_same(model, again);
        CHECK(packed(again) == bytes && unknown.empty());
    }
    // What a model does not have takes no room.
    ShapeModel small;
    small.materials.resize(1), small.parts.push_back({.shape = ball(4)});
    for (const auto& [tag, all] : sections_of(packed(small))) {
        CHECK(tag == "MATE" || tag == "PART");
    }
}

void test_sections() {
    const Bytes good = packed(bent());
    const Sections all = sections_of(good);
    CHECK(file_of(all) == good);
    // One from later, in the middle and at the end: the rest is read as always, and the user hears of it.
    Sections later = all;
    later.insert(later.begin() + 1, {"SHEE", {1, 2, 3}}), later.push_back({"\x01\xffÄ", {}});
    std::vector<std::string> unknown;
    check_same(bent(), unpacked(file_of(later), &unknown));
    CHECK(unknown.size() == 2 && unknown[0].contains("'" + std::string(4, '?') + "'") && unknown[1].contains("'SHEE'"));
    check_same(bent(), unpacked(file_of(later)));  // and the log, if nobody asks
    // In any order.
    Sections turned = all;
    std::ranges::reverse(turned);
    check_same(bent(), unpacked(file_of(turned)));
    for (std::size_t i = 0; i < all.size(); ++i) {
        Sections twice = all, longer = all, shorter = all, empty = all;
        twice.push_back(all[i]), longer[i].second.push_back(0), shorter[i].second.pop_back(), empty[i].second.clear();
        CHECK(why_not(file_of(twice)).contains("twice") && why_not(file_of(longer)).contains("behind its end") && why_not(file_of(shorter)).contains("cut short") && why_not(file_of(empty)).contains("cut short"));
    }
    for (const std::string_view needed : {"MATE", "PART"}) {
        Sections less = all;
        std::erase_if(less, [&](const auto& one) { return one.first == needed; });
        CHECK(why_not(file_of(less)).contains(needed));
    }
    Bytes long_section = good;  // that says it is longer than the file
    long_section[kHead + 4 + 7] = 0xff;
    CHECK(why_not(file_with(ByteView(long_section).subspan(kHead))).contains("cut short"));
}

// Later a picture may be packed for the card, and have its smaller ones beside it: both can be said already.
void test_pictures() {
    const auto with_pictures = [](const std::function<void(ByteWriter&)>& write) {
        Sections all = sections_of(packed(ShapeModel{}));
        ByteWriter out;
        write(out);
        all.emplace_back("PICT", out.take());
        return file_of(all);
    };
    const auto picture = [](ByteWriter& out, std::uint32_t form, std::initializer_list<std::pair<std::uint32_t, std::uint32_t>> sizes, std::uint64_t too_many = 0) {
        out.number(1U), out.number(form), out.number(static_cast<std::uint32_t>(sizes.size()));
        for (const auto& [wide, high] : sizes) {
            out.number(wide), out.number(high), out.number(std::uint64_t{4} * wide * high + too_many);
            for (std::uint64_t i = 0; i < std::uint64_t{4} * wide * high + too_many && i < 4096; ++i) {
                out.number(static_cast<std::uint8_t>(i));
            }
        }
    };
    const ShapeModel got = unpacked(with_pictures([&](ByteWriter& out) { picture(out, 1, {{4, 3}, {2, 1}, {1, 1}}); }));
    CHECK(got.pictures.size() == 1 && got.pictures[0].width == 4 && got.pictures[0].height == 3 && got.pictures[0].rgba[47] == 47);
    CHECK(why_not(with_pictures([&](ByteWriter& out) { picture(out, 99, {{4, 3}}); })).contains("99"));
    for (const auto& sizes : {std::initializer_list<std::pair<std::uint32_t, std::uint32_t>>{}, {{4, 3}, {2, 2}}, {{4, 3}, {2, 1}, {1, 1}, {1, 1}}, {{0, 1}}, {{8193, 1}}, {{0xffffffff, 0xffffffff}}}) {
        CHECK(why_not(with_pictures([&](ByteWriter& out) { picture(out, 1, sizes); })) != "it was read");
    }
    CHECK(why_not(with_pictures([&](ByteWriter& out) { picture(out, 1, {{4, 3}}, 4); })) != "it was read");
}

void test_packed_pictures() {
    const ShapeModel model = with_packed_pictures();
    CHECK(model.pictures[0].rgba.empty() && model.packed_pictures[0].kind == PictureKind::colours && !model.pictures[1].rgba.empty() && model.packed_pictures[1].empty());  // the second is a single point
    CHECK(model.packed_numbers[0].layers[0].packing == Packing::colours && model.packed_numbers[1].layers.size() == 2 && model.packed_numbers[2].layers[0].packing == Packing::one_number);  // the last is shade alone
    const Bytes file = packed(model);
    check_same(unpacked(file), model);
    CHECK(packed(unpacked(file)) == file);

    // The section stands for pictures that are there, each once, and says all of it or is refused.
    Sections all = sections_of(file);
    const auto pack = std::ranges::find(all, "PACK", &Sections::value_type::first);
    CHECK(pack != all.end());
    const Bytes good = pack->second;
    const auto with = [&](std::size_t at, std::uint8_t byte) {
        pack->second = good, pack->second.at(at) = byte;
        return why_not(file_of(all));
    };
    constexpr std::size_t kCount = 4, kWhich = kCount, kAt = kCount + 1, kKind = kCount + 5, kLayers = kCount + 6, kPacking = kCount + 7, kWidth = kCount + 8;
    for (const auto& [at, byte] : {std::pair<std::size_t, std::uint8_t>{0, 9}, {0, 1}, {kWhich, 3}, {kWhich, 1}, {kAt, 7}, {kKind, 2}, {kKind, 9}, {kLayers, 0}, {kLayers, 2}, {kPacking, 1}, {kPacking, 8}, {kWidth, 0}, {kWidth, 17}, {kWidth + 3, 255}}) {
        CHECK(with(at, byte) != "it was read");
    }
    std::erase_if(all, [](const auto& one) { return one.first == "PACK"; });
    CHECK(why_not(file_of(all)) != "it was read");  // pictures that are said to stand there and do not
    ShapeModel twice = model;
    twice.pictures[0] = {1, 1, {1, 2, 3, 4}};
    CHECK(throws<std::invalid_argument>([&] { packed(twice); }));
    twice = model, twice.packed_numbers.pop_back();
    CHECK(throws<std::invalid_argument>([&] { packed(twice); }));
}

void test_from_before() {
    for (const std::uint32_t version : {1U, 5U, 6U, 7U, 9U}) {
        const std::string why = why_not(file_with(Bytes{1, 2, 3}, version));
        CHECK(why.contains("version " + std::to_string(version)) && why.contains("knows 8") && why.contains(version > 8 ? "made by a newer one" : "engine_convert MODEL.glb MODEL.shape"));
    }
}

void test_what_does_not_fit() {
    const auto refused = [](const std::function<void(ShapeModel&)>& spoil) {
        ShapeModel model = whole();
        must_fit(model);
        spoil(model);
        CHECK(throws<std::invalid_argument>([&] { packed(model); }));
    };
    using Maps = SurfaceMaps<ShapePicture>;
    const auto maps = [&](const std::function<void(Maps&)>& spoil) { refused([&](ShapeModel& model) { spoil(*model.materials[1].maps); }); };
    const auto original = [&](const std::function<void(ShapeOriginal&)>& spoil) { refused([&](ShapeModel& model) { spoil(*model.materials[1].original); }); };
    const float none = std::numeric_limits<float>::quiet_NaN(), endless = std::numeric_limits<float>::infinity();
    maps([](Maps& m) { m.colour.picture = {2}; });
    maps([](Maps& m) { m.glow.picture = {7}; });
    maps([](Maps& m) { m.normals.picture = {0}; });      // shares
    maps([](Maps& m) { m.rough_metal.picture = {1}; });  // normals
    maps([](Maps& m) { m.shade.picture = {2}; });
    maps([](Maps& m) { m.shade.set = 2; });
    maps([](Maps& m) { m.shade.across = static_cast<PictureEdge>(3); });
    maps([&](Maps& m) { m.shade.moved[4] = endless; });
    maps([](Maps& m) { m.alpha = static_cast<SurfaceAlpha>(3); });
    for (float Maps::* const share : {&Maps::rough, &Maps::metal, &Maps::shade_strength, &Maps::opacity, &Maps::cut_at, &Maps::specular}) {
        for (const float wrong : {-0.1F, 1.1F, none}) {
            maps([&](Maps& m) { m.*share = wrong; });
        }
    }
    for (float Maps::* const number : {&Maps::normal_scale, &Maps::ior}) {
        for (const float wrong : {endless, none}) {
            maps([&](Maps& m) { m.*number = wrong; });
        }
    }
    maps([](Maps& m) { m.ior = 0.9F; });
    maps([](Maps& m) { m.glows[1] = -1; });
    maps([&](Maps& m) { m.specular_colour[2] = none; });
    original([](ShapeOriginal& o) { o.through = 2; });
    original([&](ShapeOriginal& o) { o.colour[0] = none; });
    original([](ShapeOriginal& o) { o.varnish_normals.picture = {0}; });
    original([](ShapeOriginal& o) { o.specular_colour.picture = {2}; });
    original([&](ShapeOriginal& o) { o.varnish_normal_scale = none; });
    refused([](ShapeModel& m) { m.numbers[0].rgba.pop_back(); });
    refused([](ShapeModel& m) { m.numbers[0].kind = static_cast<NumberImage::Kind>(2); });
    refused([](ShapeModel& m) { m.parts[1].shape.extra.pop_back(); });
    refused([&](ShapeModel& m) { m.parts[1].shape.extra[0].texture[1] = none; });
    refused([](ShapeModel& m) { m.nodes[1].parent = 1; });
    refused([](ShapeModel& m) { m.nodes[1].mesh = 2; });
    refused([](ShapeModel& m) { m.nodes[1].bone = 0; });
    refused([](ShapeModel& m) { m.nodes[1].turn.w = 1; });
    refused([](ShapeModel& m) { m.nodes[1].size.y = -1; });
    refused([&](ShapeModel& m) { m.nodes[1].at.x = none; });
    refused([](ShapeModel& m) { m.meshes[0].stands = 3; });
    refused([](ShapeModel& m) { m.meshes[0].pieces[0].part = 3; });
    refused([](ShapeModel& m) { m.meshes[0].pieces[0].corners -= 1; });
    refused([](ShapeModel& m) { m.meshes[0].pieces[0].triangle = 3; });
    refused([](ShapeModel& m) { m.meshes[0].pieces[0].triangles -= 1; });
    refused([](ShapeModel& m) { m.meshes[1].pieces = m.meshes[0].pieces; });  // the same triangles twice
    refused([](ShapeModel& m) { m.meshes[1].pieces = {m.meshes[0].pieces[0]}, m.meshes[1].pieces[0].triangles = 0; });  // and the same corners
    refused([](ShapeModel& m) { m.nodes[1].size.y = 0; });  // a mesh stands there
    refused([](ShapeModel& m) { m.nodes[0].size.x = 0; });  // or below it
    refused([](ShapeModel& m) { m.nodes[0].size.z = 1e-9F; });
    refused([](ShapeModel& m) { m.nodes[0].size = m.nodes[1].size = {1e-30F, 1e-30F, 1e-30F}; });
    refused([](ShapeModel& m) { m.nodes[0].size = {1, 0, 1}, m.nodes[0].turn = m.nodes[1].turn = evened(Quat{0.1F, 0.2F, 0.3F, 0.4F}); });  // turned, it is not quite 0
    refused([](ShapeModel& m) { m.parts[0].before[1].corner = 2; });
    refused([](ShapeModel& m) { m.parts[0].before[1].corner = 100'000; });
    refused([&](ShapeModel& m) { m.parts[0].before[1].along[2] = none; });
    refused([&](ShapeModel& m) { m.lamps[0].strength = none; });
    refused([&](ShapeModel& m) { m.lamps[0].at.y = endless; });
    refused([](ShapeModel& m) { m.lamps[0].kind = static_cast<ShapeLamp::Kind>(3); });
}

void test_before() {
    const ShapePart part = whole().parts[0];
    const Shape before = without_maps(part);
    for (std::size_t i = 0; i < before.corners.size(); ++i) {
        CHECK(before.corners[i].along == (i == 2 ? std::array<float, 4>{1, 0, 0, -1} : i == 5 ? std::array<float, 4>{0, 1, 0, 1} : part.shape.corners[i].along));
    }
}

// Clear as light passes through, and not as it is see-through because little of it is there.
void test_surfaces() {
    ShapeMaterial glass{.name = "glass", .colour = {0.25F, 0.5F, 0.75F}, .clear = 0.8F, .varnish = 0.3F};
    CHECK(surface_beside_maps(glass).clear == 0.8F);  // nobody says what it was worked out from
    glass.original = ShapeOriginal{.colour = {0.25F, 0.5F, 0.75F}};
    CHECK(surface_beside_maps(glass).clear == 0 && surface_beside_maps(glass).green == 0.5F && surface_beside_maps(glass).varnish == 0.3F && surface_of(glass).clear == 0.8F);
    glass.original->through = 0.6F;
    const Surface s = surface_beside_maps(glass);
    CHECK(std::abs(s.clear - 0.3F) < 1e-6F && std::abs(s.red * (1 - s.clear) - 0.25F * 0.4F) < 1e-6F && std::abs(s.blue * (1 - s.clear) - 0.75F * 0.4F) < 1e-6F);
    glass.original = ShapeOriginal{.through = 1};
    CHECK(surface_beside_maps(glass).clear == 1 && surface_beside_maps(glass).red == 0);
}

void test_damage() {
    const Bytes good = packed(bent());
    std::vector<std::size_t> ends{kHead};  // of the sections
    for (const auto& [tag, all] : sections_of(good)) {
        ends.push_back(ends.back() + 12 + all.size());
    }
    for (std::size_t i = 0; i < good.size(); i += i < 200 || good.size() - i < 200 ? 1 : 37) {
        CHECK(why_not(ByteView(good).first(i)) != "it was read");  // cut off, and cut off with a checksum that fits: between two sections that is simply a smaller model
        if (i >= kHead && !std::ranges::contains(ends, i)) {
            CHECK(why_not(file_with(ByteView(good).subspan(kHead, i - kHead))) != "it was read");
        }
    }
    // Few bytes of it are corners, so that the damage hits what says how much there is of something.
    ShapeModel small = bent();
    for (ShapePart& part : small.parts) {
        part.shape.corners.resize(3), part.shape.triangles = {0, 1, 2}, part.shape.skin.resize(3), part.before.resize(part.before.empty() ? 0 : 1), part.shape.extra.resize(part.shape.extra.empty() ? 0 : 3);
    }
    small.meshes[0].pieces[0].corners = small.meshes[0].pieces[0].triangles = 3;
    small.pictures[0] = {16, 8, std::vector<std::uint8_t>(512, 99)}, small.numbers[1] = {8, 8, std::vector<std::uint8_t>(256, 128), NumberImage::Kind::normals};
    Jobs one(1);
    pack_pictures(small, one);
    for (ShapePart& part : small.parts) {
        part.levels = {.triangles = {0, 1, 2, 2, 1, 0}, .levels = {{.first = 0, .count = 3, .error = 0.001F, .seen = 0.002F}, {.first = 3, .count = 3, .error = 0.01F, .seen = 0.01F}, {.first = 6, .count = 0, .error = 0.5F, .seen = 0.5F}}, .middle = {0, 1, 0}, .half = {1, 1, 1}};
    }
    const Bytes ours = packed(small);
    CHECK(std::ranges::contains(sections_of(ours), "LEVL", [](const auto& section) { return section.first; }));
    Dice dice;
    int well = 0, refused = 0;
    for (int i = 0; i < (kWatched ? 20'000 : 200'000); ++i) {
        Bytes rest(ours.begin() + kHead, ours.end());
        for (std::uint32_t k = dice.next(3) + 1; k > 0; --k) {
            rest[dice.next(static_cast<std::uint32_t>(rest.size()))] = static_cast<std::uint8_t>(dice.next(4) == 0 ? 255 : dice.next(256));
        }
        try {
            std::vector<std::string> unknown;
            must_fit(unpacked(file_with(rest), &unknown));
            ++well;
        } catch (const std::runtime_error&) {
            ++refused;
        }
    }
    std::println("of our own files, damaged with a checksum that fits, {} could still be read and {} were refused", well, refused);
    CHECK(well > 1000 && refused > 1000);
}

}  // namespace

int main() {
    test_all_comes_back();
    test_sections();
    test_pictures();
    test_packed_pictures();
    test_from_before();
    test_what_does_not_fit();
    test_before();
    test_surfaces();
    test_damage();
}
