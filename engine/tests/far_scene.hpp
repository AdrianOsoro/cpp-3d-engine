// One and the same land, in the middle of the world or anywhere else: what differs between two pictures of it is a fault. All of it
// glows, because the light gives each cell of the world a shade of its own, and those differ from place to place on purpose.
#pragma once

#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "engine/tests/check.hpp"
#include "engine/view/world_loader.hpp"

namespace far_scene {

using namespace engine;

// How far east and south. All levels of detail begin anew at each multiple of 16384 m, so the coarse ones look alike too.
//   409,600 m      as far as Victoria reaches
//   16,777,216 m   from here on a float cannot even count metres
//   1,073,741,824 m   half of what fits into the numbers of the cells
inline constexpr std::array kAway{409'600, -409'600, 16'777'216, 1'073'741'824};

class Land : public WorldSource {
public:
    explicit Land(Int3 moved) : moved_(moved) {}
    std::optional<Region> load(int x, int z) override {
        const Int3 low{x * 512, -32, z * 512};
        if (const Int3 here = low - moved_; std::abs(here.x) > 1024 || std::abs(here.z) > 1024) {
            return std::nullopt;
        }
        // Making one takes long, and it is the same everywhere: only its place differs.
        static std::map<std::pair<int, int>, Region> made;
        Region& region = made[{low.x - moved_.x, low.z - moved_.z}];
        const bool is_new = region.sections.empty();
        region.low = low;
        region.high = low + Int3{512, 96, 512};
        region.names = {"nothing", "stone", "grass", "lamp"};
        const Box3 box = region.box();
        for (std::size_t i = 0; is_new && i < box.size(); ++i) {
            const Int3 corner = box.place(i) * kSectionEdge - moved_;
            Cells cells;
            for (int cz = 0; cz < 32; ++cz) {
                for (int cx = 0; cx < 32; ++cx) {
                    const int px = corner.x + cx, pz = corner.z + cz;
                    const int ground = static_cast<int>(8 * std::sin(px * 0.04) * std::cos(pz * 0.05));
                    const bool tower = (px & 63) >= 20 && (px & 63) < 28 && (pz & 63) >= 20 && (pz & 63) < 28;
                    for (int cy = 0; cy < 32; ++cy) {
                        const int y = corner.y + cy;
                        cells[cell_index(cx, cy, cz)] = static_cast<CellId>(y < -32 ? 0 : y < ground ? 1 : y == ground ? 2 : tower && y < 40 ? 1 + (y & 1) * 2 : 0);
                    }
                }
            }
            region.sections.push_back(PackedSection::pack(cells));
        }
        return region;
    }
    std::vector<Look> looks_of(std::span<const std::string> names) override {
        std::vector<Look> out(names.size());
        for (std::size_t i = 0; i < names.size(); ++i) {
            const auto kind = static_cast<std::uint16_t>(names[i] == "nothing" ? 0 : names[i] == "stone" ? 1 : names[i] == "grass" ? 2 : 3);
            out[i].empty = kind == 0;
            out[i].body = kind;
            out[i].material.fill(kind);
        }
        return out;
    }
    std::vector<Material> materials() override {
        return {{}, {0.3F, 0.3F, 0.35F, 1, true}, {0.1F, 0.5F, 0.1F, 1, true}, {1, 0.7F, 0.2F, 1, true}};
    }

private:
    Int3 moved_;
};

struct View {
    const char* name;
    Place from, to;
};
inline const std::array kViews{View{"street", {40.3, 11.7, 50.1}, {24, 12, 24}}, View{"above", {10.6, 90, 10.2}, {140, 0, 150}}, View{"wide", {-3.7, 45.3, 4.4}, {500, -20, 420}}};

inline Place moved(Place p, Int3 by) { return {p.x + by.x, p.y + by.y, p.z + by.z}; }

struct Picture {
    std::size_t sections = 0;
    std::vector<std::uint8_t> rgb;
};
// All views of the land that lies so far away, as `painter` draws them. Everything is loaded on this thread.
template <typename AnyPainter>
std::vector<Picture> pictures(AnyPainter& painter, int width, int height, Int3 by, std::span<const View> views = kViews) {
    Land land(by);
    Errands errands(0);
    LoadRules rules;
    rules.full_detail = 64;
    rules.view = 500;
    WorldLoader loader(land, painter, errands, rules);
    std::vector<Picture> out;
    for (const View& view : views) {
        const Camera camera = Camera::looking(moved(view.from, by), moved(view.to, by), 75, width, height);
        const auto is_all_there = [&] { return loader.state().under_way == 0 && loader.state().late == 0; };
        for (int frame = 0; frame < 3000 && (frame < 10 || !is_all_there()); ++frame) {
            loader.update(camera.eye, {});
            while (errands.run_one()) {
            }
        }
        CHECK(is_all_there() && loader.state().problems.empty() && loader.state().gaps == 0);
        std::vector<DrawItem> items;
        loader.choose(camera, items);
        CHECK(!items.empty());
        painter.draw(camera, items);
        const auto rgb = painter.rgb();
        out.push_back({items.size(), {rgb.begin(), rgb.end()}});
    }
    return out;
}

// How many pixels differ in more than what rounding may do.
inline std::size_t different(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
    CHECK(a.size() == b.size());
    std::size_t out = 0;
    for (std::size_t i = 0; i < a.size(); i += 3) {
        out += std::abs(a[i] - b[i]) > 2 || std::abs(a[i + 1] - b[i + 1]) > 2 || std::abs(a[i + 2] - b[i + 2]) > 2 ? 1 : 0;
    }
    return out;
}

}  // namespace far_scene
