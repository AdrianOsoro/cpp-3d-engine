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
    test_small_things(*card);
    test_no_more_handles(*card, levels);
}
