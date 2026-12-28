// Random, damaged and cut-off bytes into everything that reads what the plugin sends. The seeds are fixed, so a failure
// repeats. Only FormatError may come out; the debug preset's sanitizers watch for the rest.
#include <chrono>
#include <cstdint>
#include <functional>
#include <print>
#include <vector>

#include "check.hpp"
#include "core/noise.hpp"
#include "net/life_bridge.hpp"
#include "net/wire.hpp"

namespace {

constexpr std::chrono::milliseconds kTimeForEach{400};
constexpr int kLeastRounds = 200;

wire::Bytes random_bytes(Rng& rng, int most) {
    wire::Bytes out(static_cast<std::size_t>(rng.pick(0, most)));
    for (std::uint8_t& byte : out) {
        byte = static_cast<std::uint8_t>(rng.bits());
    }
    return out;
}

// A few changes of the kinds that matter: other bytes, extreme values, missing and extra ends.
void damage(wire::Bytes& bytes, Rng& rng) {
    for (int changes = rng.pick(1, 4); changes > 0 && !bytes.empty(); --changes) {
        const auto at = static_cast<std::size_t>(rng.bits() % bytes.size());
        switch (rng.pick(0, 4)) {
            case 0: bytes[at] = static_cast<std::uint8_t>(rng.bits()); break;
            case 1: bytes[at] = 0xff; break;
            case 2: bytes[at] = 0; break;
            case 3: bytes.resize(at); break;
            default: bytes.push_back(static_cast<std::uint8_t>(rng.bits())); break;
        }
    }
}

void for_a_while(std::string_view what, std::uint64_t seed, const std::function<void(Rng&)>& round) {
    Rng rng(seed);
    const auto end = std::chrono::steady_clock::now() + kTimeForEach;
    int rounds = 0;
    while (rounds < kLeastRounds || std::chrono::steady_clock::now() < end) {
        round(rng);
        ++rounds;
    }
    std::println("{}: {} rounds", what, rounds);
}

void frames_survive_any_stream() {
    for_a_while("frames", 11, [](Rng& rng) {
        wire::Bytes stream;
        std::size_t good = 0;
        for (int i = rng.pick(1, 5); i > 0; --i) {
            const wire::Bytes payload = random_bytes(rng, 400);
            wire::append_frame(stream, static_cast<wire::Type>(rng.pick(0, 255)), static_cast<std::uint32_t>(rng.bits()), payload);
            ++good;
        }
        const bool damaged = rng.chance(0.7);
        if (damaged) {
            damage(stream, rng);
        }
        wire::FrameParser parser;
        std::size_t found = 0, bytes = 0;
        try {
            for (std::size_t at = 0; at < stream.size();) {
                const auto piece = std::min(stream.size() - at, static_cast<std::size_t>(rng.pick(1, 90)));
                parser.append(std::span(stream).subspan(at, piece));
                at += piece;
                while (const auto frame = parser.next()) {
                    ++found;
                    bytes += frame->payload.size() + 9;
                    CHECK(bytes <= at);
                }
            }
        } catch (const wire::FormatError&) {
            CHECK(damaged);
            return;
        }
        CHECK(damaged || found == good);
    });
}

// Reads damaged and random versions of a proper message.
void decoder_survives(std::string_view what, std::uint64_t seed, const wire::Bytes& proper, const std::function<void(const wire::Bytes&)>& decode) {
    decode(proper);
    for_a_while(what, seed, [&](Rng& rng) {
        wire::Bytes bytes = rng.chance(0.3) ? random_bytes(rng, 200) : proper;
        damage(bytes, rng);
        try {
            decode(bytes);
        } catch (const wire::FormatError&) {
            // As it should be.
        }
    });
}

wire::Bytes copy(const wire::Writer& written) { return {written.bytes().begin(), written.bytes().end()}; }

void put_place(wire::Writer& out) {
    out.f64(1);
    out.f64(70);
    out.f64(-3);
}

void a_count_alone_reserves_nothing() {
    // Two bytes that promise 65535 players.
    CHECK(throws<wire::FormatError>([] { life_wire::read_viewers(wire::Bytes{0xff, 0xff}); }));
}

}  // namespace

int main() {
    frames_survive_any_stream();

    std::vector<BlockId> cells(section_cells);
    for (std::size_t i = 0; i < cells.size(); ++i) {
        cells[i] = static_cast<BlockId>(i / 50 % 4);
    }
    wire::Writer runs;
    wire::write_runs(runs, ConstSection(cells));
    decoder_survives("runs", 21, copy(runs), [](const wire::Bytes& bytes) {
        wire::Reader in(bytes);
        wire::read_runs(in);
    });

    wire::Writer viewers;
    viewers.u16(3);
    for (int i = 0; i < 3; ++i) {
        viewers.string("someone");
        put_place(viewers);
        viewers.f32(0);
        viewers.f32(0);
    }
    decoder_survives("viewers", 22, copy(viewers), [](const wire::Bytes& bytes) { life_wire::read_viewers(bytes); });
    a_count_alone_reserves_nothing();

    wire::Writer grounds;
    for (int i = 0; i < 4; ++i) {
        grounds.u8(1);
        grounds.f32(64);
        grounds.u8(0);
        grounds.u8(1);
        grounds.string("stone");
    }
    decoder_survives("grounds", 23, copy(grounds), [](const wire::Bytes& bytes) {
        for (const Ground& g : life_wire::read_grounds(bytes, 4)) {
            CHECK(g.kind <= GroundKind::not_loaded);
        }
    });

    wire::Writer places;
    for (int i = 0; i < 4; ++i) {
        places.u8(2);
        put_place(places);
    }
    decoder_survives("places", 24, copy(places), [](const wire::Bytes& bytes) {
        for (const Whereabouts& w : life_wire::read_places(bytes, 4)) {
            CHECK(w.presence <= Presence::walking);
        }
    });
    decoder_survives("done", 25, wire::Bytes{1, 0, 1}, [](const wire::Bytes& bytes) { life_wire::read_done(bytes, 3); });
}
