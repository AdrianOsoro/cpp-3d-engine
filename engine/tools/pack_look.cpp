// How good pictures are after packing (view/packed_picture.hpp), and how long it takes.
//   engine_pack_look                              a picture of 2048 x 2048 points and all smaller ones, by each way and with one thread and all
//   engine_pack_look FOLDER MODEL.glb ...         every picture inside these models: its size before and after and how like it is. Of the three that came out
//                                                 worst, FOLDER gets the worst corner and the worst one that is nearly smooth: before, after, and 8 times the difference
#include <sys/resource.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <print>
#include <string>
#include <utility>
#include <vector>

#include "engine/base/jobs.hpp"
#include "engine/tools/convert/gltf.hpp"
#include "engine/view/packed_picture.hpp"
#include "render/png.hpp"

using namespace engine;

namespace {

double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
double processor_seconds() {  // of all threads: this tells how long it takes also while others use the computer
    rusage used{};
    getrusage(RUSAGE_SELF, &used);
    return static_cast<double>(used.ru_utime.tv_sec) + static_cast<double>(used.ru_utime.tv_usec) * 1e-6;
}

// Soft paint, a grain, edges between colours and holes, a quarter each, so that every way to write a block is taken.
Image mixed(int edge) {
    Image out{edge, edge, {}};
    std::uint32_t dice = 2463534242;
    const auto byte = [](float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.0F, 255.0F)); };
    for (int y = 0; y < edge; ++y) {
        for (int x = 0; x < edge; ++x) {
            dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5;
            const float u = static_cast<float>(x), v = static_cast<float>(y), grain = static_cast<float>(dice % 40);
            const bool right = x >= edge / 2, low = y >= edge / 2;
            const float wave = 100 + 80 * std::sin(u * 0.01F) * std::cos(v * 0.013F), step = std::sin(u * 0.4F + std::sin(v * 0.3F) * 2) > 0 ? 200.0F : 30.0F;
            const std::array<std::uint8_t, 4> p = !low ? (right ? std::array<std::uint8_t, 4>{byte(wave + grain), byte(wave * 0.8F + grain), byte(wave * 0.6F + grain * 0.5F), 255}
                                                                : std::array<std::uint8_t, 4>{byte(wave), byte(wave * 0.3F), byte(wave * 0.25F), 255})
                                                       : (right ? std::array<std::uint8_t, 4>{byte(wave * 0.5F + grain), byte(wave), byte(grain), byte(step * 2 - 60)}
                                                                : std::array<std::uint8_t, 4>{byte(step), byte(255 - step), byte(wave), 255});
            out.rgba.insert(out.rgba.end(), p.begin(), p.end());
        }
    }
    return out;
}

void measure() {
    const std::vector<Image> sizes = with_smaller_ones(mixed(2048));
    const std::vector<PictureView> views = views_of(sizes);
    Jobs all;
    Jobs one(1);
    std::println("2048 x 2048 points and all smaller ones, the best of five with {} threads, and of one with one", all.threads());
    const auto time = [&](const char* what, const auto& pack) {
        double wall = 1e9, worked = 1e9;
        for (int i = 0; i < 5; ++i) {
            const double from = seconds(), from_worked = processor_seconds();
            pack(all);
            wall = std::min(wall, seconds() - from), worked = std::min(worked, processor_seconds() - from_worked);
        }
        const double from = processor_seconds();
        pack(one);
        std::println("{:<28} {:6.3f} s, in which all threads together worked {:6.2f} s; with one {:6.2f} s", what, wall, worked, processor_seconds() - from);
    };
    time("colours (BC7), for the eye", [&](Jobs& jobs) { static_cast<void>(pack_colours(views, jobs)); });
    time("colours (BC7), as numbers", [&](Jobs& jobs) { static_cast<void>(pack_colours(views, jobs, PackedFor::numbers)); });
    time("two numbers (BC5)", [&](Jobs& jobs) { static_cast<void>(pack_two_numbers(views, 0, 1, jobs)); });
    time("one number (BC4)", [&](Jobs& jobs) { static_cast<void>(pack_one_number(views, 0, jobs)); });
    time("colours unpacked", [&, packed = pack_colours(views, all)](Jobs& jobs) { static_cast<void>(unpacked(packed.sizes[0], packed.packing, jobs)); });
}

struct Seen {
    std::string name;
    Image before, after;
    double likeness = 0;
};

// Mean of the squares of all mistakes in a square of points, and how far its points are from their mean.
constexpr int kCorner = 48, kLarger = 10;
struct Corner {
    int x = 0, y = 0;
    double off = -1, spread = 0;
};
Corner corner(const Seen& seen, int x0, int y0) {
    Corner out{x0, y0, 0, 0};
    for (std::size_t c = 0; c < 3; ++c) {
        double sum = 0, squares = 0;
        for (int y = y0; y < y0 + kCorner; ++y) {
            for (int x = x0; x < x0 + kCorner; ++x) {
                const std::size_t at = 4 * (static_cast<std::size_t>(y) * static_cast<std::size_t>(seen.before.width) + static_cast<std::size_t>(x)) + c;
                const double was = seen.before.rgba[at], off = was - seen.after.rgba[at];
                sum += was, squares += was * was, out.off += off * off / (3 * kCorner * kCorner);
            }
        }
        out.spread += squares / (kCorner * kCorner) - sum * sum / (static_cast<double>(kCorner * kCorner) * kCorner * kCorner);
    }
    return out;
}

// As it is seen before a grey wall: what colour a hole has, nobody sees.
void lay_on_grey(Image& image) {
    for (std::size_t i = 0; i < image.rgba.size(); ++i) {
        const int solid = image.rgba[i / 4 * 4 + 3];
        if (i % 4 < 3) {
            image.rgba[i] = static_cast<std::uint8_t>((image.rgba[i] * solid + 128 * (255 - solid) + 127) / 255);
        }
    }
}

// `stronger`: so many times further from the mean of the corner, to see steps that are too small for the eye.
void show(const Seen& seen, const Corner& where, const std::filesystem::path& path, int stronger = 1) {
    constexpr int kGap = 8, kEdge = kCorner * kLarger;
    const int width = 3 * kEdge + 2 * kGap;
    std::vector<std::uint8_t> rgb(static_cast<std::size_t>(width) * kEdge * 3, 255);
    const std::size_t middle = 4 * (static_cast<std::size_t>(where.y + kCorner / 2) * static_cast<std::size_t>(seen.before.width) + static_cast<std::size_t>(where.x + kCorner / 2));
    for (int y = 0; y < kEdge; ++y) {
        for (int x = 0; x < 3 * kEdge; ++x) {
            const int which = x / kEdge;
            const std::size_t from = 4 * (static_cast<std::size_t>(where.y + y / kLarger) * static_cast<std::size_t>(seen.before.width) + static_cast<std::size_t>(where.x + x % kEdge / kLarger));
            for (std::size_t c = 0; c < 3; ++c) {
                const int was = seen.before.rgba[from + c], is = seen.after.rgba[from + c], mid = seen.before.rgba[middle + c];
                const int told = which == 2 ? 128 + 8 * (is - was) : mid + stronger * ((which == 0 ? was : is) - mid);
                rgb[3 * (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x + which * kGap)) + c] =
                    static_cast<std::uint8_t>(std::clamp(told, 0, 255));
            }
        }
    }
    write_png(path, width, kEdge, rgb);
    std::println("  {}: at {}, {}", path.filename().string(), where.x, where.y);
}

void look(const std::filesystem::path& folder, const std::vector<std::filesystem::path>& models) {
    Jobs jobs;
    std::vector<Seen> all;
    std::println("{:<52} {:>11} {:>9} {:>9} {:>7} {:>8}", "picture", "points", "before", "after", "dB", "seconds");
    for (const std::filesystem::path& path : models) {
        const ShapeModel model = convert::read_gltf(path).model;
        std::size_t before = 0, after = 0;
        double took = 0;
        const auto take = [&](const std::string& kind, std::size_t number, const std::vector<Image>& sizes, auto pack, const std::vector<std::size_t>& which) {
            const double from = seconds();
            const PackedPicture packed = pack(views_of(sizes));
            const double time = seconds() - from;
            std::size_t raw = 0, small = 0;
            for (std::size_t i = 0; i < sizes.size(); ++i) {
                raw += sizes[i].rgba.size(), small += packed.sizes[i].blocks.size();
            }
            Seen seen{path.stem().string().substr(0, 24) + "-" + kind + "-" + std::to_string(number), sizes[0], unpacked(packed.sizes[0], packed.packing, jobs), 0};
            double squares = 0;
            for (std::size_t i = 0; i < seen.before.rgba.size(); i += 4) {
                for (const std::size_t c : which) {
                    squares += std::pow(static_cast<double>(seen.before.rgba[i + c]) - static_cast<double>(seen.after.rgba[i + c]), 2);
                }
            }
            squares /= static_cast<double>(seen.before.rgba.size()) / 4 * static_cast<double>(which.size());
            seen.likeness = squares > 0 ? 10 * std::log10(255.0 * 255.0 / squares) : 99;
            std::println("{:<52} {:>4} x {:>4} {:>6.1f} MB {:>6.1f} MB {:>7.1f} {:>8.3f}", seen.name, seen.before.width, seen.before.height, static_cast<double>(raw) * 1e-6, static_cast<double>(small) * 1e-6, seen.likeness, time);
            before += raw, after += small, took += time;
            lay_on_grey(seen.before);
            lay_on_grey(seen.after);
            if (seen.before.width >= kCorner && seen.before.height >= kCorner && which.size() != 2) {
                all.push_back(std::move(seen));
            }
        };
        const auto colours = [&](const std::vector<PictureView>& v) { return pack_colours(v, jobs); };
        for (std::size_t i = 0; i < model.pictures.size(); ++i) {
            take("colours", i, with_smaller_ones(model.pictures[i]), colours, {0, 1, 2, 3});
        }
        for (std::size_t i = 0; i < model.numbers.size(); ++i) {  // without smaller ones
            const NumberImage& image = model.numbers[i];
            const std::vector<Image> sizes{{image.width, image.height, image.rgba}};
            if (image.kind == NumberImage::Kind::normals) {
                take("normals", i, sizes, [&](const std::vector<PictureView>& v) { return pack_two_numbers(v, 0, 1, jobs); }, {0, 1});
            } else {
                take("shares", i, sizes, [&](const std::vector<PictureView>& v) { return pack_colours(v, jobs, PackedFor::numbers); }, {0, 1, 2, 3});
            }
        }
        for (std::size_t i = 0; i < model.reliefs.size(); ++i) {
            std::vector<Image> sizes;
            for (const Relief& one : with_smaller_ones(model.reliefs[i])) {
                sizes.push_back({one.width, one.height, one.points});
            }
            take("relief", i, sizes, [&](const std::vector<PictureView>& v) { return pack_two_numbers(v, 0, 1, jobs); }, {0, 1});
        }
        std::println("{:<52} {:>11} {:>6.1f} MB {:>6.1f} MB {:>7} {:>8.3f}", path.stem().string() + ", all", "", static_cast<double>(before) * 1e-6, static_cast<double>(after) * 1e-6, "", took);
    }
    std::ranges::stable_sort(all, {}, &Seen::likeness);
    std::filesystem::create_directories(folder);
    for (std::size_t i = 0; i < std::min<std::size_t>(all.size(), 3); ++i) {
        Corner worst, smooth;
        for (int y = 0; y + kCorner <= all[i].before.height; y += kCorner / 2) {
            for (int x = 0; x + kCorner <= all[i].before.width; x += kCorner / 2) {
                const Corner here = corner(all[i], x, y);
                worst = here.off > worst.off ? here : worst;
                smooth = here.spread > 3 && here.spread < 60 && here.off > smooth.off ? here : smooth;
            }
        }
        show(all[i], worst, folder / ("packed-" + std::to_string(i + 1) + "-worst-" + all[i].name + ".png"));
        show(all[i], smooth, folder / ("packed-" + std::to_string(i + 1) + "-smooth-" + all[i].name + ".png"));
    }
    Seen paint{"paint", mixed(2048), {}, 0};  // its upper left is paint
    const PictureView view = view_of(paint.before);
    paint.after = unpacked(pack_colours({&view, 1}, jobs).sizes[0], Packing::colours, jobs);
    show(paint, {500, 300, 0, 0}, folder / "packed-paint.png");
    show(paint, {500, 300, 0, 0}, folder / "packed-paint-8-times-stronger.png", 8);
}

}  // namespace

int main(int count, char** arguments) try {
    if (count == 1) {
        measure();
        return 0;
    }
    if (count == 2) {
        std::println(stderr, "engine_pack_look [FOLDER MODEL.glb ...]");
        return 2;
    }
    look(arguments[1], {arguments + 2, arguments + count});
    return 0;
} catch (const std::exception& error) {
    std::println(stderr, "engine_pack_look: {}", error.what());
    return 1;
}
