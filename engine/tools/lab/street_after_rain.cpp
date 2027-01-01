// The end of a rainy autumn day in a street: low sun, wet asphalt with puddles, trees, lamps and lit windows. It brings together what the engine can do for
// a game without blocks. With --cars, those stand at the kerbs.
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <optional>
#include <vector>

#include "engine/tools/lab/autumn_tree.hpp"
#include "engine/tools/lab/brick_house.hpp"
#include "engine/tools/lab/car_model.hpp"
#include "engine/tools/lab/car_paint.hpp"
#include "engine/tools/lab/people.hpp"
#include "engine/tools/lab/real_cars.hpp"
#include "engine/tools/lab/scene.hpp"
#include "engine/tools/lab/wet_ground.hpp"

namespace lab {

using namespace engine;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kFronts = 7.6F;     // from the middle of the road to the houses
constexpr float kStep = 1.0F / 60;
constexpr float kLong = 47;         // half the street
constexpr float kCrossing = 74;     // where another street crosses this one, and houses close it
constexpr float kKerb = 0.13F;      // high
constexpr float kHouses = 11.7F;    // from one to the next
constexpr int kInRow = 8, kTrees = 12;
constexpr std::uint64_t kFirstPerson = 1000;  // numbers for who is who: the cars have those before
constexpr Vec3 kSun{-0.99F, 0.125F, -0.05F};  // before unit(): down the street, 7 degrees high

enum Stuff : std::size_t { kKerbs, kWalls, kCaps, kGrass, kEarth, kIron, kLantern, kStuffs };
constexpr std::array<Surface, kStuffs> kSurfaces{{{.red = 0.26F, .green = 0.29F, .blue = 0.34F, .rough = 0.5F},  // wet, and blue-grey as the slabs
                                                  {.red = 0.8F, .green = 0.75F, .blue = 0.7F, .rough = 0.95F},
                                                  {.rough = 0.8F},
                                                  {.red = 0.05F, .green = 0.075F, .blue = 0.025F},
                                                  {.red = 0.05F, .green = 0.034F, .blue = 0.022F, .rough = 0.7F},
                                                  {.red = 0.02F, .green = 0.022F, .blue = 0.024F, .rough = 0.35F},
                                                  {.red = 0, .green = 0, .blue = 0, .shines = {9, 5.4F, 2.5F}}}};
constexpr std::array<Coverings::Layer, kStuffs> kLayers{Coverings::cut_stone, Coverings::bricks, Coverings::cut_stone, Coverings::plain, Coverings::plaster, Coverings::plain, Coverings::level};
constexpr Surface kBark{.rough = 0.85F}, kLeaves{.rough = 0.55F, .clear = 0.75F, .holes = 0.45F}, kFallen{.red = 0.7F, .green = 0.62F, .blue = 0.55F, .rough = 0.4F, .holes = 0.45F}, kGround{};

Vec3 colour_of(const Surface& surface, Vec3 picture) { return {surface.red * picture.x, surface.green * picture.y, surface.blue * picture.z}; }

class StreetAfterRain final : public Scene {
public:
    explicit StreetAfterRain(Host& host) : painter_(host.painter()), jobs_(host.jobs()), coverings_(painter_), house_(painter_, coverings_), people_(painter_) {
        lay_ground();
        place_houses();
        const std::array<Shape, kStuffs> shapes = make_street();
        for (std::size_t i = 0; i < kStuffs; ++i) {
            kept_[i] = painter_.keep_shape(shapes[i]);
            thrown_.add(shapes[i], {}, colour_of(kSurfaces[i], coverings_.colour(kLayers[i])));  // the lantern's glass only shows where a lamp is, and the lamps are told below
        }
        lay_road(), lay_paving();
        plant_trees();
        house_.throw_light(houses_, thrown_);
        thrown_.use_lamps(lamps_);
        park_cars();
        let_walk();
        painter_.mirror_around(MirrorBox{.from = {4, 1.6, 0}, .low = {-kLong, 0, -kFronts}, .high = {kLong, BrickHouse::kHigh + BrickHouse::kRidge, kFronts}});
    }
    ~StreetAfterRain() override {
        painter_.mirror_around({});
        painter_.place_shapes({});
        for (const ShapeHandle shape : kept_) {
            painter_.forget_shape(shape);
        }
        for (const TreeKind& tree : trees_) {
            for (const ShapeHandle shape : {tree.wood, tree.leaves, tree.wood_afar, tree.leaves_afar}) {
                painter_.forget_shape(shape);
            }
        }
        painter_.forget_shape(road_), painter_.forget_shape(paving_), painter_.forget_shape(fallen_);
        painter_.forget_textures(road_picture_), painter_.forget_textures(road_relief_), painter_.forget_textures(paving_picture_), painter_.forget_textures(paving_relief_), painter_.forget_textures(leaf_picture_);
        painter_.forget_textures(bark_picture_), painter_.forget_textures(bark_relief_);
    }
    StreetAfterRain(const StreetAfterRain&) = delete;
    StreetAfterRain& operator=(const StreetAfterRain&) = delete;

    View view() const override { return {{23.5, 1.5, 0.9}, {-10, 2.1, -0.7}}; }
    std::optional<Daylight> daylight() const override {
        Daylight day = daylight_at(unit(kSun));
        day.haze_metres = 420;  // the air is still full of water
        return day;
    }
    BouncedLight* thrown_light() override { return &thrown_; }
    void step() override {
        for (std::size_t i = 0; i < people_.size(); ++i) {
            people_.step(i, world_, onward(walks_[i], people_.walker(i).feet()), {}, false);
        }
        world_.step(kStep, &jobs_);
    }

    void draw(Picture& picture, double share) override {
        const Place eye = picture.camera.eye;
        people_.seen_from(eye);
        const Placement here = placement(Transform{}, eye);
        groups_.clear();
        house_.show(houses_, eye, groups_, true);
        for (std::size_t i = 0; i < kStuffs; ++i) {
            things_[i] = {here, kSurfaces[i]};
            groups_.push_back(coverings_.group(kept_[i], {&things_[i], 1}, kLayers[i]));
            groups_.back().surrounds = true;
        }
        ground_thing_ = {here, kGround}, fallen_thing_ = {here, kFallen};
        groups_.push_back({.shape = road_, .things = {&ground_thing_, 1}, .textures = road_picture_, .reliefs = road_relief_, .surrounds = true});
        groups_.push_back({.shape = paving_, .things = {&ground_thing_, 1}, .textures = paving_picture_, .reliefs = paving_relief_, .surrounds = true});
        groups_.push_back({.shape = fallen_, .things = {&fallen_thing_, 1}, .textures = leaf_picture_, .no_shadow = true});
        for (TreeKind& tree : trees_) {
            show_trees(tree, eye);
        }
        for (ShapeGroup& group : groups_) {  // all but the cars, which one may drive one day
            group.stays = 1;
        }
        for (const auto& model : models_) {
            model->begin();
        }
        std::uint64_t who = 1;
        for (const Parked& car : cars_) {
            models_[car.model]->add(picture.camera, car.at, car.hubs, who, car.paint);
            who += 8;
        }
        for (const auto& model : models_) {
            model->show(groups_);
        }
        people_.show(picture, static_cast<float>(share), groups_, kFirstPerson);
        painter_.place_shapes(groups_);
        picture.lamps.insert(picture.lamps.end(), lamps_.begin(), lamps_.end());
    }
    std::uint64_t state() const override { return people_.state(kNothingYet); }

private:
    struct TreeKind {
        ShapeHandle wood{}, leaves{}, wood_afar{}, leaves_afar{};
        std::vector<Transform> at;
        struct Drawn {
            std::vector<ShapeThing> woods, crowns;
        } near, afar;
    };
    struct Parked {
        std::size_t model;
        Transform at;
        std::array<Transform, 4> hubs;
        std::optional<Surface> paint;
    };

    // The near ones throw the shadow of the simpler tree as well: nobody can tell.
    void show_trees(TreeKind& tree, const Place& eye) {
        constexpr double kNear = 24;  // metres
        for (TreeKind::Drawn* const drawn : {&tree.near, &tree.afar}) {
            drawn->woods.clear(), drawn->crowns.clear();
        }
        for (const Transform& at : tree.at) {
            TreeKind::Drawn& drawn = std::hypot(at.at.x - eye.x, at.at.z - eye.z) < kNear ? tree.near : tree.afar;
            drawn.woods.push_back({placement(at, eye), kBark}), drawn.crowns.push_back({placement(at, eye), kLeaves});
        }
        const auto show = [&](ShapeHandle wood, ShapeHandle leaves, const TreeKind::Drawn& drawn, bool only_shadow, bool no_shadow) {
            groups_.push_back({.shape = wood, .things = drawn.woods, .only_shadow = only_shadow, .textures = bark_picture_, .reliefs = bark_relief_, .no_shadow = no_shadow, .surrounds = !no_shadow});
            groups_.push_back({.shape = leaves, .things = drawn.crowns, .only_shadow = only_shadow, .textures = leaf_picture_, .no_shadow = no_shadow, .surrounds = !no_shadow});
        };
        show(tree.wood, tree.leaves, tree.near, false, true);
        show(tree.wood_afar, tree.leaves_afar, tree.near, true, false);
        show(tree.wood_afar, tree.leaves_afar, tree.afar, false, false);
    }

    void place_houses() {
        struct Look {
            Vec3 walls;
            bool plastered;
        };
        constexpr std::array<Look, 6> kLooks{{{{1, 1, 1}, false}, {{0.95F, 0.9F, 0.8F}, true}, {{0.6F, 0.6F, 0.62F}, false}, {{0.66F, 0.72F, 0.72F}, true}, {{1.35F, 1.5F, 1.5F}, false}, {{0.92F, 0.76F, 0.55F}, true}}};
        constexpr std::array<Vec3, 4> kDoors{{{0.02F, 0.09F, 0.07F}, {0.25F, 0.02F, 0.02F}, {0.02F, 0.04F, 0.14F}, {0.3F, 0.2F, 0.05F}}};
        for (int i = 0; i < 5; ++i) {  // across the end of the street. The sun still shines over them
            const auto number = static_cast<std::size_t>(i);
            houses_.push_back({.at = {{-kCrossing, kKerb, (static_cast<float>(i) - 2) * kHouses}, turn_about({0, 1, 0}, kPi / 2)}, .walls = kLooks[(number + 1) % kLooks.size()].walls, .door = kDoors[number % kDoors.size()], .plastered = kLooks[(number + 1) % kLooks.size()].plastered, .lit = i % 2 == 0 ? 1.0F : 0.0F});
        }
        for (int row = 0; row < 2; ++row) {
            for (int i = 0; i < kInRow; ++i) {
                const auto number = static_cast<std::size_t>(row * 5 + i);
                const float x = (static_cast<float>(i) - (kInRow - 1) / 2.0F) * kHouses;
                houses_.push_back({.at = {{x, kKerb, row == 0 ? -kFronts : kFronts}, turn_about({0, 1, 0}, row == 0 ? 0 : kPi)}, .walls = kLooks[number * 5 % kLooks.size()].walls, .door = kDoors[number * 3 % kDoors.size()], .plastered = kLooks[number * 5 % kLooks.size()].plastered, .lit = number % 3 == 1 ? 1.0F : 0.0F});
            }
        }
    }

    static Vec3 tree_at(int i) {
        const int pair = i / 2;
        const float side = i % 2 == 0 ? -1.0F : 1.0F;
        return {19 - static_cast<float>(pair) * 11.7F - (side > 0 ? 5.0F : 0.0F), kKerb, side * (kWetRoadHalf + 0.78F)};
    }

    std::array<Shape, kStuffs> make_street() {
        std::array<Shape, kStuffs> shapes;
        beam(shapes[kGrass], {-160, -0.6F, -160}, {160, -0.03F, 160});
        beam(shapes[kKerbs], {-kCrossing + 3.2F, -0.2F, -40}, {-kCrossing + 3.36F, kKerb + 0.004F, 40});
        for (const float side : {-1.0F, 1.0F}) {
            for (float x = -kLong; x < kLong; x += 1) {  // the kerb is made of stones a metre long
                beam(shapes[kKerbs], {x + 0.004F, -0.2F, side * kWetRoadHalf}, {x + 0.996F, kKerb + 0.004F, side * (kWetRoadHalf + 0.16F)}, {}, {}, {x * 0.37F, 0, 0});
            }
            const float wall = side * (kFronts + 0.5F);
            beam(shapes[kWalls], {-kLong, 0, wall}, {kLong, 2.2F, wall + side * 0.23F});
            beam(shapes[kCaps], {-kLong, 2.2F, wall - side * 0.04F}, {kLong, 2.29F, wall + side * 0.27F});
        }
        for (int i = 0; i < kTrees; ++i) {  // each stands in earth, with a rim of stone
            const Vec3 at = tree_at(i);
            constexpr float kPit = 0.5F, kRim = 0.07F;
            beam(shapes[kEarth], at - Vec3{kPit, 0.1F, kPit}, at + Vec3{kPit, 0.006F, kPit});
            for (const float way : {-1.0F, 1.0F}) {
                beam(shapes[kKerbs], at + Vec3{-kPit - kRim, -0.1F, way * kPit}, at + Vec3{kPit + kRim, 0.02F, way * (kPit + kRim)});
                beam(shapes[kKerbs], at + Vec3{way * kPit, -0.1F, -kPit}, at + Vec3{way * (kPit + kRim), 0.02F, kPit});
            }
        }
        for (int i = 0; i < 6; ++i) {
            const float side = i % 2 == 0 ? 1.0F : -1.0F;
            add_lamp(shapes, {-36 + static_cast<float>(i) * 11.7F, kKerb, side * (kWetRoadHalf + 0.55F)});
        }
        return shapes;
    }

    // A post of cast iron with a foot, a ring and a lantern.
    void add_lamp(std::array<Shape, kStuffs>& shapes, Vec3 at) {
        constexpr std::array<std::array<float, 2>, 14> kPost{{{0, 3.62F}, {0.05F, 3.62F}, {0.055F, 3.55F}, {0.03F, 3.48F}, {0.032F, 3.1F}, {0.06F, 3.07F}, {0.06F, 3.0F}, {0.035F, 2.95F}, {0.045F, 1.1F}, {0.085F, 1.04F}, {0.085F, 0.9F}, {0.07F, 0.86F}, {0.1F, 0.12F}, {0.14F, 0}}};
        const Shape post = bent(16, kPost.size() - 1, [&](float round, float down) {
            const auto& [radius, high] = kPost[static_cast<std::size_t>(std::lround(down * (kPost.size() - 1)))];
            return at + Vec3{radius * std::cos(round * 2 * kPi), high, -radius * std::sin(round * 2 * kPi)};
        });
        Shape& iron = shapes[kIron];
        const auto first = static_cast<std::uint32_t>(iron.corners.size());
        iron.corners.insert(iron.corners.end(), post.corners.begin(), post.corners.end());
        std::ranges::transform(post.triangles, std::back_inserter(iron.triangles), [&](std::uint32_t corner) { return first + corner; });
        constexpr float kHalf = 0.13F;
        for (const float x : {-1.0F, 1.0F}) {
            for (const float z : {-1.0F, 1.0F}) {
                beam(iron, at + Vec3{x * kHalf - 0.012F, 3.62F, z * kHalf - 0.012F}, at + Vec3{x * kHalf + 0.012F, 4.02F, z * kHalf + 0.012F});
            }
        }
        beam(iron, at + Vec3{-0.17F, 4.02F, -0.17F}, at + Vec3{0.17F, 4.06F, 0.17F}), beam(iron, at + Vec3{-0.1F, 4.06F, -0.1F}, at + Vec3{0.1F, 4.13F, 0.1F}), beam(iron, at + Vec3{-0.15F, 3.6F, -0.15F}, at + Vec3{0.15F, 3.63F, 0.15F});
        beam(shapes[kLantern], at + Vec3{-0.07F, 3.68F, -0.07F}, at + Vec3{0.07F, 3.94F, 0.07F});
        lamps_.push_back({.at = Place{} + at + Vec3{0, 3.8F, 0}, .light = Vec3{1, 0.62F, 0.3F} * 2.2F, .reach = 11});
    }

    void lay_road() {
        Shape road;
        constexpr float kEnd = 100;
        for (const auto& [x, z] : {std::pair{-kEnd, -kWetRoadHalf}, {-kEnd, kWetRoadHalf}, {kEnd, kWetRoadHalf}, {kEnd, -kWetRoadHalf}}) {
            road.corners.push_back({.at = {x, 0, z}, .texture = {x / kWetRoadMetres, z / kWetRoadMetres + 0.5F}, .along = {1, 0, 0, -1}});
        }
        road.triangles = {0, 1, 2, 0, 2, 3};
        road_ = painter_.keep_shape(road);
        const Covering wet = make_wet_road();
        road_picture_ = painter_.keep_textures(std::array{wet.image}), road_relief_ = painter_.keep_reliefs(std::array{wet.relief});
        const std::array<float, 3> mean = mean_light(wet.image);
        thrown_.add(road, {}, {mean[0], mean[1], mean[2]});
    }

    // The picture's upper edge lies along the kerb, whichever side of the street that is.
    void lay_paving() {
        Shape paving;
        const auto lay = [&](Vec3 from, Vec3 along, Vec3 away, float wide, float moved) {  // `moved`: or both sides would have the same stains
            constexpr float kReach = 2 * kLong;
            const auto first = static_cast<std::uint32_t>(paving.corners.size());
            const float hand = cross({0, 1, 0}, along).x * away.x + cross({0, 1, 0}, along).z * away.z;
            for (const auto& [far, deep] : {std::pair{0.0F, 0.0F}, {0.0F, wide}, {kReach, wide}, {kReach, 0.0F}}) {
                paving.corners.push_back({.at = from + along * far + away * deep, .texture = {(far + moved) / kWetPavingMetres, deep / kWetPavingMetres}, .along = {along.x, along.y, along.z, hand}});
            }
            for (const std::uint32_t corner : hand < 0 ? std::array{0U, 1U, 2U, 0U, 2U, 3U} : std::array{0U, 2U, 1U, 0U, 3U, 2U}) {
                paving.triangles.push_back(first + corner);
            }
        };
        constexpr float kWide = kFronts + 0.4F - kWetRoadHalf - 0.16F;
        lay({-kLong, kKerb, kWetRoadHalf + 0.16F}, {1, 0, 0}, {0, 0, 1}, kWide, 0);
        lay({-kLong, kKerb, -kWetRoadHalf - 0.16F}, {1, 0, 0}, {0, 0, -1}, kWide, 2.5F);
        lay({-kCrossing + 3.2F, kKerb, -kLong}, {0, 0, 1}, {-1, 0, 0}, 3.6F, 0);
        paving_ = painter_.keep_shape(paving);
        const Covering wet = make_wet_paving();
        paving_picture_ = painter_.keep_textures(std::array{wet.image}), paving_relief_ = painter_.keep_reliefs(std::array{wet.relief});
        const std::array<float, 3> mean = mean_light(wet.image);
        thrown_.add(paving, {}, {mean[0], mean[1], mean[2]});
    }

    void plant_trees() {
        for (std::size_t i = 0; i < trees_.size(); ++i) {
            const AutumnTree tree = grow_tree(static_cast<std::uint32_t>(i) + 3);
            trees_[i].wood = painter_.keep_shape(tree.wood), trees_[i].leaves = painter_.keep_shape(tree.leaves);
            trees_[i].wood_afar = painter_.keep_shape(tree.wood_afar), trees_[i].leaves_afar = painter_.keep_shape(tree.leaves_afar);
        }
        const Covering bark = make_bark();
        bark_picture_ = painter_.keep_textures(std::array{bark.image}), bark_relief_ = painter_.keep_reliefs(std::array{bark.relief});
        leaf_picture_ = painter_.keep_textures(std::array{make_leaves()});
        for (int i = 0; i < kTrees; ++i) {
            trees_[static_cast<std::size_t>(i) * 2 % trees_.size()].at.push_back({Place{} + tree_at(i), turn_about({0, 1, 0}, static_cast<float>(i) * 2.4F)});
        }
        for (int i = 0; i < 26; ++i) {  // and a wood behind the last houses
            const float round = static_cast<float>(i) * 2.399F, far = kCrossing + 14 + static_cast<float>(i) * 1.7F;
            trees_[static_cast<std::size_t>(i) % trees_.size()].at.push_back({{-far, -0.05, 30 * std::sin(round)}, turn_about({0, 1, 0}, round)});
        }
        Shape fallen = scatter_leaves({-40, kKerb, kWetRoadHalf + 0.1F}, {27, kKerb, kFronts - 0.1F}, 2600, 5);
        const auto add = [&](const Shape& more) {
            const auto first = static_cast<std::uint32_t>(fallen.corners.size());
            fallen.corners.insert(fallen.corners.end(), more.corners.begin(), more.corners.end());
            std::ranges::transform(more.triangles, std::back_inserter(fallen.triangles), [&](std::uint32_t corner) { return first + corner; });
        };
        add(scatter_leaves({-40, kKerb, -kFronts + 0.1F}, {27, kKerb, -kWetRoadHalf - 0.1F}, 2600, 6));
        add(scatter_leaves({-40, 0, -kWetRoadHalf + 0.02F}, {27, 0, -kWetRoadHalf + 0.6F}, 1500, 7)), add(scatter_leaves({-40, 0, kWetRoadHalf - 0.6F}, {27, 0, kWetRoadHalf - 0.02F}, 1500, 8));  // most lie in the gutters
        add(scatter_leaves({-40, 0, -kWetRoadHalf}, {27, 0, kWetRoadHalf}, 700, 9));
        fallen_ = painter_.keep_shape(fallen);
    }

    void lay_ground() {
        const auto lay = [&](Vec3 low, Vec3 high) {
            rigid::Setup box;
            box.solid.half = (high - low) * 0.5F;
            box.where.at = Place{} + (low + high) * 0.5F;
            box.density = 0;
            world_.add(box);
        };
        lay({-60, -1, -20}, {60, 0, 20});
        for (const float side : {-1.0F, 1.0F}) {
            lay({-kLong, -0.5F, std::min(side * kWetRoadHalf, side * 9)}, {kLong, kKerb, std::max(side * kWetRoadHalf, side * 9)});
        }
    }

    // Up and down the pavement, between the trees and the houses, each on the left as here everybody does.
    struct Walk {
        float side = 1, way = 1, aside = 0, pace = 1.2F;
    };
    static rigid::WalkerWish onward(Walk& walk, Place at) {
        constexpr double kTurns = 34;  // metres from the middle of the street
        if (at.x * static_cast<double>(walk.way) > kTurns) {
            walk.way = -walk.way;
        }
        const float lane = walk.side * 6.35F + walk.way * walk.aside, off = lane - static_cast<float>(at.z);
        return {.velocity = unit({walk.way, 0, std::clamp(off, -0.6F, 0.6F)}) * walk.pace};
    }
    void let_walk() {
        struct From {
            float x, side, way;
        };
        constexpr std::array<From, 9> kFrom{{{11, 1, -1}, {9.9F, 1, -1}, {3, 1, 1}, {-9, 1, -1}, {-20, 1, 1}, {8, -1, 1}, {1.5F, -1, -1}, {-8, -1, 1}, {-22, -1, -1}}};
        for (std::size_t i = 0; i < kFrom.size(); ++i) {
            const auto& [x, side, way] = kFrom[i];
            people_.add({static_cast<double>(x), static_cast<double>(kKerb) + 0.02, static_cast<double>(side * 6.35F + way * 0.4F)}, {way, 0, 0});
            walks_.push_back({.side = side, .way = way, .aside = i == 1 ? 0.75F : 0.25F, .pace = i < 2 ? 1.15F : 1.05F + 0.05F * static_cast<float>(i * 7 % 5)});  // the first two go together
        }
    }

    void park_cars() {
        const std::filesystem::path& folder = offered_cars();
        if (folder.empty()) {
            return;
        }
        std::vector<std::filesystem::path> found = cars_in(folder);
        constexpr std::array kPaints{plain_paint(0.17F, 0.012F, 0.015F), flake_paint(0.62F, 0.63F, 0.65F), flake_paint(0.015F, 0.045F, 0.19F), flake_paint(0.09F, 0.095F, 0.105F), plain_paint(0.8F, 0.8F, 0.77F)};
        for (const std::filesystem::path& one : found) {
            models_.push_back(std::make_unique<CarModel>(painter_, one));
        }
        std::vector<rigid::Car> standing;
        for (std::size_t i = 0; i < 8; ++i) {  // on the left as one drives, so those on the other side look here
            const bool here = i % 2 == 0;
            const std::size_t model = (i * 2 + 4) % models_.size();
            const std::size_t pair = i / 2;
            const float x = 16.5F - static_cast<float>(pair) * 8.3F - (here ? 0.0F : 5.5F);
            rigid::Car car = models_[model]->put(world_, {{x, 0, here ? -kWetRoadHalf + 1.25F : kWetRoadHalf - 1.25F}, turn_about({0, 1, 0}, here ? -kPi / 2 : kPi / 2)});
            cars_.push_back(Parked{.model = model, .at = {}, .hubs = {}, .paint = kPaints[i * 3 % kPaints.size()]});
            standing.push_back(std::move(car));
        }
        for (int i = 0; i < 150; ++i) {  // until their weight rests on the springs
            for (rigid::Car& car : standing) {
                car.drive(world_, {.hand_brake = true}, kStep);
            }
            world_.step(kStep);
        }
        for (std::size_t i = 0; i < cars_.size(); ++i) {
            const Transform body = world_.where(standing[i].body());
            cars_[i].at = standing[i].stands(body);
            for (std::size_t wheel = 0; wheel < 4; ++wheel) {
                cars_[i].hubs[wheel] = standing[i].hub(body, wheel);
            }
        }
    }

    Painter& painter_;
    Jobs& jobs_;
    Coverings coverings_;
    BrickHouse house_;
    BouncedLight thrown_{{.low = {-kLong - 1, 0.4, -kFronts - 3.4}, .counts = {50, 5, 12}, .apart = 2}};
    std::vector<BrickHouse::One> houses_;
    std::array<ShapeHandle, kStuffs> kept_{};
    std::array<ShapeThing, kStuffs> things_;
    std::array<TreeKind, 5> trees_;
    ShapeHandle road_{}, paving_{}, fallen_{};
    TextureHandle road_picture_{}, road_relief_{}, paving_picture_{}, paving_relief_{}, leaf_picture_{}, bark_picture_{}, bark_relief_{};
    ShapeThing ground_thing_, fallen_thing_;
    std::vector<Lamp> lamps_;
    rigid::World world_;
    std::vector<std::unique_ptr<CarModel>> models_;
    std::vector<Parked> cars_;
    std::vector<ShapeGroup> groups_;
    People people_;
    std::vector<Walk> walks_;
};

const SceneEntry kEntry{"Street after rain", "The low sun shines down a wet street. The puddles mirror the houses, the lamps and the sky, and what lies in the shade is lit by the walls across the road.",
                        [](Host& host) { return std::make_unique<StreetAfterRain>(host); }};

}  // namespace

}  // namespace lab
