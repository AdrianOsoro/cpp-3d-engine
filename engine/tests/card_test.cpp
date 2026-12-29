// The graphics card's pictures against the software painter's, and meshes that come and go. Nothing appears on the desktop.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <print>
#include <vector>

#include "engine/card/card_painter.hpp"
#include "engine/card/named.hpp"
#include "engine/draw/software_painter.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/dice.hpp"
#include "engine/view/levels.hpp"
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
    };
    const std::vector<View> views{
        {"street", at(40.5, 11, 50), at(24, 12, 24), 1e9},     {"above", at(10, 90, 10), at(140, 0, 150), 1e9}, {"levels", at(4, 40, 4), at(250, 0, 250), 40},
        {"tree", at(43.7, 8.3, 40.2), at(50, 13, 48), 1e9},     {"down", at(100, 80, 100), at(100.01, 0, 100), 1e9}, {"sky", at(100, 80, 100), at(180, 200, 60), 1e9},
        {"through glass", at(10, 30, 25), at(60, 31, 27), 1e9},
    };
    for (const View& view : views) {
        const Camera camera = Camera::looking(view.from, view.to, 75, kWidth, kHeight);
        SoftwarePainter software(kWidth, kHeight, jobs);
        CardPainter fast(card, kWidth, kHeight, 1);
        software.use_materials(kMaterials);
        fast.use_materials(kMaterials);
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
    items = scene(levels, camera, 1e9, busy);
    busy.draw(camera, items);
    CHECK(busy.rgb() == expected);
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
    CHECK(painter.keep({}) == empty);
    CHECK(throws<std::out_of_range>([&] { painter.draw({}, std::vector<DrawItem>{{static_cast<MeshHandle>(9), {}, 1, 0}}); }));
}

// All sections, whichever way a camera looks.
std::vector<DrawItem> whole_scene(const Levels& levels, Painter& painter) { return scene(levels, Camera::looking(at(-400, 400, -400), at(128, 0, 128), 90, kWidth, kWidth), 1e9, painter); }

// Sixteen pixels for each one, mixed as the eye would: what every way to smooth edges tries to come near. Samples are no measure,
// since they do nothing for the holes in leaves.
std::vector<std::uint8_t> sixteen_for_one(Card& card, const Levels& levels, const Camera& camera) {
    constexpr int kTimes = 4;
    CardPainter painter(card, kWidth * kTimes, kHeight * kTimes, 4);
    painter.use_materials(kMaterials);
    painter.draw(camera, whole_scene(levels, painter));
    const std::vector<std::uint8_t> large = painter.rgb();
    std::vector<int> sums(static_cast<std::size_t>(kWidth) * kHeight * 3);
    for (std::size_t y = 0; y < std::size_t{kHeight} * kTimes; ++y) {
        for (std::size_t x = 0; x < std::size_t{kWidth} * kTimes * 3; ++x) {
            sums[y / kTimes * kWidth * 3 + x / 3 / kTimes * 3 + x % 3] += large[y * kWidth * kTimes * 3 + x];
        }
    }
    std::vector<std::uint8_t> out;
    for (const int sum : sums) {
        out.push_back(static_cast<std::uint8_t>(sum / (kTimes * kTimes)));
    }
    return out;
}

// Edges smoothed over time: as good as many samples where all stands still, and nothing of the past where something has changed.
void test_smooth_over_time(Card& card, const Levels& levels, const std::filesystem::path& folder) {
    const Camera camera = Camera::looking(at(40.5, 11, 50), at(24, 12, 24), 75, kWidth, kHeight);
    struct Set {
        CardPainter painter;
        std::vector<DrawItem> items;
        Set(Card& card, const Levels& levels, int samples, Smooth smooth) : painter(card, kWidth, kHeight, samples, smooth) {
            painter.use_materials(kMaterials);
            items = whole_scene(levels, painter);
        }
        std::vector<std::uint8_t> after(const Camera& camera, std::span<const DrawItem> what, int pictures) {
            for (int i = 0; i < pictures; ++i) {
                painter.draw(camera, what);
            }
            return painter.rgb();
        }
        std::vector<std::uint8_t> after(const Camera& camera, int pictures) { return after(camera, items, pictures); }
    };
    Set four(card, levels, 4, Smooth::nothing), rough(card, levels, 1, Smooth::nothing), within(card, levels, 1, Smooth::picture), time(card, levels, 1, Smooth::time);
    const auto compare = [&](const char* what, const Camera& seen, const std::vector<std::uint8_t>& mixed) {
        const auto wanted = sixteen_for_one(card, levels, seen);
        const double one = difference(rough.after(seen, 1), wanted).mean, over_time = difference(mixed, wanted).mean;
        std::println("{} against 16 pixels for each: 1 sample {:.2f} of 255, 4 samples {:.2f}, smoothed within the picture {:.2f}, over time {:.2f}", what, one, difference(four.after(seen, 1), wanted).mean,
                     difference(within.after(seen, 1), wanted).mean, over_time);
        write_png(folder / std::format("card_test_smooth_{}.png", what), kWidth, kHeight, mixed);
        return over_time / one;
    };
    const Place tree = at(43.7, 8.3, 40.2);
    const Camera leaves = Camera::looking(tree, at(50, 13, 48), 75, kWidth, kHeight), above = Camera::looking(at(10, 90, 10), at(140, 0, 150), 75, kWidth, kHeight);
    CHECK(compare("above", above, time.after(above, 40)) < 0.6);
    const auto still = time.after(leaves, 40);
    CHECK(compare("leaves", leaves, still) < 0.6);
    // It must not go on changing, or edges would crawl.
    const double restless = difference(time.after(leaves, 1), still).mean;
    std::println("from one picture to the next: {:.3f}", restless);
    CHECK(restless < 0.25);

    // While one walks and turns the edges stay smooth, and nothing smears.
    Camera last = leaves;
    for (int i = 0; i < 30; ++i) {
        last = Camera::looking({tree.x - 0.03 * i, tree.y + 0.02 * std::sin(i * 0.5), tree.z - 0.07 * i}, at(50 + 0.1 * i, 13, 48), 75, kWidth, kHeight);
        time.painter.draw(last, time.items);
    }
    CHECK(compare("walking", last, time.painter.rgb()) < 1);

    // A thing in front of all is taken away, or goes away: where it was there is the land again, at once.
    const auto with = [&](Set& set, Place where) {
        std::vector<DrawItem> items = set.items;
        items.insert(items.begin(), {items.front().mesh, where, 1.0F / 16, 0});
        return items;
    };
    const Place in_front = at(37, 10.5, 43);
    const auto wanted = four.after(camera, 1), thing = four.after(camera, with(four, in_front), 1);
    CHECK(difference(thing, wanted).far_off > 0.01);  // or the test would prove nothing
    const auto gone = [&](const std::vector<std::uint8_t>& now, std::string_view what) {
        // Only where the thing was, and only what is nearer to the thing than to the land.
        std::size_t was = 0, ghost = 0;
        for (std::size_t i = 0; i < now.size(); i += 3) {
            int apart = 0, to_thing = 0, to_land = 0;
            for (std::size_t c = 0; c < 3; ++c) {
                apart += std::abs(thing[i + c] - wanted[i + c]);
                to_thing += std::abs(now[i + c] - thing[i + c]);
                to_land += std::abs(now[i + c] - wanted[i + c]);
            }
            was += apart > 90 ? 1 : 0;
            ghost += apart > 90 && to_thing < to_land ? 1 : 0;
        }
        std::println("{}: {} of {} pixels still show it", what, ghost, was);
        return static_cast<double>(ghost) < 0.02 * static_cast<double>(was);
    };
    CHECK(gone(time.after(camera, 30), "before it was there"));  // so many edges are nearer to its colour by chance
    time.after(camera, with(time, in_front), 30);
    write_png(folder / "card_test_smooth_thing.png", kWidth, kHeight, time.painter.rgb());
    CHECK(gone(time.after(camera, 1), "one picture after a block was taken"));
    CHECK(gone(time.after(camera, 1), "two pictures after it"));
    time.after(camera, 30);
    for (int i = 0; i < 40; ++i) {
        time.painter.draw(camera, with(time, {in_front.x + (i < 38 ? 0.0 : 6.0), in_front.y, in_front.z}));
    }
    CHECK(gone(time.painter.rgb(), "two pictures after a creature went on"));

    // Somewhere else at once, or in a picture of another size: just as if it had only begun.
    const Camera elsewhere = Camera::looking(at(100, 40, 100), at(180, 0, 60), 75, kWidth, kHeight);
    Set fresh(card, levels, 1, Smooth::time);
    CHECK(time.after(elsewhere, 1) == fresh.after(elsewhere, 1));
    time.painter.forget_pictures();
    fresh.painter.forget_pictures();
    CHECK(time.after(camera, 1) == fresh.after(camera, 1));
    time.painter.resize(kWidth / 2, kHeight / 2);
    fresh.painter.resize(kWidth / 2, kHeight / 2);
    fresh.painter.forget_pictures();
    CHECK(time.after(camera, 1) == fresh.after(camera, 1));

    time.painter.resize(kWidth, kHeight);
    fresh.painter.resize(kWidth, kHeight);
    // The way can be changed while playing, and nothing of the old one is left.
    time.painter.smooth_by(4, Smooth::nothing);
    CHECK(time.after(leaves, 1) == four.after(leaves, 1));
    time.painter.smooth_by(1, Smooth::time);
    fresh.painter.forget_pictures();
    CHECK(time.after(leaves, 3) == fresh.after(leaves, 3));

    // Another share of the pixels throws nothing away.
    time.after(leaves, 40);
    time.painter.draw_share(0.67);
    fresh.painter.draw_share(0.67);
    fresh.painter.forget_pictures();
    rough.painter.draw_share(0.67);
    const auto best = sixteen_for_one(card, levels, leaves);
    const double kept = difference(time.after(leaves, 1), best).mean, begun = difference(fresh.after(leaves, 1), best).mean;
    const auto fewer = time.after(leaves, 60);
    write_png(folder / "card_test_smooth_fewer.png", kWidth, kHeight, fewer);
    const double enlarged = difference(rough.after(leaves, 1), best).mean, settled = difference(fewer, best).mean;
    std::println("with 67 % of the pixels: {:.2f} at once, {:.2f} without the pictures before, {:.2f} after a second; FSR 1 {:.2f}", kept, begun, settled, enlarged);
    CHECK(kept < begun);
    CHECK(settled < enlarged);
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
    test_small_things(*card);
    test_smooth_over_time(*card, levels, std::filesystem::current_path());
}
