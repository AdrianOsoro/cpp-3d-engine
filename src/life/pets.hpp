// All pets of the living world, as one part of it: those out with their owners, and those at home and in the places for
// them. They share the limits pets_near and pets_all in config/life.txt.
#pragma once

#include <cstdint>

#include "life/part.hpp"
#include "life/walked_pets.hpp"

namespace pets {

class Pets : public Part {
public:
    explicit Pets(std::uint64_t seed) : walked_(stream_seed(seed, "walked")) {}

    const char* name() const override { return "pets"; }
    void step(Scene& scene) override;
    int people() const override { return walked_.riders(); }
    std::string summary() const override;
    void heard(Scene& scene, int tag, const GroundQuestion& question, const Ground& ground) override { walked_.heard(tag, question, ground, scene); }

    const WalkedPets& walked() const { return walked_; }

private:
    bool room(const Scene& scene, const Spot& at, int more) const;

    WalkedPets walked_;
};

}  // namespace pets
