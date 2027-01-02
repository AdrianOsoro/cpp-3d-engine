// Many shapes lie in a few large buffers: however many a picture shows, it binds few. And a place that one shape gives back and another takes shows what lies there now.
#include <array>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <print>
#include <string>
#include <vector>

#include "engine/card/card_renderer.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr ViewId kView{3};
constexpr int kAcross = 16;

Shape shape_of(int number) { return number % 2 == 0 ? ball(4 + number % 7) : rounded_box({0.3F, 0.2F + 0.01F * static_cast<float>(number % 20), 0.3F}, 0.05F, 2); }

struct Row {  // each of its things has a mesh of its own, and all have the same material
    explicit Row(CardRenderer& to) : renderer(to), material(to.keep(SurfaceMaterial{.surface = {.red = 0.8F, .green = 0.5F, .blue = 0.2F}})) {}
    void fill(int many) {
        while (static_cast<int>(there.size()) < many) {
            there.push_back(renderer.keep(shape_of(static_cast<int>(there.size()))));
        }
    }
    std::vector<std::uint8_t> picture(double seconds) const {
        Snapshot snapshot;
        snapshot.seconds = seconds;
        for (std::size_t i = 0; i < there.size(); ++i) {
            const int n = static_cast<int>(i);
            snapshot.add({.at = {1.1 * (n % kAcross - kAcross / 2), 0, -1.5 * (n / kAcross)}, .mesh = there[i], .material = material, .id = InstanceId{i % 2 == 0 ? 0 : i}});
        }
        renderer.draw(snapshot, std::array{View{.id = kView, .camera = Camera::looking({0, 9, 12}, {0, 0, -6}, 60, 320, 200), .width = 320, .height = 200}});
        return renderer.rgb(kView);
    }
    CardRenderer& renderer;
    MaterialId material;
    std::vector<MeshId> there;
};

void test_few_binds(Card& card) {
    CardRenderer renderer(card);
    Row row(renderer);
    row.fill(8);
    static_cast<void>(row.picture(0));
    const CardNumbers few = renderer.numbers(kView);
    row.fill(160);
    static_cast<void>(row.picture(1.0 / 64));
    const CardNumbers many = renderer.numbers(kView);
    std::println("8 shapes: {} calls, {} binds; 160 shapes: {} calls, {} binds", few.calls, few.shape_binds, many.calls, many.shape_binds);
    CHECK(many.calls >= few.calls + 140);
    CHECK(few.shape_binds > 0 && many.shape_binds <= few.shape_binds + 4);  // one more buffer may have begun meanwhile
}

// Every third is forgotten and comes back, in the gaps and in another order: the picture is that of a renderer in which nothing was ever forgotten.
void test_places_again(Card& card) {
    CardRenderer plain(card), stirred(card);
    Row still(plain), changes(stirred);
    still.fill(96), changes.fill(96);
    CHECK(still.picture(0) == changes.picture(0));
    for (int round = 1; round < 6; ++round) {
        for (std::size_t i = static_cast<std::size_t>(round) % 3; i < changes.there.size(); i += 3) {
            stirred.forget(changes.there[i]);
        }
        for (std::size_t i = changes.there.size() - 1; i < changes.there.size(); --i) {
            if (i % 3 == static_cast<std::size_t>(round) % 3) {
                changes.there[i] = stirred.keep(shape_of(static_cast<int>(i)));
            }
        }
        CHECK(still.picture(round / 64.0) == changes.picture(round / 64.0));
    }
}

// One that gets other corners leaves its neighbours in the large buffer as they were.
void test_change_beside_others(Card& card) {
    CardRenderer plain(card), changed(card);
    Row still(plain), moves(changed);
    still.fill(24), moves.fill(24);
    for (int n = 0; n < 5; ++n) {
        Shape other = shape_of(6);
        for (ShapeCorner& corner : other.corners) {
            corner.at = corner.at * (1 + 0.1F * static_cast<float>(n));
        }
        plain.forget(still.there[6]);
        still.there[6] = plain.keep(other);
        changed.change(moves.there[6], other.corners);
        static_cast<void>(still.picture(n / 64.0)), static_cast<void>(moves.picture(n / 64.0));
    }
    std::vector<std::uint8_t> a, b;
    for (int n = 5; n < 40; ++n) {  // until nothing of the way there is left over
        a = still.picture(n / 64.0), b = moves.picture(n / 64.0);
    }
    CHECK(a == b);
}

}  // namespace

int main() {
    setenv("ACO_DEBUG", "force-waitcnt", 1);  // see card_renderer_test.cpp
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    test_few_binds(*card);
    test_places_again(*card);
    test_change_beside_others(*card);
}
