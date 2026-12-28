// The bytes of the messages about sound, sight, weather and light, against PROTOCOL.md.
#include "check.hpp"
#include "life/census.hpp"
#include "net/senses_wire.hpp"

namespace {

wire::Bytes copy(const wire::Writer& writer) { return {writer.bytes().begin(), writer.bytes().end()}; }

wire::Bytes joined(std::initializer_list<wire::Bytes> parts) {
    wire::Bytes out;
    for (const wire::Bytes& part : parts) {
        out.insert(out.end(), part.begin(), part.end());
    }
    return out;
}

const wire::Bytes kOne{0x3f, 0x80, 0, 0}, kHalf{0x3f, 0, 0, 0};             // f32
const wire::Bytes kPlace{0x3f, 0xf0, 0, 0, 0, 0, 0, 0, 0x40, 0, 0, 0, 0, 0, 0, 0, 0xbf, 0xf0, 0, 0, 0, 0, 0, 0};  // 1, 2, -1

void sounds_and_particles() {
    const sense::Sound sound{"A", "b", sense::Slider::ambient, 0.5F, 1, {1, 2, -1}, 258};
    CHECK(copy(senses_wire::sounds("A", std::span(&sound, 1))) ==
          joined({{0, 1, 'A', 0, 1, 0, 11, 'm', 'i', 'n', 'e', 'c', 'r', 'a', 'f', 't', ':', 'b', 8}, kHalf, kOne, kPlace, {0, 0, 1, 2}}));
    const sense::Particles particles{"A", "b", 300, {1, 2, -1}, 1, 0.5F, 1, 0.5F, 0xff010203, 1};
    CHECK(copy(senses_wire::particles("A", std::span(&particles, 1))) ==
          joined({{0, 1, 'A', 0, 1, 0, 11, 'm', 'i', 'n', 'e', 'c', 'r', 'a', 'f', 't', ':', 'b', 1, 0x2c}, kPlace, kOne, kHalf, kOne, kHalf, {0xff, 1, 2, 3}, kOne}));
}

void sky_and_light() {
    CHECK(copy(senses_wire::clock({-1, 0.5F})) == joined({{0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}, kHalf}));
    CHECK(copy(senses_wire::clock({0x100000002, 1})) == joined({{0, 0, 0, 1, 0, 0, 0, 2}, kOne}));
    const sense::Rain rain{"A", sense::Shown::rain};
    CHECK(copy(senses_wire::rain(std::span(&rain, 1))) == (wire::Bytes{0, 1, 0, 1, 'A', 2}));
    const sense::Burst burst{{1, 2, -1}, 1, 0xff0000, 0xff, false, true};
    CHECK(copy(senses_wire::bursts(std::span(&burst, 1))) == joined({{0, 1}, kPlace, {1, 0, 0xff, 0, 0, 0, 0, 0, 0xff, 2}}));
    const sense::Place place{1, 2, -1};
    CHECK(copy(senses_wire::places(std::span(&place, 1))) == joined({{0, 1}, kPlace}));
    CHECK(copy(senses_wire::look({"A", "", {{1, 64, -1}}})) == (wire::Bytes{0, 1, 'A', 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 64, 0xff, 0xff, 0xff, 0xff}));
    const std::uint32_t id = 7;
    CHECK(copy(senses_wire::shine(true, std::span(&id, 1))) == (wire::Bytes{1, 0, 1, 0, 0, 0, 7}));
}

void searches() {
    const wire::Bytes asked = copy(senses_wire::search({-1, 2}));
    CHECK((wire::Bytes(asked.begin(), asked.begin() + 9)) == (wire::Bytes{0xff, 0xff, 0xff, 0xff, 0, 0, 0, 2, census::kinds}));
    int most = 0;
    for (const census::Sought& one : census::sought) {
        most += one.most;
    }
    CHECK(most <= 8192 && census::sought.size() <= 32);  // the plugin's limits

    wire::Writer answer;
    answer.u8(1);
    for (std::size_t i = 0; i < census::sought.size(); ++i) {
        answer.u32(i == 0 ? 70000 : 0);
        answer.u16(i == 0 ? 1 : 0);
        if (i == 0) {
            answer.u8(3 + 5 * 16);
            answer.u16(static_cast<std::uint16_t>(-20));
        }
    }
    const sense::Found found = senses_wire::read_found(copy(answer), {-1, 2});
    CHECK(found.loaded && found.kinds.size() == census::sought.size());
    CHECK(found.kinds[0].total == 70000 && found.kinds[0].cells == (std::vector<sense::Cell>{{-13, -20, 37}}));
    CHECK(!senses_wire::read_found({0}, {0, 0}).loaded);
    CHECK(throws<wire::FormatError>([] { senses_wire::read_found({1, 0, 0}, {0, 0}); }));
}

}  // namespace

int main() {
    sounds_and_particles();
    sky_and_light();
    searches();
}
