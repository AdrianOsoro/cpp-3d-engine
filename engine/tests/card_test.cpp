// The graphics card's pictures against the software painter's, and meshes that come and go. Nothing appears on the desktop.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <print>
#include <stdexcept>
#include <vector>

#include "engine/base/handles.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/card/named.hpp"
#include "engine/draw/software_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/view/levels.hpp"
#include "engine/view/model.hpp"
#include "engine/view/tone.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 480, kHeight = 270;

enum : CellId { nothing, stone, grass, glass, leaves, lamp, step };

std::vector<Look> sample_looks() {
    std::vector<Look> looks(7);
    for (std::size_t id = 0; id < looks.size(); ++id) {
        looks[id].body = static_cast<std::uint16_t>(id);
        looks[id].material.fill(static_cast<std::uint16_t>(id));
    }
    looks[nothing].empty = true;
    looks[glass].layer = Layer::see_through;
    looks[leaves].layer = Layer::cut_out;
    looks[lamp].boxes = {{{4, 4, 4}, {12, 13, 11}}};
    looks[step].boxes = {{{0, 0, 0}, {16, 8, 16}}, {{0, 8, 8}, {16, 16, 16}}};
    return looks;
}
const std::vector<Material> kMaterials{{}, {0.3F, 0.3F, 0.3F}, {0.1F, 0.4F, 0.1F}, {0.2F, 0.3F, 0.5F, 0.4F}, {0.05F, 0.2F, 0.04F}, {1, 0.8F, 0.4F, 1, true}, {0.5F, 0.2F, 0.1F}};
// The same, polished: wet stone, leaves of wax, smooth glass, copper.
const std::vector<Material> kPolished{{}, {0.3F, 0.3F, 0.3F, 1, false, 0.3F}, {0.1F, 0.4F, 0.1F, 1, false, 0.5F, 0.5F}, {0.2F, 0.3F, 0.5F, 0.4F, false, 0}, {0.05F, 0.2F, 0.04F, 1, false, 0.2F}, {1, 0.8F, 0.4F, 1, true}, {0.9F, 0.5F, 0.3F, 1, false, 0.15F, 1}};

// Hills with towers half of glass, trees, stairs and lamps, far from the middle of the world, where floats would shake.
constexpr Int3 kFar{204800, 0, -102400};
Region sample_region() {
    Region region;
    region.low = kFar + Int3{0, -32, 0};
    region.high = kFar + Int3{256, 96, 256};
    region.names = {"nothing", "stone", "grass", "glass", "leaves", "lamp", "step"};
    const Box3 box = region.box();
    Dice dice;
    static Cells cells;
    for (std::size_t i = 0; i < box.size(); ++i) {
        for (int y = 0; y < 32; ++y) {
            for (int z = 0; z < 32; ++z) {
                for (int x = 0; x < 32; ++x) {
                    const Int3 p = box.place(i) * kSectionEdge + Int3{x, y, z} - kFar;
                    const int ground = static_cast<int>(8 * std::sin(p.x * 0.04) * std::cos(p.z * 0.05));
                    const int tx = p.x % 64, tz = p.z % 64;
                    CellId id = p.y < ground ? stone : p.y == ground ? grass : nothing;
                    if (p.y > ground) {
                        if (tx >= 20 && tx < 32 && tz >= 20 && tz < 32 && p.y < 60) {
                            id = tx == 20 && p.y % 5 != 0 ? glass : stone;
                        } else if (std::hypot(tx - 50, p.y - ground - 9, tz - 48) < 5) {
                            id = leaves;
                        } else if (p.y == ground + 1 && dice.next(90) == 0) {
                            id = dice.next(2) == 0 ? lamp : step;
                        }
                    }
                    cells[cell_index(x, y, z)] = id;
                }
            }
        }
        region.sections.push_back(PackedSection::pack(cells));
    }
    return region;
}

std::vector<DrawItem> scene(const Levels& levels, const Camera& camera, double full_detail, Painter& painter) {
    std::vector<Chosen> chosen;
    choose_sections(levels, camera, {full_detail, true}, chosen);
    std::vector<DrawItem> items;
    for (const Chosen& c : chosen) {
        const Levels::Level& level = levels.level(c.level);
        const double size = kSectionEdge << c.level;
        items.push_back({painter.keep(level.meshes[level.cells.box.index(c.section)]), {c.section.x * size, c.section.y * size, c.section.z * size}, static_cast<float>(1 << c.level), c.skirts});
    }
    return items;
}

struct Difference {
    double mean = 0;        // of all colours, 0..255
    double far_off = 0;     // share of pixels that differ by more than 40 in a colour
};
Difference difference(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b) {
    CHECK(a.size() == b.size());
    Difference out;
    for (std::size_t i = 0; i < a.size(); i += 3) {
        int most = 0;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const int gap = std::abs(a[i + channel] - b[i + channel]);
            out.mean += gap / static_cast<double>(a.size());
            most = std::max(most, gap);
        }
        out.far_off += most > 40 ? 3.0 / static_cast<double>(a.size()) : 0;
    }
    return out;
}

Place at(double x, double y, double z) { return {kFar.x + x, kFar.y + y, kFar.z + z}; }

void test_same_pictures(Card& card, const Levels& levels, const std::filesystem::path& folder) {
    Jobs jobs;
    struct View {
        const char* name;
        Place from, to;
        double full_detail;
        const std::vector<Material>& materials = kMaterials;
    };
    const std::vector<View> views{
        {"street", at(40.5, 11, 50), at(24, 12, 24), 1e9},     {"above", at(10, 90, 10), at(140, 0, 150), 1e9}, {"levels", at(4, 40, 4), at(250, 0, 250), 40},
        {"tree", at(43.7, 8.3, 40.2), at(50, 13, 48), 1e9},     {"down", at(100, 80, 100), at(100.01, 0, 100), 1e9}, {"sky", at(100, 80, 100), at(180, 200, 60), 1e9},
        {"through glass", at(10, 30, 25), at(60, 31, 27), 1e9},  {"polished", at(40.5, 11, 50), at(24, 12, 24), 1e9, kPolished}, {"polished down", at(70, 60, 100), at(60, 0, 60), 1e9, kPolished},
    };
    for (const View& view : views) {
        const Camera camera = Camera::looking(view.from, view.to, 75, kWidth, kHeight);
        SoftwarePainter software(kWidth, kHeight, jobs);
        CardPainter fast(card, kWidth, kHeight, 1);
        software.use_materials(view.materials);
        fast.use_materials(view.materials);
        software.draw(camera, scene(levels, camera, view.full_detail, software));
        fast.draw(camera, scene(levels, camera, view.full_detail, fast));
        const std::vector<std::uint8_t> picture = fast.rgb();
        write_png(folder / (std::string("card_test_") + view.name + ".png"), kWidth, kHeight, picture);
        write_png(folder / (std::string("card_test_") + view.name + "_software.png"), kWidth, kHeight, software.rgb());
        const Difference d = difference(picture, software.rgb());
        std::println("{:14} mean difference {:.2f} of 255, {:.2f} % of the pixels far off; {} triangles in {} calls", view.name, d.mean, d.far_off * 100, fast.numbers().triangles, fast.numbers().calls);
        CHECK(d.mean < 1.0 && d.far_off < 0.015);
    }
}

// Meshes come and go for a long while, also between pictures that are still being drawn. What stays must look as if nothing
// had happened, and what is gone must leave its memory.
void test_coming_and_going(Card& card, const Levels& levels) {
    const Camera camera = Camera::looking(at(10, 90, 10), at(140, 0, 150), 75, kWidth, kHeight);
    CardPainter fresh(card, kWidth, kHeight, 1), busy(card, kWidth, kHeight, 1);
    fresh.use_materials(kMaterials);
    busy.use_materials(kMaterials);
    fresh.draw(camera, scene(levels, camera, 1e9, fresh));
    const std::vector<std::uint8_t> expected = fresh.rgb();

    std::vector<DrawItem> items = scene(levels, camera, 1e9, busy);
    CHECK(busy.numbers().mesh_bytes == fresh.numbers().mesh_bytes);
    const std::vector<Mesh>& meshes = levels.level(0).meshes;
    std::vector<MeshHandle> strangers;
    Dice dice;
    for (int frame = 0; frame < 120; ++frame) {
        for (int i = 0; i < 12; ++i) {
            strangers.push_back(busy.keep(meshes[dice.next(static_cast<std::uint32_t>(meshes.size()))]));
        }
        while (strangers.size() > 40) {
            const std::size_t which = dice.next(static_cast<std::uint32_t>(strangers.size()));
            busy.forget(strangers[which]);
            strangers[which] = strangers.back();
            strangers.pop_back();
        }
        busy.draw(camera, items);
        if (frame % 40 == 39) {
            CHECK(busy.rgb() == expected);
        }
    }
    for (const MeshHandle one : strangers) {
        busy.forget(one);
    }
    CHECK(busy.numbers().mesh_bytes == fresh.numbers().mesh_bytes);
    for (const DrawItem& item : items) {
        busy.forget(item.mesh);
    }
    CHECK(busy.numbers().mesh_bytes == 0 && busy.numbers().reserved_bytes == 0);
    busy.draw(camera, {});  // nothing but sky
    const std::vector<std::uint8_t> sky = busy.rgb();
    CHECK(sky[2] > 150 && sky[2] > sky[0]);
    const std::vector<DrawItem> old = items;
    items = scene(levels, camera, 1e9, busy);
    busy.draw(camera, items);
    CHECK(busy.rgb() == expected);
    busy.draw(camera, old);  // others have their places now
    CHECK(busy.rgb() == sky);
    for (const DrawItem& item : old) {
        busy.forget(item.mesh);  // a second time
    }

    // While the card draws them, all are given back, and so many others come that they are sent off before the picture is
    // done: into the same places, and into new memory where a whole buffer was let go.
    const auto longest = std::ranges::max_element(meshes, {}, [](const Mesh& mesh) { return mesh.vertices.size(); });
    for (int round = 0; round < 5; ++round) {
        for (int i = 0; i < 10; ++i) {
            busy.draw(camera, items);
        }
        for (const DrawItem& item : items) {
            busy.forget(item.mesh);
        }
        std::vector<MeshHandle> others;
        for (std::size_t bytes = 0; bytes < 80'000'000; bytes += longest->rectangles() * 16) {
            others.push_back(busy.keep(*longest));
        }
        CHECK(busy.rgb() == expected);
        for (const MeshHandle one : others) {
            busy.forget(one);
        }
        items = scene(levels, camera, 1e9, busy);
    }
}

// How much neighbours differ on average: high where edges are sharp.
double contrast(std::span<const std::uint8_t> picture) {
    double sum = 0;
    for (std::size_t i = 3; i < picture.size(); ++i) {
        sum += std::abs(picture[i] - picture[i - 3]);
    }
    return sum / static_cast<double>(picture.size());
}
// The mean difference if `a` were moved by some pixels.
double moved(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b, int right, int down) {
    double sum = 0;
    int count = 0;
    for (int y = 2; y < kHeight - 2; ++y) {
        for (int x = 2 * 3; x < (kWidth - 2) * 3; ++x, ++count) {
            sum += std::abs(a[static_cast<std::size_t>((y + down) * kWidth * 3 + x + right * 3)] - b[static_cast<std::size_t>(y * kWidth * 3 + x)]);
        }
    }
    return sum / count;
}

// Fewer pixels, made larger again: near the full picture, not moved by even a pixel, and FSR 1 is nearer and sharper than
// mixing. (Sharpened too much it is not nearer: see fsr1_sharpen.frag.)
void test_enlarging(Card& card, const Levels& levels, const std::filesystem::path& folder) {
    const Camera camera = Camera::looking(at(40.5, 11, 50), at(24, 12, 24), 75, kWidth, kHeight);
    CardPainter painter(card, kWidth, kHeight, 4);
    painter.use_materials(kMaterials);
    const std::vector<DrawItem> items = scene(levels, camera, 1e9, painter);
    painter.draw(camera, items);
    const std::vector<std::uint8_t> full = painter.rgb();
    for (const double share : {0.77, 0.67, 0.5}) {
        double soft = 0, mixed = 0;
        for (const Enlarge how : {Enlarge::linear, Enlarge::fsr1}) {
            painter.draw_share(share, how);
            CHECK(painter.width() == kWidth && painter.scene_width() == std::lround(kWidth * share) && painter.scene_height() == std::lround(kHeight * share));
            painter.draw(camera, items);
            const std::vector<std::uint8_t> picture = painter.rgb();
            const bool fsr = how == Enlarge::fsr1;
            write_png(folder / std::format("card_test_{:.0f}_{}.png", share * 100, fsr ? "fsr1" : "linear"), kWidth, kHeight, picture);
            const Difference d = difference(picture, full);
            std::println("{:.0f} % {:6}   mean difference {:.2f} of 255 to the full picture, {:.2f} % of the pixels far off", share * 100, fsr ? "FSR 1" : "linear", d.mean, d.far_off * 100);
            CHECK(d.mean < 4);
            const double here = moved(picture, full, 0, 0);
            CHECK(here < moved(picture, full, 1, 0) && here < moved(picture, full, -1, 0) && here < moved(picture, full, 0, 1) && here < moved(picture, full, 0, -1));
            CHECK(!fsr || (contrast(picture) > soft && d.mean < mixed));
            soft = contrast(picture);
            mixed = d.mean;
        }
    }
    painter.draw_share(1);
    painter.draw(camera, items);
    CHECK(painter.rgb() == full);
    // Letters are not enlarged: where they are, nothing else shows.
    Flat flat;
    flat.box(0, 0, 60, 14, {20, 20, 20});
    flat.text(3, 3, 1, "sharp", {240, 240, 240});
    painter.put_on_top(flat);
    painter.draw(camera, items);
    const std::vector<std::uint8_t> written = painter.rgb();
    painter.draw_share(0.5);
    painter.draw(camera, items);
    const std::vector<std::uint8_t> half = painter.rgb();
    CHECK(std::equal(written.begin(), written.begin() + 3 * 60, half.begin()));
    for (const double wrong : {0.0, 0.4, 1.1}) {
        CHECK(throws<std::invalid_argument>([&] { painter.draw_share(wrong); }));
    }
    CHECK(throws<std::invalid_argument>([&] { painter.draw_share(std::nan("")); }));
}

// What lies on top is the same as paint() makes it, but for the last bit of rounding.
void test_flat(Card& card) {
    CardPainter painter(card, 200, 120, 4);
    painter.draw({}, {});
    std::vector<std::uint8_t> expected = painter.rgb();
    Flat flat;
    flat.box(-5, 100, 30, 40, {200, 10, 20, 100});
    flat.frame(50, 60, 40, 30, 3, {0, 255, 0});
    flat.text(4, 6, 2, "Caf\u00e9 \u014ctepoti\n12:34 (x)", {255, 240, 200});
    flat.text(150, 90, 3, "over the edge", {255, 255, 255, 120});
    paint(flat.boxes(), expected, 200, 120);
    painter.put_on_top(flat);
    painter.draw({}, {});
    const std::vector<std::uint8_t> picture = painter.rgb();
    int most = 0;
    for (std::size_t i = 0; i < picture.size(); ++i) {
        most = std::max(most, std::abs(picture[i] - expected[i]));
    }
    std::println("flat things differ from paint() by {} of 255 at most", most);
    CHECK(most <= 2);
}

// The outline of a cell darkens some pixels round its edges, hides behind what is nearer, and may lie behind the eye.
void test_outline(Card& card, const Levels& levels, const std::filesystem::path& folder) {
    const Camera camera = Camera::looking(at(40.5, 11, 50), at(24, 12, 24), 75, kWidth, kHeight);
    CardPainter painter(card, kWidth, kHeight, 4);
    painter.use_materials(kMaterials);
    const std::vector<DrawItem> items = scene(levels, camera, 1e9, painter);
    painter.draw(camera, items);
    const std::vector<std::uint8_t> without = painter.rgb();
    const auto changed = [&](const BoxEdges& edges) {
        painter.show_edges(edges);
        painter.draw(camera, items);
        const std::vector<std::uint8_t> with = painter.rgb();
        int count = 0;
        for (std::size_t i = 0; i < with.size(); i += 3) {
            count += with[i] != without[i] || with[i + 1] != without[i + 1] || with[i + 2] != without[i + 2] ? 1 : 0;
        }
        return count;
    };
    const auto ahead = [&](double metres) { return Place{camera.eye.x + camera.forward.x * metres, camera.eye.y + camera.forward.y * metres, camera.eye.z + camera.forward.z * metres}; };
    const auto cube = [](Place middle) { return BoxEdges{{middle.x - 0.5, middle.y - 0.5, middle.z - 0.5}, {middle.x + 0.5, middle.y + 0.5, middle.z + 0.5}}; };
    const int open = changed(cube(ahead(3)));
    write_png(folder / "card_test_outline.png", kWidth, kHeight, painter.rgb());
    CHECK(open > 300 && open < kWidth * kHeight / 8);
    CHECK(changed(cube(ahead(900))) == 0);  // behind the houses
    CHECK(changed(cube(ahead(-5))) == 0);   // behind the eye
    CHECK(changed(cube(camera.eye)) > 0);                             // all round it
    painter.show_edges(std::nullopt);
    painter.draw(camera, items);
    CHECK(painter.rgb() == without);
}

// Seen from above, a floor in the corner of two walls: darkest where the walls meet, as bright as ever away from them, and the
// same on both sides of the line through the corner.
void test_corners(Card& card, const std::filesystem::path& folder) {
    Region region;
    region.low = kFar;
    region.high = kFar + Int3{32, 32, 32};
    region.names = {"nothing", "stone"};
    static Cells cells;
    for (int i = 0; i < 32 * 32 * 32; ++i) {
        const Int3 p{i % 32, i / 1024, i / 32 % 32};
        cells[cell_index(p.x, p.y, p.z)] = p.y < 2 || (p.y < 4 && (p.x == 10 || p.z == 10)) ? stone : nothing;
    }
    region.sections.push_back(PackedSection::pack(cells));
    const std::vector<Look> looks = sample_looks();
    const LookTable table(looks);
    const PackedSection air;
    SectionBlock block;
    block.fill(&air);
    block[kMiddle] = &region.sections[0];
    const Mesh shaded = mesh_section(table, block);
    Mesh plain = shaded;
    plain.shading = {};
    const auto picture_of = [&](const Mesh& mesh, const Camera& camera) {
        CardPainter painter(card, kWidth, kHeight, 1);
        painter.draw_film(false);  // what is measured here is light, and not how film shows it
        painter.use_materials(kMaterials);
        painter.draw(camera, std::vector<DrawItem>{{painter.keep(mesh), at(0, 0, 0), 1, 0}});
        return painter.rgb();
    };
    struct View {
        Camera camera;
        std::vector<std::uint8_t> with, without;
    };
    const auto look = [&](Place from, Place to) {
        const Camera camera = Camera::looking(from, to, 60, kWidth, kHeight);
        return View{camera, picture_of(shaded, camera), picture_of(plain, camera)};
    };
    const View above = look(at(14, 20, 14), at(14, 0, 14.001));  // the floor, in the sun
    const View beside = look(at(20, 6, 20), at(11, 3, 20.001));  // the wall's side away from the sun
    write_png(folder / "card_test_corners.png", kWidth, kHeight, above.with);
    // By how much the shade darkens a point of a face, in steps of the screen. It has to be just what is missing of the sky's light:
    // were the sun's own light less as well, corners in the sun would turn grey.
    const Daylight& day = afternoon();
    const auto darkened = [&](const View& view, Vec3 in_section, Side side) {
        const Vec3 to = at(static_cast<double>(in_section.x), static_cast<double>(in_section.y), static_cast<double>(in_section.z)) - view.camera.eye;
        const float deep = dot(to, view.camera.forward);
        const auto px = static_cast<std::size_t>((dot(to, view.camera.right) / deep / view.camera.half_width + 1) / 2 * kWidth);
        const auto py = static_cast<std::size_t>((1 - dot(to, view.camera.up) / deep / view.camera.half_height) / 2 * kHeight);
        const std::size_t pixel = (py * kWidth + px) * 3;
        const float open = open_to_sky(shaded.shading, side, in_section), facing = std::max(0.0F, day.to_sun.y * (side == Side::up ? 1.0F : 0.0F) + day.to_sun.x * (side == Side::east ? 1.0F : 0.0F));
        const Vec3 sky = day.sky_light[index_of(side)], sun = day.sun_light * facing;
        const Vec3 arrives = with_light_thrown_back(open, {kMaterials[stone].red, kMaterials[stone].green, kMaterials[stone].blue});
        const std::array<float, 3> left{(sun.x + sky.x * arrives.x) / (sun.x + sky.x), (sun.y + sky.y * arrives.y) / (sun.y + sky.y), (sun.z + sky.z * arrives.z) / (sun.z + sky.z)};
        const auto shown = [&](std::size_t i) { return static_cast<float>(view.without[pixel + i]) / 255; };
        const Vec3 full = to_light({shown(0), shown(1), shown(2)}, -1), kept = to_screen({full.x * left[0], full.y * left[1], full.z * left[2]}, -1);
        const std::array<float, 3> expected{kept.x * 255, kept.y * 255, kept.z * 255};
        for (std::size_t i = 0; i < 3; ++i) {
            CHECK(std::abs(static_cast<float>(view.with[pixel + i]) - expected[i]) < 2);
        }
        return view.without[pixel] - view.with[pixel];
    };
    const auto darker = [&](double x, double z) { return darkened(above, {static_cast<float>(x), 2, static_cast<float>(z)}, Side::up); };
    std::println("in the sun a corner is {} of 255 darker, beside a wall {}, in the open {}", darker(11.1, 11.1), darker(11.1, 15.5), darker(15.5, 15.5));
    CHECK(darker(11.1, 11.1) > darker(11.1, 15.5) && darker(11.1, 15.5) > darker(11.6, 15.5) && darker(11.6, 15.5) > 0);
    CHECK(darker(15.5, 15.5) == 0 && darker(12.5, 12.5) == 0);
    const int foot = darkened(beside, {11, 2.1F, 20.5F}, Side::east), top = darkened(beside, {11, 3.5F, 20.5F}, Side::east);
    std::println("in the shade the foot of a wall is {} of 255 darker, its top {}", foot, top);
    CHECK(foot > 10 && foot > 2 * darker(11.1, 15.5) && top == 0);
    for (const double a : {0.15, 0.35, 0.65, 0.85}) {
        for (const double b : {0.15, 0.35, 0.65, 0.85}) {
            CHECK(std::abs(darker(11 + a, 11 + b) - darker(11 + b, 11 + a)) <= 2);
        }
    }
}

// Models that are turned every way, with joints, glass and lamps, between the towers and partly behind them.
void test_models(Card& card, const Levels& levels, const std::filesystem::path& folder) {
    Jobs jobs;
    const BoxModel walker = read_model("model walker\ndrives metres\ncolour coat #c03020 #2040c0 #30a040 rough 0.2\ncolour skin #c89070 #7a4a2a #f0c8a8\ncolour lamp #ffffd0 glows\n"
                                       "part body\nbox coat -0.6 1.6 -0.3 0.6 3.4 0.3 front skin\nbox skin -0.3 3.4 -0.3 0.3 4 0.3 top lamp\n"
                                       "part leg on body\npivot 0.3 1.6 0\nswing x 40 by metres every 1.4\nbox skin 0.05 0 -0.2 0.55 1.6 0.2\n", "walker");
    const BoxModel tank = read_model("model tank\ncolour frame #808890 rough 0.3 metal\ncolour pane #4080c0 clear 0.4\npart all\nbox frame -1.5 0 -1.5 1.5 0.4 1.5\nbox pane -1.4 0.4 -1.4 1.4 2.4 1.4\n", "tank");
    Dice dice;
    const Camera camera = Camera::looking(at(4, 24, 4), at(70, 0, 74), 75, kWidth, kHeight);
    std::vector<Placement> walkers, tanks;
    std::vector<std::uint16_t> variants, plain;
    std::vector<Placement> parts(2);
    for (int i = 0; i < 400; ++i) {
        const Transform where{at(dice.next(1200) * 0.1, 6 + dice.next(200) * 0.1, dice.next(1200) * 0.1),
                              turn_about({0, 1, 0}, static_cast<float>(dice.next(628)) * 0.01F) * turn_about({1, 0, 0}, static_cast<float>(dice.next(628)) * 0.01F)};
        place_parts(walker, where, {{static_cast<float>(i) * 0.1F}}, camera.eye, parts);
        walkers.insert(walkers.end(), parts.begin(), parts.end());
        variants.push_back(static_cast<std::uint16_t>(i));  // more than the model has
    }
    for (int i = 0; i < 12; ++i) {
        tanks.push_back(placement(Transform{at(16 + i * 7, 14, 22 + i * 5), turn_about({0, 1, 0}, static_cast<float>(i))}, camera.eye));
        plain.push_back(0);
    }
    const auto draw = [&](Painter& painter, bool with) {
        painter.use_materials(kMaterials);
        const ModelHandle gone = painter.keep_model(tank), first = painter.keep_model(walker), second = painter.keep_model(tank);
        painter.forget_model(gone);
        const std::vector<ModelGroup> groups{{first, walkers, variants}, {second, tanks, plain}};
        painter.place_models(with ? std::span(groups) : std::span<const ModelGroup>());
        painter.draw(camera, scene(levels, camera, 1e9, painter));
    };
    SoftwarePainter software(kWidth, kHeight, jobs);
    CardPainter fast(card, kWidth, kHeight, 1), without(card, kWidth, kHeight, 1);
    draw(software, true);
    draw(fast, true);
    draw(without, false);
    const std::vector<std::uint8_t> picture = fast.rgb();
    write_png(folder / "card_test_models.png", kWidth, kHeight, picture);
    write_png(folder / "card_test_models_software.png", kWidth, kHeight, software.rgb());
    const Difference d = difference(picture, software.rgb()), seen = difference(picture, without.rgb());
    std::println("{:14} mean difference {:.2f} of 255, {:.2f} % of the pixels far off; without the models {:.2f} %", "models", d.mean, d.far_off * 100, seen.far_off * 100);
    CHECK(d.mean < 1.0 && d.far_off < 0.015 && seen.far_off > 0.05);
    CHECK(fast.numbers().triangles == without.numbers().triangles + 400 * 3 * 12 + 12 * 2 * 12 * 2);  // what may be clear is drawn in both passes

    const ModelHandle once = fast.keep_model(tank);
    fast.forget_model(once);
    const std::vector<ModelGroup> stale{{once, tanks, plain}};
    fast.place_models(stale);
    CHECK(throws<std::invalid_argument>([&] { fast.draw(camera, {}); }));
    fast.place_models({});
    fast.draw(camera, {});
}

// Lamps near the ground, in every colour: the card asks only those in its lists, the software painter asks all of them.
void test_lamps(Card& card, const Levels& levels, const std::filesystem::path& folder) {
    Jobs jobs;
    Dice dice;
    std::vector<Lamp> lamps;
    for (int i = 0; i < 60; ++i) {
        const auto part = [&] { return static_cast<float>(dice.next(100)) * 0.8F; };  // bright, for it is day
        lamps.push_back({at(4 + dice.next(900) * 0.1, 5 + dice.next(120) * 0.1, 4 + dice.next(900) * 0.1), {part(), part(), part()}, 4 + static_cast<float>(dice.next(80)) * 0.1F});
    }
    const BoxModel post = read_model("model post\ncolour steel #a0a0a8 rough 0.3 metal\npart all\nbox steel -1 0 -1 1 6 1\n", "post");
    const Camera camera = Camera::looking(at(4, 24, 4), at(70, 0, 74), 75, kWidth, kHeight);
    std::vector<Placement> posts;
    std::vector<std::uint16_t> plain;
    for (int i = 0; i < 40; ++i) {
        posts.push_back(placement(Transform{at(8 + dice.next(800) * 0.1, 3, 8 + dice.next(800) * 0.1), turn_about({0, 1, 0}, static_cast<float>(i))}, camera.eye));
        plain.push_back(0);
    }
    const auto draw = [&](Painter& painter, bool with) {
        painter.use_materials(kMaterials);
        const std::vector<ModelGroup> groups{{painter.keep_model(post), posts, plain}};
        painter.place_models(groups);
        painter.place_lamps(with ? std::span<const Lamp>(lamps) : std::span<const Lamp>());
        painter.draw(camera, scene(levels, camera, 1e9, painter));
    };
    SoftwarePainter software(kWidth, kHeight, jobs);
    CardPainter fast(card, kWidth, kHeight, 1), without(card, kWidth, kHeight, 1);
    Daylight bare = afternoon();  // what is measured here is light, and not how film shows it, see tone.hpp
    bare.exposure = -bare.exposure;
    software.use_daylight(bare);
    fast.draw_film(false);
    without.draw_film(false);
    draw(software, true);
    draw(fast, true);
    draw(without, false);
    const std::vector<std::uint8_t> picture = fast.rgb();
    write_png(folder / "card_test_lamps.png", kWidth, kHeight, picture);
    write_png(folder / "card_test_lamps_software.png", kWidth, kHeight, software.rgb());
    const Difference d = difference(picture, software.rgb()), lit = difference(picture, without.rgb());
    std::println("{:14} mean difference {:.2f} of 255, {:.2f} % of the pixels far off; without the lamps {:.2f} and {:.2f} %", "lamps", d.mean, d.far_off * 100, lit.mean, lit.far_off * 100);
    CHECK(d.mean < 1.0 && d.far_off < 0.015 && lit.mean > 5 * d.mean);
}

// Levels by chance, which fit nothing that stands there: both painters have to make the same of them.
void test_lit_cells(Card& card, const Levels& levels, const std::filesystem::path& folder) {
    Jobs jobs;
    Dice dice;
    const Camera camera = Camera::looking(at(4, 24, 4), at(70, 0, 74), 75, kWidth, kHeight);
    const Int3 low = floor_div(Int3{static_cast<int>(std::floor(at(0, 0, 0).x)), static_cast<int>(std::floor(at(0, 0, 0).y)), static_cast<int>(std::floor(at(0, 0, 0).z))}, kSectionEdge) - Int3{1, 0, 1}, sections{8, 2, 4};
    std::vector<LitTexels> texels(64);
    std::vector<LitSection> changed;
    for (std::size_t i = 0; i < texels.size(); ++i) {
        for (std::size_t k = 0; k < kSectionCells; ++k) {
            const bool open = dice.next(5) != 0;
            texels[i][4 * k] = static_cast<std::uint8_t>(open ? 17 * dice.next(16) : 0);
            texels[i][4 * k + 1] = static_cast<std::uint8_t>(open ? 17 * dice.next(16) : 0);
            texels[i][4 * k + 2] = open ? 255 : 0;
        }
        changed.push_back({low + Int3{static_cast<int>(i) % 8, static_cast<int>(i) / 32, static_cast<int>(i) / 8 % 4}, &texels[i]});
    }
    const auto draw = [&](Painter& painter, bool with) {
        painter.use_materials(kMaterials);
        if (with) {
            painter.light_cells({low, sections, {3, 2, 1}, changed});
        }
        painter.draw(camera, scene(levels, camera, 1e9, painter));
    };
    SoftwarePainter software(kWidth, kHeight, jobs);
    CardPainter fast(card, kWidth, kHeight, 1), without(card, kWidth, kHeight, 1);
    draw(software, true);
    draw(fast, true);
    draw(without, false);
    const std::vector<std::uint8_t> picture = fast.rgb();
    write_png(folder / "card_test_lit_cells.png", kWidth, kHeight, picture);
    write_png(folder / "card_test_lit_cells_software.png", kWidth, kHeight, software.rgb());
    const Difference d = difference(picture, software.rgb()), lit = difference(picture, without.rgb());
    std::println("{:14} mean difference {:.2f} of 255, {:.2f} % of the pixels far off; without them {:.2f} and {:.2f} %", "light of cells", d.mean, d.far_off * 100, lit.mean, lit.far_off * 100);
    CHECK(d.mean < 1.0 && d.far_off < 0.015 && lit.mean > 5 * d.mean);
    fast.light_cells({});  // and all is as it was
    fast.draw(camera, scene(levels, camera, 1e9, fast));
    CHECK(fast.rgb() == without.rgb());
}

void test_small_things(Card& card) {
    CardPainter painter(card, 33, 17, 4);
    CHECK(throws<std::logic_error>([&] { painter.rgb(); }));
    painter.draw({}, {});
    CHECK(painter.rgb().size() == 33 * 17 * 3);
    CHECK(throws<std::invalid_argument>([&] { painter.resize(0, 5); }));
    Flat flat;
    flat.text(3, 3, 1, "30 frames\nand more letters than fit in the picture", {240, 240, 240});
    painter.put_on_top(flat);
    for (const int size : {1, 7, 700, 64}) {
        painter.resize(size, size);
        painter.draw_share(size == 7 ? 0.5 : 1);
        painter.draw({}, {});
        CHECK(painter.rgb().size() == static_cast<std::size_t>(size * size * 3));
    }
    const std::vector<std::uint8_t> with = painter.rgb();
    painter.put_on_top({});
    painter.draw({}, {});
    CHECK(painter.rgb() != with);
    const MeshHandle empty = painter.keep({});
    painter.draw({}, std::vector<DrawItem>{{empty, {}, 1, 0x3f}});
    painter.forget(empty);
    CHECK(painter.keep({}) != empty);
}

// Copies more than there is room for, to see that Vulkan's checks notice it and call the buffer by its name. The work is
// thrown away before the card sees it.
void copy_too_much(SDL_GPUDevice* device) {
    const CardBuffer small = make_buffer(device, "a buffer too small", SDL_GPU_BUFFERUSAGE_VERTEX, 16);
    const CardTransfer large = make_transfer(device, "too much for it", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, 4096);
    SDL_GPUCommandBuffer* const buffer = check(SDL_AcquireGPUCommandBuffer(device), "work for the card");
    {
        const CopyPass pass(buffer, "a fault on purpose");
        const SDL_GPUTransferBufferLocation from{large.get(), 0};
        const SDL_GPUBufferRegion to{small.get(), 0, 4096};
        SDL_UploadToGPUBuffer(pass.get(), &from, &to, false);
    }
    SDL_CancelGPUCommandBuffer(buffer);
}

// Every handle is given out. The next mesh is refused, and leaves no room taken that nobody could give back.
void test_no_more_handles(Card& card, const Levels& levels) {
    const std::vector<Mesh>& meshes = levels.level(0).meshes;
    const Mesh& mesh = *std::ranges::find_if(meshes, [](const Mesh& one) { return !one.empty(); });
    CardPainter painter(card, 64, 64, 1);
    painter.use_materials(kMaterials);
    const MeshHandle first = painter.keep({});
    for (std::uint32_t i = 1; i < Handles<MeshHandle, Mesh>::kPlaces; ++i) {
        painter.keep({});  // takes a handle, but no room on the card
    }
    bool refused = false;
    try {
        painter.keep(mesh);
    } catch (const std::length_error&) {
        refused = true;
    }
    CHECK(refused && painter.numbers().mesh_bytes == 0 && painter.numbers().reserved_bytes == 0);
    painter.forget(first);
    painter.forget(painter.keep(mesh));
    CHECK(painter.numbers().mesh_bytes == 0 && painter.numbers().reserved_bytes == 0);
}

}  // namespace

int main(int argc, char** argv) {
    const std::string_view only = argc > 1 ? argv[1] : "";
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    std::println("{}", card->name());
    keep_driver_loaded();
    if (only == "nothing") {  // see find_card.cmake
        return 0;
    }
    if (!only.empty()) {  // see engine_leaks_are_noticed and engine_faults_are_noticed in CMakeLists.txt
        only == "leak" ? forget_on_purpose() : copy_too_much(card->device());
        return 0;
    }
    Jobs jobs;
    const std::vector<Look> looks = sample_looks();
    const Levels levels(sample_region(), LookTable(looks), LookTable(far_looks(looks)), jobs);
    test_same_pictures(*card, levels, std::filesystem::current_path());
    test_coming_and_going(*card, levels);
    test_enlarging(*card, levels, std::filesystem::current_path());
    test_flat(*card);
    test_outline(*card, levels, std::filesystem::current_path());
    test_corners(*card, std::filesystem::current_path());
    test_models(*card, levels, std::filesystem::current_path());
    test_lamps(*card, levels, std::filesystem::current_path());
    test_lit_cells(*card, levels, std::filesystem::current_path());
    test_small_things(*card);
    test_no_more_handles(*card, levels);
}
