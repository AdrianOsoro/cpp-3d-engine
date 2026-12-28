// Builds one tower or house on bare ground and looks inside it, without generating a whole region:
// look_at_rooms FOLDER WIDTH DEPTH FLOORS OUTLINE INSIDE CHARACTER SEED FLOOR... ; INSIDE is 0 offices, 1 flats
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <print>
#include <vector>

#include "core/connect.hpp"
#include "core/settle.hpp"
#include "interior/blocks.hpp"
#include "metro/looks.hpp"
#include "metro/tower.hpp"
#include "render/render.hpp"
#include "validate/lamp_light.hpp"
#include "validate/validate.hpp"

int main(int argc, char** argv) {
    if (argc < 10) {
        std::println(stderr, "usage: look_at_rooms FOLDER WIDTH DEPTH FLOORS OUTLINE INSIDE CHARACTER SEED FLOOR...");
        return 2;
    }
    const std::filesystem::path folder(argv[1]);
    std::filesystem::create_directories(folder);
    const auto number = [&](int n) { return std::atoi(argv[n]); };
    constexpr int kGround = 80, kCorner = 100;
    const int width = number(2), depth = number(3), floors = number(4);
    World world;
    world.box(60, kGround, 60, 200, kGround, 200, world.id("grass_block[snowy=false]"));
    const metro::CityLooks looks = metro::looks_of(world, static_cast<Character>(number(7)), Climate::mild);
    std::vector<metro::Spot> spots;
    const metro::Kit kit(world, {kCorner, kCorner, kCorner + width - 1, kCorner + depth - 1, Dir::south}, kGround, &spots);
    const auto inside = static_cast<metro::Inside>(number(6));
    const auto seed = static_cast<std::uint64_t>(number(8));
    const auto& all = inside == metro::Inside::offices ? looks.towers : looks.flats;
    const auto begin = std::chrono::steady_clock::now();
    metro::build_tower(kit, {floors, static_cast<metro::Outline>(number(5)), inside, inside == metro::Inside::flats, inside == metro::Inside::flats, metro::Crown::parapet}, all[seed % all.size()], Rng(seed));
    std::println("built in {:.1f} ms", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count());
    settle_plants(world);
    connect_blocks(world);
    const Renderer renderer(world, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    const LampLight light(world, {kCorner - 2, kGround, kCorner - 2}, {kCorner + width + 1, kGround + 6 + floors * 4, kCorner + depth + 1});
    Walker walker(world);
    walker.explore_from(kCorner + width / 2, kGround + 1, kCorner + depth + 8);
    const double mid_x = kCorner + width / 2.0, mid_z = kCorner + depth / 2.0;
    for (int n = 9; n < argc; ++n) {
        const int floor = number(n), y = kGround + (floor == 0 ? 0 : 6 + 4 * (floor - 1));
        View plan;
        plan.width = 1400;
        plan.height = std::min(1400, 1400 * (depth + 4) / (width + 4));
        plan.from = {mid_x, 280, mid_z};
        plan.to = {mid_x, 0, mid_z};
        plan.flat_width = width + 4;
        plan.cut_above = y + 3;
        renderer.draw(plan, folder / std::format("plan-{}.png", floor));
        View slant = corner_view(1, {mid_x, y + 1.0, mid_z}, width * 1.35);
        slant.cut_above = y + 3;
        renderer.draw(slant, folder / std::format("cut-{}.png", floor));
        int seen = 0, dark = 0, lost = 0, darkest = 15, views = 0;
        for (int z = kCorner; z < kCorner + depth; ++z) {
            for (int x = kCorner; x < kCorner + width; ++x) {
                if (walker.reached(x, y + 1, z)) {
                    ++seen;
                    darkest = std::min(darkest, light.at(x, y + 1, z));
                    dark += light.at(x, y + 1, z) < 7 ? 1 : 0;
                }
            }
        }
        for (const metro::Spot& spot : spots) {
            if (spot.y != y + 1 || !spot.name.contains("room")) {
                continue;
            }
            lost += walker.reached(spot.x, spot.y, spot.z) ? 0 : 1;
            // From the cell of the room where the most of it lies in front of the eye.
            const auto clear = [&](double px, double pz) {
                const interior::Matter m = interior::matter_of(world.state(world.get(static_cast<int>(std::floor(px)), y + 2, static_cast<int>(std::floor(pz)))));
                return m == interior::Matter::air || m == interior::Matter::passable;
            };
            double best = 0, bx = 1, bz = 0;
            int ex = spot.x, ez = spot.z;
            std::vector<std::pair<int, int>> cells{{spot.x, spot.z}};
            for (std::size_t at = 0; at < cells.size() && at < 150; ++at) {
                const auto [cx, cz] = cells[at];
                for (const Dir d : all_dirs) {
                    const std::pair next{cx + dx(d), cz + dz(d)};
                    if (clear(next.first, next.second) && walker.reached(next.first, y + 1, next.second) && !std::ranges::contains(cells, next)) {
                        cells.push_back(next);
                    }
                }
                std::array<double, 32> far{};
                for (std::size_t angle = 0; angle < far.size(); ++angle) {
                    const double ax = std::cos(static_cast<double>(angle) * 0.19635), az = std::sin(static_cast<double>(angle) * 0.19635);
                    while (far[angle] < 9 && clear(cx + 0.5 + ax * far[angle], cz + 0.5 + az * far[angle])) {
                        far[angle] += 0.25;
                    }
                }
                for (std::size_t angle = 0; angle < far.size(); ++angle) {
                    double sum = 0;
                    for (std::size_t k = 0; k < 7; ++k) {
                        sum += far[(angle + 29 + k) % far.size()];
                    }
                    if (sum > best) {
                        best = sum, ex = cx, ez = cz;
                        bx = std::cos(static_cast<double>(angle) * 0.19635), bz = std::sin(static_cast<double>(angle) * 0.19635);
                    }
                }
            }
            View eye;
            eye.width = 960;
            eye.height = 640;
            eye.field_of_view = 88;
            eye.from = {ex + 0.5 - bx * 0.3, y + 2.62, ez + 0.5 - bz * 0.3};
            eye.to = {eye.from[0] + bx * 8, y + 1.6, eye.from[2] + bz * 8};
            if (std::getenv("EYES") != nullptr) {
                renderer.draw(eye, folder / std::format("eye-{}-{}.png", floor, views++));
            }
            std::println("  {} at {} {} {}{}", spot.name, spot.x, spot.y, spot.z, walker.reached(spot.x, spot.y, spot.z) ? "" : "  OUT OF REACH");
        }
        std::println("floor {}: {} cells to stand on, darkest {}, {} below 7, {} rooms out of reach", floor, seen, darkest, dark, lost);
    }
    return 0;
}
