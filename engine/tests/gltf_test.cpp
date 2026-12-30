// The converter: models written here by hand, read, saved in our own file and loaded again. Then the same models damaged in every way that a
// stranger, or a broken disk, might think of: each has to be refused in words, and none may read what it should not.
#include <unistd.h>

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

#include "engine/base/files.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/tools/convert/gltf.hpp"

using namespace engine;

namespace {

const std::filesystem::path kFolder = std::filesystem::temp_directory_path() / std::format("engine_gltf_test_{}", getpid());  // two builds may test at once

ByteView view_of(std::string_view text) { return {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()}; }

std::string with(std::string text, std::string_view what, std::string_view instead) {
    const std::size_t at = text.find(what);
    CHECK(at != std::string::npos);
    return text.replace(at, what.size(), instead);
}

Bytes glb(std::string text, ByteView data) {
    text.resize((text.size() + 3) / 4 * 4, ' ');
    ByteWriter out;
    out.bytes(view_of("glTF"));
    out.number(2U);
    out.number(static_cast<std::uint32_t>(12 + 8 + text.size() + 8 + data.size()));
    out.number(static_cast<std::uint32_t>(text.size()));
    out.bytes(view_of("JSON"));
    out.bytes(view_of(text));
    out.number(static_cast<std::uint32_t>(data.size()));
    out.bytes(view_of(std::string_view("BIN\0", 4)));
    out.bytes(data);
    return out.take();
}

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
    CHECK((got.model.materials[0] == ShapeMaterial{.name = "copper", .colour = {0.9F, 0.5F, 0.3F}, .metal = 1, .rough = 0.25F, .glows = {0, 2, 0}}));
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

// Bytes changed at random and files cut off. The build with sanitizers sees every step outside of the memory.
void test_damage() {
    Dice dice;
    const Bytes good = glb(std::string(kSquare), square_data()), ours = packed(read(good).model);
    int read_well = 0, turned_away = 0;
    for (int i = 0; i < 4000; ++i) {
        Bytes bad = good;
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
                must_fit(unpacked(bad));
            } catch (const std::runtime_error&) {
            }
        }
    }
    std::println("of 4000 damaged models {} could still be read and {} were refused", read_well, turned_away);
}

}  // namespace

int main() {
    std::filesystem::create_directories(kFolder);
    test_square();
    test_other_ways();
    test_traps();
    test_damage();
    std::filesystem::remove_all(kFolder);
}
