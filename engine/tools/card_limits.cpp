// What limits a frame in the city: engine_card_limits FOLDER [VIEW,VIEW...] [SAMPLES] [ROUNDS] [SECONDS_OF_WALKING]
// It runs from Flinders Street Station up Swanston Street once and remembers where the eyes were. Then, for each view distance:
//   standing: at places along that way, every other one 150 m above it, everything loaded, the processor's share of a picture and the card's, for
//     all        what the engine draws today
//     box test   without the sections whose box lies behind what is drawn, as a depth pyramid in tiles of 8 x 8 pixels would find
//     seen       only sections of which at least one pixel shows: no way of leaving out sections can do better
//     corners    all, in a tiny picture: nearly only the work for corners and triangles is left
//     nothing    only sky, so what every picture costs
//   walking: the first seconds of the way, sixty frames a second, with everything the engine does in a frame.
// With PICTURES=folder in the environment it saves what was drawn at each place.
// The cases run in mixed order and the views in rounds, so that whatever else the computer does meets all alike.
// Beyond its edge the city is repeated, or a view of 4 km would see less land than it asks for.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <numbers>
#include <print>
#include <random>
#include <thread>

#include "engine/adapter/replica.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/draw/software_painter.hpp"
#include "engine/physics/walker.hpp"
#include "engine/tools/arguments.hpp"
#include "engine/view/loaded_land.hpp"
#include "engine/view/world_loader.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

constexpr int kWidth = 1920, kHeight = 1080, kPlaces = 8;
constexpr double kStep = 1.0 / 60;

class Repeated : public WorldSource {
public:
    explicit Repeated(WorldSource& source) : source_(source) {}
    std::optional<Region> load(int x, int z) override {
        const int from_x = around(x, -3, 6), from_z = around(z, -4, 6);  // the regions -3..2 and -4..1 are there
        std::optional<Region> region = source_.load(from_x, from_z);
        if (region) {
            for (Int3* corner : {&region->low, &region->high}) {
                corner->x += (x - from_x) * kRegionEdge;
                corner->z += (z - from_z) * kRegionEdge;
            }
        }
        return region;
    }
    std::string name_of_empty() override { return source_.name_of_empty(); }
    std::vector<Look> looks_of(std::span<const std::string> names) override { return source_.looks_of(names); }
    std::vector<Material> materials() override { return source_.materials(); }
    std::vector<Feel> feels_of(std::span<const std::string> names) override { return source_.feels_of(names); }

private:
    static int around(int at, int first, int count) { return ((at - first) % count + count) % count + first; }
    WorldSource& source_;
};

class Both : public Painter {  // the software painter gets the same meshes and tells what is hidden
public:
    Both(CardPainter& card, SoftwarePainter& software) : card_(card), software_(software) {}
    void use_materials(std::span<const Material> materials) override {
        card_.use_materials(materials);
        software_.use_materials(materials);
    }
    MeshHandle keep(const Mesh& mesh) override {
        const MeshHandle handle = card_.keep(mesh);
        if (software_.keep(mesh) != handle) {
            throw std::logic_error("the painters count their meshes differently");
        }
        return handle;
    }
    void forget(MeshHandle mesh) override {
        card_.forget(mesh);
        software_.forget(mesh);
    }
    void draw(const Camera&, std::span<const DrawItem>) override {}

private:
    CardPainter& card_;
    SoftwarePainter& software_;
};

class Nobody : public Painter {  // for finding the way
public:
    void use_materials(std::span<const Material>) override {}
    MeshHandle keep(const Mesh&) override { return MeshHandle{}; }
    void forget(MeshHandle) override {}
    void draw(const Camera&, std::span<const DrawItem>) override {}
};

struct Numbers {  // of one kind, in milliseconds or whatever they count
    std::vector<double> all;
    void add(double value) { all.push_back(value); }
    double at(double share) {
        if (all.empty()) {
            return 0;
        }
        std::ranges::sort(all);
        return all[static_cast<std::size_t>(share * static_cast<double>(all.size() - 1))];
    }
};
using Table = std::map<std::string, std::map<std::string, Numbers>>;  // [case][what]

double number_in(const std::filesystem::path& file) {
    std::ifstream in(file);
    double value = 0;
    in >> value;
    return value;
}

// The card's own clock and what card and processor take from the battery, where the system tells it (AMD on Linux).
struct Sensors {
    std::filesystem::path folder;
    Sensors() {
        std::error_code none;
        for (const auto& entry : std::filesystem::directory_iterator("/sys/class/hwmon", none)) {
            std::string name;
            std::ifstream(entry.path() / "name") >> name;
            if (name == "amdgpu") {
                folder = entry.path();
            }
        }
    }
    double megahertz() const { return number_in(folder / "freq1_input") / 1e6; }
    double watts() const { return number_in(folder / "power1_input") / 1e6; }
    double busy() const { return number_in(folder / "device/gpu_busy_percent"); }
};

void say_load(const Sensors& sensors, std::string_view when) {
    std::println("load {}: {:.1f} programs of the last minute on {} threads; card {:.0f} % busy at {:.0f} MHz, {:.0f} W", when, number_in("/proc/loadavg"), std::thread::hardware_concurrency(), sensors.busy(), sensors.megahertz(), sensors.watts());
}

struct Gaze {
    Place at;
    engine::Vec3 forward;
};

Camera camera_at(const Gaze& gaze) {
    const Place ahead{gaze.at.x + gaze.forward.x, gaze.at.y + gaze.forward.y, gaze.at.z + gaze.forward.z};
    return Camera::looking(gaze.at, ahead, 80, kWidth, kHeight);
}

// Along the walk engine/tools/walks/rmit.txt. A view of 300 m is enough to walk on.
std::vector<Gaze> find_way(WorldSource& world) {
    const std::vector<std::pair<double, double>> corners{{-48, -168}, {-190, -431}, {-350, -728}, {-437, -896}, {-490, -1003}};
    Nobody nobody;
    Errands errands(4);
    LoadRules rules;
    rules.view = 300;
    WorldLoader loader(world, nobody, errands, rules);
    LoadedLand land;
    Player player({24, 40, -36});
    std::vector<Gaze> way;
    std::vector<DrawItem> items;
    std::size_t next = 0;
    double closest = 1e9, waited = -3;
    for (int frame = 0; next < corners.size() && waited < 20; ++frame) {
        const Eye eye = player.eye();
        do {  // the way must not depend on how quick the disk is
            loader.update(eye.at, {});
            loader.choose(camera_at({eye.at, eye.forward()}), items);
            if (loader.state().under_way > 0) {
                std::this_thread::sleep_for(std::chrono::microseconds(200));
            }
        } while (loader.state().under_way > 0 || loader.near_regions().empty());
        land.update(loader);
        const double x = corners[next].first - eye.at.x, z = corners[next].second - eye.at.z, distance = std::hypot(x, z);
        if (distance < 1.5) {
            ++next;
            closest = 1e9;
            continue;
        }
        waited += kStep;
        if (distance < closest - 0.5) {
            closest = distance;
            waited = std::min(waited, 0.0);
        }
        Wishes wishes;
        const double turn = std::remainder(std::atan2(x, -z) - static_cast<double>(eye.yaw), 2 * std::numbers::pi);
        wishes.turn_right = static_cast<float>(std::clamp(turn, -4 * kStep, 4 * kStep));
        wishes.forward = std::abs(turn) < 0.5 ? 1 : 0;
        wishes.run = true;
        if (waited > 0.5) {
            wishes.right = waited < 1.5 ? 1.0F : waited < 4 ? -1.0F : 1.0F;
            wishes.jump = true;
        }
        player.frame(land.cells(), land.solids(), kStep, wishes);
        if (frame > 120) {  // it has landed
            way.push_back({player.eye().at, player.eye().forward()});
        }
    }
    std::println("the way: {} steps, {} of {} corners reached, ends at {:.0f} {:.0f} {:.0f}", way.size(), next, corners.size(), way.back().at.x, way.back().at.y, way.back().at.z);
    return way;
}

// What a depth pyramid could leave out: the box of a section is behind the farthest thing in all tiles that it covers.
std::vector<DrawItem> behind_nothing(const SoftwarePainter& picture, const Camera& camera, std::span<const DrawItem> items) {
    constexpr int kTile = 8;
    const int across = (kWidth + kTile - 1) / kTile, down = (kHeight + kTile - 1) / kTile;
    std::vector<float> farthest(static_cast<std::size_t>(across * down), 1e30F);
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) {
            float& tile = farthest[static_cast<std::size_t>(y / kTile * across + x / kTile)];
            tile = std::min(tile, picture.inverse_depth(x, y));
        }
    }
    std::vector<DrawItem> out;
    for (const DrawItem& item : items) {
        const engine::Vec3 low = item.corner - camera.eye;
        const float edge = item.cell * kSectionEdge;
        float left = 1e30F, right = -1e30F, top = 1e30F, bottom = -1e30F, nearest = 1e30F;
        for (int corner = 0; corner < 8; ++corner) {
            const engine::Vec3 at = low + engine::Vec3{(corner & 1) != 0 ? edge : 0, (corner & 2) != 0 ? edge : 0, (corner & 4) != 0 ? edge : 0};
            const float deep = dot(at, camera.forward);
            nearest = std::min(nearest, deep);
            const float x = (dot(at, camera.right) / (deep * camera.half_width) + 1) * 0.5F * kWidth, y = (1 - dot(at, camera.up) / (deep * camera.half_height)) * 0.5F * kHeight;
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = std::max(bottom, y);
        }
        bool shows = nearest <= camera.nearest;  // it reaches behind the eye
        if (!shows) {
            const auto tile = [](float at, int count) { return static_cast<int>(std::clamp(at / kTile, 0.0F, static_cast<float>(count - 1))); };
            for (int y = tile(top, down); y <= tile(bottom, down) && !shows; ++y) {
                for (int x = tile(left, across); x <= tile(right, across) && !shows; ++x) {
                    shows = 1 / nearest >= farthest[static_cast<std::size_t>(y * across + x)];
                }
            }
        }
        if (shows) {
            out.push_back(item);
        }
    }
    return out;
}

void add_drawing(std::map<std::string, Numbers>& row, const CardNumbers& n) {
    row["list"].add(n.listing * 1000);
    row["send"].add(n.sending * 1000);
    row["record"].add(n.recording * 1000);
    row["hand in"].add(n.handing_in * 1000);
}

void stand(Card& card, WorldSource& world, double view, int samples, std::span<const Gaze> way, int round, Table& table, const Sensors& sensors) {
    Jobs jobs;
    CardPainter painter(card, kWidth, kHeight, samples);
    SoftwarePainter software(kWidth, kHeight, jobs);
    Both both(painter, software);
    Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);
    LoadRules rules;
    rules.view = view;
    WorldLoader loader(world, both, errands, rules);
    std::mt19937 chance(static_cast<unsigned>(round) * 100 + 7);
    // Four places in each round, every other one seen from high above, where nothing stands in the way.
    for (int place = round % 2; place < kPlaces; place += 2) {
        const bool above = place / 2 % 2 == 1;
        const std::string over = above ? " from above" : "";
        Gaze look = way[way.size() * static_cast<std::size_t>(place) / kPlaces];
        if (above) {
            look.at.y += 150;
            look.forward.y -= 0.35F;
        }
        const Camera camera = camera_at(look);
        std::vector<DrawItem> all, seen;
        const Stopwatch loading;
        do {
            loader.update(look.at, {});
            loader.choose(camera, all);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (all.empty() || loader.state().under_way > 0 || (loader.state().late > 0 && loading.seconds() < 40));
        auto& facts = table["facts" + over];
        facts["seconds until all is there"].add(loading.seconds());
        facts["places too coarse"].add(static_cast<double>(loader.state().late));
        facts["detail"].add(loader.state().detail);
        facts["MB of world"].add(static_cast<double>(loader.state().memory) / 1e6);
        software.draw(camera, all);
        const std::vector<std::uint32_t> shown = software.shown();
        double faces = 0;
        for (std::size_t i = 0; i < all.size(); ++i) {
            faces += shown[i];
            if (shown[i] > 0) {
                seen.push_back(all[i]);
            }
        }
        const std::vector<DrawItem> boxes = behind_nothing(software, camera, all);
        facts["million triangles facing the eye"].add(static_cast<double>(software.faces_in_picture()) * 2 / 1e6);
        facts["million triangles with a pixel"].add(faces * 2 / 1e6);
        if (const char* const pictures = std::getenv("PICTURES")) {
            for (const auto& [name, items] : {std::pair{"all", std::as_const(all)}, std::pair{"seen", std::as_const(seen)}, std::pair{"boxes", boxes}}) {
                painter.draw(camera, items);
                write_png(std::format("{}/{:.0f}_{}{}_{}.png", pictures, view, place, over, name), kWidth, kHeight, painter.rgb());
            }
        }
        const std::vector<DrawItem> nothing;
        struct Case {
            const char* name;
            std::span<const DrawItem> items;
            bool tiny = false;
        };
        std::vector<Case> cases{{"all", all}, {"box test", boxes}, {"seen", seen}, {"corners", all, true}, {"nothing", nothing}};
        for (int turn = 0; turn < 6; ++turn) {
            std::ranges::shuffle(cases, chance);
            for (const Case& one : cases) {
                painter.resize(one.tiny ? 96 : kWidth, one.tiny ? 54 : kHeight);
                auto& row = table[one.name + over];
                for (int i = 0; i < 4; ++i) {  // the card's clock and memory settle
                    painter.draw(camera, one.items);
                }
                card.wait();
                for (int i = 0; i < 6; ++i) {
                    painter.draw(camera, one.items);
                    const Stopwatch waiting;
                    card.wait();
                    row["card alone"].add((waiting.seconds() + painter.numbers().handing_in) * 1000);
                    add_drawing(row, painter.numbers());
                }
                constexpr int kInRow = 12;
                const Stopwatch watch;
                for (int i = 0; i < kInRow; ++i) {
                    painter.draw(camera, one.items);
                }
                card.wait();
                row["in a row"].add(watch.milliseconds() / kInRow);
                row["MHz"].add(sensors.megahertz());
                row["sections"].add(static_cast<double>(one.items.size()));
                row["commands"].add(static_cast<double>(painter.numbers().commands));
                row["M triangles"].add(static_cast<double>(painter.numbers().triangles) / 1e6);
            }
            for (int i = 0; i < 5; ++i) {
                const Stopwatch watch;
                loader.choose(camera, all);
                table["all" + over]["choose"].add(watch.milliseconds());
            }
            for (int i = 0; i < 5; ++i) {
                const Stopwatch watch;
                loader.update(look.at, {});
                table["all" + over]["load"].add(watch.milliseconds());
            }
        }
        painter.resize(kWidth, kHeight);
    }
    table["facts"]["MB of meshes on the card"].add(static_cast<double>(painter.numbers().mesh_bytes) / 1e6);
}

void walk(Card& card, WorldSource& world, double view, int samples, std::span<const Gaze> way, double seconds, Table& table) {
    CardPainter painter(card, kWidth, kHeight, samples);
    Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);
    LoadRules rules;
    rules.view = view;
    WorldLoader loader(world, painter, errands, rules);
    std::vector<DrawItem> items;
    auto& row = table["walking"];
    const auto count = std::min(way.size() - 1, static_cast<std::size_t>(seconds / kStep));
    const Stopwatch loading;
    do {
        loader.update(way[0].at, {});
        loader.choose(camera_at(way[0]), items);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } while (items.empty() || loader.state().under_way > 0 || (loader.state().late > 0 && loading.seconds() < 40));
    auto next = std::chrono::steady_clock::now();
    for (std::size_t i = 0; i < count; ++i) {
        const engine::Vec3 velocity = (way[i + 1].at - way[i].at) * static_cast<float>(1 / kStep);
        const Stopwatch frame;
        loader.update(way[i].at, velocity);
        const double loaded = frame.milliseconds();
        loader.choose(camera_at(way[i]), items);
        const double chosen = frame.milliseconds();
        painter.draw(camera_at(way[i]), items);
        const double drawn = frame.milliseconds();
        card.wait();
        row["load"].add(loaded);
        row["choose"].add(chosen - loaded);
        add_drawing(row, painter.numbers());
        row["processor"].add(drawn);
        row["card alone"].add(frame.milliseconds() - drawn + painter.numbers().handing_in * 1000);
        row["whole frame"].add(frame.milliseconds());
        row["sections"].add(static_cast<double>(items.size()));
        row["commands"].add(static_cast<double>(painter.numbers().commands));
        row["M triangles"].add(static_cast<double>(painter.numbers().triangles) / 1e6);
        row["places too coarse"].add(static_cast<double>(loader.state().late));
        next += std::chrono::microseconds(16667);
        next = std::max(next, std::chrono::steady_clock::now() - std::chrono::milliseconds(50));
        std::this_thread::sleep_until(next);
    }
}

void tell(double view, Table& table) {
    std::println("\n=== view {:.0f} m", view);
    for (auto& [name, row] : table) {
        std::println("  {} (best tenth / middle / 99 of 100 / longest)", name);
        for (auto& [what, value] : row) {
            std::println("    {:32} {:8.3f} {:8.3f} {:8.3f} {:8.3f}", what, value.at(0.1), value.at(0.5), value.at(0.99), value.at(1));
        }
    }
}

int measure(int argc, char** argv) {
    const std::vector<double> views = argc > 2 ? tools::numbers(argv[2]) : std::vector<double>{1024, 2048, 4096};
    const int samples = argc > 3 ? static_cast<int>(tools::numbers(argv[3]).at(0)) : 4;
    const int rounds = argc > 4 ? static_cast<int>(tools::numbers(argv[4]).at(0)) : 2;
    const double seconds = argc > 5 ? tools::numbers(argv[5]).at(0) : 40;
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println(stderr, "{}", why);
        return 1;
    }
    const Sensors sensors;
    const Stopwatch whole;
    std::println("{}; {} x {}, {} samples", card->name(), kWidth, kHeight, samples);
    say_load(sensors, "before");
    const auto colours = std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt";
    replica::RegionFolder city(argv[1], colours);
    const std::vector<Gaze> way = find_way(city);
    std::map<double, Table> tables;
    for (int round = 0; round < rounds; ++round) {
        std::vector<double> order = views;
        if (round % 2 == 1) {
            std::ranges::reverse(order);
        }
        for (const double view : order) {
            replica::RegionFolder folder(argv[1], colours);
            Repeated world(folder);
            stand(*card, world, view, samples, way, round, tables[view], sensors);
            if (seconds > 0 && round == 0) {
                walk(*card, world, view, samples, way, seconds, tables[view]);
            }
            say_load(sensors, std::format("after round {}, view {:.0f} m, {:.0f} s", round + 1, view, whole.seconds()));
        }
    }
    for (const double view : views) {
        tell(view, tables[view]);
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::println(stderr, "engine_card_limits FOLDER [VIEW,VIEW...] [SAMPLES] [ROUNDS] [SECONDS_OF_WALKING]");
        return 2;
    }
    try {
        return measure(argc, argv);
    } catch (const std::exception& error) {
        std::println(stderr, "{}", error.what());
        return 1;
    }
}
