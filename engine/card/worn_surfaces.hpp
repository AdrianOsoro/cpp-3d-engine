// What things are made of, side by side on the card, so that a thing only says the number of its material. CardRenderer has one such list for all views, whose
// numbers are those of the materials; of the old calls, where each thing brings its own Surface, every view makes one anew for each picture.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "engine/card/parts.hpp"
#include "engine/view/shape.hpp"

namespace engine {

// What SurfaceMaps says, as the card reads it: Maps in shaders/shape.glsl. Everything that can be worked out once for a material is.
struct WornMaps {
    float rough = 1, metal = 1, normal_scale = 0, shade_strength = 0;  // the last two are 0 without a picture
    std::array<float, 3> glows{};
    float glow_picture = 0;                            // 1 if there is one
    float opacity = 1, cut_at = 0, fades = 0, both_sides = 0;  // `cut_at`: as Surface::holes. The last two are 0 or 1
    std::array<float, 3> straight{};                   // how much of each colour it mirrors straight on where it is no metal,
    float flat = 1;                                    // and along the surface
    std::array<std::array<float, 4>, 10> moved{};      // two rows for the place on each picture, in the order of ShapePictures; the fourth of the first: which UV set
};
static_assert(sizeof(WornMaps) == 14 * 16);

// A list as the card has it. It is always sent whole, so that the card can go on reading the last one.
class ListOnCard {
public:
    ListOnCard(SDL_GPUDevice* device, const char* name) : device_(device), name_(name) {}
    void changed() { sent_ = sending_ = false; }
    void send(SDL_GPUCommandBuffer* buffer, std::span<const std::byte> all);  // if the card does not have it as it is
    void handed_in() { sent_ = sending_; }  // only now: work that is called off has sent nothing
    SDL_GPUBuffer* buffer() const { return buffer_.get(); }

private:
    SDL_GPUDevice* device_;
    const char* name_;
    CardBuffer buffer_;
    CardTransfer way_;
    std::size_t room_ = 0;
    bool sent_ = false, sending_ = false;
};

class WornSurfaces {
public:
    explicit WornSurfaces(SDL_GPUDevice* device) : surfaces_(device, "what shapes are made of"), all_maps_(device, "what shapes are made of point by point") {}

    void begin(std::size_t most);  // without any, and with room for so many
    std::uint32_t add(const Surface& surface) {
        all_.push_back(surface);
        surfaces_.changed();
        return static_cast<std::uint32_t>(all_.size() - 1);
    }
    bool change(std::uint32_t number, const Surface& to, const WornMaps* maps = nullptr);  // those before it that were never told are plain. False if it is so already

    void send(SDL_GPUCommandBuffer* buffer);  // for each picture
    void handed_in();
    SDL_GPUBuffer* surfaces() const { return surfaces_.buffer(); }
    SDL_GPUBuffer* maps() const { return all_maps_.buffer(); }  // nothing until one has any
    std::span<const Surface> all() const { return all_; }
    std::span<const WornMaps> all_maps() const { return maps_; }  // shorter, if the last ones have none

private:
    std::vector<Surface> all_;
    std::vector<WornMaps> maps_;
    ListOnCard surfaces_, all_maps_;
};

}  // namespace engine
