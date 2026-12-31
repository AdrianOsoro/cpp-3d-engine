// How something of wood looks that can break (rigid/breaking/breakable.hpp): beams whose grain goes on from piece to piece, so that nobody sees where they might
// break, splinters where one has torn, and chips and dust that fly from there. It only shows something and is not felt by anything.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "engine/app/game.hpp"
#include "engine/rigid/breaking/breakable.hpp"

namespace lab {

class TimberLooks {
public:
    explicit TimberLooks(engine::Painter& painter);
    ~TimberLooks();
    TimberLooks(const TimberLooks&) = delete;
    TimberLooks& operator=(const TimberLooks&) = delete;

    void clear();  // forgets splinters, chips and dust, and which part was where
    void before(const engine::rigid::World& world, const engine::rigid::Breakable& wood, std::size_t which);  // before each step of the world
    void after(const engine::rigid::World& world, const engine::rigid::Breakable& wood, std::size_t which);  // after wood.act()
    void sawdust(engine::Place at, engine::Vec3 away);  // while a tool eats wood there: in each step
    void fly(float seconds);  // the chips and the dust, once in each step

    void begin();
    // `which`: 0, 1 and so on for each thing of wood, the same as above. `who`: see DrawItem::thing; it takes 65536 numbers from there on.
    void draw(const engine::rigid::World& world, const engine::rigid::Breakable& wood, std::size_t which, const engine::Camera& camera, float share, std::uint64_t who);
    void draw_flying(engine::Picture& picture, float share);
    std::vector<engine::ShapeGroup> groups() const;  // valid until the next begin()

    bool strains = false;  // in colours how much each part bears: green nothing, red just about to break

private:
    struct Kind {  // all pieces of one size that show the same bit of wood
        std::array<int, 5> name;
        engine::ShapeHandle shape{};
        std::vector<engine::ShapeThing> things;
        std::vector<std::uint64_t> who;
    };
    struct Torn {
        std::size_t part;
        float end;  // -1 or 1: at which of the two
        float deep;
    };
    struct Wood {
        std::vector<engine::Transform> before;
        std::vector<Torn> torn;
        std::vector<float> strain;  // of each part
    };
    struct Chip {
        engine::Place at;
        engine::Vec3 velocity, half;
        engine::Quat turn;
        engine::Vec3 spin;
        float age = 0;
    };
    struct Dust {
        engine::Place at;
        engine::Vec3 velocity;
        float size, age, lasts, seed;
    };
    Kind& kind_of(const engine::rigid::BreakPart& part);
    Wood& wood_of(std::size_t which);
    void chips(engine::Place at, engine::Vec3 velocity, int many, float wild);
    void dust(engine::Place at, engine::Vec3 velocity, float size, float lasts);
    float dice() { return static_cast<float>((dice_ = dice_ * 1664525U + 1013904223U) >> 8) / 16777216.0F; }  // 0 to 1; only for what is seen

    engine::Painter& painter_;
    engine::TextureHandle textures_{}, reliefs_{};
    std::vector<Kind> kinds_;
    Kind splinters_{}, chip_{};
    std::vector<Wood> woods_;
    std::vector<Chip> flying_;
    std::vector<Dust> dust_;
    float seconds_ = 0;
    std::uint32_t dice_ = 1;
};

}  // namespace lab
