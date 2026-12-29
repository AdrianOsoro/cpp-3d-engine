// The same game on the graphics card, once with clouds that come little by little and a glow, and once under a plain sky: what is to be
// seen has no say in the steps, so both recordings are the same to the last byte, and both play again without card and window.
#include <unistd.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <print>
#include <string>

#include "engine/app/run.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"

using namespace engine;

namespace {

const std::filesystem::path kFolder = std::filesystem::temp_directory_path() / ("engine_record_card_test_" + std::to_string(getpid()));
constexpr int kSteps = 630;  // the clouds take some 270 pictures and fade in for 60

class Swinging final : public Game, public Recordable {
public:
    Swinging(Host& host, double& last) : host_(host), last_(last) { keep_driver_loaded(); }
    ~Swinging() override { last_ = at_; }
    void step(const Actions&) override {
        speed_ -= std::sin(at_) / 60;
        at_ += speed_ / 60;
        if (++steps_ == kSteps) {
            CHECK(replayed_ || host_.numbers().sky_ready);  // or the clouds would not have been there
            host_.leave(0, Leave::now);
        }
    }
    void draw(Picture& picture, double) override { picture.camera = Camera::looking({0, 2, 0}, {1, 3 + at_, 0}, 80, picture.width, picture.height); }
    void write_start(ByteWriter& out) const override { out.number(std::bit_cast<std::uint64_t>(at_)); }
    void begin_as(ByteReader& in) override {
        at_ = std::bit_cast<double>(in.number<std::uint64_t>());
        replayed_ = true;
    }
    std::uint64_t fingerprint() const override { return std::bit_cast<std::uint64_t>(at_) ^ std::bit_cast<std::uint64_t>(speed_) << 1; }

private:
    Host& host_;
    double& last_;
    double at_ = 1, speed_ = 0;
    int steps_ = 0;
    bool replayed_ = false;
};

std::string bytes_of(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}

}  // namespace

int main() {
    std::filesystem::create_directories(kFolder);
    double last[2]{};
    for (const bool sky : {true, false}) {
        const std::filesystem::path file = kFolder / (sky ? "sky.game" : "plain.game");
        AppRules rules{.title = "Swing", .width = 320, .height = 200, .clouds = sky, .glow = sky, .record = file, .desktop = Desktop::none, .step_each_picture = true};
        const int code = run(rules, [&](Host& host) { return std::make_unique<Swinging>(host, last[sky]); });
        if (code == kNoCard) {
            std::filesystem::remove_all(kFolder);
            return kNoCard;
        }
        CHECK(code == 0);
        double again = 0;
        CHECK(run({.title = "Swing", .replay = file}, [&](Host& host) { return std::make_unique<Swinging>(host, again); }) == 0);
        CHECK(again == last[sky]);
    }
    CHECK(last[0] == last[1] && bytes_of(kFolder / "sky.game") == bytes_of(kFolder / "plain.game"));
    std::filesystem::remove_all(kFolder);
    std::println("recordings with the sky and without it: the same");
}
