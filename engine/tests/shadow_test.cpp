// The shadows of the sun as the graphics card draws them, against rays that are followed cell by cell through a small world.
// Each pixel is asked: does the sun reach what it shows? So a shadow in the wrong place, light under a wall and dark specks
// on a lit face are all found. Not a single pixel may be wrong.
//
// Two sorts are not asked: where the light changes within one texel of the map, which cannot know it finer, and what lies
// behind leaves, whose holes the rays do not know. Each view has a limit for how many those may be, so that no fault can
// hide among them. Nothing appears on the desktop.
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
#include "engine/view/tone.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 270;
constexpr Int3 kFar{204800, 0, -102400};  // where floats would shake
constexpr int kEdge = 128;
const Vec3 kSun = unit({-0.55F, 0.85F, 0.62F});  // south-west. The limits of the views below were counted for it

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
        static constexpr std::array<int, 3> kLow{0, -30, 0}, kHigh{kEdge, 90, kEdge};
        bool outside = false, lost = false;  // lost: it can never come in again
        for (std::size_t i = 0; i < 3; ++i) {
            outside = outside || p[i] < kLow[i] || p[i] >= kHigh[i];
            lost = lost || (p[i] < kLow[i] && step[i] <= 0) || (p[i] >= kHigh[i] && step[i] >= 0);
        }
        if (!outside) {
            if (const CellId id = cell({p[0], p[1], p[2]}, true); id != nothing && stops(id)) {
                return {id, {from.x + way.x * far, from.y + way.y * far, from.z + way.z * far}, static_cast<int>(axis), step[axis] < 0};
            }
        } else if (lost) {
            break;
        }
    }
    return {};
}

enum class Corners : std::uint8_t { shaded, left_out };

std::vector<DrawItem> all_of(const Levels& levels, CardPainter& painter, Corners corners = Corners::shaded) {
    std::vector<DrawItem> items;
    const Levels::Level& level = levels.level(0);
    for (std::size_t i = 0; i < level.meshes.size(); ++i) {
        if (!level.meshes[i].empty()) {
            const Int3 low = level.cells.box.place(i) * kSectionEdge;
            Mesh mesh = level.meshes[i];
            if (corners == Corners::left_out) {
                mesh.shading = {};
            }
            items.push_back({painter.keep(mesh), {static_cast<double>(low.x), static_cast<double>(low.y), static_cast<double>(low.z)}, 1, 0});
        }
    }
    return items;
}

Place at(double x, double y, double z) { return {kFar.x + x, kFar.y + y, kFar.z + z}; }

struct View {
    const char* name;
    Place from, to;
    int at_edges, leafy;  // at most so many pixels of this view may stay unasked: a little more than there are
};

// The width of a texel in the coarsest map that is looked at for this place.
double texel_at(const SunAxes& axes, const SunRules& rules, Place eye, Place place) {
    const Place way = axes.seen(eye, place);
    const double far = std::max({std::abs(way.x), std::abs(way.y), std::abs(way.z) / kDeep});
    for (std::size_t map = 0; map < rules.maps; ++map) {
        if (far < rules.radius[map] * kWhole) {
            return rules.texel(map);
        }
    }
    return 1e9;
}

enum class Sun : std::uint8_t {
    elsewhere,      // no stone here
    behind_leaves,  // which let some light through
    at_an_edge,     // the light changes within one texel of here. Finer than that the map cannot know the answer
    near_an_edge,   // within 2.2 texels: a shadow's edge is soft, but more than half of the answer must be right
    clear,          // all of it must be
    turned_away,    // from the sun: such a face has none of its light, so shadows must not change it
};
struct Answer {
    Sun sun = Sun::elsewhere;
    bool lit = false;
    int axis = 0;  // of the face
    double plane = 0;  // where the face lies along that axis
    double texel = 0;  // of the map that shows it
    bool same_face(const Answer& other) const { return sun != Sun::elsewhere && other.sun != Sun::elsewhere && axis == other.axis && std::abs(plane - other.plane) < 0.01; }
};

// What the rays say about the sun on what one sees at this place of the picture, in pixels. `before` is what they said with other
// rules: where the texels are as wide, it is still true.
Answer ask_rays(const Camera& camera, const SunRules& rules, double px, double py, const Answer& before = {}) {
    static const SunAxes axes(kSun);
    const Vec3 way = camera.forward + camera.right * (static_cast<float>(2 * px / kWidth - 1) * camera.half_width) + camera.up * (static_cast<float>(1 - 2 * py / kHeight) * camera.half_height);
    const Place eye{camera.eye.x - kFar.x, camera.eye.y - kFar.y, camera.eye.z - kFar.z};
    const Hit hit = follow(eye, {static_cast<double>(way.x), static_cast<double>(way.y), static_cast<double>(way.z)}, [](CellId) { return true; });
    const std::array<double, 3> to_sun{static_cast<double>(kSun.x), static_cast<double>(kSun.y), static_cast<double>(kSun.z)};
    const auto n = static_cast<std::size_t>(hit.axis), a = (n + 1) % 3, b = (n + 2) % 3;
    std::array<double, 3> here{hit.at.x, hit.at.y, hit.at.z};
    if (hit.id != stone) {
        return {};
    }
    if ((to_sun[n] > 0) != hit.positive) {
        return {Sun::turned_away, false, hit.axis, here[n]};
    }
    const double texel = texel_at(axes, rules, eye, hit.at);
    if (before.texel == texel) {
        return before;
    }
    here[n] += hit.positive ? 1e-6 : -1e-6;
    bool leafy = false;
    const auto reached = [&](const std::array<double, 3>& from) {
        return follow({from[0], from[1], from[2]}, {to_sun[0], to_sun[1], to_sun[2]}, [&](CellId id) {
                   leafy = leafy || id == leaves;
                   return id == stone;
               }).id == nothing;
    };
    Answer out{Sun::clear, reached(here), hit.axis, hit.positive ? here[n] - 1e-6 : here[n] + 1e-6, texel};
    for (const double texels : {2.2, 1.0}) {
        bool same = true;
        for (const auto& [across, along] : {std::pair{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}}) {
            std::array<double, 3> beside = here;
            beside[a] += across * texels * texel;
            beside[b] += along * texels * texel;
            // Within a wall that stands here there is no light to ask about, and it must not matter that the map is dark there.
            if (cell({static_cast<int>(std::floor(beside[0])), static_cast<int>(std::floor(beside[1])), static_cast<int>(std::floor(beside[2]))}, true) == nothing) {
                same = same && reached(beside) == out.lit;
            }
        }
        out.sun = same ? out.sun : texels > 1 ? Sun::near_an_edge : Sun::at_an_edge;
    }
    out.sun = leafy ? Sun::behind_leaves : out.sun;
    return out;
}

// The light that all three colours of a pixel show together. The exposure is the same in all pictures that are compared, so it does not matter here.
double light_of(std::span<const std::uint8_t> picture, std::size_t pixel) {
    const auto shown = [&](std::size_t part) { return static_cast<float>(picture[3 * pixel + part]) / 255; };
    const Vec3 light = to_light({shown(0), shown(1), shown(2)}, 1);
    return static_cast<double>(light.x + light.y + light.z);
}

int brightness(std::span<const std::uint8_t> picture, std::size_t pixel) { return picture[3 * pixel] + picture[3 * pixel + 1] + picture[3 * pixel + 2]; }

// The same view in five lights. The yardstick for each pixel is itself: without a sun it shows what full shadow is there, corners
// included, and without corners how much the sun adds. So neither may a corner take any of the sun nor the sun leak into a shadow.
struct Pictures {
    std::vector<std::uint8_t> with, without;       // shadows
    std::vector<std::uint8_t> sunless;             // the sun gives no light
    std::vector<std::uint8_t> bare, bare_sunless;  // no shadows, and corners left out
};
struct Kept {
    double light;  // the part of its light that a pixel has kept in spite of shadows
    double sun;    // the part of the sun's light that arrives: 0 in the shadow, 1 in the sun
};
Kept kept(const Pictures& all, std::size_t pixel) {
    const double without = std::max(1e-6, light_of(all.without, pixel)), sun = light_of(all.bare, pixel) - light_of(all.bare_sunless, pixel);
    const double light = light_of(all.with, pixel) / without;
    // Where the sun adds next to nothing, the pixel shows a face beside, one that is turned away: it has only to keep its light.
    return {light, sun < 0.1 * without ? light : (light_of(all.with, pixel) - light_of(all.sunless, pixel)) / sun};
}

enum class Verdict : std::uint8_t { right, wrong, cannot_say };

// Is a pixel that has kept this as bright as the rays say?
Verdict judge(const Answer& answer, const Kept& kept_here) {
    constexpr double kLittle = 0.06;  // the picture has 256 steps, and dark ones are few
    const double off = std::abs(answer.lit ? 1 - kept_here.sun : kept_here.sun);
    switch (answer.sun) {
        case Sun::turned_away: return std::abs(1 - kept_here.light) > kLittle ? Verdict::wrong : Verdict::right;
        case Sun::clear: return off > kLittle ? Verdict::wrong : Verdict::right;
        case Sun::near_an_edge: return off > 0.5 ? Verdict::wrong : Verdict::right;
        default: return Verdict::cannot_say;
    }
}

void test_against_rays(Card& card, const Levels& levels, Jobs& jobs, const std::filesystem::path& folder) {
    const std::vector<View> views{
        {"tower's shadow", at(70, 6, 90), at(54, 0, 44), 200, 0},
        {"tower behind the eye", at(50, 3, 58), at(70, 0, 36), 400, 0},
        {"foot of the wall", at(66, 2.5, 60), at(61, 0.2, 52), 420, 0},
        {"sunny side of the wall", at(54, 2.5, 60), at(60, 0.5, 66), 0, 0},
        {"under the roof", at(15, 3, 40), at(30, 1, 22), 440, 20},
        {"step and glass", at(110, 9, 90), at(86, 1, 60), 40, 220},
        {"from above", at(64, 90, 64), at(64.01, 0, 64), 700, 0},
        {"from high above", at(64, 420, 64), at(64.01, 0, 64), 3800, 0},  // seen in the third map, whose texels are 1/4 metre
    };
    int wrong_views = 0;  // all are looked at before the test fails
    std::array<int, 2> in_all{};
    std::vector<std::vector<Answer>> all_answers(views.size(), std::vector<Answer>(static_cast<std::size_t>(kWidth) * kHeight));
    for (const ShadowQuality quality : {ShadowQuality::normal, ShadowQuality::fine}) {
        const SunRules rules = sun_rules(quality);
        CardPainter painter(card, kWidth, kHeight, 1, kSun);
        painter.soften_shadows(false);  // the rays go to the middle of the sun. soft_shadows_test asks all of it
        painter.use_materials(kMaterials);
        const std::vector<DrawItem> items = all_of(levels, painter), bare = all_of(levels, painter, Corners::left_out);
        Daylight no_sun = daylight_at(kSun);
        no_sun.sun_light = {};
        CardPainter sunless(card, kWidth, kHeight, 1, no_sun);
        sunless.use_materials(kMaterials);
        const std::vector<DrawItem> sunless_items = all_of(levels, sunless), sunless_bare = all_of(levels, sunless, Corners::left_out);
        for (std::size_t v = 0; v < views.size(); ++v) {
            const View& view = views[v];
            const Camera camera = Camera::looking(view.from, view.to, view.from.y > 300 ? 20 : 75, kWidth, kHeight);
            const auto picture_of = [&](CardPainter& by, const std::vector<DrawItem>& what) {
                by.draw(camera, what);
                return by.rgb();
            };
            Pictures all;
            painter.draw_shadows(ShadowQuality::off);
            all.without = picture_of(painter, items);
            all.bare = picture_of(painter, bare);
            all.sunless = picture_of(sunless, sunless_items);
            all.bare_sunless = picture_of(sunless, sunless_bare);
            painter.draw_shadows(quality);
            painter.throw_shadows(items, items);
            all.with = picture_of(painter, items);
            const std::vector<std::uint8_t>& with = all.with;
            write_png(folder / std::format("shadow_test_{}{}.png", view.name, quality == ShadowQuality::fine ? " fine" : ""), kWidth, kHeight, with);
            std::vector<Answer>& answers = all_answers[v];
            jobs.for_each(answers.size(), [&](std::size_t i) { answers[i] = ask_rays(camera, rules, static_cast<double>(i % kWidth) + 0.5, static_cast<double>(i / kWidth) + 0.5, answers[i]); });
            // Shade must be much darker than sun on each side, or there would be nothing to tell apart.
            std::array<std::vector<double>, 3> in_shadow;
            for (std::size_t i = 0; i < answers.size(); ++i) {
                if (answers[i].sun == Sun::clear && !answers[i].lit) {
                    in_shadow[static_cast<std::size_t>(answers[i].axis)].push_back(light_of(all.sunless, i) / light_of(all.without, i));
                }
            }
            for (std::vector<double>& side : in_shadow) {
                std::ranges::sort(side);
                CHECK(side.empty() || side[side.size() / 2] < 0.6);
            }
            std::array<int, 2> asked{}, wrong{};  // [0] in the shadow, [1] in the sun
            int turned_away = 0, turned_wrong = 0, at_edges = 0, leafy = 0, other_face = 0;
            std::vector<std::uint8_t> marked = with;
            for (std::size_t i = 0; i < answers.size(); ++i) {
                const Answer& answer = answers[i];
                at_edges += answer.sun == Sun::at_an_edge ? 1 : 0;
                leafy += answer.sun == Sun::behind_leaves ? 1 : 0;
                const Kept kept_here = kept(all, i);
                Verdict verdict = judge(answer, kept_here);
                if (verdict == Verdict::cannot_say) {
                    continue;
                }
                // The middle of a pixel can lie so exactly between two faces that the card shows the other one: it draws each a
                // little larger, see world.vert. Then the pixel must be right for a face that one sees a twentieth of a pixel further.
                for (const auto& [right, down] : {std::pair{0.05, 0.0}, {-0.05, 0.0}, {0.0, 0.05}, {0.0, -0.05}}) {
                    if (verdict == Verdict::wrong) {
                        const Answer other = ask_rays(camera, rules, static_cast<double>(i % kWidth) + 0.5 + right, static_cast<double>(i / kWidth) + 0.5 + down);
                        if (!answer.same_face(other) && judge(other, kept_here) == Verdict::right) {
                            verdict = Verdict::right;
                            ++other_face;
                        }
                    }
                }
                const bool bad = verdict == Verdict::wrong;
                if (answer.sun == Sun::turned_away) {
                    ++turned_away;
                    turned_wrong += bad ? 1 : 0;
                } else {
                    ++asked[answer.lit ? 1 : 0];
                    wrong[answer.lit ? 1 : 0] += bad ? 1 : 0;
                }
                if (bad) {
                    std::ranges::copy(answer.lit ? std::array<std::uint8_t, 3>{255, 0, 0} : std::array<std::uint8_t, 3>{255, 255, 0}, marked.begin() + static_cast<std::ptrdiff_t>(3 * i));
                }
            }
            std::println("{:23} wrong: {} of {} in the sun, {} of {} in the shadow, {} of {} turned away; {} show the face beside; not asked: {} at a shadow's edge, {} behind leaves", view.name, wrong[1], asked[1],
                         wrong[0], asked[0], turned_wrong, turned_away, other_face, at_edges, leafy);
            CHECK(at_edges <= view.at_edges && leafy <= view.leafy);
            CHECK(other_face <= 10);  // of 100,000. More would be a fault that hides behind this rule
            CHECK(asked[0] + asked[1] > 20000);
            in_all[0] += asked[0];
            in_all[1] += asked[1];
            if (wrong[0] + wrong[1] + turned_wrong > 0) {
                ++wrong_views;
                write_png(folder / std::format("shadow_test_{} wrong.png", view.name), kWidth, kHeight, marked);
            }
        }
    }
    CHECK(in_all[0] > 200'000 && in_all[1] > 200'000);
    CHECK(wrong_views == 0);
}

// Without anything that stands on it, the land is as bright as without shadows, wherever one looks from.
void test_no_shadow_from_nothing(Card& card) {
    Jobs jobs;
    const Levels empty(region(false), LookTable(looks()), LookTable(far_looks(looks())), jobs);
    CardPainter painter(card, kWidth, kHeight, 1, kSun);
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
void test_edges_stay(Card& card, const Levels& levels, bool soft) {
    CardPainter painter(card, kWidth, kHeight, 1, kSun);
    painter.soften_shadows(soft);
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
        std::println("maps drawn from elsewhere, {} edges: {} of {} numbers differ", soft ? "soft" : "sharp", changed, first.size());
        CHECK(changed <= 10);
    }
}

// A changed mesh changes the shadow, though it lies in the old one's place.
void test_changes_are_seen(Card& card, const Levels& levels) {
    Jobs jobs;
    const Levels empty(region(false), LookTable(looks()), LookTable(far_looks(looks())), jobs);
    CardPainter painter(card, kWidth, kHeight, 1, kSun);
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
        CHECK(item.mesh != before);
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
    test_against_rays(*card, levels, jobs, std::filesystem::current_path());
    test_no_shadow_from_nothing(*card);
    test_edges_stay(*card, levels, false);
    test_edges_stay(*card, levels, true);
    test_changes_are_seen(*card, levels);
}
