#include "net/wire.hpp"

#include <algorithm>
#include <vector>

#include "check.hpp"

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

}  // namespace

int main() {
    fill_region_has_the_documented_bytes();
    frames_are_found_however_the_stream_is_split();
    sections_survive_the_trip();
    bad_input_is_rejected();
}
