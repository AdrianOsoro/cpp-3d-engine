// What a street of parked and driving cars costs, from 5 to 150 metres away: memory on the card, calls, triangles, and with card_clock.cpp the card's time.
//   engine_far_bench [OPTIONS] [MODEL.shape | FOLDER ...]      the models take turns along the street; without any, cars that are made here. A folder is of a car
//                           that scripts/prepare-cars.sh has made ready: its body, and its wheels where car.txt says
//     --plain               pictures are kept with four bytes a point, as on a card that cannot read packed ones
//     --detail PIXELS       so many may what is far away be off (0.5); 0: all is drawn as it was made
//     --show-levels         each level of detail has a colour
//     --pictures FOLDER     pictures of one car at 5, 15, 40 and 100 metres, and of the street
//     --row FILE            a picture of all models side by side
//     --change FOLDER       the first car drives away slowly, drawn with levels of detail and as it was made side by side: says where a change of level is seen, and saves the worst
//     --one METRES          instead of the street only the first car, so far away
//     --without WHAT        shadows, occlusion, mirrors or glow, to see what that costs; may be said several times
//     --share SHARE         of the pixels each way, 0.5 to 1
//     --small TIMES         a picture so many times smaller each way, of the same triangles: what is left is the cost of corners and calls
//     --drive HOW_MANY      so many pictures of the street in a row, 1/60 s each (300)
//   CARD_CLOCK_PICTURES=times.txt SDL_VULKAN_LIBRARY=build/engine/libengine_card_clock.so build/engine/engine_far_bench --drive 300 car.shape
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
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
#include "engine/tools/lab/car_facts.hpp"
#include "engine/tools/view_model/drawing.hpp"
#include "engine/tools/view_model/models.hpp"
#include "engine/tools/view_model/png.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/shape_file.hpp"

using namespace engine;

namespace {

constexpr int kWidth = 1920, kHeight = 1200;
constexpr int kRows = 25, kWarm = 80;       // pictures that do not count: until shadows and light have settled
constexpr double kFirst = 5, kApart = 6;    // metres
constexpr double kSecond = 1.0 / 60;

struct Options {
    bool plain = false;
    CardLook look = viewer::kLook;
    std::filesystem::path pictures, change, row;
    int drive = 300;
    int small = 1;
    double one = 0;  // metres
    std::vector<std::filesystem::path> models;
};

void leave_out(CardLook& look, std::string_view what) {
    if (what == "shadows") {
        look.shadows = ShadowQuality::off;
    } else if (what == "occlusion") {
        look.occlusion = false;
    } else if (what == "mirrors") {
        look.mirrors = false;
    } else if (what == "glow") {
        look.glow = false;
    } else {
        throw std::invalid_argument("nothing that could be left out is called " + std::string(what));
    }
}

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
        } else if (word == "--row") {
            out.row = next();
        } else if (word == "--change") {
            out.change = next();
        } else if (word == "--without") {
            leave_out(out.look, next());
        } else if (word == "--share") {
            out.look.share = std::stod(next());
        } else if (word == "--small") {
            out.small = std::max(std::stoi(next()), 1);
        } else if (word == "--one") {
            out.one = std::stod(next());
        } else if (word == "--drive") {
            out.drive = std::stoi(next());
        } else {
            out.models.push_back(std::filesystem::absolute(word));
        }
    }
    out.look.detail /= static_cast<float>(out.small);  // so many pixels are so many times as much
    return out;
}

// Some files are in centimetres, and one in neither: a car is between half a metre and fifty long, so that by a hundred it is the right one.
float to_metres(const std::filesystem::path& file) {
    constexpr float kShortest = 0.5F, kLongest = 50, kStep = 100;
    Vec3 low{}, high{};  // the middle of a car stands near its model's own
    for (const ShapePart& part : load_shape_model(file).parts) {
        for (const ShapeCorner& corner : part.shape.corners) {
            low = {std::min(low.x, corner.at.x), std::min(low.y, corner.at.y), std::min(low.z, corner.at.z)};
            high = {std::max(high.x, corner.at.x), std::max(high.y, corner.at.y), std::max(high.z, corner.at.z)};
        }
    }
    const Vec3 edges = high - low;
    const float longest = std::max({edges.x, edges.y, edges.z});
    return longest > kLongest ? 1 / kStep : longest < kShortest ? kStep : 1;
}

class Street {
public:
    Street(CardRenderer& renderer, const Options& options) : renderer_(renderer), scene_(kinds_), models_(scene_, renderer, {}, [](const std::string& what) { std::println(stderr, "{}", what); }) {
        for (const std::filesystem::path& file : options.models) {
            cars_.emplace_back();
            if (!std::filesystem::is_directory(file)) {
                put_together(file, {});
                sizes_.push_back(to_metres(file));
                continue;
            }
            put_together(file / "body.shape", {});
            const InputFile facts(file / "car.txt");
            const Bytes text = facts.read(0, facts.size());
            const auto wheels = lab::read_car_facts({text.begin(), text.end()}).wheels;
            for (std::size_t i = 0; i < wheels.size(); ++i) {
                put_together(file / std::format("wheel_{}.shape", i), wheels[i].at);
            }
            sizes_.push_back(1);
        }
        if (cars_.empty()) {
            const made_car::Car car = made_car::car();
            std::vector<PartOfThing> parts;
            parts.reserve(car.parts.size());
            for (const made_car::Part& part : car.parts) {
                parts.push_back({.shape = &part.shape, .shine = shine_of({.name = "", .rough = part.surface.rough, .varnish = part.surface.varnish}), .keeps_order = part.surface.clear > 0});
            }
            Jobs jobs;
            const std::vector<ShapeLevels> levels = levels_of(parts, &jobs);
            for (std::size_t i = 0; i < parts.size(); ++i) {
                made_.push_back({.mesh = renderer.keep(*parts[i].shape, levels[i]), .material = renderer.keep(SurfaceMaterial{.surface = car.parts[i].surface})});
            }
            cars_.push_back(made_), sizes_.push_back(1);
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
        const float size = sizes_[which % sizes_.size()];
        for (const ModelPiece& piece : cars_[which % cars_.size()]) {
            into.add({.at = at + turned(turn, piece.at.at * size), .turn = turn, .size = {size, size, size}, .mesh = piece.mesh, .material = piece.material, .id = InstanceId{number}, .part = part++, .stays = stays ? 1U : 0U});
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

    std::size_t cars() const { return cars_.size(); }

    static Quat turned_by(float angle) { return {0, std::sin(angle / 2), 0, std::cos(angle / 2)}; }

private:
    void put_together(const std::filesystem::path& file, Vec3 at) {
        models_.load(file.string());
        for (ModelPiece piece : models_.pieces({.path = file.string()})) {
            piece.at = {.at = at, .turn = {}};
            cars_.back().push_back(piece);
        }
    }

    CardRenderer& renderer_;
    Descriptions kinds_;
    Scene scene_;
    viewer::ViewedModels models_;
    std::vector<std::vector<ModelPiece>> cars_;
    std::vector<float> sizes_;  // of each
    std::vector<ModelPiece> made_;
    MeshId ground_{};
    MaterialId asphalt_{};
    std::shared_ptr<const Daylight> day_;
};

View looking(Place eye, Place at, double across = 60) { return {.camera = Camera::looking(eye, at, static_cast<float>(across), kWidth, kHeight), .width = kWidth, .height = kHeight}; }

void save(const std::filesystem::path& path, const std::vector<std::uint8_t>& rgb) { write_file(path, viewer::png_of(kWidth, kHeight, rgb)); }
void save(const std::filesystem::path& path, const CardRenderer& renderer) { save(path, renderer.rgb(ViewId{})); }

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

void take_row(CardRenderer& renderer, const Street& street, const std::filesystem::path& file) {
    constexpr double kBeside = 2.9;
    constexpr float kAside = 0.55F;  // so that each shows its face and its side
    const double half = kBeside * static_cast<double>(street.cars()) / 2;
    Snapshot snapshot;
    street.begin(snapshot, 0);
    for (std::size_t i = 0; i < street.cars(); ++i) {
        street.add(snapshot, i, {kBeside * (static_cast<double>(i) + 0.5) - half, 0, 0}, Street::turned_by(3.1415927F + kAside), i + 1, true);
    }
    constexpr int kWide = 3840, kHigh = 900;
    const View view{.camera = Camera::looking({0, 3.6, 2.3 * half}, {0, 1, 0}, 60, kWide, kHigh), .width = kWide, .height = kHigh};
    for (int i = 0; i < viewer::kSettled; ++i) {
        renderer.draw(snapshot, {&view, 1});
    }
    write_file(file, viewer::png_of(kWide, kHigh, renderer.rgb(ViewId{})));
}

// How much more of the picture changes from one moment to the next than it does without levels: the worst square of 8 x 8 pixels, the mean of its numbers.
double jump(const std::array<std::vector<std::uint8_t>, 2>& before, const std::array<std::vector<std::uint8_t>, 2>& now) {
    constexpr int kSquare = 8;
    double worst = 0;
    for (int top = 0; top < kHeight; top += kSquare) {
        for (int left = 0; left < kWidth; left += kSquare) {
            int sum = 0;
            for (int y = top; y < top + kSquare; ++y) {
                for (int i = 3 * (y * kWidth + left); i < 3 * (y * kWidth + left + kSquare); ++i) {
                    const auto at = static_cast<std::size_t>(i);
                    sum += std::abs((now[0][at] - before[0][at]) - (now[1][at] - before[1][at]));
                }
            }
            worst = std::max(worst, sum / (3.0 * kSquare * kSquare));
        }
    }
    return worst;
}

// How much of a picture is another from one moment to the next: whether a car of few triangles shimmers more than the same of many.
double restless(const std::vector<std::uint8_t>& before, const std::vector<std::uint8_t>& now) {
    double sum = 0;
    for (std::size_t i = 0; i < now.size(); ++i) {
        sum += std::abs(now[i] - before[i]);
    }
    return sum;
}

void watch_changes(CardRenderer& renderer, const Street& street, const Options& options) {
    std::filesystem::create_directories(options.change);
    constexpr double kFrom = 6, kTo = 110, kFarther = 1.004;  // each picture
    CardLook whole = options.look;
    whole.detail = 0;
    const ViewId other{1};
    renderer.look(other, whole);
    Snapshot snapshot;
    std::array<std::vector<std::uint8_t>, 2> before, now;
    std::vector<double> usual, changed;
    std::size_t triangles = 0;
    double worst = 0, with_levels = 0, as_made = 0;
    int warm = 0;
    for (double metres = kFrom; metres < kTo; metres *= warm < kWarm ? 1 : kFarther, ++warm) {
        street.begin(snapshot, warm * kSecond);
        street.add(snapshot, 0, {0.3 * metres, 0, -metres}, {}, 1, false);
        std::array<View, 2> views{looking({0, 1.6, 0}, {0.25 * metres, 0.8, -metres}), {}};
        views[1] = views[0], views[1].id = other;
        renderer.draw(snapshot, views);
        now = {renderer.rgb(ViewId{}), renderer.rgb(other)};
        const std::size_t drawn = renderer.numbers(ViewId{}).triangles;
        if (warm > kWarm) {
            const double one = jump(before, now);
            with_levels += restless(before[0], now[0]), as_made += restless(before[1], now[1]);
            (drawn == triangles ? usual : changed).push_back(one);
            if (drawn != triangles) {
                std::println("{:5.1f} m: from {} to {} triangles, a square jumps by {:.2f} of 255", metres, triangles, drawn, one);
                if (one > worst) {
                    worst = one;
                    save(options.change / "before.png", before[0]), save(options.change / "after.png", now[0]), save(options.change / "after-as-made.png", now[1]);
                }
            }
        }
        triangles = drawn, before = now;
    }
    std::ranges::sort(usual);
    std::println("between changes: {:.2f} in the middle, {:.2f} in the worst hundredth, {:.2f} at most", usual[usual.size() / 2], usual[usual.size() * 99 / 100], usual.back());
    std::println("from picture to picture the car changes {:.3f} times as much as the one of all triangles", with_levels / as_made);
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
        View view = looking({0.5, 1.6, -1.5 * std::sin(seconds)}, {0, 1.2, -30 - 1.5 * std::sin(seconds)});
        view.width /= options.small, view.height /= options.small;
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
    if (!options.row.empty()) {
        take_row(renderer, street, options.row);
    }
    if (!options.change.empty()) {
        watch_changes(renderer, street, options);
    }
    if (options.drive > 0) {
        drive(*card, renderer, street, options);
    }
    return 0;
} catch (const std::exception& error) {
    std::println(stderr, "engine_far_bench: {}", error.what());
    return 1;
}
