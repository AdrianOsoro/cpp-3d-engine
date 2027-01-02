// What a game asks of its pictures in AppRules and does not get, with the real graphics card: the log says it, once and with the true reason, and the
// pictures are as it says. effects_test.cpp looks at the sentences themselves.
#include "engine/app/run.hpp"

#include <unistd.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/refusing_card.hpp"
#include "engine/tests/waves.hpp"

using namespace engine;

namespace {

const std::filesystem::path kFolder = std::filesystem::temp_directory_path() / ("engine_run_effects_test_" + std::to_string(getpid()));

struct Played {
    int code = 0, calls_before = 0, calls_at_picture = 0;  // of SDL, before the game began and before its first picture was drawn
    std::vector<std::uint8_t> pixels;
    std::vector<std::string> warnings;
};

// Land with hills, seen for a few pictures. The last one is taken.
class Hills final : public Game {
public:
    Hills(Host& host, Played& out, double share) : host_(host), out_(out), mesh_(host.painter().keep(a_mesh(32))) {
        keep_driver_loaded();
        host_.painter().use_materials(kMaterials);
        host_.follow({.share = share});
    }
    ~Hills() override { host_.painter().forget(mesh_); }
    void step(const Actions&) override {}
    void draw(Picture& picture, double) override {
        picture.camera = Camera::looking({16, 10, -4}, {16, 0, 16}, 60, picture.width, picture.height);
        picture.items.push_back({mesh_, {0, 0, 0}});
        out_.calls_at_picture = pictures_ == 0 ? calls : out_.calls_at_picture;
        if (++pictures_ == 4) {
            host_.take_picture([this](int, int, std::span<const std::uint8_t> rgb) { out_.pixels.assign(rgb.begin(), rgb.end()); });
            host_.leave();
        }
    }

private:
    Host& host_;
    Played& out_;
    MeshHandle mesh_;
    int pictures_ = 0;
};

Played play(AppRules rules, int refused = -1, int many = 1, double share = 1) {
    std::filesystem::remove_all(kFolder);
    fail_at = refused;
    fail_many = many;
    calls = 0;
    rules.title = "effects", rules.width = 200, rules.height = 120, rules.logs = kFolder, rules.desktop = Desktop::none, rules.step_each_picture = true;
    Played out;
    out.code = run(rules, [&](Host& host) {
        out.calls_before = calls;
        return std::make_unique<Hills>(host, out, share);
    });
    fail_at = -1;
    for (const auto& entry : std::filesystem::directory_iterator(kFolder)) {
        std::ifstream file(entry.path());
        for (std::string line; std::getline(file, line);) {
            if (line.contains(" WARNING ")) {
                out.warnings.push_back(line);
            }
        }
    }
    return out;
}

bool has(const Played& played, std::string_view part) {
    int lines = 0;
    for (const std::string& line : played.warnings) {
        lines += line.contains(part) ? 1 : 0;
    }
    CHECK(lines <= 1);  // never twice
    return lines == 1;
}

}  // namespace

int main() {
    const Played plain = play({});
    if (plain.code == kNoCard) {
        return kNoCard;
    }
    const AppRules everything{.smooth_over_time = true, .occlusion = true, .mirrors = true};
    const Played smooth = play({.smooth_over_time = true}), all = play(everything);
    for (const Played* const good : {&plain, &smooth, &all}) {
        CHECK(good->code == 0 && good->warnings.empty());
    }
    CHECK(smooth.pixels != plain.pixels && all.pixels != smooth.pixels);

    const Played alone = play({.occlusion = true, .mirrors = true});
    CHECK(alone.pixels == plain.pixels);
    CHECK(alone.warnings.size() == 2 && has(alone, "no soft shade") && has(alone, "mirror only the sky"));
    const Played half = play({.smooth_over_time = true, .mirrors = true});
    CHECK(half.pixels == smooth.pixels);
    CHECK(half.warnings.size() == 1 && has(half, "mirror only the sky"));
    const Played both = play({.samples = 8, .smooth_over_time = true});
    CHECK(both.pixels == smooth.pixels);
    CHECK(both.warnings.size() == 1 && has(both, "the 8 samples"));
    const Played odd = play({.samples = 3});
    CHECK(odd.pixels == play({.samples = 2}).pixels);
    CHECK(odd.warnings.size() == 1 && has(odd, "there are 2"));

    // A card that can do fewer samples than the game wants.
    const Played four = play({.samples = 4});
    most_samples = SDL_GPU_SAMPLECOUNT_4;
    const Played fewer = play({.samples = 8});
    CHECK(fewer.pixels == four.pixels);
    CHECK(fewer.warnings.size() == 1 && has(fewer, "8 samples were asked for and there are 4: the card"));
    CHECK(play({.samples = 4}).warnings.empty() && play(everything).warnings.empty());
    most_samples = SDL_GPU_SAMPLECOUNT_2;
    const Played usual = play({}), rough = play(everything, plain.calls_before);  // the second: nor does it smooth over time
    CHECK(usual.warnings.size() == 1 && has(usual, "4 samples were asked for and there are 2: the card"));
    CHECK(rough.pixels == usual.pixels && has(rough, "not smoothed over time but with 2 samples"));
    most_samples = SDL_GPU_SAMPLECOUNT_8;

    // The card refuses one thing that the smoothing or the shade needs. The game goes on without that and whatever needs it, and nothing else.
    int no_smoothing = 0, no_shade = 0;
    for (int at = plain.calls_before; at < all.calls_before; ++at) {
        const Played less = play(everything, at);
        CHECK(less.code == 0 && has(less, "mirror only the sky") && has(less, "no soft shade") && has(less, "the test refuses"));
        const bool none = has(less, "not smoothed over time");
        CHECK(less.pixels == (none ? plain.pixels : smooth.pixels));
        ++(none ? no_smoothing : no_shade);
    }
    std::println("of {} things that the card refused, {} took the smoothing away and {} only the shade", no_smoothing + no_shade, no_smoothing, no_shade);
    CHECK(no_smoothing > 0 && no_shade > 0);

    // The same for the glow, which needs nothing else.
    const Played glowing = play({.glow = true});
    CHECK(glowing.code == 0 && glowing.warnings.empty() && glowing.calls_before > plain.calls_before);
    for (int at = plain.calls_before; at < glowing.calls_before; ++at) {
        const Played less = play({.glow = true}, at);
        CHECK(less.code == 0 && less.warnings.size() == 1 && has(less, "no glow") && has(less, "the test refuses") && less.pixels == plain.pixels);
    }

    // There is no room for pictures as large as the window wants them: the scene is drawn with fewer pixels, and with still fewer if that is refused too.
    const Played smaller = play({}, -1, 1, 0.75), smallest = play({}, -1, 1, 0.5);
    CHECK(smaller.warnings.empty() && smallest.warnings.empty() && smaller.pixels != plain.pixels && smallest.pixels != smaller.pixels);
    constexpr int kOfAResize = 8;  // four pictures, and a name for each
    for (int at = 0; at < kOfAResize; ++at) {
        const Played less = play({}, plain.calls_at_picture + at);
        CHECK(less.code == 0 && less.warnings.size() == 1 && has(less, "75 %") && has(less, "the test refuses") && less.pixels == smaller.pixels);
    }
    const Played least = play({}, plain.calls_at_picture, 2);
    CHECK(least.code == 0 && least.warnings.size() == 1 && has(least, "50 %") && least.pixels == smallest.pixels);
    CHECK(play({}, plain.calls_at_picture, 3).code == kFailed);
    std::filesystem::remove_all(kFolder);
}
