// Pictures that the card reads packed look like the ones they were made from, near by and where only the smaller sizes are seen, and take a quarter to a half of the memory. A card that
// refuses these formats shows the same from four bytes a point.
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <memory>
#include <print>
#include <string>
#include <thread>
#include <vector>

#include "engine/card/card_renderer.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/packed_pictures.hpp"
#include "engine/tests/refusing_card.hpp"
#include "engine/view/daylight.hpp"
#include "engine/view/packed_texture.hpp"

using namespace engine;
using namespace packed_pictures;

namespace {

constexpr int kSkipped = 77, kWide = 192;
using Picture = std::vector<std::uint8_t>;

// What a plate wears: letters on paint, bumps, and how rough, metal and shaded it is, all with a grain that only the largest size holds.
struct Worn {
    Image colours = lettering(256);
    NumberImage normals, shares;
    Worn() {
        Dice dice{4};
        const Image bumps = picture(256, 256, [&](int x, int y) {
            const float u = static_cast<float>(x), v = static_cast<float>(y);
            const Vec3 way = unit(Vec3{0.45F * std::sin(u * 1.1F), 0.35F * std::sin(v * 0.8F + u * 0.05F), 1});
            return Point{byte(127.5F + 127.5F * way.x), byte(127.5F + 127.5F * way.y), byte(127.5F + 127.5F * way.z), 255};
        });
        const Image parts = picture(256, 256, [&](int x, int y) {
            return Point{byte(200 + 50 * std::sin(static_cast<float>(x) * 0.05F)), byte(60 + 40 * std::sin(static_cast<float>(y) * 0.09F) + static_cast<float>(dice.next(8))), static_cast<std::uint8_t>(x / 32 % 2 == 0 ? 255 : 0), 255};
        });
        normals = {256, 256, bumps.rgba, NumberImage::Kind::normals}, shares = {256, 256, parts.rgba};
    }
};

Shape plate() {
    Shape out;
    for (const auto& [x, y] : {std::pair{-1.0F, -1.0F}, {1.0F, -1.0F}, {1.0F, 1.0F}, {-1.0F, 1.0F}}) {
        out.corners.push_back({.at = {x, y, 0}, .normal = {0, 0, 1}, .texture = {(x + 1) / 2, (1 - y) / 2}, .along = {1, 0, 0, -1}});
    }
    out.triangles = {0, 1, 2, 0, 2, 3};
    return out;
}

struct Seen {
    Picture near, far;
    std::size_t bytes = 0;
};
Seen seen(Card& card, const auto& keep_all, bool take_packed = true) {
    CardRenderer renderer(card, 1);
    renderer.take_packed(take_packed);
    const std::array<TextureId, 3> kept = keep_all(renderer);
    SurfaceMaps<TextureId> maps;
    maps.colour.picture = kept[0], maps.normals.picture = kept[1], maps.rough_metal.picture = kept[2], maps.shade.picture = kept[2];
    Snapshot snapshot;
    snapshot.day = std::make_shared<const Daylight>(daylight_at(unit({0.3F, 0.45F, 0.85F})));
    CHECK(snapshot.add({.at = {}, .mesh = renderer.keep(plate()), .material = renderer.keep(SurfaceMaterial{.surface = {}, .colour = {}, .relief = {}, .maps = maps})}));
    const auto from = [&](double metres) {  // the plate fills the picture from each
        const Camera camera = Camera::looking({0, 0, metres}, {0, 0, 0}, static_cast<float>(2 * std::atan(1 / metres) * 57.29578), kWide, kWide);
        renderer.draw(snapshot, std::array{View{.camera = camera, .width = kWide, .height = kWide}});
        return renderer.rgb(ViewId{});
    };
    Seen out{.near = from(2), .far = {}, .bytes = renderer.numbers(ViewId{}).picture_bytes};
    // Small in the middle of the picture: a pixel covers some eight points each way.
    const Camera camera = Camera::looking({0, 0, 20}, {0, 0, 0}, 34, kWide, kWide);
    renderer.draw(snapshot, std::array{View{.camera = camera, .width = kWide, .height = kWide}});
    out.far = renderer.rgb(ViewId{});
    return out;
}

double apart(const Picture& a, const Picture& b) {
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        sum += std::abs(static_cast<double>(a[i]) - static_cast<double>(b[i]));
    }
    return sum / static_cast<double>(a.size());
}

void test(Card& card) {
    const Worn worn;
    Jobs jobs;
    const PackedTexture colours = packed_texture(worn.colours, jobs), normals = packed_texture(worn.normals, jobs), shares = packed_texture(worn.shares, jobs);
    const auto plain = [&](CardRenderer& r) { return std::array{r.keep(worn.colours), r.keep(worn.normals), r.keep(worn.shares)}; };
    const auto packed = [&](CardRenderer& r) { return std::array{r.keep(colours), r.keep(normals), r.keep(shares)}; };
    const Seen before = seen(card, plain), after = seen(card, packed), unpacked = seen(card, packed, false);
    knows_packed = false;
    const Seen refused = seen(card, packed);
    knows_packed = true;
    std::println("packed: {} KB instead of {}; a number of the picture is off by {:.2f} of 255 near by and {:.2f} from afar", after.bytes / 1024, before.bytes / 1024, apart(before.near, after.near), apart(before.far, after.far));
    CHECK(refused.near == unpacked.near && refused.far == unpacked.far && refused.bytes == before.bytes);
    CHECK(apart(before.near, after.near) < 2 && apart(before.far, after.far) < 0.5 && apart(unpacked.near, after.near) < 0.5);
    if (after.bytes == before.bytes) {
        std::println("this card reads none of these formats");
        return;
    }
    CHECK(after.bytes * 2 < before.bytes);  // a quarter for two of them, and a half for the normals

    // A flat picture of normals in place of the bumps: then it shows that their second layer was read.
    NumberImage flat = worn.normals;
    for (std::size_t i = 0; i < flat.rgba.size(); i += 4) {
        flat.rgba[i] = flat.rgba[i + 1] = 128, flat.rgba[i + 2] = 255;
    }
    const PackedTexture level = packed_texture(flat, jobs);
    const Seen smooth = seen(card, [&](CardRenderer& r) { return std::array{r.keep(colours), r.keep(level), r.keep(shares)}; });
    CHECK(apart(smooth.far, after.far) > 4 * apart(before.far, after.far));
}

// One takes the place of another, packed or not, and the memory is counted; what is of another kind is a mistake, and nothing happens.
void test_change(Card& card) {
    Jobs jobs;
    CardRenderer renderer(card, 1);
    const Image small = ramp(64), large = ramp(128);
    const TextureId one = renderer.keep(small);
    SurfaceMaps<TextureId> maps;
    maps.colour.picture = one;
    Snapshot snapshot;
    CHECK(snapshot.add({.at = {}, .mesh = renderer.keep(plate()), .material = renderer.keep(SurfaceMaterial{.surface = {}, .colour = {}, .relief = {}, .maps = maps})}));
    const auto bytes = [&] {
        renderer.draw(snapshot, std::array{View{.camera = Camera::looking({0, 0, 3}, {0, 0, 0}, 40, kWide, kWide), .width = kWide, .height = kWide}});
        return renderer.numbers(ViewId{}).picture_bytes;
    };
    const std::size_t first = bytes();
    renderer.change(one, packed_texture(large, jobs));
    const std::size_t second = bytes();
    constexpr std::size_t kNone = 4;  // the single white point for what has no picture
    CHECK(second == packed_texture(large, jobs).bytes() + kNone || second == 4 * (first - kNone) + 4 + kNone);  // four times the points, and the single one
    renderer.change(one, small);
    CHECK(bytes() == first);
    const TextureId other = renderer.keep(packed_texture(large, jobs));
    renderer.forget(other);
    CHECK(bytes() == first);
}

// Threads unpack what the card cannot read, and are gone with the next picture.
void test_threads(Card& card) {
    const auto threads = [] { return std::distance(std::filesystem::directory_iterator("/proc/self/task"), std::filesystem::directory_iterator()); };
    CardRenderer renderer(card, 1);
    const auto draw = [&] { renderer.draw(Snapshot{}, std::array{View{.camera = Camera::looking({0, 0, 3}, {0, 0, 0}, 40, kWide, kWide), .width = kWide, .height = kWide}}), renderer.rgb(ViewId{}); };
    draw();
    Jobs alone(1);
    const PackedTexture relief = packed_texture(Relief{2, 2, {128, 128, 0, 255, 128, 128, 0, 255, 128, 128, 0, 255, 128, 128, 0, 255}}, alone);
    const auto before = threads();
    renderer.keep(relief), renderer.keep(relief);
    const auto while_loading = threads();
    draw();
    std::println("threads: {} before, {} while pictures come, {} after", before, while_loading, threads());
    CHECK(threads() == before && while_loading < before + 2 * static_cast<long>(std::max(1U, std::thread::hardware_concurrency())));
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (card == nullptr) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    test(*card);
    test_change(*card);
    test_threads(*card);
    std::println("packed textures on the card: all good");
}
