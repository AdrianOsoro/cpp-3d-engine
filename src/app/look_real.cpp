// Draws a part of the real map, 512 blocks wide, that may lie across the borders of regions. No server needed.
#include <chrono>
#include <filesystem>
#include <format>
#include <memory>
#include <print>
#include <thread>
#include <vector>

#include "app/numbers.hpp"
#include "real/region.hpp"
#include "real/span.hpp"
#include "render/render.hpp"

namespace {

constexpr std::string_view kHelp = R"(usage: look_real FOLDER X,Z VIEW...
X,Z is the north-west corner of the part to draw. Views, in blocks from that corner:
  map   near:CORNER,X,Y,Z,WIDTH   walk:X,Z,TOX,TOZ   plan:X,Z,WIDTH (straight down))";

int floor_div(int a, int b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }

View parse_view(std::string_view text, const World& world) {
    const auto colon = text.find(':');
    const std::string_view kind = text.substr(0, colon);
    const auto n = colon == text.npos ? std::vector<double>{} : read_numbers(kind, text.substr(colon + 1), 0, -100000, 100000);
    if (kind == "map") {
        View view = map_view(world.top());
        return view;
    }
    if (kind == "plan" && n.size() == 3) {
        View view = map_view(world.top());
        view.width = view.height = 1000;
        const double dx = n[0] - view.to[0], dz = n[1] - view.to[2];
        view.from[0] += dx, view.to[0] += dx, view.from[2] += dz, view.to[2] += dz;
        view.flat_width = n[2];
        return view;
    }
    if (kind == "near" && n.size() == 5) {
        View view = corner_view(static_cast<int>(n[0]) & 3, {n[1], n[2], n[3]}, n[4]);
        view.cut_above = world.top();
        return view;
    }
    if (kind == "walk" && n.size() == 4) {
        const int x = world.x0() + static_cast<int>(n[0]), z = world.z0() + static_cast<int>(n[1]);
        int y = world.top() - 1;
        // Under trees and wires: the highest place with two free blocks above stone.
        const auto solid = [&](int h) {
            const BlockId id = world.get(x, h, z);
            const std::string& state = world.state(id);
            return id != air && !state.contains("leaves") && !state.contains("chain") && !state.contains("bars") && !state.contains("wood[");
        };
        while (y > world.bottom() && !solid(y)) {
            --y;
        }
        View view;
        view.from = {n[0], y + 2.62, n[1]};
        view.to = {n[2], y + 3.4, n[3]};
        view.field_of_view = 80;
        view.cut_above = world.top();
        return view;
    }
    throw std::invalid_argument("unknown view: " + std::string(text));
}

}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::string_view> args(argv + 1, argv + argc);
    if (args.size() < 3) {
        std::println(stderr, "{}", kHelp);
        return 2;
    }
    try {
        const auto corner = read_numbers("X,Z", args[1], 2, -10'000'000, 10'000'000);
        const int x0 = static_cast<int>(corner[0]), z0 = static_cast<int>(corner[1]);
        const std::filesystem::path folder(args[0]), tiles = std::filesystem::path(PROJECT_DIR) / "data/tiles";
        std::filesystem::create_directories(folder);
        int bottom = 1'000'000, top = -1'000'000;
        std::vector<std::unique_ptr<World>> parts;
        for (int rz = floor_div(z0, region_size); rz <= floor_div(z0 + region_size - 1, region_size); ++rz) {
            for (int rx = floor_div(x0, region_size); rx <= floor_div(x0 + region_size - 1, region_size); ++rx) {
                const auto start = std::chrono::steady_clock::now();
                const real::Tile tile = real::load_tile(tiles, rx, rz);
                const auto loaded = std::chrono::steady_clock::now();
                const real::Span span = real::span_of(tile);
                parts.push_back(std::make_unique<World>(rx, rz, span.bottom, span.top));
                real::build_real_region(*parts.back(), tile);
                std::println("region {},{}: tile in {:.2f} s, built in {:.2f} s, y {} to {}", rx, rz, std::chrono::duration<double>(loaded - start).count(),
                             std::chrono::duration<double>(std::chrono::steady_clock::now() - loaded).count(), span.bottom, span.top);
                bottom = std::min(bottom, span.bottom);
                top = std::max(top, span.top);
            }
        }
        World window(0, 0, bottom, top);
        for (const auto& part : parts) {
            std::vector<BlockId> ids;
            for (const std::string& state : part->palette().states()) {
                ids.push_back(window.id(std::string_view(state).substr(state.find(':') + 1)));
            }
            for (int z = std::max(0, part->z0() - z0); z < std::min(region_size, part->z0() + region_size - z0); ++z) {
                for (int x = std::max(0, part->x0() - x0); x < std::min(region_size, part->x0() + region_size - x0); ++x) {
                    for (int y = part->bottom(); y < part->top(); ++y) {
                        if (const BlockId id = part->get(x + x0, y, z + z0); id != air) {
                            window.set(x, y, z, ids[id]);
                        }
                    }
                }
            }
        }
        parts.clear();
        const Renderer renderer(window, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
        for (std::size_t i = 2; i < args.size(); ++i) {
            const auto file = folder / std::format("{}-{}.png", i - 1, args[i].substr(0, args[i].find(':')));
            renderer.draw(parse_view(args[i], window), file);
            std::println("{}", file.string());
        }
        return 0;
    } catch (const std::exception& error) {
        std::println(stderr, "failed: {}", error.what());
        return 1;
    }
}
