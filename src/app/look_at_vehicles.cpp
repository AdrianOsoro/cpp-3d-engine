// Draws the vehicles much enlarged, to check their shapes without the game: look_at_vehicles FOLDER
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <print>

#include "core/world.hpp"
#include "life/vehicles.hpp"
#include "render/render.hpp"

namespace {

constexpr double kScale = 10;  // cells for each block

void stamp(World& world, const Model& model, double seat_y, double seat_z, double x0, double y0, double z0) {
    for (const ModelPart& p : model.parts) {
        const BlockId block = world.id(p.block);
        const double reach = std::hypot(p.width, p.height, p.length);
        const auto low = [&](double from, double origin) { return static_cast<int>(std::floor((from - reach) * kScale + origin)); };
        const auto high = [&](double from, double origin) { return static_cast<int>(std::ceil((from + reach) * kScale + origin)); };
        const double ox = p.x, oy = p.y + seat_y, oz = p.z + seat_z;
        for (int y = low(oy, y0); y <= high(oy, y0); ++y) {
            for (int z = low(oz, z0); z <= high(oz, z0); ++z) {
                for (int x = low(ox, x0); x <= high(ox, x0); ++x) {
                    // Back into the part's own frame: turn by the opposite rotation.
                    const double vx = (x + 0.5 - x0) / kScale - ox, vy = (y + 0.5 - y0) / kScale - oy, vz = (z + 0.5 - z0) / kScale - oz;
                    const double qx = -p.qx, qy = -p.qy, qz = -p.qz, qw = p.qw;
                    const double tx = 2 * (qy * vz - qz * vy), ty = 2 * (qz * vx - qx * vz), tz = 2 * (qx * vy - qy * vx);
                    const double lx = vx + qw * tx + qy * tz - qz * ty, ly = vy + qw * ty + qz * tx - qx * tz, lz = vz + qw * tz + qx * ty - qy * tx;
                    // Thin parts still fill a cell.
                    const auto within = [](double v, double size) { const double slack = std::max(0.0, 0.5 / kScale - size / 2); return v >= -slack && v <= size + slack; };
                    if (within(lx, p.width) && within(ly, p.height) && within(lz, p.length)) {
                        world.set(x, y, z, block);
                    }
                }
            }
        }
    }
}

// Draws single models by name, side by side: look_at_vehicles FOLDER NAME...
void draw_models(const std::filesystem::path& folder, const Fleet& fleet, int count, char** names) {
    World world;
    const BlockId floor = world.id("stone");
    for (int z = 0; z < region_size; ++z) {
        for (int x = 0; x < region_size; ++x) {
            world.set(x, 60, z, floor);
        }
    }
    double x = 60;
    for (int i = 0; i < count; ++i) {
        const auto model = std::ranges::find(fleet.models, names[i], &Model::name);
        if (model == fleet.models.end()) {
            std::println(stderr, "no model {}", names[i]);
            continue;
        }
        double width = 0, low = 0;
        for (const ModelPart& p : model->parts) {
            width = std::max({width, std::fabs(double{p.x}), std::fabs(double{p.x} + p.width)});
            low = std::min<double>(low, p.y);
        }
        x += width * kScale;
        stamp(world, *model, 0, 0, x, 61 - low * kScale, 256);
        x += width * kScale + 20;
    }
    const Renderer renderer(world, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    renderer.draw(corner_view(1, {256, 90, 256}, 520), folder / "models.png");
    renderer.draw(corner_view(3, {256, 90, 256}, 520), folder / "models-behind.png");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::println(stderr, "usage: look_at_vehicles FOLDER");
        return 2;
    }
    const std::filesystem::path folder(argv[1]);
    std::filesystem::create_directories(folder);
    const Fleet fleet = make_fleet();
    if (argc > 2) {
        draw_models(folder, fleet, argc - 2, argv + 2);
        return 0;
    }
    std::size_t next = 0;
    for (int page = 0; next < fleet.kinds.size(); ++page) {
        World world;
        const BlockId floor = world.id("stone"), line = world.id("white_concrete");
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                world.set(x, 60, z, x % 30 == 0 ? line : floor);  // a lane between two lines
            }
        }
        double x = 20;
        for (; next < fleet.kinds.size(); ++next) {
            const VehicleKind& kind = fleet.kinds[next];
            const double width = kind.width * kScale;
            if (x + width > 500) {
                break;
            }
            double z = 40;
            for (const std::uint16_t look : kind.looks) {
                if (z + kind.length * kScale > 500) {
                    break;
                }
                stamp(world, fleet.models[look], kind.seat_y, kind.seat_z, x + width / 2, 61, z + kind.length * kScale / 2);
                z += (kind.length + 1.5) * kScale;
            }
            for (const std::uint16_t look : kind.trailer_looks) {
                if (z + kind.trailer_length * kScale < 500) {
                    stamp(world, fleet.models[look], 0, 0, x + width / 2, 61, z + kind.trailer_length * kScale / 2);
                    z += (kind.trailer_length + 1.5) * kScale;
                }
            }
            std::println("page {}: {} at {:.0f}", page, kind.name, x);
            x += width + 14;
        }
        const Renderer renderer(world, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
        renderer.draw(corner_view(1, {256, 70, 200}, 560), folder / std::format("vehicles-{}.png", page));
        renderer.draw(corner_view(3, {256, 70, 200}, 560), folder / std::format("vehicles-{}-behind.png", page));
    }
    return 0;
}
