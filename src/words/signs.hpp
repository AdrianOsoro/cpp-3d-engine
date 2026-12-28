// Signs, banners, notice boards and books that say something. Every function looks before it builds: if there is no room, or
// nothing to hang on, it changes nothing and returns false. So a generator can call them hopefully, in any order, once the
// walls and the ground stand.
//
// y is the lowest free height, not the ground's. `faces` is the side the reader stands on.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/extras.hpp"
#include "core/world.hpp"

struct SignLook {
    std::string wood = "oak";
    Dye ink = Dye::black;
    bool glowing = false;
};
// White writing on dark wood, readable by day and by night.
inline SignLook night_sign() { return {"dark_oak", Dye::white, true}; }

// How wide text is in the game's own letters, and how wide a line may be.
inline constexpr int kSignWidth = 90, kHangingSignWidth = 60;
int text_width(std::string_view text);
// Breaks text between words into lines of at most this width.
std::vector<std::string> wrapped(std::string_view text, int width = kSignWidth);

using Lines = std::vector<std::string>;  // at most four; fewer are centred

// Flat on a wall: (x, y, z) is the free cell in front of it.
bool hang_sign(World& world, int x, int y, int z, Dir faces, const Lines& lines, const SignLook& look = {});
// On a post in the ground. The back says the same unless it is given its own lines.
bool stand_sign(World& world, int x, int y, int z, Dir faces, const Lines& lines, const SignLook& look = {}, const Lines& back = {});
// Sticks out from a wall over the pavement, readable from both ways along the street. (x, y, z) as for hang_sign, about
// three above the ground; `street` is the side away from the wall.
bool shop_sign(World& world, int x, int y, int z, Dir street, std::string_view name, const SignLook& look = night_sign());
// A post at a corner with the name of each street on the two sides that look along the other one. Four high.
bool street_sign(World& world, int x, int y, int z, std::string_view north_south, std::string_view east_west);

struct Direction {
    Dir way;  // where it lies from here
    std::string text;
    int blocks = -1;  // how far, or -1 to say nothing about it
};
// A wooden post with a pointer for each direction, readable from all sides; at most eight directions.
bool finger_post(World& world, int x, int y, int z, const std::vector<Direction>& directions, const SignLook& look = {"spruce", Dye::white, false});
std::string distance_text(double blocks);  // "480 m", "1.2 km"
Dir direction_to(double from_x, double from_z, double to_x, double to_z);

bool banner(World& world, int x, int y, int z, Dir faces, Dye cloth, std::vector<BannerPattern> patterns);
bool hang_banner(World& world, int x, int y, int z, Dir faces, Dye cloth, std::vector<BannerPattern> patterns);
// A coat of arms: the same number always gives the same one.
struct Crest {
    Dye cloth;
    std::vector<BannerPattern> patterns;
};
Crest crest(std::uint64_t place);

// A board on two posts under a small roof, `columns` wide, with two rows of signs. Notices go left to right, top row first.
// (x, y, z) is the middle of its foot; the signs hang one block further out on the side it faces.
bool notice_board(World& world, int x, int y, int z, Dir faces, const std::vector<Lines>& notices, int columns = 3, const SignLook& look = {"spruce", Dye::black, false});

// An open book on a lectern.
bool book(World& world, int x, int y, int z, Dir faces, const Book& what);
