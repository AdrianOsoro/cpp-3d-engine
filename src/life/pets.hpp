// All pets of the living world, as one part of it: those out with their owners, and those at home and in the places for
// them. They share the limits pets_near and pets_all in config/life.txt.
#pragma once

#include <cstdint>

#include "life/adoption.hpp"
#include "life/part.hpp"
#include "life/walked_pets.hpp"
#include "life/yards.hpp"

namespace pets {

class Pets : public Part {
public:
    explicit Pets(std::uint64_t seed) : walked_(stream_seed(seed, "walked")), yards_(stream_seed(seed, "yards")) {}

    const char* name() const override { return "pets"; }
    void step(Scene& scene) override;
    int people() const override { return walked_.riders() + yards_.people(); }
    std::string summary() const override;
    void heard(Scene& scene, int tag, const GroundQuestion& question, const Ground& ground) override;
    void found(Scene&, ThingId id, const Whereabouts& where) override { adoption_.found(id, where); }
    void no_way(Scene&, ThingId id) override { adoption_.no_way(id); }
    std::string keep() const override { return adoption_.to_text(); }
    bool remember(std::string_view text) override { return adoption_.read(text); }

    const WalkedPets& walked() const { return walked_; }
    const Yards& yards() const { return yards_; }
    // Clicks, choices and the command "pet" go in here; what it says and offers comes out.
    Adoption& adoption() { return adoption_; }
    const Adoption& adoption() const { return adoption_; }

private:
    int near(const Spot& at, bool walked) const;

    WalkedPets walked_;
    Yards yards_;
    Adoption adoption_;
};

}  // namespace pets
