#include "net/wire.hpp"

#include <algorithm>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "check.hpp"
#include "net/life_bridge.hpp"

namespace {

void fill_region_has_the_documented_bytes() {
    wire::Writer payload;
    payload.vec3({1, -2, 256});
    payload.string("ab");
    wire::Bytes frame;
    wire::append_frame(frame, wire::Type::fill_region, 7, payload.bytes());
    const wire::Bytes expected{
        0, 0, 0, 21, 0x12, 0, 0, 0, 7,                    // length, type, request id
        0, 0, 0, 1,  0xff, 0xff, 0xff, 0xfe, 0, 0, 1, 0,  // x, y, z
        0, 2, 'a', 'b'};
    CHECK(frame == expected);
}

void biomes_have_the_documented_bytes() {
    biome::Plan plan;
    plan.fill(20, 32, 31, 47, biome::Kind::bush);  // all of a chunk but its first column of cells
    const wire::Writer payload = wire::biomes_of_chunk(-1, 2, plan, 16, 32);
    wire::Reader reader(payload.bytes());
    CHECK(reader.u32() == 0xffffffff && reader.u32() == 2);
    CHECK(reader.u8() == 2);
    CHECK(reader.string() == "minecraft:plains" && reader.string() == "mc_world:bush");
    for (int i = 0; i < 16; ++i) {
        CHECK(reader.u8() == (i % 4 == 0 ? 0 : 1));
    }
    CHECK(reader.empty());
    CHECK(wire::biomes_of_chunk(0, 0, biome::Plan{}, 0, 0).bytes().size() == 8 + 1 + 2 + 16 + 16);
}

// The plugin's data pack and the renderer must agree on every colour, and nothing may freeze.
void the_plugin_brings_every_biome() {
    for (const biome::Colours& each : biome::kAll) {
        if (each.name.starts_with("minecraft:")) {
            continue;
        }
        const std::string file = std::string(PROJECT_DIR) + "/plugin/src/main/resources/datapack/data/mc_world/worldgen/biome/" + std::string(each.name.substr(9)) + ".json";
        std::ifstream in(file);
        const std::string text((std::istreambuf_iterator<char>(in)), {});
        for (const auto& [what, colour] : {std::pair{"grass_color", each.grass}, {"foliage_color", each.foliage}, {"water_color", each.water}}) {
            CHECK(text.contains(std::format("\"{}\": \"#{:06x}\"", what, colour)));
        }
        const auto at = text.find("\"temperature\": ");
        CHECK(at != text.npos);
        // Cooler with height: the top of a region is about 0.27 below the ground. Under 0.15 snow would fall and stay.
        CHECK(at != text.npos && std::stod(text.substr(at + 15)) > 0.15 + 0.3);
    }
}

void frames_are_found_however_the_stream_is_split() {
    wire::Bytes stream;
    wire::append_frame(stream, wire::Type::ok, 1, wire::Bytes{9});
    wire::append_frame(stream, wire::Type::error, 2, {});
    for (std::size_t piece = 1; piece <= stream.size(); ++piece) {
        wire::FrameParser parser;
        std::vector<wire::Frame> found;
        for (std::size_t at = 0; at < stream.size(); at += piece) {
            parser.append(std::span(stream).subspan(at, std::min(piece, stream.size() - at)));
            while (auto frame = parser.next()) {
                found.push_back(*frame);
            }
        }
        CHECK(found.size() == 2);
        CHECK(found[0].type == wire::Type::ok && found[0].request_id == 1 && found[0].payload == wire::Bytes{9});
        CHECK(found[1].type == wire::Type::error && found[1].request_id == 2 && found[1].payload.empty());
    }
}

void sections_survive_the_trip() {
    std::vector<BlockId> cells(section_cells, 5);
    wire::Writer uniform;
    wire::write_runs(uniform, ConstSection(cells));
    CHECK(uniform.bytes().size() == 4);

    for (std::size_t i = 0; i < cells.size(); ++i) {
        cells[i] = static_cast<BlockId>(i * i % 7 / 3);
    }
    cells.back() = untouched;
    wire::Writer mixed;
    wire::write_runs(mixed, ConstSection(cells));
    wire::Reader reader(mixed.bytes());
    CHECK(std::ranges::equal(wire::read_runs(reader), cells));
    CHECK(reader.empty());
}

void bad_input_is_rejected() {
    for (const wire::Bytes& bytes : {wire::Bytes{0, 0, 0, 4}, wire::Bytes{0, 1, 0, 1}}) {
        wire::FrameParser parser;
        parser.append(bytes);
        CHECK(throws<wire::FormatError>([&] { parser.next(); }));
    }
    CHECK(throws<wire::FormatError>([] { wire::Reader(wire::Bytes{0, 5, 'a'}).string(); }));
    CHECK(throws<wire::FormatError>([] {
        wire::Bytes out;
        wire::append_frame(out, wire::Type::ok, 1, wire::Bytes(wire::max_payload_bytes + 1));
    }));
    for (const wire::Bytes& runs : {wire::Bytes{0, 0, 0, 1}, wire::Bytes{0x10, 1, 0, 1}, wire::Bytes{0, 9, 0, 1}}) {
        CHECK(throws<wire::FormatError>([&] {
            wire::Reader reader(runs);
            wire::read_runs(reader);
        }));
    }
}

wire::Bytes copy(const wire::Writer& written) { return {written.bytes().begin(), written.bytes().end()}; }

void moving_things_have_the_documented_bytes() {
    const Step step{7, {1, -2, 0.5}, 90, 0};
    const wire::Bytes move{3, 0, 1, 0, 0, 0, 7,  // ticks, count, id
                           0x3f, 0xf0, 0, 0, 0, 0, 0, 0, 0xc0, 0, 0, 0, 0, 0, 0, 0, 0x3f, 0xe0, 0, 0, 0, 0, 0, 0,
                           0x42, 0xb4, 0, 0, 0, 0, 0, 0};
    CHECK(copy(life_wire::move(std::span(&step, 1), 3)) == move);

    const ThingId id = 258;
    CHECK(copy(life_wire::ids(std::span(&id, 1))) == (wire::Bytes{0, 1, 0, 0, 1, 2}));

    const SpawnMob mob{1, "cow", Mind::limited, "a=b", {0, 0, 0}, 0};
    const wire::Bytes spawned = copy(life_wire::spawn_mobs(std::span(&mob, 1)));
    const wire::Bytes start{0, 1, 0, 0, 0, 1, 0, 13, 'm', 'i', 'n', 'e', 'c', 'r', 'a', 'f', 't', ':', 'c', 'o', 'w', 1, 0, 3, 'a', '=', 'b'};
    CHECK(spawned.size() == start.size() + 28 && std::equal(start.begin(), start.end(), spawned.begin()));

    const GroundQuestion question{1, 64, -1, 5};
    CHECK(copy(life_wire::questions(std::span(&question, 1))) == (wire::Bytes{5, 0, 1, 0, 0, 0, 1, 0, 0, 0, 64, 0xff, 0xff, 0xff, 0xff}));

    Model model;
    model.name = "crate";
    model.parts.resize(2);
    model.parts[0].block = model.parts[1].block = "stone";
    CHECK(life_wire::model(3, model).bytes().size() == 3 + 2 * (2 + 15 + 40));
}

void answers_about_moving_things_are_read() {
    wire::Writer grounds;
    for (const std::string_view block : {"water", "sand"}) {
        grounds.u8(block == "water" ? 2 : 1);
        grounds.f32(63.5F);
        grounds.u8(block == "water" ? 4 : 0);
        grounds.u8(1);
        grounds.string(block);
    }
    const std::vector<Ground> found = life_wire::read_grounds(copy(grounds), 2);
    CHECK(found[0].kind == GroundKind::water && found[0].depth == 4 && found[0].height == 63.5F && found[0].open_sky);
    CHECK(found[1].kind == GroundKind::ground && found[1].block == "sand");
    CHECK(throws<wire::FormatError>([&] { life_wire::read_grounds(copy(grounds), 3); }));

    CHECK(life_wire::read_done(wire::Bytes{1, 0, 1}, 3) == (std::vector<bool>{true, false, true}));

    wire::Writer players;
    players.u16(1);
    players.string("someone");
    for (const double value : {1.5, 70.0, -3.0}) {
        players.f64(value);
    }
    players.f32(90);
    players.f32(-10);
    const std::vector<Viewer> viewers = life_wire::read_viewers(copy(players));
    CHECK(viewers.size() == 1 && viewers[0].name == "someone" && viewers[0].at.z == -3 && viewers[0].yaw == 90);
}

}  // namespace

int main() {
    moving_things_have_the_documented_bytes();
    answers_about_moving_things_are_read();
    fill_region_has_the_documented_bytes();
    biomes_have_the_documented_bytes();
    the_plugin_brings_every_biome();
    frames_are_found_however_the_stream_is_split();
    sections_survive_the_trip();
    bad_input_is_rejected();
}
