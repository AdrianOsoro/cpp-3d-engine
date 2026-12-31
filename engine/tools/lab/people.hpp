// People with bones, for scenes in which somebody is to be seen and not only a capsule: a rigid::Walker says where each is and how fast, an Acting what the
// bones do about it, Feet put the soles on whatever ground is there, and the graphics card bends the skin.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "engine/animation/acting.hpp"
#include "engine/animation/limb.hpp"
#include "engine/app/game.hpp"
#include "engine/rigid/people/walker.hpp"
#include "engine/view/shape_file.hpp"
#include "engine/view/shown_model.hpp"

namespace lab {

class People {
public:
    explicit People(engine::Painter& painter);
    ~People() = default;
    People(const People&) = delete;
    People& operator=(const People&) = delete;

    std::size_t add(engine::Place feet, engine::Vec3 ahead);  // each looks different from the one before
    std::size_t size() const { return people_.size(); }

    // One step of one of them; the walker comes from here. `looks`: where they turn to if they do not walk, or nothing.
    void step(std::size_t i, engine::rigid::World& world, const engine::rigid::WalkerWish& wish, engine::Vec3 looks, bool waves);
    bool trod() const { return !heard_.empty(); }  // in the last step(): a foot came down
    const engine::rigid::Walker& walker(std::size_t i) const { return people_[i].walker; }
    // Adds all of them. `out` points into this until the next call. They take the numbers from `who` on.
    void show(const engine::Picture& picture, float share, std::vector<engine::ShapeGroup>& out, std::uint64_t who);

    void seen_from(engine::Place eye) { eye_ = eye; }  // whoever is far from there is reckoned less often
    double slides() const { return slid_ / static_cast<double>(std::max(looked_, std::size_t{1})); }  // metres a second on average, of the foot on which somebody walks
    // Without the bones: how often those are reckoned depends on who looks.
    std::uint64_t state(std::uint64_t so_far) const;

private:
    enum Input : std::uint32_t { speed, leaps, lands, greets, kInputs };
    struct Figure {  // what somebody looks like, and how they move
        Figure(engine::Painter& painter, const std::string& path);
        engine::ShapeModel model;  // its skeleton and its movements; the painter has the rest
        engine::ShownModel shown;
        engine::Role role;
        std::array<engine::Limb, 2> legs{};
        std::array<std::uint32_t, 2> toes{};
        std::uint32_t hips = 0;
        // Of this picture:
        std::vector<engine::Placement> places, bones;
        std::vector<std::uint64_t> who;
    };
    struct Person {
        const Figure* figure;
        engine::rigid::Walker walker;
        engine::Acting acting;
        engine::Feet feet;
        engine::Place at, was;
        float turn = 0, turned_from = 0;  // radians, as looking() takes them
        float fast = 0;
        bool in_air = false;
        std::vector<engine::Placement> now, before;  // of each bone, for the skin
        std::array<engine::Vec3, 4> soles{};         // ankles and toes, in the world's ways, from `at`
    };
    void put_feet(Person& person, const engine::rigid::World& world, float seconds);
    void watch_soles(Person& person, bool even_pace, float seconds);

    std::vector<std::unique_ptr<Figure>> figures_;  // each stays where it is: people and their movements point to it
    std::vector<Person> people_;
    engine::Place eye_{};
    double slid_ = 0;  // over all
    std::size_t looked_ = 0;
    std::vector<engine::Heard> heard_;
    std::vector<engine::BonePose> stance_, stood_;
};

}  // namespace lab
