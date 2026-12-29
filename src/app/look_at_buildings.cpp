// Draws the real buildings of one tile on bare ground, without land and streets: look_at_buildings TILES X Z FOLDER VIEW...
// Views count from the region's corner; heights count from the ground there.
//   map   near:CORNER,X,Z,WIDTH   eye:X,H,Z,TOX,TOH,TOZ   cut:X,H,Z,WIDTH (from above, cut off H over the ground)
// "names" instead of a view lists the buildings that have a name.
#include <charconv>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <print>
#include <string>
#include <vector>

#include "core/connect.hpp"
#include "core/settle.hpp"
#include "real/buildings.hpp"
#include "real/span.hpp"
#include "real/whole_tile.hpp"
#include "render/render.hpp"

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

void lay_ground(World& world, const real::Tile& tile) {
    const BlockId grass = world.id("green_terracotta"), dirt = world.id("dirt"), road = world.id("gray_concrete"), path = world.id("smooth_stone");
    std::vector<BlockId> top(static_cast<std::size_t>(region_size) * region_size, grass);
    constexpr double kStep = 0.7, kFootpath = 3.5;
    for (const real::Way& way : tile.ways) {
        if (way.kind > real::WayKind::pedestrian || way.tunnel) {
            continue;
        }
        for (std::size_t i = 0; i + 1 < way.points.size(); ++i) {
            const real::Metres a = way.points[i], b = way.points[i + 1];
            const double length = std::max(0.01, std::hypot(b.x - a.x, b.z - a.z)), r = way.width / 2;
            for (double t = 0; t <= length; t += kStep) {
                const double cx = a.x + (b.x - a.x) * t / length - world.x0(), cz = a.z + (b.z - a.z) * t / length - world.z0();
                for (int z = static_cast<int>(cz - r - 4); z <= static_cast<int>(cz + r + 4); ++z) {
                    for (int x = static_cast<int>(cx - r - 4); x <= static_cast<int>(cx + r + 4); ++x) {
                        if (x >= 0 && z >= 0 && x < region_size && z < region_size) {
                            const double off = std::hypot(x + 0.5 - cx, z + 0.5 - cz);
                            BlockId& here = top[static_cast<std::size_t>(z) * region_size + static_cast<std::size_t>(x)];
                            here = off <= r ? road : off <= r + kFootpath && here == grass ? path : here;
                        }
                    }
                }
            }
        }
    }
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            const int y = real::ground_y(tile, world.x0() + x, world.z0() + z);
            for (int h = world.bottom(); h < y; ++h) {
                world.set(world.x0() + x, h, world.z0() + z, dirt);
            }
            world.set(world.x0() + x, y, world.z0() + z, top[static_cast<std::size_t>(z) * region_size + static_cast<std::size_t>(x)]);
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 6) {
        std::println(stderr, "look_at_buildings TILES X Z FOLDER VIEW...");
        return 2;
    }
    const auto whole = [](const char* text) { return static_cast<int>(numbers(text).at(0)); };
    const real::Tile tile = real::load_whole_tile(argv[1], whole(argv[2]), whole(argv[3]));
    const real::Span span = real::span_of(tile);
    World world(tile.region_x, tile.region_z, span.bottom, span.top);
    if (std::string_view(argv[5]) == "names") {
        for (const real::Building& b : tile.buildings) {
            if (!b.name.empty() || b.sort == "train_station" || b.height > 60) {
                const real::Metres p = b.outline.outer.front();
                std::println("{} | {} | {} | {:.0f}..{:.0f} m{} | at {:.0f},{:.0f}", b.id, b.name, b.sort, b.from, b.height, b.part ? " part" : "", p.x - world.x0(), p.z - world.z0());
            }
        }
        return 0;
    }
    lay_ground(world, tile);
    const auto start = std::chrono::steady_clock::now();
    std::vector<real::SignText> signs;
    real::build_buildings(world, tile, &signs);
    std::println("{} buildings, {} signs, {:.2f} s", tile.buildings.size(), signs.size(), std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    settle_plants(world);
    connect_blocks(world);
    const Renderer renderer(world, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    std::filesystem::create_directories(argv[4]);
    const auto ground = [&](double x, double z) { return real::ground_y(tile, world.x0() + static_cast<int>(x), world.z0() + static_cast<int>(z)) + 1.0; };
    for (int i = 5; i < argc; ++i) {
        const std::string_view text = argv[i], kind = text.substr(0, text.find(':'));
        const std::vector<double> n = numbers(text.substr(std::min(text.size(), kind.size() + 1)));
        View view = map_view(world.top());
        if (kind == "near" && n.size() == 4) {
            view = corner_view(static_cast<int>(n[0]) & 3, {n[1], ground(n[1], n[2]) + n[3] * 0.12, n[2]}, n[3]);
            view.cut_above = world.top();
        } else if (kind == "eye" && n.size() == 6) {
            view = {};
            view.cut_above = world.top();
            view.from = {n[0], ground(n[0], n[2]) + n[1], n[2]};
            view.to = {n[3], ground(n[3], n[5]) + n[4], n[5]};
            view.field_of_view = 80;
        } else if (kind == "cut" && n.size() == 4) {
            view.cut_above = static_cast<int>(ground(n[0], n[2]) + n[1]);
            view.from = {n[0], view.cut_above + 60.0, n[2] + 0.1};
            view.to = {n[0], view.cut_above + 0.0, n[2]};
            view.flat_width = n[3];
        }
        view.width = 1000;
        view.height = 640;
        renderer.draw(view, std::filesystem::path(argv[4]) / std::format("{}.png", i - 5));
    }
}
