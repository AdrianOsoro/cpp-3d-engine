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
#include "engine/view/shape_file.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr int kRound = 20 * 60;  // steps for one turn: slow enough to look at, and every side comes by

Surface surface_of(const ShapeMaterial& m) {
    return {.red = m.colour[0], .green = m.colour[1], .blue = m.colour[2], .rough = m.rough, .shines = m.glows, .metal = m.metal};
}

class OwnModel final : public Scene {
public:
    OwnModel(Host& host, const std::filesystem::path& file) : painter_(host.painter()), yard_(host), post_(painter_, yard_, {20, 90, 20}, Yard::yellow) {
        const ShapeModel model = load_shape_model(file);
        Vec3 low{1e9F, 1e9F, 1e9F}, high = low * -1;
        for (const ShapePart& part : model.parts) {
            for (const ShapeCorner& corner : part.shape.corners) {
                low = {std::min(low.x, corner.at.x), std::min(low.y, corner.at.y), std::min(low.z, corner.at.z)};
                high = {std::max(high.x, corner.at.x), std::max(high.y, corner.at.y), std::max(high.z, corner.at.z)};
            }
        }
        if (low.x > high.x) {
            throw std::runtime_error(file.string() + " has nothing in it to show");
        }
        to_middle_ = {-(low.x + high.x) / 2, -low.y, -(low.z + high.z) / 2};  // it stands on the ground and turns round its own middle
        height_ = high.y - low.y;
        reach_ = std::hypot(high.x - low.x, high.z - low.z) / 2;
        const int edge = std::clamp(static_cast<int>(std::ceil(reach_ * 2)) + 3, 5, 30);
        yard_.fill({-edge, -1, -edge}, {edge - 1, -1, edge - 1}, Yard::stone);
        yard_.finish();
        try {
            for (const Image& picture : model.pictures) {
                pictures_.push_back(painter_.keep_textures({&picture, 1}));
            }
            for (const ShapePart& part : model.parts) {
                parts_.push_back(painter_.keep_shape(part.shape));
                const ShapeMaterial& material = model.materials.at(part.material);
                things_.push_back({.at = {}, .surface = surface_of(material)});
                worn_.push_back(material.picture != kNoPicture ? pictures_.at(material.picture) : TextureHandle{});
            }
        } catch (...) {
            forget();
            throw;
        }
    }
    ~OwnModel() override { forget(); }

    View view() const override {
        const double size = std::max({static_cast<double>(reach_), static_cast<double>(height_) / 2, 0.15});
        const double middle = static_cast<double>(height_) / 2;
        return {{0.4 * size, middle + 2.2 * size, 3.4 * size}, {0, middle, 0}};
    }
    void step() override { turned_ = (turned_ + 1) % kRound; }
    void draw(Picture& picture, double share) override {
        yard_.draw(picture);
        for (const double y : {0.0, 0.9}) {  // two of them are as high as a person
            post_.draw(picture, {-static_cast<double>(reach_) - 0.4, y, -static_cast<double>(reach_) - 0.4});
        }
        // Its front looks to the north, and whoever comes in stands in the south: so it begins half way round.
        const float angle = std::numbers::pi_v<float> * (1 + 2 * (static_cast<float>(turned_) + static_cast<float>(share)) / kRound);
        const Quat turn = turn_about({0, 1, 0}, angle);
        const Vec3 moved = turned(turn, to_middle_);
        groups_.clear();
        for (std::size_t i = 0; i < parts_.size(); ++i) {
            things_[i].at = placement({Place{} + moved, turn}, picture.camera.eye);
            groups_.push_back({.shape = parts_[i], .things = {&things_[i], 1}, .textures = worn_[i]});
        }
        painter_.place_shapes(groups_);
    }
    std::uint64_t state() const override { return mix(kNothingYet, turned_); }

private:
    void forget() {
        painter_.place_shapes({});
        for (const ShapeHandle part : parts_) {
            painter_.forget_shape(part);
        }
        for (const TextureHandle picture : pictures_) {
            painter_.forget_textures(picture);
        }
    }
    Painter& painter_;
    Yard yard_;
    Block post_;
    Vec3 to_middle_;
    float height_ = 0, reach_ = 0;
    std::vector<ShapeHandle> parts_;
    std::vector<TextureHandle> pictures_, worn_;  // the second: one for each part
    std::vector<ShapeThing> things_;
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
