// The shadows of a whole small game through run(), with the real graphics card and a window on SDL's invisible desktop: AppRules says
// whether a game has any, ScreenRules how fine, and the game what throws them.
#include "engine/app/run.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <print>
#include <span>
#include <tuple>

#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/waves.hpp"

using namespace engine;

namespace {

// A floor under something that hangs in the air. How bright the middle of the picture is tells whether that throws a shadow.
class Shaded final : public Game {
public:
    Shaded(Host& host, bool wanted, ShadowQuality quality, int& brightness) : host_(host), wanted_(wanted), brightness_(brightness), mesh_(host.painter().keep(a_mesh(32))) {
        keep_driver_loaded();
        host_.painter().use_materials(kMaterials);
        host_.follow({.shadows = quality});
    }
    ~Shaded() override { host_.painter().forget(mesh_); }
    void step(const Actions&) override {}
    void draw(Picture& picture, double) override {
        CHECK(picture.casters.wanted == wanted_ && (picture.casters.coarse_within > 0) == wanted_);
        CHECK((host_.numbers().shadow_bytes > 0) == (wanted_ && pictures_ > 0));
        picture.camera = Camera::looking({16, 10, 4}, {16, 0, 16}, 60, picture.width, picture.height);
        picture.items.push_back({mesh_, {0, 0, 0}});
        const Vec3 up = kAfternoonSun * (20 / kAfternoonSun.y);  // twenty metres up along the sun's rays, and not in the picture
        picture.casters.items = {picture.items.front(), {mesh_, {static_cast<double>(up.x), static_cast<double>(up.y), static_cast<double>(up.z)}}};
        if (++pictures_ == 3) {
            host_.take_picture([this](int width, int height, std::span<const std::uint8_t> rgb) {
                const std::size_t middle = 3 * (static_cast<std::size_t>(height / 2) * static_cast<std::size_t>(width) + static_cast<std::size_t>(width / 2));
                brightness_ = rgb[middle] + rgb[middle + 1] + rgb[middle + 2];
            });
            host_.leave();
        }
    }

private:
    Host& host_;
    bool wanted_;
    int& brightness_;
    MeshHandle mesh_;
    int pictures_ = 0;
};

// Only a game that wants them has shadows, and only as long as its player does.
bool test_shadows() {  // false if there is no card
    std::array<int, 3> brightness{};
    for (const auto& [i, has, quality] : {std::tuple{0U, false, ShadowQuality::normal}, {1U, true, ShadowQuality::off}, {2U, true, ShadowQuality::normal}}) {
        const AppRules rules{.title = "shaded", .width = 320, .height = 200, .shadows = has, .desktop = Desktop::none, .step_each_picture = true};
        const int code = run(rules, [&](Host& host) { return std::make_unique<Shaded>(host, has && quality != ShadowQuality::off, quality, brightness.at(i)); });
        if (code == kNoCard) {
            return false;
        }
        CHECK(code == 0);
    }
    std::println("a floor without shadows {}, switched off {}, with them {} of 765", brightness[0], brightness[1], brightness[2]);
    CHECK(brightness[0] == brightness[1] && brightness[2] < brightness[0] * 8 / 10 && brightness[2] > 20);
    return true;
}

}  // namespace

int main() { return test_shadows() ? 0 : kNoCard; }
