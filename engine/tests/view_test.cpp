// Levels of detail, the choice of sections, and the picture that the software painter makes of them.
#include <algorithm>
#include <cmath>
#include <print>

#include "engine/draw/software_painter.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/levels.hpp"

using namespace engine;

namespace {

enum : CellId { nothing, stone, grass, glass, post };

std::vector<Look> sample_looks() {
    std::vector<Look> looks(5);
    for (std::size_t id = 0; id < looks.size(); ++id) {
        looks[id].body = static_cast<std::uint16_t>(id);
        looks[id].material.fill(static_cast<std::uint16_t>(id));
    }
    looks[nothing].empty = true;
    looks[glass].layer = Layer::see_through;
    looks[post].boxes = {{{6, 0, 6}, {10, 16, 10}}};
    return looks;
}

// Rolling ground with towers, the most western ones of glass (which coarse levels draw as solid), 512 x 512 metres, bottom at -48.
Region sample_region() {
    Region region;
    region.low = {0, -48, -512};
    region.high = {512, 208, 0};
    region.names = {"nothing", "stone", "grass", "glass", "post"};
    const Box3 box = region.box();
    static Cells cells;
    for (std::size_t i = 0; i < box.size(); ++i) {
        const Int3 corner = box.place(i) * kSectionEdge;
        for (int y = 0; y < 32; ++y) {
            for (int z = 0; z < 32; ++z) {
                for (int x = 0; x < 32; ++x) {
                    const Int3 p = corner + Int3{x, y, z};
                    const int ground = static_cast<int>(12 * std::sin(p.x * 0.02) * std::cos(p.z * 0.03));
                    const bool tower = p.x % 128 >= 40 && p.x % 128 < 60 && -p.z % 128 >= 40 && -p.z % 128 < 60 && p.y < 150;
                    CellId id = p.y < ground ? stone : p.y == ground ? grass : tower ? (p.x < 128 && p.y % 4 != 0 ? glass : stone) : nothing;
                    if (p.y < region.low.y) {
                        id = nothing;
                    }
                    cells[cell_index(x, y, z)] = id;
                }
            }
        }
        region.sections.push_back(PackedSection::pack(cells));
    }
    return region;
}

void test_halving(const LookTable& far) {
    static Cells fine, coarse;
    fine.fill(nothing);
    coarse.fill(77);
    for (int z = 0; z < 32; ++z) {
        for (int x = 0; x < 32; ++x) {
            fine[cell_index(x, 0, z)] = stone;
            fine[cell_index(x, 1, z)] = grass;  // over stone: the coarse cell is seen from above, so it is grass
            fine[cell_index(x, 2, z)] = grass;  // the lower half of its cell: just enough to stay
        }
        fine[cell_index(7, 10, z)] = fine[cell_index(7, 11, z)] = stone;  // a wall one cell thick
    }
    fine[cell_index(20, 10, 20)] = fine[cell_index(20, 11, 20)] = stone;  // a thin pole
    fine[cell_index(25, 10, 20)] = fine[cell_index(25, 11, 20)] = fine[cell_index(24, 10, 20)] = fine[cell_index(24, 11, 20)] = post;
    halve(far, fine, {1, 0, 1}, coarse);
    CHECK(coarse[cell_index(16, 0, 16)] == grass && coarse[cell_index(31, 1, 31)] == grass && coarse[cell_index(20, 2, 20)] == nothing);
    CHECK(coarse[cell_index(16 + 3, 5, 16 + 9)] == stone);
    CHECK(coarse[cell_index(16 + 10, 5, 16 + 10)] == nothing && coarse[cell_index(16 + 12, 5, 16 + 10)] == nothing);
    CHECK(coarse[cell_index(15, 0, 16)] == 77 && coarse[cell_index(16, 16, 16)] == 77);  // the other eighths are not touched
}

// Every metre with something to draw is covered by exactly one chosen section.
void test_choice(const Levels& levels) {
    std::vector<Chosen> chosen;
    const Camera camera = Camera::looking({100, 20, -100}, {400, 10, -400}, 60, 160, 90);
    const auto covered = [&](const ChooseRules& rules) {
        choose_sections(levels, camera, rules, chosen);
        CHECK(!chosen.empty());
        const Levels::Level& finest = levels.level(0);
        std::vector<int> times(finest.cells.box.size());
        for (const Chosen& c : chosen) {
            for (std::size_t i = 0; i < times.size(); ++i) {
                times[i] += floor_div(finest.cells.box.place(i), 1 << c.level) == c.section ? 1 : 0;
            }
        }
        return times;
    };
    const auto& finest = levels.level(0);
    for (const double full : {16.0, 64.0, 200.0, 1e9}) {
        const std::vector<int> times = covered({full, false});
        for (std::size_t i = 0; i < times.size(); ++i) {
            CHECK(times[i] <= 1 && (times[i] == 1 || finest.something[i] == 0));
        }
        for (const Chosen& c : chosen) {
            CHECK(c.level == 0 || c.distance >= full * (1 << (c.level - 1)));
        }
        const bool all_fine = std::ranges::all_of(chosen, [](const Chosen& c) { return c.level == 0; });
        CHECK(all_fine == (full > 1e6));
        CHECK(std::ranges::is_sorted(chosen, {}, &Chosen::distance));
    }
    // What is left out for not being in view has no point in view. Points are tried, because sees() is what is tested.
    const std::vector<int> all = covered({64, false}), seen = covered({64, true});
    // The eye stands inside the region's corner and looks across it at 60 degrees, so a good part is beside the picture.
    std::println("sections in view: {} of {}", std::ranges::count(seen, 1), std::ranges::count(all, 1));
    CHECK(std::ranges::count(seen, 1) * 4 < std::ranges::count(all, 1) * 3);
    Dice dice;
    for (int n = 0; n < 200000; ++n) {
        const Place p{dice.next(512) + 0.5, dice.next(256) - 48 + 0.5, dice.next(512) - 512 + 0.5};
        const Vec3 d = p - camera.eye;
        const float depth = dot(d, camera.forward);
        if (depth > camera.nearest && std::abs(dot(d, camera.right)) < depth * camera.half_width && std::abs(dot(d, camera.up)) < depth * camera.half_height) {
            const std::size_t i = finest.cells.box.index(floor_div(Int3{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), static_cast<int>(std::floor(p.z))}, kSectionEdge));
            CHECK(all[i] == seen[i]);
        }
    }
    // Between two sections of one level there is no skirt; at every change of level there is.
    choose_sections(levels, camera, {64, false}, chosen);
    for (const Chosen& c : chosen) {
        const bool beside = std::ranges::any_of(chosen, [&](const Chosen& o) { return o.level == c.level && o.section == c.section + Int3{1, 0, 0}; });
        CHECK(((c.skirts & 1) == 0) == beside);
    }
}

// A plain day that stays as it is when the engine's own becomes prettier or later: these tests are about shapes, and their numbers fit
// this light. The sun lies on both sides of the towers that the eye sees; with one of them in the shade the same small differences in
// shape would count for twice as much.
Daylight plain_day() {
    Daylight day;
    day.to_sun = unit({-0.55F, 0.85F, 0.62F});
    day.sun_light = {1.0F, 0.95F, 0.85F};
    day.sky_light.fill({0.20F, 0.24F, 0.30F});
    day.sky.assign(Daylight::kAcross * Daylight::kUp, {0.28F, 0.33F, 0.42F, 0});  // pale blue everywhere
    return day;
}

std::vector<std::uint8_t> picture(const Levels& levels, const Camera& camera, const ChooseRules& rules, unsigned threads, std::size_t* faces = nullptr) {
    Jobs jobs(threads);
    SoftwarePainter painter(320, 180, jobs);
    painter.use_daylight(plain_day());
    painter.use_materials(std::vector<Material>{{}, {0.3F, 0.3F, 0.3F}, {0.1F, 0.4F, 0.1F}, {0.2F, 0.3F, 0.5F, 0.4F}, {0.5F, 0.2F, 0.1F}});
    std::vector<Chosen> chosen;
    choose_sections(levels, camera, rules, chosen);
    std::vector<DrawItem> items;
    for (const Chosen& c : chosen) {
        const Levels::Level& level = levels.level(c.level);
        const double size = kSectionEdge << c.level;
        items.push_back({painter.keep(level.meshes[level.cells.box.index(c.section)]), {c.section.x * size, c.section.y * size, c.section.z * size}, static_cast<float>(1 << c.level), c.skirts});
    }
    painter.draw(camera, items);
    if (faces != nullptr) {
        *faces = painter.faces_in_picture();
    }
    return {painter.rgb().begin(), painter.rgb().end()};
}

double difference(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        sum += std::abs(a[i] - b[i]);
    }
    return sum / static_cast<double>(a.size());
}

void test_pictures(const Levels& levels) {
    const Camera camera = Camera::looking({10, 60, -10}, {400, 20, -400}, 70, 320, 180);
    std::size_t faces_all = 0, faces_seen = 0, faces_levels = 0;
    const auto everything = picture(levels, camera, {1e9, false}, 4, &faces_all);
    // Leaving out what is not in view changes no pixel, and neither does the number of threads.
    CHECK(picture(levels, camera, {1e9, true}, 4, &faces_seen) == everything);
    CHECK(picture(levels, camera, {1e9, true}, 1) == everything);
    // Coarser levels draw less and look much the same. The numbers go from 0 to 255.
    const auto coarser = picture(levels, camera, {100, true}, 4, &faces_levels);
    std::println("faces in the picture: {} at full detail, {} with levels; mean difference {:.2f}", faces_seen, faces_levels, difference(everything, coarser));
    CHECK(faces_all == faces_seen && faces_levels < faces_seen);
    CHECK(difference(everything, coarser) < 8);
    // Under the horizon there are no holes to the sky, also where levels meet. Looking down, sky-blue would be a hole.
    const Camera down = Camera::looking({250, 180, -250}, {256, 0, -262}, 60, 320, 180);
    const auto sky = picture(levels, Camera::looking({250, 5000, -250}, {250, 9000, -251}, 60, 320, 180), {60, true}, 2);
    const auto ground = picture(levels, down, {60, true}, 2);
    const auto is_hole = [](const std::vector<std::uint8_t>& in, std::size_t i) { return in[i + 2] > 200 && in[i] > 150; };
    for (std::size_t i = 0; i < ground.size(); i += 3) {
        CHECK(!is_hole(ground, i));
        CHECK(is_hole(sky, i));  // or a hole would not be noticed
    }
    CHECK(sky[0] > 100 && sky[2] > sky[0]);
}

void test_meshes_can_go(Jobs& jobs) {
    SoftwarePainter painter(8, 8, jobs);
    const MeshHandle a = painter.keep({}), b = painter.keep({});
    painter.forget(a);
    CHECK(painter.keep({}) != a && painter.keep({}) != b);
}

// A handle that was given back must not show the mesh that has its place now.
void test_old_handles(Jobs& jobs, const Levels& levels) {
    SoftwarePainter painter(64, 64, jobs);
    painter.use_materials(std::vector<Material>{{}, {0.3F, 0.3F, 0.3F}, {0.1F, 0.4F, 0.1F}, {0.2F, 0.3F, 0.5F, 0.4F}, {0.5F, 0.2F, 0.1F}});
    const auto& cells = levels.level(0).cells;
    const auto& meshes = levels.level(0).meshes;
    const auto full = static_cast<std::size_t>(std::ranges::max_element(meshes, {}, [](const Mesh& mesh) { return mesh.vertices.size(); }) - meshes.begin());
    CHECK(!meshes[full].empty() && cells.sections.size() == meshes.size());
    const Camera camera = Camera::looking({16, 80, 16}, {16.5, 0, 16.5}, 60, 64, 64);
    const auto faces = [&](MeshHandle mesh) {
        painter.draw(camera, std::vector<DrawItem>{{mesh, {}, 1, 0}});
        return painter.faces_in_picture();
    };
    const MeshHandle old = painter.keep(meshes[full]);
    CHECK(faces(old) > 0);
    painter.forget(old);
    const MeshHandle now = painter.keep(meshes[full]);  // in the same place
    CHECK(faces(now) > 0 && faces(old) == 0);
    painter.forget(old);  // a second time: must leave the new one alone
    CHECK(faces(now) > 0);
    CHECK(faces(static_cast<MeshHandle>(12345)) == 0 && faces(MeshHandle{}) == 0);  // never given out
}

}  // namespace

int main() {
    Jobs jobs(4);
    const std::vector<Look> looks = sample_looks();
    const LookTable near(looks), far(far_looks(looks));
    test_halving(far);
    const Region region = sample_region();
    const Levels levels(region, near, far, jobs);
    Jobs alone(1);
    const Levels again(region, near, far, alone);
    std::size_t rectangles[kLevels]{};
    for (int i = 0; i < kLevels; ++i) {
        CHECK(levels.level(i).cells.sections == again.level(i).cells.sections && levels.level(i).meshes == again.level(i).meshes);
        for (const Mesh& mesh : levels.level(i).meshes) {
            rectangles[i] += mesh.rectangles();
        }
        CHECK(i == 0 || rectangles[i] < rectangles[i - 1]);
    }
    test_choice(levels);
    test_pictures(levels);
    test_meshes_can_go(jobs);
    test_old_handles(jobs, levels);
}
