// A scene of the lab: a little world that shows one thing the engine can do. It is one file in tools/lab, and nothing else has to be
// changed for it: the file enters itself in the list with a SceneEntry. The idea is Box2D's testbed.
//
//   class Falling final : public Scene { ... };
//   const SceneEntry entry{"Falling boxes", "Every box ends flat on what is under it.", [](Host& host) { return std::make_unique<Falling>(host); }};
//
// This works only because the scenes are compiled into the program itself. In a library the linker would leave such a file out,
// because nobody calls anything in it, and the scene would be missing without a word.
#pragma once

#include <array>
#include <bit>
#include <concepts>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "engine/app/game.hpp"
#include "engine/view/bounced_light.hpp"
#include "engine/view/daylight.hpp"

namespace lab {

struct View {  // where the eye is at the start
    engine::Place from, to;
};

class Scene {
public:
    virtual ~Scene() = default;
    virtual View view() const = 0;
    // Its own light of the day. Nothing: the same as in every other scene.
    virtual std::optional<engine::Daylight> daylight() const { return {}; }
    // The light that what stands here throws on each other. The lab works it out whenever the light of the day changes. Nothing: only the sky lights the shade.
    virtual engine::BouncedLight* thrown_light() { return nullptr; }
    // Where the eye is for someone who takes part, and does not only look on. Nothing: here one can only look on.
    virtual std::optional<View> seat(double) const { return {}; }
    // What that one does in the next step. `up`, `down`: the keys for going up and down when one flies.
    virtual void steer(const engine::Actions&, bool /*up*/, bool /*down*/) {}
    virtual void step() = 0;  // 1/60 second
    // Fills in what is to be seen; the camera is there already. `share`: where the picture lies between the last two steps.
    virtual void draw(engine::Picture& picture, double share) = 0;
    // What someone may turn while they look on. It changes how the scene looks, never what happens in it.
    virtual void knobs(engine::Knobs&) {}
    // A number made of all that moves. The same steps have to give the same number, on every run.
    virtual std::uint64_t state() const = 0;
    // What is not as the scene promises, or nothing. Tests ask after every step.
    virtual std::string wrong() const { return {}; }
};

struct SceneEntry {
    std::string_view name, look_at;  // the second in one line: what someone should look at
    std::function<std::unique_ptr<Scene>(engine::Host&)> make;

    SceneEntry(std::string_view name, std::string_view look_at, std::function<std::unique_ptr<Scene>(engine::Host&)> make);
};

// All of them in order of their names. Throws std::logic_error if two have the same one.
const std::vector<const SceneEntry*>& scenes();

// For state(): goes on from `so_far` with the bytes of one more value (FNV-1a).
template <typename T>
    requires std::has_unique_object_representations_v<T> || std::floating_point<T>
std::uint64_t mix(std::uint64_t so_far, const T& value) {
    for (const unsigned char byte : std::bit_cast<std::array<unsigned char, sizeof(T)>>(value)) {
        so_far = (so_far ^ byte) * 0x100000001b3;
    }
    return so_far;
}
inline constexpr std::uint64_t kNothingYet = 0xcbf29ce484222325;

}  // namespace lab
