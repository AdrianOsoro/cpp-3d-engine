// The piece of Melbourne that the street is made from, cut out of the map's large files and kept in a small one of plain lines.
// Places are metres from the crossing of Flinders Street and Swanston Street: x to the east, z to the south, and heights above the sea.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace street {

struct Point {
    double x = 0, z = 0;
    friend bool operator==(const Point&, const Point&) = default;
};
using Line = std::vector<Point>;

// One storey-like slice of a building, as it was measured from the air: an upright block from `low` to `high`.
struct Slice {
    std::int64_t structure = 0;  // slices with the same number are one building, and `foot` is where that stands
    double low = 0, high = 0, foot = 0;
    std::string kind, roof;      // "Structure", "Bridge" and so on; "Flat", "Hip", "Pyramid" and so on
    Line outline;                // without its first point again at the end
    std::vector<Line> holes;
    friend bool operator==(const Slice&, const Slice&) = default;
};
using Words = std::map<std::string, std::string, std::less<>>;
struct Thing {           // of the map of everybody: a way, or the outline of an area, or one point
    std::int64_t id = 0;
    bool closed = false;
    Words words;
    Line line;
    std::vector<Line> holes;
    std::string_view word(std::string_view key) const;  // empty: it has none
    friend bool operator==(const Thing&, const Thing&) = default;
};
struct Tree {
    Point at;
    std::string kind;
    double trunk = 0;  // metres through, at the height of a man's breast; 0: nobody measured it
    friend bool operator==(const Tree&, const Tree&) = default;
};
struct Piece {           // of the street's furniture
    Point at;
    std::string kind, what;
    friend bool operator==(const Piece&, const Piece&) = default;
};
struct MapCut {
    std::vector<Slice> slices;
    std::vector<Thing> things;
    std::vector<Tree> trees;
    std::vector<Piece> pieces;
    friend bool operator==(const MapCut&, const MapCut&) = default;
};

inline constexpr double kCutWest = -1000, kCutEast = 950, kCutNorth = -900, kCutSouth = 900;  // what reaches into here is kept

// Throws std::runtime_error, with the name of the file, if it is none of these or damaged.
MapCut load_cut(const std::filesystem::path& file);
void save_cut(const std::filesystem::path& file, const MapCut& cut);
std::string written(const MapCut& cut);
MapCut read_cut(std::string_view text);

}  // namespace street
