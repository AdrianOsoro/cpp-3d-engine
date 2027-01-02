// Pictures from the graphics card, and how long each takes:
//   engine_card_look FOLDER WIDTH,HEIGHT,SAMPLES,VIEW EYE_X,Y,Z,TO_X,Y,Z PICTURE.png [EYE... PICTURE.png]...
// WALK=600 walks towards the second place while it measures, for so many pictures, as fast as someone runs: then shadow maps have to be
// drawn anew now and then, as in a game. PLAIN=clouds,glow,shadows,moving leaves out what it names, to see what that costs (moving: the
// shadows of people); FINE=1 draws the finer shadows. PEOPLE=300 puts so many round the eye, who walk along with it.
// SMOOTH=1 smooths edges over time, whatever SAMPLES says. NEAR=1 also draws what the picture itself knows of things near each other: soft shade
// between them, and their images in water and in smooth things.
// SUN=X,Y,Z says from where the sun shines, Y being up, and EYE=1 lets the eye get used to how bright it is there.
// MODEL=chair.shape MODEL_AT=X,Y,Z,DEGREES stands a model from a file on the ground below that place, as large as it is; several
// places follow one another.
// The same land for all of them, loaded once round each eye, so that the look of the same place can be compared from day to day.
// Nothing appears on the desktop.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <numbers>
#include <optional>
#include <print>
#include <thread>

#include "engine/adapter/replica.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/tools/arguments.hpp"
#include "engine/physics/ray.hpp"
#include "engine/view/eye.hpp"
#include "engine/view/figures.hpp"
#include "engine/view/land_light.hpp"
#include "engine/view/loaded_land.hpp"
#include "engine/view/shown_model.hpp"
#include "engine/view/world_loader.hpp"
#include "render/png.hpp"

using namespace engine;

int main(int argc, char** argv) {
    if (argc < 5 || argc % 2 == 0) {
        std::println(stderr, "engine_card_look FOLDER WIDTH,HEIGHT,SAMPLES,VIEW EYE_X,Y,Z,TO_X,Y,Z PICTURE.png ...");
        return 2;
    }
    const std::vector<double> how = tools::numbers(argv[2]);
    const int width = static_cast<int>(how.at(0)), height = static_cast<int>(how.at(1));
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, std::getenv("SDL_VULKAN_LIBRARY") != nullptr);  // see card_clock.cpp
    if (!card) {
        std::println(stderr, "{}", why);
        return 1;
    }
    CardPainter painter(*card, width, height, static_cast<int>(how.at(2)));
    const char *const plain = std::getenv("PLAIN"), *const walk = std::getenv("WALK");
    const std::string_view without = plain == nullptr ? "" : plain;
    const int walked = walk == nullptr ? 0 : static_cast<int>(tools::numbers(walk).at(0));
    const Stopwatch cloud_watch;
    painter.smooth_over_time(std::getenv("SMOOTH") != nullptr);
    painter.draw_occlusion(std::getenv("NEAR") != nullptr);
    painter.draw_mirrors(std::getenv("NEAR") != nullptr);
    if (const char* const sun = std::getenv("SUN")) {
        const std::vector<double> to = tools::numbers(sun);
        painter.use_daylight(daylight_at(unit({static_cast<float>(to.at(0)), static_cast<float>(to.at(1)), static_cast<float>(to.at(2))})));
    }
    if (std::getenv("EYE") != nullptr) {
        painter.adapt_eye(EyeRules{});
    }
    painter.draw_clouds(!without.contains("clouds"));
    painter.draw_glow(!without.contains("glow"));
    painter.draw_film(!without.contains("film"));
    painter.calm_curves(!without.contains("curves"));
    painter.soften_shadows(!without.contains("wide"));
    painter.draw_shadows(without.contains("shadows") ? ShadowQuality::off : std::getenv("FINE") != nullptr ? ShadowQuality::fine : ShadowQuality::normal);
    card->wait();
    std::println("clouds made in {:.0f} ms", cloud_watch.milliseconds());
    replica::RegionFolder world(argv[1], std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);
    LoadRules rules;
    rules.view = how.at(3);
    WorldLoader loader(world, painter, errands, rules);
    LandLight light(loader, painter, errands);
    std::vector<DrawItem> items, casters, coarser, all_items, moving;
    const char* const people = std::getenv("PEOPLE");
    const int many = people == nullptr ? 0 : static_cast<int>(tools::numbers(people).at(0));
    std::optional<Figures> figures;
    std::optional<ShownModel> model;
    std::vector<Transform> stands, wanted;
    LoadedLand land;
    std::vector<Placement> placed;
    std::vector<ShapeGroup> shapes;
    if (const char *const file = std::getenv("MODEL"), *const where = std::getenv("MODEL_AT"); file != nullptr && where != nullptr) {
        model.emplace(painter, load_shape_model(file));
        const std::vector<double> n = tools::numbers(where);
        for (std::size_t i = 0; i + 4 <= n.size(); i += 4) {
            wanted.push_back({{n[i], n[i + 1], n[i + 2]}, turn_about({0, 1, 0}, static_cast<float>(n[i + 3] / 180 * std::numbers::pi))});
        }
    }
    int drawn = 0;
    const auto draw = [&](const Camera& camera) {
        loader.casters(painter.coarse_casters_within(), casters, coarser);
        painter.throw_shadows(casters, coarser);
        all_items = items;
        moving.clear();
        if (many > 0 && !figures) {
            const CellId kind = loader.names().number(replica::creature_look());
            figures.emplace(painter, *loader.looks_of(kind), kind, standing_figure());
        }
        for (int i = 0; i < many; ++i) {  // in rows of 20, two metres apart; every second one goes the other way
            const double on = std::fmod(drawn * 0.02, 2.0) * (i % 2 == 0 ? 1 : -1);
            const int column = i % 20, row = i / 20;
            const Place at{camera.eye.x + (column - 9.5) * 2 + on, camera.eye.y - 1.7, camera.eye.z + (row - many / 40.0) * 2 + 0.7};
            figures->add({at, static_cast<float>(i), 0}, camera, 200, all_items, &moving, static_cast<std::uint64_t>(i) + 1);
        }
        if (model) {
            placed.clear();
            for (const Transform& at : stands) {
                placed.push_back(placement(at, camera.eye));
            }
            shapes.clear();
            model->show(placed, shapes);
            painter.place_shapes(shapes);
        }
        painter.throw_moving_shadows(without.contains("moving") ? std::span<const DrawItem>() : moving);
        painter.let_pass(1.0 / 60);
        painter.draw(camera, all_items);
        ++drawn;
    };
    for (int i = 3; i + 1 < argc; i += 2) {
        const std::vector<double> n = tools::numbers(argv[i]);
        const Place eye{n.at(0), n.at(1), n.at(2)};
        Camera camera = Camera::looking(eye, {n.at(3), n.at(4), n.at(5)}, 80, width, height);
        painter.forget_pictures();  // the last camera's say nothing of this one: neither how bright it is here nor where anything was
        do {
            loader.update(eye, {});
            if (!without.contains("rooms")) {
                light.update(eye);
            }
            loader.choose(camera, items);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (items.empty() || loader.state().under_way > 0 || loader.state().late > 0 || (!without.contains("rooms") && !light.settled()));
        land.update(loader);
        stands = wanted;
        for (Transform& at : stands) {
            Ground ground(land.cells(), land.solids());
            constexpr double kDown = 64;
            if (const std::optional<Seen> below = look_along(ground, at.at, {0, -1, 0}, kDown); below && below->id != kUnknown) {
                at.at.y = below->at.y;
            } else {
                std::println(stderr, "no ground below {}, {}, {}: the model hangs in the air there", at.at.x, at.at.y, at.at.z);
            }
        }
        std::vector<double> times, asking;  // the whole, and the processor's part of it
        std::size_t maps = 0;
        const engine::Vec3 ahead = unit(engine::Vec3{camera.forward.x, 0, camera.forward.z}) * (7.0F / 60);
        for (int frame = 0; frame < std::max(220, walked); ++frame) {
            if (walked > 0) {
                camera.eye = {eye.x + static_cast<double>(ahead.x) * frame, eye.y, eye.z + static_cast<double>(ahead.z) * frame};
                loader.update(camera.eye, ahead * 60);
                if (!without.contains("rooms")) {
                    light.update(camera.eye);
                }
                loader.choose(camera, items);
            }
            const Stopwatch watch;
            draw(camera);
            maps += painter.numbers().shadow_maps;
            const double asked = watch.milliseconds();
            card->wait();
            if (frame >= 20) {  // the card first has to wake up
                times.push_back(watch.milliseconds());
                asking.push_back(asked);
            }
        }
        std::ranges::sort(times);
        std::ranges::sort(asking);
        std::println("{:40} {:.2f} ms, a tenth under {:.2f}, 99 % under {:.2f}; the processor {:.2f}, 99 % under {:.2f}", argv[i + 1], times[times.size() / 2], times[times.size() / 10], times[times.size() * 99 / 100], asking[asking.size() / 2],
                     asking[asking.size() * 99 / 100]);
        if (painter.shadows() != ShadowQuality::off) {
            std::println("{} shadow maps drawn in {} pictures; {} MB for them", maps, std::max(220, walked), painter.numbers().shadow_bytes / 1'000'000);
        }
        write_png(argv[i + 1], width, height, painter.rgb());
    }
}
