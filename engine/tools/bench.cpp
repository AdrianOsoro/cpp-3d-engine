// Times and sizes for saved regions: engine_bench FILE...   (made by engine_export)
#include <array>
#include <filesystem>
#include <memory>
#include <print>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/base/timing.hpp"
#include "engine/tools/arguments.hpp"
#include "engine/view/levels.hpp"

using namespace engine;

namespace {

// The way one would write it first: ask for every cell's six neighbours, and make a rectangle for each side that shows.
// Only for whole cubes, so it does less than the Mesher.
std::size_t simple_way(const LookTable& looks, const Region& region) {
    const Box3 box = region.box();
    std::vector<Cells> all(box.size());
    for (std::size_t i = 0; i < box.size(); ++i) {
        region.sections[i].unpack(all[i]);
    }
    const auto at = [&](Int3 p) {
        const Int3 section = floor_div(p, kSectionEdge);
        return box.contains(section) ? all[box.index(section)][cell_index(p.x & 31, p.y & 31, p.z & 31)] : kUnknown;
    };
    std::vector<Vertex> vertices;
    constexpr std::array<Int3, 6> kSteps{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
    const Int3 low = box.low * kSectionEdge, high = (box.low + box.count) * kSectionEdge;
    for (int y = low.y; y < high.y; ++y) {
        for (int z = low.z; z < high.z; ++z) {
            for (int x = low.x; x < high.x; ++x) {
                const CellId id = at({x, y, z});
                if ((looks.traits(id) & (LookTable::kSolidCube | LookTable::kOtherCube)) == 0) {
                    continue;
                }
                for (const Side side : kSides) {
                    if ((looks.traits(at(Int3{x, y, z} + kSteps[index_of(side)])) & LookTable::hides(opposite(side))) == 0) {
                        vertices.insert(vertices.end(), 4, Vertex{static_cast<std::uint32_t>((x & 31) | (y & 31) << 10 | (z & 31) << 20), looks.face_key(id, side)});
                    }
                }
            }
        }
    }
    return vertices.size() / 4;
}

struct Size {
    std::size_t sections = 0, rectangles = 0, skirts = 0;
};
Size size_of(const Levels::Level& level) {
    Size size;
    for (const Mesh& mesh : level.meshes) {
        size.sections += mesh.empty() ? 0 : 1;
        size.rectangles += mesh.rectangles();
        size.skirts += mesh.vertices.size() / 4 - mesh.rectangles();
    }
    return size;
}

double megabytes(std::size_t bytes) { return static_cast<double>(bytes) / 1e6; }

}  // namespace

int main(int argc, char** argv) {
    replica::Appearance appearance(std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    Jobs all, one(1);
    for (int i = 1; i < argc; ++i) {
        const RegionFile file(argv[i]);
        const Region region = file.everything();
        std::size_t packed = 0, with_bytes = 0;
        for (const PackedSection& section : region.sections) {
            packed += section.bytes().size();
            with_bytes += section.same_everywhere() ? 0 : 1;
        }
        std::println("{}: {} sections, {} not all the same; {:.2f} MB packed, {:.0f} MB as plain cells", argv[i], region.sections.size(), with_bytes, megabytes(packed),
                     megabytes(region.sections.size() * sizeof(Cells)));
        const double open = tools::best_ms(5, [&] { RegionFile{argv[i]}; });
        const auto each = [&](auto use) {
            for (std::size_t s = 0; s < region.sections.size(); ++s) {
                if (!region.sections[s].same_everywhere()) {
                    use(s);
                }
            }
        };
        static Cells cells;
        const double read = tools::best_ms(5, [&] { each([&](std::size_t s) { file.section(file.box().place(s)); }); });
        const double unpack = tools::best_ms(5, [&] { each([&](std::size_t s) { region.sections[s].unpack(cells); }); });
        const double sections = static_cast<double>(with_bytes);
        std::println("  open the file {:.2f} ms; one section: read and check {:.1f} us, unpack {:.1f} us", open, read * 1000 / sections, unpack * 1000 / sections);

        const std::vector<Look> looks = appearance.looks_of(region.names);
        std::unique_ptr<LookTable> near, far;
        const double tables = tools::best_ms(1, [&] {
            near = std::make_unique<LookTable>(looks);
            far = std::make_unique<LookTable>(far_looks(looks));
        });
        std::size_t simple = 0;
        const double slow = tools::best_ms(2, [&] { simple = simple_way(*near, region); });
        std::println("  simple way, cubes only, 1 thread: {:7.1f} ms, {} rectangles, {:.1f} MB", slow, simple, megabytes(simple * 4 * sizeof(Vertex)));
        std::unique_ptr<Levels> levels;
        const double alone = tools::best_ms(3, [&] { levels = std::make_unique<Levels>(region, *near, *far, one); });
        const double together = tools::best_ms(5, [&] { levels = std::make_unique<Levels>(region, *near, *far, all); });
        std::println("  all five levels: {:.1f} ms with 1 thread, {:.1f} ms with {}; tables of {} looks {:.1f} ms", alone, together, all.threads(), looks.size(), tables);
        const double halved = tools::best_ms(10, [&] {
            LevelCells cells_of = finest_level(region);
            for (int level = 1; level < kLevels; ++level) {
                cells_of = coarser_level(cells_of, *far);
            }
        });
        std::println("    of that the cells of the four coarser ones: {:.2f} ms with 1 thread", halved);
        for (int level = 0; level < kLevels; ++level) {
            const Size size = size_of(levels->level(level));
            std::println("    level {} ({:2} m): {:5} meshes, {:8} triangles, {:6.2f} MB, and {:7} triangles of skirts, {:5.2f} MB", level, 1 << level, size.sections, 2 * size.rectangles,
                         megabytes(size.rectangles * 4 * sizeof(Vertex)), 2 * size.skirts, megabytes(size.skirts * 4 * sizeof(Vertex)));
        }
        if (levels->level(0).meshes.size() == region.sections.size()) {
            Mesher mesher;
            std::size_t busiest = 0;
            for (std::size_t s = 0; s < region.sections.size(); ++s) {
                busiest = levels->level(0).meshes[s].vertices.size() > levels->level(0).meshes[busiest].vertices.size() ? s : busiest;
            }
            region.sections[busiest].unpack(cells);
            const double ms = tools::best_ms(200, [&] { mesher.build(*near, cells, {}); });
            std::println("  the busiest section ({} triangles) takes {:.0f} us", levels->level(0).meshes[busiest].rectangles() * 2, ms * 1000);
        }
    }
}
