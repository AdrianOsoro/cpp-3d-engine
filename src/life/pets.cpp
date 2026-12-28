#include "life/pets.hpp"

#include <format>

#include "life/limits.hpp"

namespace pets {

namespace {
constexpr double kNear = 90;  // as for people
constexpr int kYardTag = 1 << 21, kOwnTag = 1 << 24;  // of questions; walked pets use the tags below
// Of a hundred pets, at most so many stay at home; the others are for people who walk by.
constexpr int kAtHome = 60;
}  // namespace

int Pets::near(const Spot& at, bool walked) const {
    int count = 0;
    const auto look = [&](const Puppet& pet) { count += distance(pet.at, at) < kNear ? 1 : 0; };
    if (walked) {
        for (const auto& [owner, party] : walked_.parties()) {
            for (const Walked& pet : party.pets) {
                look(pet.self);
            }
        }
    } else {
        for (const auto& [index, yard] : yards_.yards()) {
            for (const Resident& r : yard.residents) {
                look(r.self);
            }
            for (const Regular& r : yard.regulars) {
                look(r.dog.self);
            }
        }
    }
    return count;
}

void Pets::step(Scene& scene) {
    const auto room = [&](const Spot& at, int more) {
        return walked_.count() + yards_.count() + adoption_.count() + more <= scene.limits.all_pets && near(at, true) + near(at, false) + more <= scene.limits.pets;
    };
    adoption_.step(scene, yards_);
    walked_.step(scene, room);
    std::vector<Spot> dogs;
    for (const auto& [owner, party] : walked_.parties()) {
        for (const Walked& pet : party.pets) {
            if (pet.what.type == "wolf") {
                dogs.push_back(pet.self.at);
            }
        }
    }
    yards_.step(scene, dogs, [&](const Spot& at, int more) { return room(at, more) && (near(at, false) + more) * 100 <= scene.limits.pets * kAtHome; });
}

void Pets::heard(Scene& scene, int tag, const GroundQuestion& question, const Ground& ground) {
    if (tag >= kOwnTag) {
        adoption_.heard(tag, question, ground, scene);
    } else if (tag >= kYardTag) {
        yards_.heard(tag - kYardTag, ground);
    } else {
        walked_.heard(tag, question, ground, scene);
    }
}

std::string Pets::summary() const { return std::format("{} pets out with {} owners, {} at home and in dog parks", walked_.count(), walked_.parties().size(), yards_.count()); }

}  // namespace pets
