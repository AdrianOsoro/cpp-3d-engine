// The card refuses what a CardRenderer asks for, once at every single call: from keep() that is a NoRoom, from draw() an error that calls the picture off, and
// the next one is right again, in both views.
#include <array>
#include <memory>
#include <print>
#include <stdexcept>
#include <string>
#include <vector>

#include "engine/card/card_renderer.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/refusing_card.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kWidth = 160, kHeight = 100;

struct Game {
    explicit Game(Card& card) : renderer(card, 1) {
        for (const View& view : views) {
            renderer.look(view.id, {.shadows = ShadowQuality::normal});
        }
        renderer.draw(snapshot, views);  // without anything: what every picture needs is there
    }
    void keep() {
        mesh = mesh == MeshId{} ? renderer.keep(ball(16)) : mesh;
        texture = texture == TextureId{} ? renderer.keep(Image{2, 1, {255, 40, 40, 255, 40, 255, 40, 255}}) : texture;
        material = material == MaterialId{} ? renderer.keep(SurfaceMaterial{.surface = {.rough = 0.5F}, .colour = texture}) : material;
    }
    void draw() {
        snapshot.clear();
        snapshot.add({.at = {0, 1, 0}, .mesh = mesh, .material = material, .stays = 1});
        snapshot.add({.at = {0, -3, 0}, .size = {3, 3, 3}, .mesh = mesh});
        renderer.draw(snapshot, views);
    }
    std::array<std::vector<std::uint8_t>, 2> pictures() const { return {renderer.rgb(views[0].id), renderer.rgb(views[1].id)}; }

    CardRenderer renderer;
    std::array<View, 2> views{{{.id = ViewId{1}, .camera = Camera::looking({2, 3, 6}, {0, 0, 0}, 55, kWidth, kHeight), .width = kWidth, .height = kHeight},
                               {.id = ViewId{2}, .camera = Camera::looking({-4, 2, 1}, {0, 0, 0}, 55, kHeight, kWidth), .width = kHeight, .height = kWidth}}};
    Snapshot snapshot;
    MeshId mesh{};
    TextureId texture{};
    MaterialId material{};
};

void test(Card& card) {
    Game first(card);
    const auto empty = first.pictures();
    first.keep(), first.draw();
    const auto right = first.pictures();
    CHECK(right[0] != empty[0] && right[1] != empty[1]);
    int no_room = 0, called_off = 0;
    for (int at = 0;; ++at) {
        Game game(card);
        calls = 0, fail_at = at;
        const bool not_kept = throws<NoRoom>([&] { game.keep(); });
        const bool not_drawn = !not_kept && throws<std::runtime_error>([&] { game.draw(); });
        fail_at = -1;
        no_room += not_kept ? 1 : 0, called_off += not_drawn ? 1 : 0;
        game.keep();
        for (int again = 0; again < 3; ++again) {  // whatever was begun and called off
            game.draw();
        }
        CHECK(game.pictures() == right);
        if (!not_kept && !not_drawn && calls <= at) {
            break;
        }
    }
    std::println("refused once at every call: {} times there was no room, {} pictures were called off", no_room, called_off);
    CHECK(no_room > 3 && called_off > 5);
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    test(*card);
}
