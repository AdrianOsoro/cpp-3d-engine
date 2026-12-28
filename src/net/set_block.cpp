// Places one block: set_block X Y Z BLOCK
#include <charconv>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

#include "net/bridge.hpp"

namespace {

std::int32_t parse_coordinate(std::string_view text) {
    std::int32_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        throw std::invalid_argument("not a whole number: " + std::string(text));
    }
    return value;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 5) {
        std::cerr << "usage: set_block X Y Z BLOCK\nexample: set_block 0 -50 0 minecraft:gold_block\n";
        return 2;
    }
    try {
        const std::int32_t x = parse_coordinate(argv[1]);
        const std::int32_t y = parse_coordinate(argv[2]);
        const std::int32_t z = parse_coordinate(argv[3]);
        Bridge bridge;
        bridge.set_block(x, y, z, argv[4]);
        std::cout << "placed " << argv[4] << " at " << x << ' ' << y << ' ' << z << '\n';
        return 0;
    } catch (const RequestError& error) {
        std::cerr << "refused (error " << error.code << "): " << error.what() << '\n';
    } catch (const std::exception& error) {
        std::cerr << "failed: " << error.what() << '\n';
    }
    return 1;
}
