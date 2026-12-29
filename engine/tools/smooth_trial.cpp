// Ways to smooth edges, beside each other in the city: engine_smooth_trial FOLDER PICTURES_FOLDER [PLACES]
// At places on the walk from the station to the university, every fourth seen from high above, it draws the same view in each
// way, once after standing there for a second and once after a second of walking up to it, and saves all pictures. The measure is a
// picture with 16 pixels for each one. It says how far each way is from that, how much a picture differs from the one
// before while all stands still, and how long the card needs, with its clock.
#include <algorithm>
#include <filesystem>
#include <format>
#include <print>
#include <random>
#include <ranges>
#include <thread>

#include "engine/adapter/replica.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/tools/arguments.hpp"
#include "engine/tools/city_way.hpp"
#include "render/png.hpp"

using namespace engine;
using namespace tools;

namespace {

constexpr int kTimes = 4, kSecond = 60;

struct Way {
    std::string name;
    std::unique_ptr<CardPainter> painter;
    double standing = 0, walking = 0, restless = 0, best = 1e9, sum = 0, megahertz = 0;
    int measured = 0;
};

class All : public Painter {  // the same meshes for everyone
public:
    explicit All(std::vector<CardPainter*> painters) : painters_(std::move(painters)) {}
    void use_materials(std::span<const Material> materials) override {
        for (CardPainter* one : painters_) {
            one->use_materials(materials);
        }
    }
    MeshHandle keep(const Mesh& mesh) override {
        const MeshHandle handle = painters_.front()->keep(mesh);
        for (CardPainter* one : painters_ | std::views::drop(1)) {
            if (one->keep(mesh) != handle) {
                throw std::logic_error("the painters count their meshes differently");
            }
        }
        return handle;
    }
    void forget(MeshHandle mesh) override {
        for (CardPainter* one : painters_) {
            one->forget(mesh);
        }
    }
    void draw(const Camera&, std::span<const DrawItem>) override {}

private:
    std::vector<CardPainter*> painters_;
};

std::vector<std::uint8_t> made_small(const std::vector<std::uint8_t>& large) {
    std::vector<int> sums(static_cast<std::size_t>(kWidth) * kHeight * 3);
    for (std::size_t y = 0; y < std::size_t{kHeight} * kTimes; ++y) {
        for (std::size_t x = 0; x < std::size_t{kWidth} * kTimes * 3; ++x) {
            sums[y / kTimes * kWidth * 3 + x / 3 / kTimes * 3 + x % 3] += large[y * kWidth * kTimes * 3 + x];
        }
    }
    std::vector<std::uint8_t> out;
    out.reserve(sums.size());
    for (const int sum : sums) {
        out.push_back(static_cast<std::uint8_t>(sum / (kTimes * kTimes)));
    }
    return out;
}

double apart(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        sum += std::abs(a[i] - b[i]);
    }
    return sum / static_cast<double>(a.size());
}

int compare(const std::filesystem::path& regions, const std::filesystem::path& pictures, int places) {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println(stderr, "{}", why);
        return 1;
    }
    const Sensors sensors;
    say_load(sensors, "before");
    std::filesystem::create_directories(pictures);
    replica::RegionFolder city(regions, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    const std::vector<Gaze> way = find_way(city);
    std::vector<Way> ways;
    const auto add = [&](std::string name, int samples, Smooth smooth, double share = 1) {
        ways.push_back({std::move(name), std::make_unique<CardPainter>(*card, kWidth, kHeight, samples, smooth)});
        ways.back().painter->draw_share(share);
    };
    add("1 sample", 1, Smooth::nothing);
    add("4 samples", 4, Smooth::nothing);
    add("2 samples", 2, Smooth::nothing);
    add("1 sample, within the picture", 1, Smooth::picture);
    add("1 sample, over time", 1, Smooth::time);
    add("67 %, over time", 1, Smooth::time, 0.67);
    add("67 %, 4 samples, FSR 1", 4, Smooth::nothing, 0.67);
    CardPainter reference(*card, kWidth * kTimes, kHeight * kTimes, 1);
    std::vector<CardPainter*> painters{&reference};
    for (const Way& one : ways) {
        painters.push_back(one.painter.get());
    }
    All all(painters);
    Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);
    LoadRules rules;
    rules.view = 2048;
    WorldLoader loader(city, all, errands, rules);
    std::mt19937 chance(3);
    std::vector<DrawItem> items;
    for (int place = 0; place < places; ++place) {
        const std::size_t end = kSecond + (way.size() - kSecond - 1) * static_cast<std::size_t>(place) / static_cast<std::size_t>(places);
        const auto seen = [&](std::size_t i) {
            Gaze gaze = way[i];
            if (place % 4 == 3) {
                gaze.at.y += 150;
                gaze.forward.y -= 0.35F;
            }
            return camera_at(gaze);
        };
        const Camera camera = seen(end);
        do {
            loader.update(camera.eye, {});
            loader.choose(camera, items);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (items.empty() || loader.state().under_way > 0 || loader.state().late > 0);
        reference.draw(camera, items);
        const std::vector<std::uint8_t> wanted = made_small(reference.rgb());
        const auto save = [&](const std::string& name, const std::vector<std::uint8_t>& picture) { write_png(pictures / std::format("{} {}.png", place, name), kWidth, kHeight, picture); };
        save("16 pixels for each", wanted);
        for (Way& one : ways) {
            CardPainter& painter = *one.painter;
            painter.forget_pictures();
            for (int i = 0; i < kSecond; ++i) {
                painter.draw(camera, items);
            }
            std::vector<std::uint8_t> picture = painter.rgb();
            one.standing += apart(picture, wanted) / places;
            save(one.name + ", standing", picture);
            for (int i = 0; i < 4; ++i) {
                painter.draw(camera, items);
                const std::vector<std::uint8_t> next = painter.rgb();
                one.restless += apart(next, picture) / 4 / places;
                picture = next;
            }
            painter.forget_pictures();
            for (std::size_t i = end - kSecond; i <= end; ++i) {
                loader.choose(seen(i), items);
                painter.draw(seen(i), items);
            }
            picture = painter.rgb();
            one.walking += apart(picture, wanted) / places;
            save(one.name + ", walking", picture);
        }
        std::vector<Way*> order;
        for (Way& one : ways) {
            order.push_back(&one);
        }
        for (int turn = 0; turn < 8; ++turn) {
            std::ranges::shuffle(order, chance);
            for (Way* one : order) {
                const auto draw = [&](int count) {
                    const Stopwatch watch;
                    for (int i = 0; i < count; ++i) {
                        one->painter->draw(camera, items);
                    }
                    card->wait();
                    return watch.milliseconds() / count;
                };
                draw(5);
                const double took = draw(15);
                one->megahertz += sensors.megahertz();
                one->sum += took;
                one->best = std::min(one->best, took);
                ++one->measured;
            }
        }
    }
    say_load(sensors, "after");
    std::println("{} places, {} x {}; how far from 16 pixels for each, of 255", places, kWidth, kHeight);
    std::println("{:30} {:>9} {:>9} {:>9} {:>10} {:>8}", "", "standing", "walking", "restless", "card", "clock");
    for (const Way& one : ways) {
        std::println("{:30} {:9.2f} {:9.2f} {:9.3f} {:7.2f} ms {:4.0f} MHz", one.name, one.standing, one.walking, one.restless, one.sum / one.measured, one.megahertz / one.measured);
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::println(stderr, "engine_smooth_trial FOLDER PICTURES_FOLDER [PLACES]");
        return 2;
    }
    try {
        return compare(argv[1], argv[2], argc > 3 ? static_cast<int>(numbers(argv[3]).at(0)) : 4);
    } catch (const std::exception& error) {
        std::println(stderr, "{}", error.what());
        return 1;
    }
}
