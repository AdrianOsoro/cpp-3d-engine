// Gives one chunk a biome, by name; for trying things out: set_biome CHUNK_X CHUNK_Z BIOME
#include <cstdint>
#include <exception>
#include <print>
#include <string>

#include "net/bridge.hpp"

int main(int argc, char** argv) {
    if (argc != 4) {
        std::println(stderr, "usage: set_biome CHUNK_X CHUNK_Z BIOME\nexample: set_biome 0 0 mc_world:bush");
        return 2;
    }
    try {
        wire::Writer payload;
        payload.i32(std::stoi(argv[1]));
        payload.i32(std::stoi(argv[2]));
        payload.u8(1);
        payload.string(argv[3]);
        for (int column = 0; column < 16; ++column) {
            payload.u8(0);
        }
        Bridge bridge;
        bridge.answer_to(bridge.queue(wire::Type::set_biome, payload));
        bridge.finish();
        std::println("chunk {} {} is now {}", argv[1], argv[2], argv[3]);
        return 0;
    } catch (const RequestError& error) {
        std::println(stderr, "refused (error {}): {}", error.code, error.what());
    } catch (const std::exception& error) {
        std::println(stderr, "failed: {}", error.what());
    }
    return 1;
}
