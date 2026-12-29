// The shadows of the sun as the graphics card draws them, against rays that are followed cell by cell through a small world.
// Each pixel is asked: does the sun reach what it shows? So a shadow in the wrong place, light under a wall and dark specks
// on a lit face are all found. Nothing appears on the desktop.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <optional>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/view/levels.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 270;
constexpr Int3 kFar{204800, 0, -102400};  // where floats would shake
constexpr int kEdge = 128;

enum : CellId { nothing, stone, glass, leaves };
const std::vector<Material> kMaterials{{}, {0.3F, 0.3F, 0.3F}, {0.2F, 0.3F, 0.5F, 0.4F}, {0.05F, 0.2F, 0.04F}};

// Everything in cells from kFar: a floor with a step, a tower, a thin wall, a roof on posts, a pane of glass and a tree.
CellId cell(Int3 p, bool casters) {
    const auto in = [&](Int3 low, Int3 high) { return p.x >= low.x && p.x < high.x && p.y >= low.y && p.y < high.y && p.z >= low.z && p.z < high.z; };
    if (p.y < 0 || in({80, 0, 0}, {kEdge, 2, kEdge})) {
        return stone;
    }
    if (!casters) {
        return nothing;
    }
    if (in({40, 0, 60}, {48, 40, 68}) || in({60, 0, 40}, {61, 4, 76}) || in({20, 6, 20}, {36, 7, 36}) || in({20, 0, 20}, {21, 6, 21}) || in({35, 0, 35}, {36, 6, 36})) {
        return stone;
    }
    if (in({90, 2, 60}, {91, 10, 76})) {
        return glass;
    }
    return in({100, 6, 20}, {105, 11, 25}) ? leaves : nothing;
}

Region region(bool casters) {
    Region out;
    out.low = kFar + Int3{0, -32, 0};
    out.high = kFar + Int3{kEdge, 96, kEdge};
    out.names = {"nothing", "stone", "glass", "leaves"};
    const Box3 box = out.box();
    static Cells cells;
    for (std::size_t i = 0; i < box.size(); ++i) {
        for (int y = 0; y < 32; ++y) {
            for (int z = 0; z < 32; ++z) {
                for (int x = 0; x < 32; ++x) {
                    cells[cell_index(x, y, z)] = cell(box.place(i) * kSectionEdge + Int3{x, y, z} - kFar, casters);
                }
            }
        }
        out.sections.push_back(PackedSection::pack(cells));
    }
    return out;
}

std::vector<Look> looks() {
    std::vector<Look> out(4);
    for (std::size_t id = 0; id < out.size(); ++id) {
        out[id].body = static_cast<std::uint16_t>(id);
        out[id].material.fill(static_cast<std::uint16_t>(id));
    }
    out[nothing].empty = true;
    out[glass].layer = Layer::see_through;
    out[leaves].layer = Layer::cut_out;
    return out;
}

struct Hit {
    CellId id = nothing;
    Place at;       // from kFar
    int axis = 0;   // of the face
    bool positive = false;
};
// Follows a ray from cell to cell. nothing if it leaves the world.
template <typename Stops>
Hit follow(Place from, Place way, Stops stops) {
    const std::array<double, 3> start{from.x, from.y, from.z}, step{way.x, way.y, way.z};
    std::array<int, 3> p{};
    std::array<double, 3> next{};
    for (std::size_t i = 0; i < 3; ++i) {
        p[i] = static_cast<int>(std::floor(start[i]));
        next[i] = step[i] == 0 ? 1e30 : ((step[i] > 0 ? p[i] + 1 : p[i]) - start[i]) / step[i];
    }
    for (int count = 0; count < 2000; ++count) {
        const auto axis = static_cast<std::size_t>(std::ranges::min_element(next) - next.begin());
        const double far = next[axis];
        p[axis] += step[axis] > 0 ? 1 : -1;
        next[axis] = ((step[axis] > 0 ? p[axis] + 1 : p[axis]) - start[axis]) / step[axis];
        const bool outside = p[0] < 0 || p[2] < 0 || p[0] >= kEdge || p[2] >= kEdge || p[1] >= 90 || p[1] < -30;
        if (!outside) {
            if (const CellId id = cell({p[0], p[1], p[2]}, true); id != nothing && stops(id)) {
                return {id, {from.x + way.x * far, from.y + way.y * far, from.z + way.z * far}, static_cast<int>(axis), step[axis] < 0};
            }
        } else if (p[1] >= 90 || p[1] < -30) {
            break;
        }
    }
    return {};
}

std::vector<DrawItem> all_of(const Levels& levels, CardPainter& painter) {
    std::vector<DrawItem> items;
    const Levels::Level& level = levels.level(0);
    for (std::size_t i = 0; i < level.meshes.size(); ++i) {
        if (!level.meshes[i].empty()) {
            const Int3 low = level.cells.box.place(i) * kSectionEdge;
            items.push_back({painter.keep(level.meshes[i]), {static_cast<double>(low.x), static_cast<double>(low.y), static_cast<double>(low.z)}, 1, 0});
        }
    }
    return items;
}

Place at(double x, double y, double z) { return {kFar.x + x, kFar.y + y, kFar.z + z}; }

struct View {
    const char* name;
    Place from, to;
    double texel;  // metres: of the coarsest map that is looked at here
};

// 1 lit, 0 shadow, nothing where one cannot say: at the edge of a shadow, or on what the sun cannot reach anyway.
std::optional<bool> sun_reaches(const Camera& camera, double x, double y, double texel) {
    static const SunAxes axes(kToSun);
    const auto ray = [&](double px, double py) {
        const Vec3 way = camera.forward + camera.right * static_cast<float>((2 * px / kWidth - 1) * static_cast<double>(camera.half_width)) + camera.up * static_cast<float>((1 - 2 * py / kHeight) * static_cast<double>(camera.half_height));
        return Place{static_cast<double>(way.x), static_cast<double>(way.y), static_cast<double>(way.z)};
    };
    const Place eye{camera.eye.x - kFar.x, camera.eye.y - kFar.y, camera.eye.z - kFar.z};
    const Hit hit = follow(eye, ray(x, y), [](CellId) { return true; });
    if (hit.id != stone) {
        return std::nullopt;
    }
    const std::array<double, 3> to_sun{-axes.away.x, -axes.away.y, -axes.away.z};
    if ((to_sun[static_cast<std::size_t>(hit.axis)] > 0) != hit.positive) {
        return std::nullopt;
    }
    std::optional<bool> all;
    for (const auto& [across, along] : {std::pair{0.0, 0.0}, {-1.0, -1.0}, {1.0, -1.0}, {-1.0, 1.0}, {1.0, 1.0}, {0.0, 1.4}, {0.0, -1.4}, {1.4, 0.0}, {-1.4, 0.0}}) {
        // Round about on the same face, as far as the soft edge of a shadow reaches, and how large the pixel is.
        const double reach = 2.2 * texel;
        std::array<double, 3> p{hit.at.x, hit.at.y, hit.at.z};
        const auto a = static_cast<std::size_t>((hit.axis + 1) % 3), b = static_cast<std::size_t>((hit.axis + 2) % 3), n = static_cast<std::size_t>(hit.axis);
        p[n] += hit.positive ? 1e-6 : -1e-6;
        const std::array<double, 3> base = p;
        const double pixel = std::hypot(p[0] - eye.x, p[1] - eye.y, p[2] - eye.z) * 2 * static_cast<double>(camera.half_width) / kWidth;
        p[a] += across * (reach * 1.5 + pixel);
        p[b] += along * (reach * 1.5 + pixel);
        // The place beside it must lie on the same open face, or it says nothing about this one.
        if (cell({static_cast<int>(std::floor(p[0])), static_cast<int>(std::floor(p[1])), static_cast<int>(std::floor(p[2]))}, true) != nothing) {
            // Beside the foot of a wall. In the shadow that must not matter, in the light the wall's face lies in the soft edge.
            p = base;
        }
        bool doubtful = false;
        const Hit between = follow({p[0], p[1], p[2]}, {to_sun[0], to_sun[1], to_sun[2]}, [&](CellId id) {
            doubtful = doubtful || id == leaves;
            return id == stone;
        });
        if (doubtful) {
            return std::nullopt;
        }
        const bool reached = between.id == nothing;
        if (all && *all != reached) {
            return std::nullopt;
        }
        all = reached;
    }
    return all;
}

int brightness(std::span<const std::uint8_t> picture, std::size_t pixel) { return picture[3 * pixel] + picture[3 * pixel + 1] + picture[3 * pixel + 2]; }

void test_against_rays(Card& card, const Levels& levels, const std::filesystem::path& folder) {
    const std::vector<View> views{
        {"tower's shadow", at(70, 6, 90), at(54, 0, 44), 0.12},
        {"tower behind the eye", at(50, 3, 58), at(70, 0, 36), 0.05},
        {"foot of the wall", at(66, 2.5, 60), at(61, 0.2, 52), 0.03},
        {"sunny side of the wall", at(54, 2.5, 60), at(60, 0.5, 66), 0.03},
        {"under the roof", at(15, 3, 40), at(30, 1, 22), 0.05},
        {"step and glass", at(110, 9, 90), at(86, 1, 60), 0.12},
        {"from above", at(64, 90, 64), at(64.01, 0, 64), 0.4},
        {"from high above", at(64, 420, 64), at(64.01, 0, 64), 1.6},
    };
    for (const ShadowQuality quality : {ShadowQuality::normal, ShadowQuality::fine}) {
        CardPainter painter(card, kWidth, kHeight, 1);
        painter.use_materials(kMaterials);
        const std::vector<DrawItem> items = all_of(levels, painter);
        for (const View& view : views) {
            const float angle = view.from.y > 300 ? 20 : 75;
            const Camera camera = Camera::looking(view.from, view.to, angle, kWidth, kHeight);
            painter.draw_shadows(ShadowQuality::off);
            painter.draw(camera, items);
            const std::vector<std::uint8_t> without = painter.rgb();
            painter.draw_shadows(quality);
            painter.throw_shadows(items, items);
            painter.draw(camera, items);
            const std::vector<std::uint8_t> with = painter.rgb();
            write_png(folder / std::format("shadow_test_{}{}.png", view.name, quality == ShadowQuality::fine ? " fine" : ""), kWidth, kHeight, with);
            int lit = 0, dark = 0, wrongly_dark = 0, wrongly_lit = 0;
            for (int y = 0; y < kHeight; ++y) {
                for (int x = 0; x < kWidth; ++x) {
                    const std::optional<bool> reached = sun_reaches(camera, x + 0.5, y + 0.5, view.texel);
                    if (!reached) {
                        continue;
                    }
                    const auto pixel = static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x);
                    const int before = brightness(without, pixel), now = brightness(with, pixel);
                    // The full loss of sunlight takes far more than a quarter of the brightness here.
                    *reached ? ++lit : ++dark;
                    wrongly_dark += *reached && now < before - 6 ? 1 : 0;
                    wrongly_lit += !*reached && now > before * 3 / 4 ? 1 : 0;
                }
            }
            std::println("{:24} {:6} pixels in the sun, {} of them dark; {:6} in the shadow, {} of them lit", view.name, lit, wrongly_dark, dark, wrongly_lit);
            CHECK(lit > 500 && dark > 500);
            CHECK(wrongly_dark <= lit / 2000 && wrongly_lit <= dark / 2000);  // some lie on the very edge of two faces
        }
    }
}

// Without anything that stands on it, the land is as bright as without shadows, wherever one looks from.
void test_no_shadow_from_nothing(Card& card) {
    Jobs jobs;
    const Levels empty(region(false), LookTable(looks()), LookTable(far_looks(looks())), jobs);
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.use_materials(kMaterials);
    const std::vector<DrawItem> items = all_of(empty, painter);
    for (const Place from : {at(20, 3, 20), at(40, 1.7, 100), at(30, 60, 30)}) {
        const Camera camera = Camera::looking(from, at(50, 0, 64), 75, kWidth, kHeight);
        painter.draw_shadows(ShadowQuality::off);
        painter.draw(camera, items);
        const std::vector<std::uint8_t> without = painter.rgb();
        painter.draw_shadows(ShadowQuality::normal);
        painter.throw_shadows(items, items);
        painter.draw(camera, items);
        const std::vector<std::uint8_t> with = painter.rgb();
        int darker = 0;
        for (std::size_t i = 0; i < with.size() / 3; ++i) {
            darker += brightness(with, i) < brightness(without, i) - 3 ? 1 : 0;
        }
        // Only behind the step at x = 80, which is two metres high and turned away from the sun's side.
        CHECK(darker < kWidth * kHeight / 100);
    }
}

// The same view with maps that were drawn round two different places: not a pixel may change, or edges would crawl as one walks.
void test_edges_stay(Card& card, const Levels& levels) {
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.use_materials(kMaterials);
    const std::vector<DrawItem> items = all_of(levels, painter);
    const Place middle = at(66, 5, 62);
    const auto picture = [&](Place drawn_from) {
        painter.draw_shadows(ShadowQuality::off);
        painter.draw_shadows(ShadowQuality::normal);  // forgets all maps
        painter.throw_shadows(items, items);
        painter.draw(Camera::looking(drawn_from, at(54, 0, 44), 75, kWidth, kHeight), items);
        CHECK(painter.numbers().shadow_maps == 4);
        painter.throw_shadows(items, items);
        painter.draw(Camera::looking(middle, at(54, 0, 44), 75, kWidth, kHeight), items);
        CHECK(painter.numbers().shadow_maps == 0);  // the maps from there still do
        return painter.rgb();
    };
    const std::vector<std::uint8_t> first = picture(middle);
    for (const Place other : {at(66.003, 5, 62.004), at(66.4, 5.2, 61.7), at(65.3, 4.9, 62.5), at(66, 5.7, 62.6)}) {
        const std::vector<std::uint8_t> second = picture(other);
        int changed = 0;
        for (std::size_t i = 0; i < first.size(); ++i) {
            changed += std::abs(first[i] - second[i]) > 2 ? 1 : 0;
        }
        std::println("maps drawn from elsewhere: {} of {} numbers differ", changed, first.size());
        CHECK(changed <= 10);
    }
}

// A changed mesh changes the shadow, even if the new mesh got the old one's handle and place.
void test_changes_are_seen(Card& card, const Levels& levels) {
    Jobs jobs;
    const Levels empty(region(false), LookTable(looks()), LookTable(far_looks(looks())), jobs);
    CardPainter painter(card, kWidth, kHeight, 1);
    painter.use_materials(kMaterials);
    std::vector<DrawItem> items = all_of(levels, painter);
    painter.draw_shadows(ShadowQuality::normal);
    const Camera camera = Camera::looking(at(70, 6, 90), at(54, 0, 44), 75, kWidth, kHeight);
    const auto frames = [&](int count) {
        std::size_t drawn = 0;
        for (int i = 0; i < count; ++i) {
            painter.throw_shadows(items, items);
            painter.draw(camera, items);
            drawn += painter.numbers().shadow_maps;
        }
        return drawn;
    };
    CHECK(frames(1) == 4);
    CHECK(frames(60) == 0);
    for (DrawItem& item : items) {
        const Box3& box = empty.level(0).cells.box;
        const Int3 section{static_cast<int>(item.corner.x) / 32, static_cast<int>(item.corner.y) / 32, floor_div(static_cast<int>(item.corner.z), 32)};
        const MeshHandle before = item.mesh;
        painter.forget(item.mesh);
        item.mesh = painter.keep(empty.level(0).meshes[box.index({section.x, floor_div(static_cast<int>(item.corner.y), 32), section.z})]);
        CHECK(item.mesh == before);
    }
    CHECK(frames(40) == 4);
    const std::vector<std::uint8_t> with = painter.rgb();
    painter.draw_shadows(ShadowQuality::off);
    painter.draw(camera, items);
    const std::vector<std::uint8_t> without = painter.rgb();
    int darker = 0;
    for (std::size_t i = 0; i < with.size() / 3; ++i) {
        darker += brightness(with, i) < brightness(without, i) - 3 ? 1 : 0;
    }
    CHECK(darker < kWidth * kHeight / 100);
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    std::println("{}", card->name());
    keep_driver_loaded();
    Jobs jobs;
    const Levels levels(region(true), LookTable(looks()), LookTable(far_looks(looks())), jobs);
    test_against_rays(*card, levels, std::filesystem::current_path());
    test_no_shadow_from_nothing(*card);
    test_edges_stay(*card, levels);
    test_changes_are_seen(*card, levels);
}
