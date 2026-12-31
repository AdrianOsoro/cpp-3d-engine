// What a creature does next, as a text says it. Each choice gets a score out of what the creature knows and feels, and the best one is done ("utility
// scoring"). So whoever makes a game changes how creatures behave in a file, without a compiler:
//
//   # a guard
//   patrol
//     score 0.2
//   search
//     score 0.6
//     when sure 0.2 to 0.5        # nothing at 0.2, all of its score at 0.5 and above
//   chase
//     score 1
//     when sure 0.8 to 1
//     when tired 1 to 0.5         # the other way round: nothing at 1, all of it at 0.5 and below
//     stays 2                     # seconds: once begun, for so long nothing else
//
// Several `when` are multiplied. For any kind of game; it knows no world.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace engine {

struct Decision {
    std::uint32_t choice = 0;
    float score = 0;
    float since = 0;  // seconds
};

class Choices {
public:
    // Throws std::runtime_error with the number of the line if the text is not right. `inputs`: what a `when` may ask for, in the order of the
    // numbers that decide() gets, so that a mistake in a name is found when the game starts and not when a guard first gets tired.
    Choices(std::string_view text, std::span<const std::string_view> inputs);

    // What to do now. What one does already counts a tenth more: or somebody between two equal choices would change their mind in every step.
    Decision decide(std::span<const float> inputs, const Decision& now, float seconds) const;
    float score(std::uint32_t choice, std::span<const float> inputs) const;

    std::size_t size() const { return choices_.size(); }
    const std::string& name(std::uint32_t choice) const { return choices_[choice].name; }
    // Its number, for the game that has to do it. Throws std::runtime_error if there is none.
    std::uint32_t find(std::string_view name) const;

private:
    struct When {
        std::uint32_t input;
        float from, to;
    };
    struct Choice {
        std::string name;
        float score = 1, stays = 0;
        std::uint32_t first = 0, end = 0;  // of whens_
    };
    std::vector<Choice> choices_;
    std::vector<When> whens_;
};

}  // namespace engine
