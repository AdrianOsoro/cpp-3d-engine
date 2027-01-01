// What a street of parked and driving cars costs, from 5 to 150 metres away: memory on the card, calls, triangles, and with card_clock.cpp the card's time.
//   engine_far_bench [OPTIONS] [MODEL.shape ...]      the models take turns along the street; without any, cars that are made here
//     --plain               pictures are kept with four bytes a point, as on a card that cannot read packed ones
//     --detail PIXELS       so many may what is far away be off (1); 0: all is drawn as it was made
//     --show-levels         each level of detail has a colour
//     --pictures FOLDER     pictures of one car at 5, 15, 40 and 100 metres, and of the street
//     --one METRES          instead of the street only the first car, so far away
//     --drive HOW_MANY      so many pictures of the street in a row, 1/60 s each (300)
//   CARD_CLOCK_PICTURES=times.txt SDL_VULKAN_LIBRARY=build/engine/libengine_card_clock.so build/engine/engine_far_bench --drive 300 car.shape
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <format>
#include <memory>
#include <print>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "engine/base/files.hpp"
#include "engine/base/jobs.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_renderer.hpp"
#include "engine/render/levels_of_detail.hpp"
#include "engine/scene/scene.hpp"
#include "engine/tests/made_car.hpp"
#include "engine/tools/view_model/drawing.hpp"
#include "engine/tools/view_model/models.hpp"
#include "engine/tools/view_model/png.hpp"
#include "engine/view/daylight.hpp"

using namespace engine;

namespace {

constexpr int kWidth = 1920, kHeight = 1200;
constexpr int kRows = 25, kWarm = 80;       // pictures that do not count: until shadows and light have settled
constexpr double kFirst = 5, kApart = 6;    // metres
constexpr double kSecond = 1.0 / 60;

struct Options {
    bool plain = false;
    CardLook look = viewer::kLook;
    std::filesystem::path pictures;
    int drive = 300;
    double one = 0;  // metres
    std::vector<std::filesystem::path> models;
};

Options read_options(int argc, char** argv) {
    Options out;
    for (int i = 1; i < argc; ++i) {
        const std::string_view word = argv[i];
        const auto next = [&] { return ++i < argc ? argv[i] : throw std::invalid_argument(std::string(word) + " wants something after it"); };
        if (word == "--plain") {
            out.plain = true;
        } else if (word == "--detail") {
            out.look.detail = std::stof(next());
        } else if (word == "--show-levels") {
            out.look.show_levels = true;
        } else if (word == "--pictures") {
            out.pictures = next();
        } else if (word == "--one") {
            out.one = std::stod(next());
        } else if (word == "--drive") {
            out.drive = std::atoi(next());
        } else {
            out.models.push_back(std::filesystem::absolute(word));
        }
    }
    return out;
}

class Street {
public:
    Street(CardRenderer& renderer, const Options& options) : renderer_(renderer), scene_(kinds_), models_(scene_, renderer, {}, [](const std::string& what) { std::println(stderr, "{}", what); }) {
        for (const std::filesystem::path& file : options.models) {
            models_.load(file.string());
            const std::span<const ModelPiece> pieces = models_.pieces({.path = file.string()});
            cars_.emplace_back(pieces.begin(), pieces.end());
        }
        if (cars_.empty()) {
            const made_car::Car car = made_car::car();
            std::vector<const Shape*> shapes;
            std::vector<float> shines;
            for (const made_car::Part& part : car.parts) {
                shapes.push_back(&part.shape), shines.push_back(shine_of({.name = "", .rough = part.surface.rough, .varnish = part.surface.varnish}));
            }
            Jobs jobs;
            const std::vector<ShapeLevels> levels = levels_of(shapes, shines, &jobs);
            for (std::size_t i = 0; i < shapes.size(); ++i) {
                made_.push_back({.mesh = renderer.keep(*shapes[i], levels[i]), .material = renderer.keep(SurfaceMaterial{.surface = car.parts[i].surface})});
            }
            cars_.push_back(made_);
        }
        ground_ = renderer.keep(rounded_box({60, 1, 220}, 0.01F, 4));
        asphalt_ = renderer.keep(SurfaceMaterial{.surface = {.red = 0.09F, .green = 0.09F, .blue = 0.1F, .rough = 0.75F}});
        day_ = std::make_shared<const Daylight>(daylight_at(unit({0.4F, 0.6F, 0.5F})));
    }

    void begin(Snapshot& into, double seconds) const {
        into.clear();
        into.day = day_, into.seconds = seconds;
        into.add({.at = {0, -1, 0}, .mesh = ground_, .material = asphalt_, .surrounds = true, .stays = 1});
    }
    void add(Snapshot& into, std::size_t which, Place at, Quat turn, std::uint64_t number, bool stays) const {
        std::uint32_t part = 0;
        for (const ModelPiece& piece : cars_[which % cars_.size()]) {
            into.add({.at = at, .turn = turn, .mesh = piece.mesh, .material = piece.material, .id = InstanceId{number}, .part = part++, .stays = stays ? 1U : 0U});
        }
    }
    // Two rows that stand, and five cars on the way between them.
    void fill(Snapshot& into, double seconds) const {
        begin(into, seconds);
        constexpr std::size_t kSides = 2, kDriving = 5;
        std::uint64_t number = 1;
        for (std::size_t row = 0; row < kRows; ++row) {
            for (std::size_t side = 0; side < kSides; ++side) {
                const double z = -kFirst - kApart * static_cast<double>(row);
                add(into, row * kSides + side, {side == 0 ? -5.5 : 5.5, 0, z}, turned_by(side == 0 ? 0.0F : 3.1415927F), number++, true);
            }
        }
        for (std::size_t i = 0; i < kDriving; ++i) {
            const double z = -12 - 27 * static_cast<double>(i) - 8 * std::fmod(seconds, 3);
            add(into, i * 3, {-1.8, 0, z}, {}, number++, false);
        }
    }

private:
    static Quat turned_by(float angle) { return {0, std::sin(angle / 2), 0, std::cos(angle / 2)}; }
    CardRenderer& renderer_;
    Descriptions kinds_;
    Scene scene_;
    viewer::ViewedModels models_;
    std::vector<std::vector<ModelPiece>> cars_;
    std::vector<ModelPiece> made_;
    MeshId ground_{};
    MaterialId asphalt_{};
    std::shared_ptr<const Daylight> day_;
};

View looking(Place eye, Place at, double across = 60) { return {.camera = Camera::looking(eye, at, static_cast<float>(across), kWidth, kHeight), .width = kWidth, .height = kHeight}; }

void save(const std::filesystem::path& path, const CardRenderer& renderer) { write_file(path, viewer::png_of(kWidth, kHeight, renderer.rgb(ViewId{}))); }

void take_pictures(CardRenderer& renderer, const Street& street, const std::filesystem::path& folder, std::size_t models) {
    std::filesystem::create_directories(folder);
    Snapshot snapshot;
    const auto settle = [&](const View& view) {
        for (int i = 0; i < viewer::kSettled; ++i) {
            renderer.draw(snapshot, {&view, 1});
        }
    };
    for (std::size_t which = 0; which < std::max<std::size_t>(models, 1); ++which) {
        for (const int metres : {5, 15, 40, 100}) {
            street.begin(snapshot, 0);
            street.add(snapshot, which, {}, {}, 1, true);
            const double way = 0.6;  // from ahead and to the side
            settle(looking({metres * std::sin(way), 1.6, -metres * std::cos(way)}, {0, 0.8, 0}));
            save(folder / std::format("car{}-{}m.png", which, metres), renderer);
        }
    }
    street.fill(snapshot, 0);
    settle(looking({0.5, 1.6, 0}, {0, 1.2, -30}));
    save(folder / "street.png", renderer);
}

void drive(Card& card, CardRenderer& renderer, const Street& street, const Options& options) {
    Snapshot snapshot;
    std::vector<double> times;
    for (int i = -kWarm; i < options.drive; ++i) {
        const double seconds = (i + kWarm) * kSecond;
        if (options.one > 0) {
            street.begin(snapshot, seconds);
            street.add(snapshot, 0, {0.5, 0, -options.one}, {}, 1, false);
        } else {
            street.fill(snapshot, seconds);
        }
        const View view = looking({0.5, 1.6, -1.5 * std::sin(seconds)}, {0, 1.2, -30 - 1.5 * std::sin(seconds)});
        const Stopwatch watch;
        renderer.draw(snapshot, {&view, 1});
        if (i >= 0) {
            times.push_back(watch.milliseconds());
        }
        card.wait();
    }
    std::ranges::sort(times);
    const CardNumbers& numbers = renderer.numbers(ViewId{});
    const auto mb = [](std::size_t bytes) { return static_cast<double>(bytes) / 1e6; };
    std::println("shapes {:.1f} MB, pictures {:.1f} MB", mb(numbers.shape_bytes), mb(numbers.picture_bytes));
    std::println("{} calls; triangles: {} seen, {} for their depth, {} in maps of shadows", numbers.calls, numbers.triangles, numbers.depth_triangles, numbers.shadow_triangles);
    if (!times.empty()) {
        std::println("the processor in draw(): {:.2f} ms, slowest hundredth {:.2f} ms", times[times.size() / 2], times[times.size() * 99 / 100]);
    }
}

}  // namespace

int main(int argc, char** argv) try {
    const Options options = read_options(argc, argv);
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, std::getenv("CARD_CLOCK_PICTURES") != nullptr);  // the clock hears the names of passes only then
    if (!card) {
        std::println(stderr, "{}", why);
        return 1;
    }
    CardRenderer renderer(*card);
    renderer.take_packed(!options.plain);
    renderer.smooth_over_time(true);
    renderer.look(ViewId{}, options.look);
    const Street street(renderer, options);
    if (!options.pictures.empty()) {
        take_pictures(renderer, street, options.pictures, options.models.size());
    }
    if (options.drive > 0) {
        drive(*card, renderer, street, options);
    }
    return 0;
} catch (const std::exception& error) {
    std::println(stderr, "engine_far_bench: {}", error.what());
    return 1;
}
