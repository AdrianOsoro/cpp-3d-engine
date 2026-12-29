// Draws a place of the real map with everything on it, also where regions meet: look_at_place TILES X Z FOLDER VIEW...
// X, Z is the middle, in blocks of the world; all views count from there, and heights from the ground.
//   map:WIDTH   near:CORNER,X,Z,WIDTH   eye:X,H,Z,TOX,TOH,TOZ
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <memory>
#include <print>
#include <string>
#include <thread>
#include <vector>

#include "real/region.hpp"
#include "real/span.hpp"
#include "real/whole_tile.hpp"
#include "render/render.hpp"

#if __has_include("real/buildings.hpp")
#include "real/buildings.hpp"
#else
namespace real {
// Without buildings nobody else needs to know where the ground is.
inline int ground_y(const Tile& tile, int x, int z) { return kSea + static_cast<int>(std::lround(tile.height(x, z))); }
}  // namespace real
#endif

namespace {

std::vector<double> numbers(std::string_view text) {
    std::vector<double> out;
    while (!text.empty()) {
        const auto comma = text.find(',');
        const std::string_view part = text.substr(0, comma);
        double value = 0;
        std::from_chars(part.data(), part.data() + part.size(), value);
        out.push_back(value);
        text.remove_prefix(comma == text.npos ? text.size() : comma + 1);
    }
    return out;
}

int region_of(int block) { return static_cast<int>(std::floor(block / static_cast<double>(region_size))); }

}  // namespace

int main(int argc, char** argv) {
    if (argc < 6) {
        std::println(stderr, "look_at_place TILES X Z FOLDER VIEW...");
        return 2;
    }
    constexpr int kHalf = region_size / 2;
    const int middle_x = static_cast<int>(numbers(argv[2]).at(0)), middle_z = static_cast<int>(numbers(argv[3]).at(0));
    const int x0 = middle_x - kHalf, z0 = middle_z - kHalf;
    struct Piece {
        real::Tile tile;
        std::unique_ptr<World> world;
        double seconds = 0;
    };
    std::vector<Piece> pieces;
    int bottom = real::kWorldTop, top = real::kWorldBottom;
    for (int rz = region_of(z0); rz <= region_of(z0 + region_size - 1); ++rz) {
        for (int rx = region_of(x0); rx <= region_of(x0 + region_size - 1); ++rx) {
            Piece& piece = pieces.emplace_back(real::load_whole_tile(argv[1], rx, rz));
            const real::Span span = real::span_of(piece.tile);
            piece.world = std::make_unique<World>(rx, rz, span.bottom, span.top);
            bottom = std::min(bottom, span.bottom);
            top = std::max(top, span.top);
        }
    }
    {
        std::vector<std::jthread> threads;
        for (Piece& piece : pieces) {
            threads.emplace_back([&piece, tiles = argv[1]] {
                const auto start = std::chrono::steady_clock::now();
                real::build_real_region(*piece.world, piece.tile, real::load_lines(tiles, piece.tile.region_x, piece.tile.region_z));
                piece.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            });
        }
    }
    // The renderer draws one World, so copy the part of each region that shows into one.
    World shown(0, 0, bottom, top);
    for (const Piece& piece : pieces) {
        const World& from = *piece.world;
        std::println("region {},{}: {:.1f} s, y {} to {}", piece.tile.region_x, piece.tile.region_z, piece.seconds, from.bottom(), from.top());
        std::vector<BlockId> ids;
        for (const std::string& state : from.palette().states()) {
            constexpr std::string_view kSpace = "minecraft:";
            ids.push_back(shown.id(std::string_view(state).substr(state.starts_with(kSpace) ? kSpace.size() : 0)));
        }
        for (int z = std::max(z0, from.z0()); z < std::min(z0, from.z0()) + region_size; ++z) {
            for (int x = std::max(x0, from.x0()); x < std::min(x0, from.x0()) + region_size; ++x) {
                for (int y = from.bottom(); y < from.top(); ++y) {
                    if (const BlockId id = from.get(x, y, z); id != air) {
                        shown.set(x - x0, y, z - z0, ids[id]);
                    }
                }
            }
        }
    }
    const auto ground = [&](double x, double z) {
        const int wx = middle_x + static_cast<int>(x), wz = middle_z + static_cast<int>(z);
        for (const Piece& piece : pieces) {
            if (piece.tile.region_x == region_of(wx) && piece.tile.region_z == region_of(wz)) {
                return real::ground_y(piece.tile, wx, wz) + 1.0;
            }
        }
        return real::kSea + 1.0;
    };
    const Renderer renderer(shown, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    std::filesystem::create_directories(argv[4]);
    for (int i = 5; i < argc; ++i) {
        const std::string_view text = argv[i], kind = text.substr(0, text.find(':'));
        const std::vector<double> n = numbers(text.substr(std::min(text.size(), kind.size() + 1)));
        View view = map_view(top);
        if (kind == "map" && n.size() == 1) {
            view.flat_width = n[0];
        } else if (kind == "near" && n.size() == 4) {
            view = corner_view(static_cast<int>(n[0]) & 3, {kHalf + n[1], ground(n[1], n[2]) + n[3] * 0.12, kHalf + n[2]}, n[3]);
        } else if (kind == "eye" && n.size() == 6) {
            view = {};
            view.from = {kHalf + n[0], ground(n[0], n[2]) + n[1], kHalf + n[2]};
            view.to = {kHalf + n[3], ground(n[3], n[5]) + n[4], kHalf + n[5]};
            view.field_of_view = 75;
        } else {
            std::println(stderr, "what view is {}?", text);
            return 2;
        }
        view.cut_above = top;
        view.width = 1400;
        view.height = kind == "map" ? 1400 : 880;
        renderer.draw(view, std::filesystem::path(argv[4]) / std::format("{}.png", i - 5));
    }
}
