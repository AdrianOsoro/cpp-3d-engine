// Where the triangles of saved regions come from: engine_anatomy FILE...
// Each line builds the same meshes with one thing changed, so the difference is what that thing costs.
#include <algorithm>
#include <filesystem>
#include <functional>
#include <map>
#include <print>
#include <vector>

#include "engine/adapter/replica.hpp"
#include "engine/view/levels.hpp"

using namespace engine;

namespace {

std::string block_of(const std::string& state) {
    const auto colon = state.find(':') + 1;
    return state.substr(colon, state.find('[') - colon);
}

// Air that daylight does not reach without passing a wall, a window or a door becomes unknown, with all that stands in it:
// what is left is the city as it looks from outside.
Region without_rooms(const Region& region, const LookTable& table) {
    std::vector<bool> shut;  // stops the way: solid cubes, glass, doors
    for (std::size_t id = 0; id < region.names.size(); ++id) {
        const std::string name = block_of(region.names[id]);
        shut.push_back((table.traits(static_cast<CellId>(id)) & LookTable::kSolidCube) != 0 || name.contains("glass") || name.ends_with("door"));
    }
    const Box3 box = region.box();
    std::vector<Cells> cells(box.size());
    for (std::size_t i = 0; i < box.size(); ++i) {
        region.sections[i].unpack(cells[i]);
    }
    const Int3 low = box.low * kSectionEdge, high = (box.low + box.count) * kSectionEdge;
    std::vector<std::vector<bool>> reached(box.size(), std::vector<bool>(kSectionCells));
    std::vector<Int3> open;
    const auto reach = [&](Int3 p) {
        if (p.x < low.x || p.y < low.y || p.z < low.z || p.x >= high.x || p.y >= high.y || p.z >= high.z) {
            return;
        }
        const std::size_t section = box.index(floor_div(p, kSectionEdge)), cell = cell_index(p.x & 31, p.y & 31, p.z & 31);
        const CellId id = cells[section][cell];
        if (!reached[section][cell] && id != kUnknown && !shut[id]) {
            reached[section][cell] = true;
            open.push_back(p);
        }
    };
    for (int z = low.z; z < high.z; ++z) {
        for (int x = low.x; x < high.x; ++x) {
            reach({x, high.y - 1, z});
        }
    }
    while (!open.empty()) {
        const Int3 p = open.back();
        open.pop_back();
        for (const Int3 step : {Int3{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}) {
            reach(p + step);
        }
    }
    Region out = region;
    for (std::size_t i = 0; i < box.size(); ++i) {
        for (std::size_t cell = 0; cell < kSectionCells; ++cell) {
            const CellId id = cells[i][cell];
            if (!reached[i][cell] && id != kUnknown && !shut[id]) {
                cells[i][cell] = kUnknown;
            }
        }
        out.sections[i] = PackedSection::pack(cells[i]);
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    replica::Appearance appearance(std::filesystem::path(PROJECT_DIR) / "config/block_colours.txt");
    Jobs jobs;
    for (int i = 1; i < argc; ++i) {
        const Region region = load_region(argv[i]);
        const std::vector<Look> looks = appearance.looks_of(region.names);
        const auto triangles = [&](const Region& what, const std::function<void(Look&, const std::string&)>& change) {
            std::vector<Look> changed = looks;
            for (std::size_t id = 0; id < changed.size(); ++id) {
                change(changed[id], block_of(region.names[id]));
            }
            const LookTable near(changed), far(far_looks(changed));
            const Levels levels(what, near, far, jobs);
            std::size_t sum = 0;
            for (const Mesh& mesh : levels.level(0).meshes) {
                sum += 2 * mesh.rectangles();
            }
            return sum;
        };
        const auto as_it_is = [](Look&, const std::string&) {};
        const auto one_material = [](Look& look, const std::string&) { look.material.fill(0); };
        const auto no_shapes = [](Look& look, const std::string&) { look.empty = look.empty || !look.boxes.empty(); };
        const std::size_t all = triangles(region, as_it_is);
        const auto say = [&](std::string_view what, std::size_t count) {
            std::println("  {:<58} {:9} triangles, {:5.1f} %", what, count, 100.0 * static_cast<double>(count) / static_cast<double>(all));
        };
        std::println("{}", argv[i]);
        say("as it is", all);
        say("cubes only (no stairs, slabs, panes, fences ...)", triangles(region, no_shapes));
        say("all of one material (how much the mix of blocks costs)", triangles(region, one_material));
        const Region outside = without_rooms(region, LookTable(looks));
        say("without closed rooms", triangles(outside, as_it_is));
        say("without closed rooms, cubes only", triangles(outside, no_shapes));
        say("without closed rooms, all of one material", triangles(outside, one_material));

        // How large the rectangles are, and which colours they have.
        const LookTable near(looks), far(far_looks(looks));
        std::map<std::pair<bool, bool>, std::size_t> by_size;
        std::map<std::uint16_t, std::size_t> by_material;
        const Levels levels(region, near, far, jobs);
        for (const Mesh& mesh : levels.level(0).meshes) {
            for (std::size_t v = 0; v < mesh.starts[kLayers]; v += 4) {
                const Vertex a = mesh.vertices[v], c = mesh.vertices[v + 2];
                const int area = std::max(1, std::abs(a.x() - c.x())) * std::max(1, std::abs(a.y() - c.y())) * std::max(1, std::abs(a.z() - c.z()));
                by_size[{area < 256, area == 256}] += 2;
                by_material[a.material()] += 2;
            }
        }
        say("rectangles smaller than one block's side", by_size[{true, false}]);
        say("exactly one block's side", by_size[{false, true}]);
        say("larger", by_size[{false, false}]);
        std::vector<std::pair<std::size_t, std::string>> dearest;
        for (const auto& [material, count] : by_material) {
            std::string users;
            for (std::size_t id = 0; id < looks.size() && users.size() < 60; ++id) {
                const std::string name = block_of(region.names[id]);
                if (!looks[id].empty && std::ranges::contains(looks[id].material, material) && !users.contains(name)) {
                    users += name + " ";
                }
            }
            dearest.emplace_back(count, users);
        }
        std::ranges::sort(dearest, std::ranges::greater{});
        for (std::size_t n = 0; n < std::min<std::size_t>(14, dearest.size()); ++n) {
            say("  " + dearest[n].second.substr(0, 55), dearest[n].first);
        }
    }
}
