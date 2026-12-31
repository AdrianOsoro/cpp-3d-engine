// How long the graphics card needs for a picture of saved regions: engine_card_bench FOLDER WIDTH,HEIGHT,SAMPLES,VIEW [PICTURES_FOLDER] [--shares]
// --shares: also with fewer pixels, enlarged in each way, and how far that is from the picture with all pixels.
// With 1 sample it also compares each picture with the software painter's, which draws the same meshes.
// Nothing appears on the desktop. SDL has no clock on the card itself, so two times are taken:
//   alone: a picture is asked for and waited for. This is what the player waits for at least, the way there and back included.
//   in a row: as many as possible one after another, divided by their number. This is what frames a second depend on.
#include <algorithm>
#include <filesystem>
#include <format>
#include <optional>
#include <print>
#include <stdexcept>
#include <thread>

#include "engine/adapter/replica.hpp"
#include "engine/base/timing.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/draw/software_painter.hpp"
#include "engine/tools/arguments.hpp"
#include "engine/view/world_loader.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

// Hands every mesh to both painters, so that they draw the very same world.
class Both : public Painter {
public:
    Both(Painter& first, Painter* second) : first_(first), second_(second) {}
    void use_materials(std::span<const Material> materials) override {
        first_.use_materials(materials);
        if (second_ != nullptr) {
            second_->use_materials(materials);
        }
    }
    MeshHandle keep(const Mesh& mesh) override {
        const MeshHandle handle = first_.keep(mesh);
        if (second_ != nullptr && second_->keep(mesh) != handle) {
            throw std::logic_error("the painters count their meshes differently");
        }
        return handle;
    }
    void forget(MeshHandle mesh) override {
        first_.forget(mesh);
        if (second_ != nullptr) {
            second_->forget(mesh);
        }
    }
    void draw(const Camera&, std::span<const DrawItem>) override {}

private:
    Painter& first_;
    Painter* second_;
};

void compare(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b, std::string_view what) {
    double sum = 0;
    std::size_t far_off = 0;
    for (std::size_t i = 0; i < a.size(); i += 3) {
        int most = 0;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const int gap = std::abs(a[i + channel] - b[i + channel]);
            sum += gap;
            most = std::max(most, gap);
        }
        far_off += most > 40 ? 1 : 0;
    }
    std::println("{:14} against {}: mean difference {:.2f} of 255, {:.2f} % of the pixels more than 40 off", "", what, sum / static_cast<double>(a.size()), 300.0 * static_cast<double>(far_off) / static_cast<double>(a.size()));
}

}  // namespace

int main(int argc, char** argv) {
    // NOLINTNEXTLINE(clang-analyzer-security.ArrayBound): argc is as many as there are
    const bool shares = argc > 1 && std::string_view(argv[argc - 1]) == "--shares";
    argc -= shares ? 1 : 0;
    if (argc < 3) {
        std::println(stderr, "engine_card_bench FOLDER WIDTH,HEIGHT,SAMPLES,VIEW [PICTURES_FOLDER] [--shares]");
        return 2;
    }
    const std::vector<double> how = tools::numbers(argv[2]);
    const int width = static_cast<int>(how.at(0)), height = static_cast<int>(how.at(1)), samples = static_cast<int>(how.at(2));
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why);
    if (!card) {
        std::println(stderr, "{}", why);
        return 1;
    }
    std::println("{}; {} x {}, {} samples", card->name(), width, height, samples);
    struct View {
        const char* name;
        Place from, to;
    };
    const std::vector<View> views{{"street", {-60, 12, 120}, {40, 14, -60}}, {"overview", {-60, 40, 120}, {40, 20, -60}}, {"far", {-480, 180, 480}, {200, 0, -200}}, {"straight down", {0, 300, 0}, {1, 0, -1}}};
    Jobs jobs;
    for (const View& view : views) {
        CardPainter painter(*card, width, height, samples);
        replica::RegionFolder world(argv[1], std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
        Errands errands(std::max(3U, std::thread::hardware_concurrency()) - 2);
        LoadRules rules;
        rules.view = how.at(3);
        std::optional<SoftwarePainter> software;
        if (samples == 1) {
            software.emplace(width, height, jobs);
        }
        Both both(painter, software ? &*software : nullptr);
        WorldLoader loader(world, both, errands, rules);
        const Camera camera = Camera::looking(view.from, view.to, 80, width, height);
        std::vector<DrawItem> items;
        do {
            loader.update(view.from, {});
            loader.choose(camera, items);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (items.empty() || !loader.state().all_there());
        const auto many = [&](int count, bool wait) {
            const Stopwatch watch;
            for (int i = 0; i < count; ++i) {
                painter.draw(camera, items);
                if (wait) {
                    card->wait();
                }
            }
            card->wait();
            return watch.milliseconds() / count;
        };
        many(20, true);
        std::vector<double> alone;
        alone.reserve(100);
        for (int i = 0; i < 100; ++i) {
            alone.push_back(many(1, true));
        }
        std::ranges::sort(alone);
        double asking = 1e9;
        for (int i = 0; i < 20; ++i) {
            const Stopwatch watch;
            painter.draw(camera, items);
            asking = std::min(asking, watch.milliseconds());
            card->wait();
        }
        const CardNumbers& n = painter.numbers();
        std::println("{:14} alone {:.2f} ms (99 % under {:.2f}), in a row {:.2f} ms, of it {:.2f} ms for the processor; {:.2f} million triangles, {} sections, {} commands, {} calls; {:.0f} MB of meshes in {:.0f} MB", view.name,
                     alone[50], alone[98], many(100, false), asking, static_cast<double>(n.triangles) / 1e6, n.sections, n.commands, n.calls, static_cast<double>(n.mesh_bytes) / 1e6,
                     static_cast<double>(n.reserved_bytes) / 1e6);
        if (software) {
            software->draw(camera, items);
            compare(painter.rgb(), software->rgb(), "the software painter");
        }
        if (argc > 3) {
            std::filesystem::create_directories(argv[3]);
            write_png(std::filesystem::path(argv[3]) / std::format("{}.png", view.name), width, height, painter.rgb());
            if (software) {
                write_png(std::filesystem::path(argv[3]) / std::format("{} software.png", view.name), width, height, software->rgb());
            }
        }
        if (shares) {
            const std::vector<std::uint8_t> full = painter.rgb();
            struct Way {
                double share;
                Enlarge how;
                double best = 1e9;
            };
            std::vector<Way> ways{{1, Enlarge::fsr1}};
            for (const double share : {0.77, 0.67, 0.5}) {
                ways.push_back({share, Enlarge::linear});
                ways.push_back({share, Enlarge::fsr1});
            }
            // In turns, and the best of them: whatever else the computer does then meets all alike.
            for (int turn = 0; turn < 6; ++turn) {
                for (Way& way : ways) {
                    painter.draw_share(way.share, way.how);
                    many(5, true);
                    way.best = std::min(way.best, many(40, false));
                }
            }
            for (const Way& way : ways) {
                const char* const name = way.how == Enlarge::fsr1 ? "FSR 1" : "linear";
                painter.draw_share(way.share, way.how);
                painter.draw(camera, items);
                const std::vector<std::uint8_t> picture = painter.rgb();
                std::println("{:14} {:3.0f} % {:6} {:.2f} ms in a row", "", way.share * 100, way.share < 1 ? name : "", way.best);
                if (way.share < 1) {
                    compare(picture, full, "all pixels");
                    if (argc > 3) {
                        write_png(std::filesystem::path(argv[3]) / std::format("{} {:.0f} {}.png", view.name, way.share * 100, name), width, height, picture);
                    }
                }
            }
        }
    }
}
