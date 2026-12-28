#include "net/wire.hpp"

#include <cstdlib>
#include <iostream>

#define CHECK(condition)                                                      \
    do {                                                                      \
        if (!(condition)) {                                                   \
            std::cerr << __FILE__ << ':' << __LINE__ << ": " #condition "\n"; \
            std::exit(1);                                                     \
        }                                                                     \
    } while (false)

namespace {

template <typename Action>
bool throws_format_error(Action action) {
    try {
        action();
    } catch (const wire::FormatError&) {
        return true;
    }
    return false;
}

void set_block_has_the_documented_bytes() {
    wire::Writer payload;
    payload.i32(1);
    payload.i32(-2);
    payload.i32(256);
    payload.string("ab");
    const std::vector<std::uint8_t> expected{
        0, 0, 0, 21, 0x02, 0, 0, 0, 7,                      // length, type, request id
        0, 0, 0, 1,  0xff, 0xff, 0xff, 0xfe, 0, 0, 1, 0,    // x, y, z
        0, 2, 'a', 'b'};
    CHECK(wire::encode({wire::Type::set_block, 7, payload.bytes()}) == expected);
}

void frames_are_found_only_when_complete() {
    const auto first = wire::encode({wire::Type::ok, 1, {9}});
    const auto second = wire::encode({wire::Type::error, 2, {}});
    std::vector<std::uint8_t> stream = first;
    stream.insert(stream.end(), second.begin(), second.end());

    std::vector<std::uint8_t> buffer;
    std::vector<wire::Frame> found;
    for (std::size_t i = 0; i < stream.size(); ++i) {
        buffer.push_back(stream[i]);
        while (auto frame = wire::take_frame(buffer)) {
            found.push_back(*frame);
        }
        CHECK(found.size() == (i + 1 >= stream.size() ? 2u : i + 1 >= first.size() ? 1u : 0u));
    }
    CHECK(found[0].type == wire::Type::ok && found[0].request_id == 1);
    CHECK(found[0].payload == std::vector<std::uint8_t>{9});
    CHECK(found[1].type == wire::Type::error && found[1].payload.empty());
    CHECK(buffer.empty());
}

void bad_input_is_rejected() {
    std::vector<std::uint8_t> too_short{0, 0, 0, 4};
    std::vector<std::uint8_t> too_long{0, 1, 0, 1};
    CHECK(throws_format_error([&] { wire::take_frame(too_short); }));
    CHECK(throws_format_error([&] { wire::take_frame(too_long); }));

    const std::vector<std::uint8_t> cut_string{0, 5, 'a'};
    CHECK(throws_format_error([&] { wire::Reader(cut_string).string(); }));
    CHECK(throws_format_error([] {
        wire::encode({wire::Type::ok, 1, std::vector<std::uint8_t>(wire::max_frame_bytes)});
    }));
}

}  // namespace

int main() {
    set_block_has_the_documented_bytes();
    frames_are_found_only_when_complete();
    bad_input_is_rejected();
    std::cout << "wire tests passed\n";
}
