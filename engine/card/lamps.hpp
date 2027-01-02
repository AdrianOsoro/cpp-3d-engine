// The lamps on the graphics card: where they are, and for each part of the view which of them reach it (view/lamps.hpp).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "engine/card/named.hpp"
#include "engine/card/parts.hpp"
#include "engine/view/lamps.hpp"

namespace engine {

class Lamps {
public:
    // Every program that lights something reads their buffers, so there are always some, even without a single lamp.
    explicit Lamps(SDL_GPUDevice* device);

    void place(std::span<const Lamp> lamps) { lamps_ = lamps; }  // looked at when a picture is drawn
    // `marks`: for each lamp what Shadows::light_lamps() said. `around`: where the surroundings are taken, which get the few lamps nearest to it.
    void send(SDL_GPUCommandBuffer* buffer, const Camera& camera, std::span<const float> marks, const std::optional<Place>& around);
    std::array<float, 2> near_ones() const { return {static_cast<float>(near_), static_cast<float>(grid_.lists().size())}; }  // how many those are, and where in the lists
    std::span<const Lamp> all() const { return lamps_; }
    void bind(SDL_GPURenderPass* pass) const;  // to the first two places for buffers of the fragment programs
    std::size_t count() const { return lamps_.size(); }
    std::size_t shadowed() const { return shadowed_; }  // of those that were sent
    std::uint64_t content() const;

private:
    struct OnCard {
        const char* name;
        CardBuffer buffer;
        CardTransfer way;
        std::size_t room = 0;  // bytes
    };
    void make_room(OnCard& one, std::size_t bytes);
    void put(SDL_GPUCopyPass* pass, OnCard& one, std::span<const std::byte> first, std::span<const std::byte> then);

    SDL_GPUDevice* device_;
    std::span<const Lamp> lamps_;
    LampGrid grid_;
    std::vector<Lamp> plain_;  // those without shadows
    std::size_t shadowed_ = 0;
    std::vector<std::array<float, 4>> seen_;
    static constexpr std::size_t kNear = 16;
    std::size_t near_ = 0;
    std::vector<std::uint32_t> numbers_;  // the lists, and then the near ones
    OnCard lists_{"lists of lamps", {}, {}}, places_{"lamps", {}, {}};
};

}  // namespace engine
