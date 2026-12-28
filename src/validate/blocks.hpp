// What the checks need to know about each block state: is it real, what can it hold up, does it let light and water by.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "core/block_state.hpp"
#include "core/palette.hpp"
#include "core/world.hpp"

// The six sides of a block, as bits.
enum Side : std::uint8_t { kNorth = 1, kEast = 2, kSouth = 4, kWest = 8, kUp = 16, kDown = 32, kAllSides = 63 };
constexpr std::uint8_t side_of(Dir d) { return static_cast<std::uint8_t>(1 << static_cast<int>(d)); }
Dir dir_of(std::string_view name);  // north for anything that is not a direction

// The game's own list of blocks, from config/block_states.txt.
class BlockBook {
public:
    explicit BlockBook(const std::filesystem::path& file);
    struct Entry {
        bool solid = false, washed = false, replaceable = false, keeps_farmland = false;
        std::map<std::string, std::vector<std::string>, std::less<>> properties;
    };
    const Entry* find(std::string_view name) const;
    // Empty if the state is one the game accepts, otherwise what is wrong with it.
    std::string complaint(const BlockState& state) const;

private:
    std::map<std::string, Entry, std::less<>> entries_;
};

struct Block {
    explicit Block(const std::string& text) : state(text) {}
    BlockState state;
    bool solid = false;        // stops movement
    bool cube = false;         // fills its whole cell
    bool washed = false;       // water may flow in here
    bool replaceable = false;  // sand falls through it
    bool keeps_farmland = false;
    bool leaves = false;
    bool water = false, lava = false;  // also water inside a waterlogged block
    int flow = 0;              // a fluid's level: 0 for a source, 8 and more for falling
    std::uint8_t whole = 0;    // sides that are complete, so that things can be fixed to them
    std::uint8_t centre = 0;   // of top and bottom: whether the middle can carry a torch or a lantern
    std::uint8_t dark = 0;     // sides light cannot pass
    std::uint8_t glow = 0;     // light given off, 0 to 15
    std::uint8_t dims = 0;     // light lost inside, on top of the usual one
    const std::string& name() const { return state.name; }
};

std::vector<Block> blocks_of(const Palette& palette, const BlockBook& book);
