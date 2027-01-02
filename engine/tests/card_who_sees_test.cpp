// Two that look at one snapshot, as two players on one screen do: each sees what is meant for it and nothing else, and the shadows are the same for both. Each
// picture is, to the last byte, that of a renderer whose snapshot was made for this one view alone.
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
#include "engine/tests/sharing_card.hpp"
#include "engine/view/shape.hpp"

using namespace engine;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested
constexpr int kPictures = 24;
constexpr int kFriends = 16;  // from this picture on everybody sees all heads
constexpr ViewMask kFirst = 1, kSecond = 2;
constexpr Place kFar{204800, 0, -102400};
using Picture = std::vector<std::uint8_t>;

// A game that says for each thing who sees it, or that leaves out by itself what one view must not see.
class Game {
public:
    explicit Game(Card& card) : renderer_(card) {
        renderer_.smooth_over_time(true);
        floor_ = renderer_.keep(sharp_box({8, 0.1F, 8})), round_ = renderer_.keep(ball(24)), arm_ = renderer_.keep(sharp_box({0.06F, 0.06F, 0.4F}));
        grey_ = renderer_.keep(SurfaceMaterial{.surface = {.red = 0.6F, .green = 0.6F, .blue = 0.6F, .rough = 0.8F}});
        red_ = renderer_.keep(SurfaceMaterial{.surface = {.red = 0.8F, .green = 0.05F, .blue = 0.05F, .rough = 0.5F}});
    }

    // `alone`: who the snapshot is made for, or nobody in particular. `heads`: whether there are any.
    void draw(int n, std::vector<View> views, ViewMask alone = 0, bool heads = true) {
        snapshot_.clear();
        const auto add = [&](Instance one) {
            if (alone != 0) {
                const bool seen = (one.shown_to & alone) != 0;
                if (!seen && one.no_shadow) {
                    return;
                }
                one.only_shadow = !seen, one.shown_to = kEveryView;
            }
            CHECK(snapshot_.add(one));
        };
        add({.at = kFar + Vec3{0, -0.1F, 0}, .mesh = floor_, .material = grey_, .stays = 1});
        for (int i = 0; i < 5; ++i) {  // what all see, of the same mesh and material as the heads
            add({.at = kFar + Vec3{static_cast<float>(i) - 2, 0.3F, -2.5F}, .size = {0.3F, 0.3F, 0.3F}, .mesh = round_, .material = red_, .id = InstanceId{static_cast<std::uint64_t>(i) + 10}});
        }
        for (const ViewMask own : {kFirst, kSecond}) {
            const std::uint64_t who = own;
            if (heads) {
                add({.at = eye_of(own, n), .size = {0.25F, 0.3F, 0.25F}, .mesh = round_, .material = red_, .id = InstanceId{who}, .shown_to = n < kFriends ? static_cast<ViewMask>(~own) : kEveryView});
            }
            add({.at = eye_of(own, n) + Vec3{0.15F, -0.3F, own == kFirst ? -0.9F : 0.9F}, .mesh = arm_, .material = grey_, .id = InstanceId{who}, .part = 1, .no_shadow = true, .shown_to = own});
        }
        snapshot_.seconds = n / 64.0;
        for (View& view : views) {
            view.camera = Camera::looking(eye_of(view.sees, n), kFar + Vec3{0, 0.4F, 0}, 75, 160, 120);
        }
        renderer_.draw(snapshot_, views);
    }
    Picture picture(ViewMask who) const { return renderer_.rgb(ViewId{who}); }

    static View view(ViewMask who) { return {.id = ViewId{who}, .width = 160, .height = 120, .sees = who}; }

private:
    static Place eye_of(ViewMask who, int n) {
        const float side = static_cast<float>(n) * 0.02F;
        return who == kFirst ? kFar + Vec3{side, 1.7F, 2.5F} : kFar + Vec3{0.5F - side, 1.6F, -4};
    }

    CardRenderer renderer_;
    Snapshot snapshot_;
    MeshId floor_{}, round_{}, arm_{};
    MaterialId grey_{}, red_{};
};

void test_each_sees_its_own(Card& card) {
    Game both(card), first(card), second(card), no_heads(card);
    int unlike = 0, without_shadow = 0;
    for (int n = 0; n < kPictures; ++n) {
        both.draw(n, {Game::view(kFirst), Game::view(kSecond)});
        first.draw(n, {Game::view(kFirst)}, kFirst);
        second.draw(n, {Game::view(kSecond)}, kSecond);
        no_heads.draw(n, {Game::view(kFirst)}, 0, false);
        unlike += both.picture(kFirst) != first.picture(kFirst) || both.picture(kSecond) != second.picture(kSecond) ? 1 : 0;
        without_shadow += both.picture(kFirst) == no_heads.picture(kFirst) ? 1 : 0;
    }
    std::println("two views of one snapshot: {} of {} pictures are not as if made for one view, {} are as if there were no heads", unlike, kPictures, without_shadow);
    CHECK(unlike == 0 && without_shadow == 0);
}

// Who says nothing of masks sees all, and who sees nothing that anything is meant for sees the sky.
void test_all_and_none(Card& card) {
    CardRenderer renderer(card);
    const MeshId round = renderer.keep(ball(24));
    const auto seen = [&](ViewMask shown_to, ViewMask sees, bool there = true) {
        Snapshot snapshot;
        if (there) {
            CHECK(snapshot.add({.at = {}, .mesh = round, .shown_to = shown_to}));
        }
        renderer.draw(snapshot, std::array{View{.id = ViewId{1}, .camera = Camera::looking({0, 0, 4}, {}, 50, 64, 48), .width = 64, .height = 48, .sees = sees}});
        return renderer.rgb(ViewId{1});
    };
    const Picture sky = seen(kEveryView, kEveryView, false), all = seen(kEveryView, kEveryView);
    CHECK(sky != all);
    CHECK(seen(4, kEveryView) == all && seen(kEveryView, 4) == all && seen(6, 12) == all);
    CHECK(seen(4, 3) == sky && seen(0, kEveryView) == sky && seen(kEveryView, 0) == sky);
}

}  // namespace

int main() {
    setenv("ACO_DEBUG", "force-waitcnt", 1);  // as in card_views_test.cpp
    share_programs = true;
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (!card) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    test_all_and_none(*card);
    test_each_sees_its_own(*card);
}
