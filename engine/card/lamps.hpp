// The lamps on the graphics card: where they are, and for each part of the view which of them reach it (view/lamps.hpp).
#pragma once

#include <cstdint>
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
    // `marks`: for each lamp what Shadows::light_lamps() said.
    void send(SDL_GPUCommandBuffer* buffer, const Camera& camera, std::span<const float> marks);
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
    OnCard lists_{"lists of lamps", {}, {}}, places_{"lamps", {}, {}};
};

}  // namespace engine
