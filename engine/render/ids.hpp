// What a renderer keeps, and who stands in a picture, by number.
//
// MeshId, MaterialId and TextureId come from a Renderer. As in base/handles.hpp, one that was forgotten never means anything again, even when something
// else has taken its place; and {} is never given out, so it stands for "none".
#pragma once

#include <cstdint>

namespace engine {

enum class MeshId : std::uint32_t {};
enum class MaterialId : std::uint32_t {};
enum class TextureId : std::uint32_t {};  // one picture of any size: colours, or a relief

// Who it is, as the game says, the same from picture to picture. With the number of its part it tells where a thing was in the picture before, even if it has
// another mesh by now, such as one with less detail. {}: nobody, for what stands as still as the land.
enum class InstanceId : std::uint64_t {};

// From where one looks, as the game says. What gets used to the light and what is smoothed over time belongs to one of these.
enum class ViewId : std::uint32_t {};

// Who sees what: a bit for each of up to eight that look on, or groups of them, as the game numbers them. A view shows a thing if Instance::shown_to and
// View::sees have a bit in common.
using ViewMask = std::uint8_t;
inline constexpr ViewMask kEveryView = 0xff;

}  // namespace engine
