#include "engine/tools/lab/real_cars.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "engine/tools/lab/car_model.hpp"
#include "engine/tools/lab/noises.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/street_round.hpp"
#include "engine/tools/lab/triangles.hpp"
#include "engine/view/grain.hpp"

namespace lab {

using namespace engine;
using rigid::BodyId;

namespace {

constexpr float kStep = 1.0F / 60, kPi = std::numbers::pi_v<float>;
constexpr float kPark = 46;                  // half of the paved square
constexpr float kRound = 24, kPace = 9;      // metres from the middle to the ring on which they drive, and metres a second there
constexpr float kApart = 3.4F;               // from one parked car to the next

// Of real cars, all under clear varnish. A plain colour is as smooth as its varnish; in the others lie flakes of metal, which spread what they mirror.
constexpr Surface plain(float red, float green, float blue) { return {.red = red, .green = green, .blue = blue, .rough = 0.08F, .varnish = 1, .varnish_rough = 0.01F}; }
constexpr Surface with_flakes(float red, float green, float blue) { return {.red = red, .green = green, .blue = blue, .rough = 0.32F, .metal = 0.75F, .varnish = 1, .varnish_rough = 0.01F}; }
constexpr std::array kPaints{plain(0.30F, 0.010F, 0.013F), with_flakes(0.46F, 0.36F, 0.23F), with_flakes(0.62F, 0.63F, 0.65F), with_flakes(0.020F, 0.060F, 0.24F), with_flakes(0.10F, 0.105F, 0.115F), plain(0.8F, 0.8F, 0.77F)};

enum Kind : std::size_t { kGrass, kTar, kPaint, kKinds };
constexpr std::array<Surface, kKinds> kSurfaces{{{.red = 0.13F, .green = 0.21F, .blue = 0.055F}, {.red = 0.1F, .green = 0.1F, .blue = 0.105F, .rough = 0.85F}, {.red = 0.75F, .green = 0.75F, .blue = 0.72F, .rough = 0.6F}}};

float land(float x, float z) {
    const float out = std::max(std::abs(x), std::abs(z)) - kPark - 1;
    return out <= 0 ? 0 : 0.05F * out + 2.2F * (1 - std::cos(std::min(out, 30.0F) * 0.1F)) * (0.6F + 0.4F * std::sin(x * 0.07F + z * 0.05F));
}

Triangles make_park(std::size_t cars) {
    Triangles all(kKinds);
    all.land(180, 180, 1, land, [](float x, float z) { return std::max(std::abs(x), std::abs(z)) < kPark ? kTar : kGrass; });
    const float wide = 0.06F, high = 0.004F, first = -kApart * static_cast<float>(cars) / 2;
    for (std::size_t i = 0; i <= cars; ++i) {
        const float x = first + kApart * static_cast<float>(i);
        all.quad(kPaint, {x - wide, high, -3.4F}, {x - wide, high, 3.4F}, {x + wide, high, 3.4F}, {x + wide, high, -3.4F});
    }
    return all;
}

class RealCars final : public Scene {
public:
    RealCars(Host& host, const std::filesystem::path& folder) : jobs_(host.jobs()), painter_(host.painter()), noises_(host), motors_(host) {
        for (const std::filesystem::path& one : cars_in(folder)) {
            models_.push_back(std::make_unique<CarModel>(painter_, one));
        }
        const std::array grounds{make_grain({.stones = 340, .uneven = 0.55F, .gaps = 0.3F, .spots = 0.35F, .seed = 7}), make_grain({.stones = 220, .uneven = 0.3F, .gaps = 0.35F, .spots = 0.12F})};
        textures_ = painter_.keep_textures(grounds);
        const Triangles all = make_park(models_.size());
        for (std::size_t kind = 0; kind < kKinds; ++kind) {
            shapes_[kind] = painter_.keep_shape(all.shape(kind));
            const std::array<float, 3> picture = kind == kPaint ? std::array{1.0F, 1.0F, 1.0F} : mean_light(grounds[kind == kGrass ? 0 : 1]);
            thrown_.add(all.shape(kind), {}, {kSurfaces[kind].red * picture[0], kSurfaces[kind].green * picture[1], kSurfaces[kind].blue * picture[2]});
        }
        rigid::Setup ground;
        ground.ground = all.ground();
        world_.add(ground);
        street_ = std::make_unique<StreetRound>(painter_, world_);
        street_->throw_light(thrown_);
        painter_.mirror_around(MirrorBox{.from = {0, 1.4, 4}, .low = {-StreetRound::kHalf, 0, -StreetRound::kHalf}, .high = {StreetRound::kHalf, BrickHouse::kHigh + BrickHouse::kRidge, StreetRound::kHalf}});
        for (std::size_t i = 0; i < models_.size(); ++i) {
            const float x = kApart * (static_cast<float>(i) + 0.5F - static_cast<float>(models_.size()) / 2);
            add(i, {{x, 0.02, 0}, turn_about({0, 1, 0}, kPi)}, false);  // their noses to the south, where whoever comes in stands
        }
        for (std::size_t i = 0; i < models_.size(); ++i) {
            const float angle = 2 * kPi * static_cast<float>(i) / static_cast<float>(models_.size());
            add(i, {{kRound * std::cos(angle), 0.02, kRound * std::sin(angle)}, turn_about({0, 1, 0}, -angle)}, true);
        }
        behind_ = behind_before_ = {0, 0, -1};
    }
    ~RealCars() override {
        painter_.mirror_around({});
        painter_.place_shapes({});
        for (const ShapeHandle shape : shapes_) {
            painter_.forget_shape(shape);
        }
        painter_.forget_textures(textures_);
    }
    RealCars(const RealCars&) = delete;
    RealCars& operator=(const RealCars&) = delete;

    View view() const override { return {{-6.5, 1.9, 9.5}, {-0.5, 0.7, 0}}; }

    BouncedLight* thrown_light() override { return &thrown_; }

    std::optional<View> seat(double share) const override {
        const One& mine = cars_.front();
        const Place at = between(mine.before, world_.where(mine.car.body()), static_cast<float>(share)).at;
        const Vec3 behind = unit(behind_before_ + (behind_ - behind_before_) * static_cast<float>(share));
        const float far = models_[mine.model]->length() * 1.35F;
        return View{at + behind * far + Vec3{0, 0.32F * far, 0}, at + behind * -3 + Vec3{0, 0.5F, 0}};
    }
    void steer(const Actions& actions, bool hand_brake, bool /*down*/) override {
        const float goes = cars_.front().car.speed(world_), push = actions.forward;
        const bool against = (push > 0 && goes < -0.5F) || (push < 0 && goes > 0.5F);  // backwards while it goes on: that brakes
        by_hand_ = rigid::Controls{.gas = against ? 0 : std::abs(push), .brake = against ? std::abs(push) : 0, .steer = actions.right / (1 + std::abs(goes) * 0.045F), .backwards = push < 0 && !against, .hand_brake = hand_brake};
    }

    void step() override {
        for (One& one : cars_) {
            one.before = world_.where(one.car.body());
            for (std::size_t i = 0; i < 4; ++i) {
                one.hubs[i] = one.car.hub(one.before, i);
            }
            rigid::Controls controls{.hand_brake = true};
            if (one.drives) {
                controls = round_and_round(one);
            }
            if (&one == &cars_.front() && by_hand_) {
                controls = *by_hand_;
            }
            one.gas = controls.gas;
            one.car.drive(world_, controls, kStep);
        }
        by_hand_.reset();
        world_.step(kStep, &jobs_);
        for (std::size_t i = 0; i < cars_.size(); ++i) {
            motors_.go_on(i, world_, cars_[i].car, cars_[i].gas);
        }
        noises_.knocks(world_, [this](BodyId id) { return world_.mass(id) == 0 ? Matter::stone : Matter::iron; });
        const Vec3 back = turned(cars_.front().car.stands(world_.where(cars_.front().car.body())).turn, {0, 0, 1});
        behind_before_ = behind_;
        behind_ = unit(behind_ + (Vec3{back.x, 0, back.z} - behind_) * 0.08F + Vec3{1e-4F, 0, 0});
    }

    void draw(Picture& picture, double share) override {
        groups_.clear();
        for (std::size_t kind = 0; kind < kKinds; ++kind) {
            land_[kind] = {placement(Transform{}, picture.camera.eye), kSurfaces[kind]};
            groups_.push_back({.shape = shapes_[kind], .things = {&land_[kind], 1}, .surrounds = true});
            if (kind != kPaint) {
                groups_.back().textures = textures_, groups_.back().layer = kind == kGrass ? 0 : 1;
            }
        }
        street_->show(picture.camera.eye, groups_);
        for (const auto& model : models_) {
            model->begin();
        }
        const auto part = static_cast<float>(share);
        std::uint64_t who = 1;
        for (const One& one : cars_) {
            const Transform now = world_.where(one.car.body());
            std::array<Transform, 4> hubs;
            for (std::size_t i = 0; i < 4; ++i) {
                hubs[i] = between(one.hubs[i], one.car.hub(now, i), part);
            }
            models_[one.model]->add(picture.camera, one.car.stands(between(one.before, now, part)), hubs, who, one.paint);
            who += 8;
        }
        for (const auto& model : models_) {
            model->show(groups_);
        }
        painter_.place_shapes(groups_);
    }

    std::uint64_t state() const override {
        std::uint64_t all = kNothingYet;
        for (const One& one : cars_) {
            const Transform& t = world_.where(one.car.body());
            all = mix(mix(mix(mix(all, t.at.x), t.at.y), t.at.z), t.turn.w);
        }
        return all;
    }

private:
    struct One {
        rigid::Car car;
        std::size_t model;
        bool drives;
        std::optional<Surface> paint;
        Transform before{};
        std::array<Transform, 4> hubs{};
        float gas = 0;
    };

    void add(std::size_t model, const Transform& at, bool drives) {
        One& one = cars_.emplace_back(One{.car = models_[model]->put(world_, at), .model = model, .drives = drives, .paint = cars_.empty() ? std::nullopt : std::optional(kPaints[(cars_.size() - 1) % kPaints.size()])});
        one.before = world_.where(one.car.body());
        for (std::size_t i = 0; i < 4; ++i) {
            one.hubs[i] = one.car.hub(one.before, i);
        }
        motors_.add();
    }
    // Along the ring, against the clock as seen from above.
    rigid::Controls round_and_round(const One& one) const {
        const Transform at = one.car.stands(world_.where(one.car.body()));
        const float angle = std::atan2(static_cast<float>(at.at.z), static_cast<float>(at.at.x)) - 0.3F;
        const Vec3 seen = turned(back(at.turn), Place{kRound * std::cos(angle), at.at.y, kRound * std::sin(angle)} - at.at);
        const float goes = one.car.speed(world_);
        return {.gas = std::clamp((kPace - goes) * 0.4F, 0.0F, 1.0F), .brake = std::clamp((goes - kPace - 1) * 0.3F, 0.0F, 1.0F), .steer = std::clamp(std::atan2(seen.x, -seen.z) * 1.8F, -1.0F, 1.0F)};
    }

    Jobs& jobs_;
    Painter& painter_;
    Noises noises_;
    CarNoise motors_;
    rigid::World world_;
    std::unique_ptr<StreetRound> street_;
    BouncedLight thrown_{{.low = {-StreetRound::kHalf - 1, 0.4, -StreetRound::kHalf - 1}, .counts = {38, 5, 38}, .apart = 2}};
    std::vector<std::unique_ptr<CarModel>> models_;
    std::vector<One> cars_;  // the first is for whoever takes part
    TextureHandle textures_{};
    std::array<ShapeHandle, kKinds> shapes_{};
    std::array<ShapeThing, kKinds> land_;
    std::vector<ShapeGroup> groups_;
    std::optional<rigid::Controls> by_hand_;  // for the next step
    Vec3 behind_, behind_before_;
};

}  // namespace

namespace {

std::filesystem::path offered;

}  // namespace

const std::filesystem::path& offered_cars() { return offered; }

std::vector<std::filesystem::path> cars_in(const std::filesystem::path& folder) {
    std::vector<std::filesystem::path> found;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        if (std::filesystem::exists(entry.path() / "car.txt") && entry.path().extension() != ".new") {
            found.push_back(entry.path());
        }
    }
    if (found.empty()) {
        throw std::runtime_error("there is no car in " + folder.string() + ", see scripts/prepare-cars.sh");
    }
    std::ranges::sort(found);  // a folder gives them in any order
    return found;
}

void offer_cars(const std::filesystem::path& folder) {
    static std::optional<SceneEntry> entry;
    if (entry) {
        throw std::logic_error("the lab has one folder of cars");
    }
    offered = folder;
    entry.emplace(kRealCars, "Press C to sit in the first car: W A S D drives, Space is the hand brake, C gets out. All cars come from files; their wheels turn, steer and spring as the physics says.",
                  [folder](Host& host) { return std::make_unique<RealCars>(host, folder); });
}

}  // namespace lab
