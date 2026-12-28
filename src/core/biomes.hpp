// Which biome each part of a region gets. Biomes only colour things here: grass, leaves and water, and whether rain falls.
// The plugin brings those that are not the game's own (see plugin/src/main/resources/datapack), and a test keeps the
// two lists alike. None is cold enough for snow to settle or water to freeze by itself.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace biome {

enum class Kind : std::uint8_t { mild, cold, warm, desert, suburb, bush, paddock, mallee };

struct Colours {
    std::string_view name;
    std::uint32_t grass, foliage, water;  // 0xRRGGBB
};
inline constexpr std::array kAll{
    Colours{"minecraft:plains", 0x91bd59, 0x77ab2f, 0x3f76e4},
    Colours{"mc_world:cold", 0x80b497, 0x60a17b, 0x3d57d6},
    Colours{"mc_world:warm", 0xbfb755, 0xaea42a, 0x45adf2},
    Colours{"mc_world:desert", 0xbfb755, 0xaea42a, 0x43d5ee},
    // Australia: watered lawns, green-grey bush, straw-coloured paddocks, and the dry north.
    Colours{"mc_world:suburb", 0x9db35a, 0x7e9a45, 0x3f8fd6},
    Colours{"mc_world:bush", 0xafaf62, 0x84965a, 0x3f8fd6},
    Colours{"mc_world:paddock", 0xcdb56e, 0x8c9660, 0x3f8fd6},
    Colours{"mc_world:mallee", 0xc2a766, 0x8f965c, 0x6f9a86},
};
constexpr const Colours& colours_of(Kind kind) { return kAll[static_cast<std::size_t>(kind)]; }

inline constexpr int kCell = 4;     // the game keeps one biome for every 4 blocks
inline constexpr int kAcross = 128;  // cells along a region's side

// Coordinates count blocks from the region's corner.
class Plan {
public:
    Kind at(int x, int z) const { return cells_[index(x, z)]; }
    void set(int x, int z, Kind kind) {
        if (x >= 0 && z >= 0 && x < kAcross * kCell && z < kAcross * kCell) {
            cells_[index(x, z)] = kind;
        }
    }
    // Every cell that these blocks touch, both corners included.
    void fill(int x0, int z0, int x1, int z1, Kind kind) {
        for (int z = z0 / kCell * kCell; z <= z1; z += kCell) {
            for (int x = x0 / kCell * kCell; x <= x1; x += kCell) {
                set(x, z, kind);
            }
        }
    }
    const auto& cells() const { return cells_; }

private:
    static std::size_t index(int x, int z) { return static_cast<std::size_t>(z / kCell * kAcross + x / kCell); }
    std::array<Kind, static_cast<std::size_t>(kAcross) * kAcross> cells_{};
};

}  // namespace biome
