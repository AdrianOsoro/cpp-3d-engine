// The narrow line between the engine and the machine it runs on. Nothing else in the engine will know whether a window
// belongs to SDL or whether pictures are made by Vulkan, so either can be replaced, and tests need neither.
//   Painter: SoftwarePainter (engine/draw), which needs no graphics card, and CardPainter (engine/card).
//   Window: SdlWindow (engine/card).
#pragma once

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "engine/platform/actions.hpp"
#include "engine/platform/bindings.hpp"
#include "engine/view/camera.hpp"
#include "engine/view/model.hpp"
#include "engine/voxel/looks.hpp"
#include "engine/voxel/mesh.hpp"

namespace engine {

enum class MeshHandle : std::uint32_t {};  // a mesh that the painter keeps in its own memory; never MeshHandle{}

struct DrawItem {
    MeshHandle mesh{};
    Place corner;             // of the section, in metres
    float cell = 1;           // width of a cell in metres: 1, 2, 4, 8 or 16
    std::uint8_t skirts = 0;  // a bit for each Side whose skirt is wanted
};

enum class ModelHandle : std::uint32_t {};

// All things in view that have the same model: one call to the graphics card.
struct ModelGroup {
    ModelHandle model{};
    std::span<const Placement> placements;    // the first thing's parts, then the second's, and so on, counted from the eye
    std::span<const std::uint16_t> variants;  // one for each thing: which row of the model's palette it has
};

// The free value of a Side. In a word that says how a surface looks it means: this belongs to a model, and faces anywhere.
inline constexpr std::uint32_t kModelSide = 7;

// Thrown by keep() when the painter has no memory left for another mesh. All that it holds already stays good, so whoever
// draws the world can do with less detail.
struct NoRoom : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class Painter {
public:
    virtual ~Painter() = default;
    virtual void use_materials(std::span<const Material> materials) = 0;
    virtual MeshHandle keep(const Mesh& mesh) = 0;
    // From now on the handle shows nothing, whatever is kept later. To use it still is a mistake, which the log tells.
    virtual void forget(MeshHandle mesh) = 0;
    // Models of things that move. A painter that cannot draw them leaves them out.
    virtual ModelHandle keep_model(const BoxModel&) { return {}; }
    virtual void forget_model(ModelHandle) {}
    // What the next picture shows of them. It must stay where it is until that picture is drawn.
    virtual void place_models(std::span<const ModelGroup>) {}
    // One whole picture. Items come nearest first, so that a graphics card can skip what is hidden.
    virtual void draw(const Camera& camera, std::span<const DrawItem> items) = 0;
};

class Window {
public:
    virtual ~Window() = default;
    // In true pixels, which on a sharp screen are smaller than the units its programs count in. Changes when the player
    // pulls at the window's edge.
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual bool visible() const = 0;  // false while it is minimised or fully covered: nothing needs to be drawn then
    // What the player did since the last call, `seconds` ago. While nothing is visible it waits a moment for something to
    // happen, so that a hidden game costs next to nothing.
    virtual Actions read_actions(double seconds) = 0;
    // From now on these keys do what they say; what is down is let go. Returns the inputs that this window does not know.
    virtual std::vector<std::string> use_bindings(const Bindings& bindings) = 0;
    // An input as the player reads it on the thing itself, on this keyboard.
    virtual std::string label_of(std::string_view input) const = 0;
    // A held mouse is hidden, stays inside and turns the head. Without it the player can click elsewhere.
    virtual void hold_mouse(bool hold) = 0;
    virtual bool holds_mouse() const = 0;
    virtual void take_text(bool take) = 0;  // whether typed letters are wanted, see MenuInput::typed
    virtual void fill_screen(bool fill) = 0;
    virtual bool fills_screen() const = 0;
    // Pictures follow the screen's beat (vsync), as at the start, or each is shown at once: the quickest answer to a key, but it may
    // show parts of two pictures. False if this screen cannot do that; then all stays as it was.
    virtual bool follow_beat(bool follow) = 0;
    virtual double beat() const = 0;  // seconds from one picture of the screen to the next, 0 if unknown
    virtual void show() = 0;  // puts the last picture on the screen, and waits for its beat if it follows that
};

}  // namespace engine
