// What a scene sounds like. The physics says who struck whom and how hard; what each thing is made of says how it rings. Nothing here changes the scene.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "engine/app/game.hpp"
#include "engine/rigid/effects/knocks.hpp"
#include "engine/rigid/vehicles/car.hpp"
#include "engine/sound/mixer.hpp"

namespace lab {

enum class Matter : std::uint8_t { wood, stone, iron, soft, count };

class Noises {
public:
    explicit Noises(engine::Host& host) : mixer_(host.mixer()) {}
    ~Noises();  // all of it fades
    Noises(const Noises&) = delete;
    Noises& operator=(const Noises&) = delete;

    // After each step of the world. `is` says what a body is made of.
    void knocks(const engine::rigid::World& world, const std::function<Matter(engine::rigid::BodyId)>& is);
    void knock(engine::Place at, Matter matter, float joules, float kilos);
    void step_of_a_foot(engine::Place at, float fast);  // metres a second
    void bang(engine::Place at, float size);            // 1: a few kilos of explosive

private:
    static constexpr std::size_t kEach = 4;  // of the same matter, so that no two in a row are alike
    engine::SoundHandle one_of(Matter matter);

    engine::Mixer& mixer_;
    std::array<std::array<engine::SoundHandle, kEach>, static_cast<std::size_t>(Matter::count)> struck_{};
    engine::SoundHandle bang_{};
    std::uint32_t next_ = 0;
    engine::rigid::Knocks knocks_;
    std::vector<engine::rigid::Knock> found_;
};

// A car's motor and its tyres. After each step of the world.
class CarNoise {
public:
    explicit CarNoise(engine::Host& host) : mixer_(host.mixer()) {}
    ~CarNoise();
    CarNoise(const CarNoise&) = delete;
    CarNoise& operator=(const CarNoise&) = delete;
    void add();  // one more car
    void go_on(std::size_t car, const engine::rigid::World& world, const engine::rigid::Car& is, float gas);

private:
    struct One {
        engine::PlayingId motor{}, tyres{};
        float gas = 0;  // as one hears it: the pedal is quicker than the ear likes
    };
    engine::Mixer& mixer_;
    engine::SoundHandle motor_{}, tyres_{};
    std::vector<One> cars_;
};

}  // namespace lab
