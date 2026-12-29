// The narrow line between the engine and the machine it runs on. Nothing else in the engine will know whether a window
// belongs to SDL or whether pictures are made by Vulkan, so either can be replaced, and tests need neither.
//   Painter has one maker today: SoftwarePainter (engine/draw), which needs no graphics card.
//   Window has none yet: it waits for the owner's word on the library.
#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "engine/view/camera.hpp"
#include "engine/view/daylight.hpp"
#include "engine/voxel/looks.hpp"
#include "engine/voxel/mesh.hpp"

namespace engine {

enum class MeshHandle : std::uint32_t {};  // a mesh that the painter keeps in its own memory

struct DrawItem {
    MeshHandle mesh{};
    Place corner;             // of the section, in metres
    float cell = 1;           // width of a cell in metres: 1, 2, 4, 8 or 16
    std::uint8_t skirts = 0;  // a bit for each Side whose skirt is wanted
    bool rooms = false;       // draw its closed rooms, and its windows as glass; else its windows are solid
};

struct Scene {
    std::span<const DrawItem> seen;     // nearest first, so that a graphics card can skip what is hidden
    std::span<const DrawItem> casters;  // what may throw a shadow into the picture, also from outside it. None: no shadows
    Daylight daylight;
};

class Painter {
public:
    virtual ~Painter() = default;
    virtual void use_materials(std::span<const Material> materials) = 0;
    virtual MeshHandle keep(const Mesh& mesh) = 0;
    virtual void forget(MeshHandle mesh) = 0;
    virtual void draw(const Camera& camera, const Scene& scene) = 0;  // one whole picture
    void draw(const Camera& camera, std::span<const DrawItem> items) { draw(camera, Scene{items, {}, {}}); }
};

enum class Key : std::uint8_t { forward, back, left, right, jump, crouch, sprint, use, menu };
inline constexpr std::size_t kKeys = 9;

// What the player did since the last frame. Which real key means `forward` is decided behind this line.
struct Input {
    std::array<bool, kKeys> held{};
    float turn_right = 0, turn_up = 0;  // of the mouse, in its own small steps
    bool wants_to_close = false;
};

class Window {
public:
    virtual ~Window() = default;
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual Input read_input() = 0;
    virtual void show() = 0;  // puts the picture on the screen and waits for the screen's own beat
};

}  // namespace engine
