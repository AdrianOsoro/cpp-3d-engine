// Meshes of cells (voxel/mesh.hpp) as the card wants them: a rectangle in 16 bytes, and beside them how the light falls on their corners. Where they lie on
// the card is up to mesh_store.cpp, which does not know what they are.
#include <algorithm>
#include <cstring>

#include "engine/base/must.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/card/surroundings.hpp"
#include "engine/card/view_state.hpp"
#include "engine/voxel/mesh.hpp"

namespace engine {

namespace {

struct Rectangle {  // see rectangles.glsl
    std::uint32_t place = 0, look = 0, size = 0, cells = 0;
};
static_assert(sizeof(Rectangle) == 16);
constexpr std::uint32_t kRectangle = sizeof(Rectangle);
constexpr std::uint32_t kLayer = ShadingCells::kLayer * 4 / kRectangle;  // as many rectangles as a layer of shading cells takes
static_assert(kLayer == 10 && ShadingCells::kLayer * 4 % kRectangle == 0);  // corners.glsl counts on it
constexpr std::uint32_t kNoCells = 0xffffffff;


int along(const Vertex& v, int axis) { return axis == 0 ? v.x() : axis == 1 ? v.y() : v.z(); }

// The first corner is the lowest and the third the highest, whichever way the four go round.
Rectangle to_rectangle(const Vertex* corners, std::uint32_t cells) {
    const Side side = corners[0].side();
    const auto size = [&](int axis) { return static_cast<std::uint32_t>(along(corners[2], axis) - along(corners[0], axis) - 1); };
    return {corners[0].place, corners[0].look, size(u_axis_of(side)) | size(v_axis_of(side)) << 9, cells};
}

Vec3 place_of(const Vertex& v) { return {static_cast<float>(v.x()), static_cast<float>(v.y()), static_cast<float>(v.z())}; }

void take_in(CardParts::Panes& all, Vec3 low, Vec3 high) {
    if (all.count++ == 0) {
        all.low = low, all.high = high;
    }
    all.low = {std::min(all.low.x, low.x), std::min(all.low.y, low.y), std::min(all.low.z, low.z)};
    all.high = {std::max(all.high.x, high.x), std::max(all.high.y, high.y), std::max(all.high.z, high.z)};
}

// Glass by side, and for each side by plane: what stands between two windows of one section is then drawn between them. A side with many planes, as the edges of
// many small panes have, stays one, or there would be a command for each.
std::vector<CardParts::Panes> sort_glass(std::span<const Vertex> corners, std::vector<const Vertex*>& sorted, std::uint32_t first) {
    constexpr int kMostPlanes = 4;
    const auto plane = [](const Vertex* v) { return along(*v, axis_of(v->side())); };
    sorted.clear();
    for (std::size_t i = 0; i < corners.size(); i += 4) {
        sorted.push_back(&corners[i]);
    }
    std::ranges::stable_sort(sorted, {}, [&](const Vertex* v) { return std::pair(v->side(), plane(v)); });
    std::vector<CardParts::Panes> glass;
    for (auto from = sorted.begin(); from != sorted.end();) {
        const Side side = (*from)->side();
        const auto to = std::find_if(from, sorted.end(), [&](const Vertex* v) { return v->side() != side; });
        int planes = 1;
        for (auto i = from + 1; i != to; ++i) {
            planes += plane(*i) != plane(i[-1]) ? 1 : 0;
        }
        for (auto i = from; i != to; ++i) {
            if (i == from || (planes <= kMostPlanes && plane(*i) != plane(i[-1]))) {
                glass.push_back({.side = side, .first = first + static_cast<std::uint32_t>(i - sorted.begin()), .count = 0, .low = {}, .high = {}});
            }
            take_in(glass.back(), place_of((*i)[0]), place_of((*i)[2]));
        }
        from = to;
    }
    return glass;
}

}  // namespace

void CardPainter::use_materials(std::span<const Material> materials) {
    std::vector<std::array<float, 4>> list;
    list.reserve(2 * materials.size());
    for (const Material& m : materials) {
        list.push_back({m.red, m.green, m.blue, m.water > 0 ? -static_cast<float>(m.water) : m.opacity + (m.glows ? 2.0F : 0.0F)});
        list.push_back({m.rough, m.metal, static_cast<float>(m.pattern), 0});
    }
    if (!list.empty()) {
        ++parts_->changes;
        parts_->materials = filled(parts_->device, "materials", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, std::as_bytes(std::span(list)));
    }
}

MeshHandle CardPainter::keep(const Mesh& mesh) {
    CardParts& p = *parts_;
    CardParts::Kept kept;
    thread_local std::vector<const Vertex*> glass;
    kept.glass = sort_glass(mesh.layer(Layer::see_through), glass, static_cast<std::uint32_t>(mesh.layer(Layer::solid).size() + mesh.layer(Layer::cut_out).size()) / 4);
    const std::span<const Vertex> water = mesh.layer(Layer::water);
    for (std::size_t i = 0; i < water.size(); i += 4) {
        take_in(kept.water, place_of(water[i]), place_of(water[i + 2]));
    }
    const auto each = [&](auto what) {
        const auto part = [&](std::span<const Vertex> corners, std::size_t to, bool by_side) {
            for (std::size_t i = 0; i < corners.size(); i += 4) {
                what(to + (by_side ? index_of(corners[i].side()) : 0), corners.data() + i);
            }
        };
        part(mesh.layer(Layer::solid), CardParts::kSolid, true);
        part(mesh.layer(Layer::cut_out), CardParts::kCutOut, true);
        for (const Vertex* const pane : glass) {
            what(CardParts::kGlass, pane);
        }
        part(mesh.layer(Layer::water), CardParts::kWater, false);
        for (const Side side : kSides) {
            part(mesh.skirt(side), CardParts::kSkirts + index_of(side), false);
        }
    };
    // Count each part first; then every rectangle can go straight to its place.
    std::array<std::uint32_t, CardParts::kMeshParts> next{};
    each([&](std::size_t part, const Vertex*) { ++next[part]; });
    for (std::size_t i = 0; i < CardParts::kMeshParts; ++i) {
        kept.starts[i + 1] = kept.starts[i] + next[i];
        next[i] = kept.starts[i];
    }
    if (const std::uint32_t count = kept.starts.back(); count > 0) {
        p.index_up_to(count);
        // Memory shared with the card is quick to write from front to back, but slow to jump about in: so sort beside it.
        thread_local std::vector<Rectangle> sorted;
        sorted.resize(count);
        const std::span<const std::uint32_t> cells = mesh.shading.words();
        kept.taken = count + static_cast<std::uint32_t>(cells.size_bytes()) / kRectangle;
        p.find_room(kept, kept.taken);
        try {
            // Where y = -1 would be. If that is before the buffer's start, it comes out right again when the card adds y.
            const std::uint32_t lowest_cells = cells.empty() ? kNoCells : kept.first + count - static_cast<std::uint32_t>(mesh.shading.low() + 1) * kLayer;
            each([&](std::size_t part, const Vertex* corners) { sorted[next[part]++] = to_rectangle(corners, lowest_cells); });
            for (std::uint32_t done = 0; done < count;) {
                const std::uint32_t now = std::min(count - done, CardParts::kStaging / kRectangle);
                std::memcpy(p.stage(kept.block, (kept.first + done) * kRectangle, now * kRectangle), sorted.data() + done, std::size_t{now} * kRectangle);
                done += now;
            }
            if (!cells.empty()) {
                std::memcpy(p.stage(kept.block, (kept.first + count) * kRectangle, static_cast<std::uint32_t>(cells.size_bytes())), cells.data(), cells.size_bytes());
            }
            ++p.changes;
            return p.kept.add(kept);
        } catch (...) {  // nobody would have a handle with which to give the room back
            p.give_back(kept);
            throw;
        }
    }
    return p.kept.add(kept);
}

// The card may still be drawing pictures with this mesh. That is safe: it does everything in the order in which it was
// asked, so whatever is written to this place later waits for them. And SDL keeps a buffer that is let go until the last
// picture that uses it is finished.
void CardPainter::forget(MeshHandle mesh) {
    CardParts& p = *parts_;
    const CardParts::Kept* const found = p.kept.find(mesh);
    if (!ENGINE_SHOULD(found != nullptr)) {
        return;  // a second time: its place may belong to another mesh by now
    }
    p.give_back(*found);
    p.kept.remove(mesh);
}

}  // namespace engine
