// Draws saved regions without a graphics card:
//   engine_look FILE,FILE... WIDTH,HEIGHT,FULL_DETAIL EYE_X,Y,Z,TO_X,Y,Z PICTURE.png [EYE... PICTURE.png]...
// FULL_DETAIL is how many metres round the eye are drawn at level 0; 0 draws everything so. Heights count from sea level.
#include <filesystem>
#include <print>
#include <string_view>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/base/timing.hpp"
#include "engine/draw/software_painter.hpp"
#include "engine/tools/arguments.hpp"
#include "engine/view/levels.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

constexpr int kFiner = 2;  // drawn twice as large and then averaged, so that edges are smooth

std::vector<std::uint8_t> averaged(const SoftwarePainter& painter) {
    const auto wide = static_cast<std::size_t>(painter.width()), width = wide / kFiner, height = static_cast<std::size_t>(painter.height()) / kFiner;
    std::vector<std::uint8_t> out;
    for (std::size_t i = 0; i < width * height * 3; ++i) {
        const std::size_t x = i / 3 % width * kFiner, y = i / 3 / width * kFiner, channel = i % 3;
        unsigned sum = 0;
        for (std::size_t part = 0; part < kFiner * kFiner; ++part) {
            sum += painter.rgb()[((y + part / kFiner) * wide + x + part % kFiner) * 3 + channel];
        }
        out.push_back(static_cast<std::uint8_t>(sum / (kFiner * kFiner)));
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5 || argc % 2 == 0) {
        std::println(stderr, "engine_look FILE,FILE... WIDTH,HEIGHT,FULL_DETAIL EYE_X,Y,Z,TO_X,Y,Z PICTURE.png ...");
        return 2;
    }
    Jobs jobs;
    Stopwatch watch;
    std::vector<Region> regions;
    for (std::string_view files = argv[1]; !files.empty();) {
        const std::string_view file = files.substr(0, files.find(','));
        regions.push_back(load_region(file));
        files.remove_prefix(std::min(files.size(), file.size() + 1));
    }
    const Region world = join_regions(regions);
    std::println("{} regions loaded in {:.0f} ms", regions.size(), watch.milliseconds());
    watch.restart();
    replica::Appearance appearance(std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    const std::vector<Look> looks = appearance.looks_of(world.names);
    const LookTable near(looks), far(far_looks(looks));
    const Levels levels(world, near, far, jobs);
    std::println("meshes of five levels in {:.0f} ms", watch.milliseconds());

    const std::vector<double> size = tools::numbers(argv[2]);
    const int width = static_cast<int>(size.at(0)), height = static_cast<int>(size.at(1));
    SoftwarePainter painter(width * kFiner, height * kFiner, jobs);
    painter.use_materials(appearance.materials());
    std::vector<std::vector<MeshHandle>> handles(kLevels);
    for (int i = 0; i < kLevels; ++i) {
        for (const Mesh& mesh : levels.level(i).meshes) {
            handles[static_cast<std::size_t>(i)].push_back(painter.keep(mesh));
        }
    }
    for (int i = 3; i + 1 < argc; i += 2) {
        const std::vector<double> n = tools::numbers(argv[i]);
        const Camera camera = Camera::looking({n.at(0), n.at(1), n.at(2)}, {n.at(3), n.at(4), n.at(5)}, 70, width, height);
        ChooseRules rules{size.at(2) > 0 ? size.at(2) : 1e9, true};
        std::vector<Chosen> chosen;
        rules.leave_out_unseen = false;
        choose_sections(levels, camera, rules, chosen);
        const std::size_t all = chosen.size();
        rules.leave_out_unseen = true;
        watch.restart();
        choose_sections(levels, camera, rules, chosen);
        const double choosing = watch.milliseconds();
        std::vector<DrawItem> items;
        std::array<int, kLevels> used{};
        std::size_t triangles = 0;
        for (const Chosen& c : chosen) {
            const Levels::Level& level = levels.level(c.level);
            const std::size_t at = level.cells.box.index(c.section);
            const double edge = kSectionEdge << c.level;
            items.push_back({handles[static_cast<std::size_t>(c.level)][at], {c.section.x * edge, c.section.y * edge, c.section.z * edge}, static_cast<float>(1 << c.level), c.skirts});
            ++used[static_cast<std::size_t>(c.level)];
            triangles += 2 * level.meshes[at].rectangles();
            for (const Side side : kSides) {
                triangles += (c.skirts >> index_of(side) & 1) != 0 ? level.meshes[at].skirt(side).size() / 2 : 0;
            }
        }
        watch.restart();
        painter.draw(camera, items);
        std::println("{}: chosen in {:.2f} ms: {} of {} sections in view, by level {} {} {} {} {}; {} triangles, {} of them facing the eye; drawn in {:.0f} ms", argv[i + 1], choosing, chosen.size(), all,
                     used[0], used[1], used[2], used[3], used[4], triangles, 2 * painter.faces_in_picture(), watch.milliseconds());
        write_png(argv[i + 1], width, height, averaged(painter));
    }
}
