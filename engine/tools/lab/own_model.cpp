#include "engine/tools/lab/own_model.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/yard.hpp"
#include "engine/view/shown_model.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr int kRound = 20 * 60;  // steps for one turn: slow enough to look at, and every side comes by

class OwnModel final : public Scene {
public:
    OwnModel(Host& host, const std::filesystem::path& file)
        : painter_(host.painter()), yard_(host), post_(painter_, yard_, {20, 90, 20}, Yard::yellow), model_(painter_, load_shape_model(file)) {
        const Vec3 low = model_.low(), high = model_.high();
        if (low.x > high.x) {
            throw std::runtime_error(file.string() + " has nothing in it to show");
        }
        to_middle_ = {-(low.x + high.x) / 2, -low.y, -(low.z + high.z) / 2};  // it stands on the ground and turns round its own middle
        height_ = high.y - low.y;
        reach_ = std::hypot(high.x - low.x, high.z - low.z) / 2;
        const int edge = std::clamp(static_cast<int>(std::ceil(reach_ * 2)) + 3, 5, 30);
        yard_.fill({-edge, -1, -edge}, {edge - 1, -1, edge - 1}, Yard::stone);
        yard_.finish();
    }
    ~OwnModel() override { painter_.place_shapes({}); }

    View view() const override {
        const double size = std::max({static_cast<double>(reach_), static_cast<double>(height_) / 2, 0.15});
        const double middle = static_cast<double>(height_) / 2;
        return {{0.4 * size, middle + 2.2 * size, 3.4 * size}, {0, middle, 0}};
    }
    void step() override { turned_ = (turned_ + 1) % kRound; }
    void draw(Picture& picture, double share) override {
        yard_.draw(picture);
        for (const double y : {0.0, 0.9}) {  // two of them are as high as a person
            post_.draw(picture, {-static_cast<double>(reach_) - 0.4, y, -static_cast<double>(reach_) - 0.4}, 0);
        }
        // Its front looks to the north, and whoever comes in stands in the south: so it begins half way round.
        const float angle = std::numbers::pi_v<float> * (1 + 2 * (static_cast<float>(turned_) + static_cast<float>(share)) / kRound);
        const Quat turn = turn_about({0, 1, 0}, angle);
        const Vec3 moved = turned(turn, to_middle_);
        const Placement at = placement({Place{} + moved, turn}, picture.camera.eye);
        groups_.clear();
        model_.show({&at, 1}, groups_, {&kWho, 1});
        painter_.place_shapes(groups_);
    }
    std::uint64_t state() const override { return mix(kNothingYet, turned_); }

private:
    Painter& painter_;
    Yard yard_;
    Block post_;
    ShownModel model_;
    Vec3 to_middle_;
    float height_ = 0, reach_ = 0;
    static constexpr std::uint64_t kWho = 1;  // all parts are of one thing, and each has a shape of its own
    std::vector<ShapeGroup> groups_;
    int turned_ = 0;
};

}  // namespace

void offer_model(const std::filesystem::path& file) {
    static std::string look_at;
    static std::optional<SceneEntry> entry;
    if (entry) {
        throw std::logic_error("the lab shows one model of your own");
    }
    look_at = file.filename().string() + ", as large as it is, in the lab's sun. The yellow post is 1.8 m high, like a person.";
    entry.emplace(kOwnModel, look_at, [file](Host& host) { return std::make_unique<OwnModel>(host, file); });
}

}  // namespace lab
