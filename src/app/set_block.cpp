// Places one block: set_block X Y Z BLOCK
#include <array>
#include <charconv>
#include <exception>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>

#include "net/bridge.hpp"

namespace {

int parse_coordinate(std::string_view text) {
    int value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        throw std::invalid_argument("not a whole number: " + std::string(text));
    }
    return value;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 5) {
        std::println(stderr, "usage: set_block X Y Z BLOCK\nexample: set_block 0 70 0 minecraft:gold_block");
        return 2;
    }
    try {
        const Vec3 where{parse_coordinate(argv[1]), parse_coordinate(argv[2]), parse_coordinate(argv[3])};
        const std::array<std::string, 1> palette{argv[4]};
        Bridge bridge;
        bridge.define_palette(palette);
        bridge.fill(where, where, 0);
        bridge.finish();
        std::println("placed {} at {} {} {}", palette[0], where.x, where.y, where.z);
        return 0;
    } catch (const RequestError& error) {
        std::println(stderr, "refused (error {}): {}", error.code, error.what());
    } catch (const std::exception& error) {
        std::println(stderr, "failed: {}", error.what());
    }
    return 1;
}
