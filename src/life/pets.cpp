#include "life/pets.hpp"

#include <format>

#include "life/limits.hpp"

namespace pets {

namespace {
constexpr double kNear = 90;  // as for people
}

bool Pets::room(const Scene& scene, const Spot& at, int more) const {
    if (walked_.count() + more > scene.limits.all_pets) {
        return false;
    }
    int near = 0;
    for (const auto& [owner, party] : walked_.parties()) {
        for (const Walked& pet : party.pets) {
            near += distance(pet.self.at, at) < kNear ? 1 : 0;
        }
    }
    return near + more <= scene.limits.pets;
}

void Pets::step(Scene& scene) {
    walked_.step(scene, [&](const Spot& at, int more) { return room(scene, at, more); });
}

std::string Pets::summary() const { return std::format("{} pets out with {} owners", walked_.count(), walked_.parties().size()); }

}  // namespace pets
