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

namespace engine {
extern std::array<float, 8> smooth_knobs;
}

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

double sharpness(const std::vector<std::uint8_t>& p) {
    double sum = 0;
    const auto at = [&](std::size_t x, std::size_t y) { const std::size_t i = (y * kWidth + x) * 3; return p[i] + 2 * p[i + 1] + p[i + 2]; };
    for (std::size_t y = 1; y + 1 < kHeight; ++y) {
        for (std::size_t x = 1; x + 1 < kWidth; ++x) {
            sum += std::abs(4 * at(x, y) - at(x - 1, y) - at(x + 1, y) - at(x, y - 1) - at(x, y + 1));
        }
    }
    return sum;
}

// How far one picture lies beside another, in pixels.
std::pair<double, double> moved(const std::vector<std::uint8_t>& p, const std::vector<std::uint8_t>& from) {
    double xx = 0, yy = 0, xy = 0, xd = 0, yd = 0;
    for (std::size_t y = 1; y + 1 < kHeight; ++y) {
        for (std::size_t x = 1; x + 1 < kWidth; ++x) {
            const std::size_t i = (y * kWidth + x) * 3 + 1;
            const double gx = (from[i + 3] - from[i - 3]) / 2.0, gy = (from[i + kWidth * 3] - from[i - kWidth * 3]) / 2.0, d = p[i] - from[i];
            xx += gx * gx, yy += gy * gy, xy += gx * gy, xd += gx * d, yd += gy * d;
        }
    }
    const double all = xx * yy - xy * xy;
    return {-(xd * yy - yd * xy) / all, -(yd * xx - xd * xy) / all};
}

int why(const std::filesystem::path& regions) {
    std::string text;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, text);
    if (!card) {
        return 1;
    }
    replica::RegionFolder city(regions, std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    const std::vector<Gaze> way = find_way(city);
    CardPainter reference(*card, kWidth * kTimes, kHeight * kTimes, 1), painter(*card, kWidth, kHeight, 1, Smooth::time), one_sample(*card, kWidth, kHeight, 1), four_samples(*card, kWidth, kHeight, 4);
    All all({&reference, &painter, &one_sample, &four_samples});
    Errands errands(6);
    LoadRules rules;
    rules.view = 2048;
    WorldLoader loader(city, all, errands, rules);
    std::vector<DrawItem> items;
    struct Try { const char* name; std::array<float, 8> knobs; };
    const std::vector<Try> tries{{"five looks 30 %", {0, 8, 0.30F, 1.25F, 0.1F, 2, 0, 0.80F}},
        {"five, calmed 30 %", {0, 8, 0.30F, 1.25F, 0.1F, 4, 0, 0.80F}},
        {"sixteen 30 %", {0, 8, 0.30F, 1.25F, 0.1F, 3, 0, 0.80F}},
        {"five looks 40 %", {0, 8, 0.40F, 1.25F, 0.1F, 2, 0, 0.80F}},
        {"five, calmed 40 %", {0, 8, 0.40F, 1.25F, 0.1F, 4, 0, 0.80F}},
        {"sixteen 40 %", {0, 8, 0.40F, 1.25F, 0.1F, 3, 0, 0.80F}},
        {"five, calmed 60 %", {0, 8, 0.60F, 1.25F, 0.1F, 4, 0, 0.80F}},
        {"five, calmed 10 %", {0, 8, 0.10F, 1.25F, 0.1F, 4, 0, 0.80F}}};
    for (int place = 0; place < 2; ++place) {
        Gaze last = way[place == 0 ? way.size() / 4 : way.size() * 3 / 4];
        if (place == 1) {
            last.at.y += 150;
            last.forward.y -= 0.35F;
        }
        const Camera camera = camera_at(last);
        do {
            loader.update(camera.eye, {});
            loader.choose(camera, items);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (items.empty() || loader.state().under_way > 0 || loader.state().late > 0);
        reference.draw(camera, items);
        const std::vector<std::uint8_t> wanted = made_small(reference.rgb());
        const double sharp = sharpness(wanted);
        std::println("== {}: off, sharpness of the reference, % thrown away, % cut to the box", place == 0 ? "street" : "above");
        for (CardPainter* plain : {&one_sample, &four_samples}) {
            plain->draw(camera, items);
            const std::vector<std::uint8_t> picture = plain->rgb();
            std::println("{} off {:.2f}, sharpness {:.2f}", plain == &one_sample ? "1 sample" : "4 samples", apart(picture, wanted), sharpness(picture) / sharp);
        }
        constexpr int kLast = 4;
        const std::vector<const char*> moves{"standing", "turning", "forward", "sideways", "slowly"};
        const auto camera_of = [&](std::string_view m, int back) {
            Gaze gaze = last;
            const engine::Vec3 ahead = unit(last.forward), side = unit(engine::Vec3{-ahead.z, 0, ahead.x});
            const float far = static_cast<float>(back) * 0.0717F;
            if (m == "turning") {
                gaze.forward = ahead + side * (static_cast<float>(back) * 0.0073F);
            } else if (m == "slowly") {  // 2.4 degrees in a second: a little less than one pixel in a picture
                gaze.forward = ahead + side * (static_cast<float>(back) * 0.0007F);
            } else if (m == "forward") {
                gaze.at.x -= ahead.x * far, gaze.at.y -= ahead.y * far, gaze.at.z -= ahead.z * far;
            } else if (m == "sideways") {
                gaze.at.x -= side.x * far, gaze.at.z -= side.z * far;
            }
            return camera_at(gaze);
        };
        std::vector<std::vector<std::vector<std::uint8_t>>> right(moves.size());
        for (std::size_t m = 0; m < moves.size(); ++m) {
            for (int back = 0; back < kLast; ++back) {
                reference.draw(camera_of(moves[m], back), items);
                right[m].push_back(made_small(reference.rgb()));
            }
        }
        // How much what is wrong changes from one picture to the next: that is what one sees as flicker.
        const auto flicker = [&](CardPainter& by, std::size_t m) {
            double sum = 0, part = 0;  // of all, and of what is above the horizon in the middle: wires and leaves in the street
            std::vector<std::uint8_t> before;
            by.forget_pictures();
            for (int back = 40; back >= 0; --back) {
                by.draw(camera_of(moves[m], back), items);
                if (back >= kLast) {
                    continue;
                }
                std::vector<std::uint8_t> now = by.rgb();
                for (std::size_t i = 0; back + 1 < kLast && i < now.size(); ++i) {
                    const double by_how_much = std::abs((now[i] - right[m][static_cast<std::size_t>(back)][i]) - (before[i] - right[m][static_cast<std::size_t>(back) + 1][i]));
                    sum += by_how_much;
                    const std::size_t x = i / 3 % kWidth, y = i / 3 / kWidth;
                    part += x >= 800 && x < 1600 && y < 500 ? by_how_much : 0;
                }
                before = std::move(now);
            }
            return std::format("{:5.2f} {:5.2f} |", sum / (kLast - 1) / (static_cast<double>(kWidth) * kHeight * 3), part / (kLast - 1) / (800.0 * 500 * 3));
        };
        std::println("flicker, in all and of wires and leaves: standing | turning | forward | sideways | slowly");
        const auto say = [&](const char* name, CardPainter& by) {
            std::print("flicker {:20}", name);
            for (std::size_t m = 0; m < moves.size(); ++m) {
                std::print(" {}", flicker(by, m));
            }
            std::println("");
        };
        say("1 sample", one_sample);
        say("4 samples", four_samples);
        for (const Try& one : tries) {
            smooth_knobs = one.knobs;
            say(one.name, painter);
        }
        for (const Try& one : tries) {
            std::print("{:26}", one.name);
            for (const char* move : {"standing", "turning", "forward", "sideways", "slowly"}) {
                const auto seen = [&](int back) {
                    Gaze gaze = last;
                    const std::string_view m = move;
                    const engine::Vec3 ahead = unit(last.forward);
                    const engine::Vec3 side = unit(engine::Vec3{-ahead.z, 0, ahead.x});
                    const float far = static_cast<float>(back) * 0.0717F;
                    if (m == "turning") {
                        gaze.forward = ahead + side * (static_cast<float>(back) * 0.0073F);
                    } else if (m == "slowly") {
                        gaze.forward = ahead + side * (static_cast<float>(back) * 0.0007F);
                    } else if (m == "forward") {
                        gaze.at.x -= ahead.x * far; gaze.at.y -= ahead.y * far; gaze.at.z -= ahead.z * far;
                    } else if (m == "sideways") {
                        gaze.at.x -= side.x * far; gaze.at.z -= side.z * far;
                    }
                    return camera_at(gaze);
                };
                smooth_knobs = one.knobs;
                std::vector<std::uint8_t> picture;
                for (const float mode : {0.0F, 1.0F}) {
                    painter.forget_pictures();
                    for (int back = 40; back >= 0; --back) {
                        smooth_knobs[0] = back == 0 ? mode : 0;
                        painter.draw(seen(back), items);
                    }
                    picture = painter.rgb();
                    if (mode == 0) {
                        const auto [x, y] = moved(picture, wanted);
                        std::print(" | {} {:.2f} {:.2f} ({:+.2f} {:+.2f})", move, apart(picture, wanted), sharpness(picture) / sharp, x, y);
                    } else {
                        double thrown = 0, cut = 0;
                        for (std::size_t i = 0; i < picture.size(); i += 3) {
                            thrown += picture[i] > 100 && picture[i + 1] < 100 ? 1 : 0;
                            cut += picture[i + 1] > 100 && picture[i] < 100 ? 1 : 0;
                        }
                        std::print(" {:3.1f} {:2.0f}", thrown * 100 / (kWidth * kHeight), cut * 100 / (kWidth * kHeight));
                    }
                }
            }
            std::println("");
        }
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
        if (std::getenv("WHY")) {
            return why(argv[1]);
        }
        return compare(argv[1], argv[2], argc > 3 ? static_cast<int>(numbers(argv[3]).at(0)) : 4);
    } catch (const std::exception& error) {
        std::println(stderr, "{}", error.what());
        return 1;
    }
}
