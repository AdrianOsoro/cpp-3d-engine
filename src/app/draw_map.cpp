// Draws tiles as a plain map: draw_map TILES OUT.png x0 z0 x1 z1 [blocks per pixel]; the first and last region.
// Houses from aerial pictures are orange; HOUSES names their folder if it is not TILES.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iterator>
#include <print>
#include <string>
#include <thread>
#include <vector>

#include "real/houses.hpp"
#include "real/shapes.hpp"
#include "render/png.hpp"

namespace {

using namespace real;
using Ink = std::array<double, 3>;

struct Sheet {
    int region_x = 0, region_z = 0;
    std::vector<Ink> ink = std::vector<Ink>(static_cast<std::size_t>(region_size) * region_size);

    void paint(int x, int z, Ink colour, double strength = 1) {  // world coordinates
        x -= region_x * region_size, z -= region_z * region_size;
        if (x >= 0 && z >= 0 && x < region_size && z < region_size) {
            Ink& at = ink[static_cast<std::size_t>(z) * region_size + static_cast<std::size_t>(x)];
            for (std::size_t c = 0; c < 3; ++c) {
                at[c] = std::lerp(at[c], colour[c], strength);
            }
        }
    }
    // Every block of the region within the box for which the test holds.
    template <typename Test>
    void paint_where(const Box& box, Ink colour, double strength, Test&& test) {
        const int x0 = std::max(region_x * region_size, static_cast<int>(std::floor(box.x0))), x1 = std::min((region_x + 1) * region_size - 1, static_cast<int>(box.x1) + 1);
        const int z0 = std::max(region_z * region_size, static_cast<int>(std::floor(box.z0))), z1 = std::min((region_z + 1) * region_size - 1, static_cast<int>(box.z1) + 1);
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                if (test(Metres{x + 0.5, z + 0.5})) {
                    paint(x, z, colour, strength);
                }
            }
        }
    }
};

Ink area_ink(AreaKind kind) {
    switch (kind) {
        case AreaKind::sea: case AreaKind::lake: case AreaKind::river: case AreaKind::swimming_pool: case AreaKind::wetland: return {130, 175, 215};
        case AreaKind::beach: case AreaKind::sand: return {240, 225, 170};
        case AreaKind::park: case AreaKind::garden: case AreaKind::golf: return {185, 220, 165};
        case AreaKind::grass: case AreaKind::farmland: return {205, 228, 180};
        case AreaKind::forest: case AreaKind::scrub: case AreaKind::heath: case AreaKind::orchard: case AreaKind::vineyard: return {150, 195, 140};
        case AreaKind::pitch: case AreaKind::playground: return {160, 215, 170};
        case AreaKind::cemetery: return {175, 200, 170};
        case AreaKind::parking: return {225, 225, 215};
        case AreaKind::railway_land: case AreaKind::industrial: return {222, 214, 226};
        case AreaKind::commercial: return {240, 220, 215};
        case AreaKind::school: case AreaKind::hospital: return {245, 235, 205};
        case AreaKind::plaza: return {225, 215, 220};
        default: return {228, 226, 222};
    }
}

Ink way_ink(const Way& way) {
    switch (way.kind) {
        case WayKind::motorway: return {225, 120, 130};
        case WayKind::trunk: case WayKind::primary: return {245, 175, 120};
        case WayKind::secondary: return {245, 215, 130};
        case WayKind::footway: case WayKind::steps: case WayKind::pedestrian: case WayKind::pier: return {235, 180, 170};
        case WayKind::cycleway: return {130, 150, 220};
        case WayKind::tram: return {200, 40, 40};
        case WayKind::train: case WayKind::disused_rail: return {70, 70, 70};
        case WayKind::track: return {190, 150, 100};
        default: return {255, 255, 255};
    }
}

void draw(Sheet& sheet, const Tile& tile) {
    for (int z = tile.region_z * region_size; z < (tile.region_z + 1) * region_size; ++z) {
        for (int x = tile.region_x * region_size; x < (tile.region_x + 1) * region_size; ++x) {
            sheet.paint(x, z, {240, 238, 233});
        }
    }
    for (const Area& area : tile.areas) {
        // Only the piece within the region: a suburb's edge has thousands of points far away.
        const Box region = tile_box(tile.region_x, tile.region_z);
        Outline here{clip(area.outline.outer, region), {}};
        if (here.outer.empty()) {
            continue;
        }
        for (const Line& hole : area.outline.holes) {
            if (Line piece = clip(hole, region); !piece.empty()) {
                here.holes.push_back(std::move(piece));
            }
        }
        sheet.paint_where(box_of(here.outer), area_ink(area.kind), 1, [&](Metres p) { return inside(here, p); });
    }
    // Light from the north-west on the land, and a line at every tenth metre.
    for (int z = tile.region_z * region_size; z < (tile.region_z + 1) * region_size; ++z) {
        for (int x = tile.region_x * region_size; x < (tile.region_x + 1) * region_size; ++x) {
            const float h = tile.height(x, z), slope = h - tile.height(x - 4, z - 4);
            sheet.paint(x, z, slope > 0 ? Ink{255, 255, 255} : Ink{60, 60, 60}, std::min(0.4, std::abs(slope) * 0.12));
            if (std::floor(h / 10) != std::floor(tile.height(x + 1, z) / 10) || std::floor(h / 10) != std::floor(tile.height(x, z + 1) / 10)) {
                sheet.paint(x, z, {150, 110, 60}, 0.5);
            }
        }
    }
    for (int above = 0; above < 2; ++above) {  // rails over roads
        for (const Way& way : tile.ways) {
            const bool rail = way.kind == WayKind::tram || way.kind == WayKind::train;
            if (rail != (above == 1)) {
                continue;
            }
            const double half = rail ? 0.8 : way.width / 2.0;
            for (std::size_t i = 1; i < way.points.size(); ++i) {
                sheet.paint_where(box_of({way.points[i - 1], way.points[i]}).wider(half), way_ink(way), way.tunnel ? 0.3 : 1, [&](Metres p) { return distance_to_segment(p, way.points[i - 1], way.points[i]) <= half; });
            }
        }
    }
    for (const Building& b : tile.buildings) {  // the higher, the darker
        const double dark = std::min(1.0, std::sqrt(b.height / 250.0));
        const Ink ink = b.id >= kFromPicture ? Ink{225, 120, 70} : Ink{205 - 130 * dark, 190 - 140 * dark, 175 - 80 * dark};
        sheet.paint_where(box_of(b.outline.outer), ink, 1, [&](Metres p) { return inside(b.outline, p); });
    }
    for (const Spot& spot : tile.spots) {
        const int x = static_cast<int>(std::floor(spot.at.x)), z = static_cast<int>(std::floor(spot.at.z));
        const bool art = spot.kind == SpotKind::statue || spot.kind == SpotKind::memorial || spot.kind == SpotKind::fountain || spot.kind == SpotKind::artwork;
        if (spot.kind == SpotKind::tree || art) {
            for (int dz = -2; dz <= 2; ++dz) {
                for (int dx = -2; dx <= 2; ++dx) {
                    if (dx * dx + dz * dz < 6) {
                        sheet.paint(x + dx, z + dz, art ? Ink{200, 0, 200} : Ink{70, 140, 60}, art ? 1 : 0.6);
                    }
                }
            }
        }
    }
}

}  // namespace

int main(int argc, char** argv) try {
    if (argc < 7) {
        std::println(stderr, "usage: draw_map TILES OUT.png x0 z0 x1 z1 [blocks per pixel]");
        return 2;
    }
    const int x0 = std::stoi(argv[3]), z0 = std::stoi(argv[4]), x1 = std::stoi(argv[5]), z1 = std::stoi(argv[6]);
    const int step = argc > 7 ? std::clamp(std::stoi(argv[7]), 1, region_size) : 1;
    const int side = region_size / step, width = (x1 - x0 + 1) * side, height = (z1 - z0 + 1) * side;
    if (width <= 0 || height <= 0 || width > 12000 || height > 12000) {
        throw std::runtime_error("no picture of that size");
    }
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3, 90);
    const int across = x1 - x0 + 1;
    std::atomic<int> next = 0;
    const auto work = [&] {  // each tile fills its own square of the picture
        for (int i = next++; i < across * (z1 - z0 + 1); i = next++) {
            const int x = x0 + i % across, z = z0 + i / across;
            if (!has_tile(argv[1], x, z)) {
                continue;
            }
            Sheet sheet{x, z};
            Tile tile = load_tile(argv[1], x, z);
            const char* houses = std::getenv("HOUSES");
            std::ranges::move(load_houses(houses ? houses : argv[1], x, z).houses, std::back_inserter(tile.buildings));
            draw(sheet, tile);
            for (int row = 0; row < side; ++row) {
                for (int column = 0; column < side; ++column) {
                    Ink sum{};
                    for (int k = 0; k < step * step; ++k) {
                        const Ink& ink = sheet.ink[static_cast<std::size_t>(row * step + k / step) * region_size + static_cast<std::size_t>(column * step + k % step)];
                        for (std::size_t c = 0; c < 3; ++c) {
                            sum[c] += ink[c];
                        }
                    }
                    const std::size_t to = (static_cast<std::size_t>((z - z0) * side + row) * static_cast<std::size_t>(width) + static_cast<std::size_t>((x - x0) * side + column)) * 3;
                    for (std::size_t c = 0; c < 3; ++c) {
                        pixels[to + c] = static_cast<std::uint8_t>(std::clamp(sum[c] / (step * step), 0.0, 255.0));
                    }
                }
            }
        }
    };
    {
        std::vector<std::jthread> crew;
        for (int t = 0; t < 6; ++t) {
            crew.emplace_back(work);
        }
    }
    write_png(argv[2], width, height, pixels);
} catch (const std::exception& problem) {
    std::println(stderr, "{}", problem.what());
    return 1;
}
