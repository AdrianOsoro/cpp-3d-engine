// Edges smoothed over time in a whole small game through run(), with the real graphics card: AppRules says whether, and a cut ends what was.
#include <cstdint>
#include <memory>
#include <print>
#include <span>
#include <vector>

#include "engine/app/run.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/waves.hpp"

using namespace engine;

namespace {

using Pixels = std::vector<std::uint8_t>;

// Looks at the same all the time, and takes the picture of the last frame.
class Still final : public Game {
public:
    struct Way {
        int pictures = 1, cut = 0, anew = 0;  // the number of the picture before which it cuts, or begins anew
    };
    Still(Host& host, const Way& way, Pixels& taken) : host_(host), way_(way), taken_(taken), mesh_(host.painter().keep(a_mesh(32))) {
        keep_driver_loaded();
        host_.painter().use_materials(kMaterials);
    }
    ~Still() override { host_.painter().forget(mesh_); }
    void frame(Actions&, const Frame&) override {
        if (++number_ == way_.anew) {
            host_.began_anew();
        }
    }
    void step(const Actions&) override {}
    void draw(Picture& picture, double) override {
        picture.camera = Camera::looking({16, 10, -4}, {16, 0, 16}, 60, picture.width, picture.height);
        picture.items.push_back({mesh_, {0, 0, 0}});
        picture.cut = picture.cut || number_ == way_.cut;
        if (number_ == way_.pictures) {
            host_.take_picture([this](int, int, std::span<const std::uint8_t> rgb) { taken_.assign(rgb.begin(), rgb.end()); });
            host_.leave();
        }
    }

private:
    Host& host_;
    Way way_;
    Pixels& taken_;
    MeshHandle mesh_;
    int number_ = 0;
};

Pixels played(bool smooth, const Still::Way& way) {  // nothing if there is no card
    Pixels taken;
    const AppRules rules{.title = "still", .width = 320, .height = 200, .smooth_over_time = smooth, .desktop = Desktop::none, .step_each_picture = true};
    const int code = run(rules, [&](Host& host) { return std::make_unique<Still>(host, way, taken); });
    CHECK(code == 0 || code == kNoCard);
    return taken;
}

}  // namespace

int main() {
    const Pixels plain = played(false, {.pictures = 1});
    if (plain.empty()) {
        return kNoCard;
    }
    CHECK(played(false, {.pictures = 20}) == plain);  // without it every picture is the same
    const Pixels first = played(true, {.pictures = 1}), smooth = played(true, {.pictures = 20});
    CHECK(first != plain && smooth != first && smooth != plain);
    CHECK(played(true, {.pictures = 20, .cut = 20}) == first);
    CHECK(played(true, {.pictures = 20, .anew = 20}) == first);
    CHECK(played(true, {.pictures = 20, .cut = 10}) != first);
    std::println("a cut begins anew");
}
