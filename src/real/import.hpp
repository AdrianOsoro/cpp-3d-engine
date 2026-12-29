// Turns open map data into the tiles of tile.hpp: OpenStreetMap for everything, SRTM for the land, and over both the City of
// Melbourne's own files, which know its buildings, trees, statues and benches better.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "real/land.hpp"
#include "real/lines.hpp"
#include "real/nature.hpp"
#include "real/osm_pbf.hpp"
#include "real/shapes.hpp"
#include "real/tile.hpp"

namespace real {

// What the map leaves open about a way, for `tidy` to settle once everything is known.
struct WayGaps {
    bool width = true;                // no width given
    bool left = true, right = true;   // nothing said about the footpath on this side
    bool parking = true;              // nothing said about parked cars
    bool lanes = true;
    bool pavement = false;            // the way is itself a footpath beside a road
};
struct Address {
    Metres at{};
    std::string number, street;
};
struct MapData {
    std::vector<Way> ways;
    std::vector<WayGaps> gaps;        // one for each way
    std::vector<Building> buildings;
    std::vector<Area> areas;
    std::vector<Spot> spots;
    std::vector<TurnRule> rules;
    std::vector<Metres> rule_places;  // one for each rule: its node
    std::vector<Line> coasts;         // the land on the left, the sea on the right
    std::vector<Address> addresses;
    std::vector<Way> streams;         // running water that the map draws as a line
    std::vector<Foot> feet;
    std::vector<MapLine> lines;       // fences, cliffs, power lines
    std::vector<Pole> poles;
    std::vector<AreaNote> notes;      // what grows in an area; in the order of their numbers once a TileMaker has them
    std::vector<Spot> nameless;       // lookouts, waterfalls and the like without a name
    std::vector<Line> state;          // the state's border, if one was asked for
    std::array<Degrees, 2> window{};  // where the map is complete: south-west and north-east
    std::map<std::string, long> count;       // what was found, merged, guessed and left out
    std::vector<std::string> problems;       // the first hundred
    void problem(std::string what);
};
// Things of several files share one row of numbers: a node keeps the map's number, a relation has it with a minus, and what
// comes from elsewhere starts here.
inline constexpr std::int64_t kFromWay = 1LL << 52, kFromCity = 1LL << 53, kTreeRow = 1LL << 54, kNextPiece = 1LL << 45;

// One thing's tags; a tag that is not there is an empty text.
class Tags {
public:
    explicit Tags(std::span<const osm::Tag> tags) : tags_(tags) {}
    std::string_view operator[](std::string_view key) const;
    bool is(std::string_view key, std::string_view value) const { return (*this)[key] == value; }
    bool has(std::string_view key) const { return !(*this)[key].empty(); }
    bool empty() const { return tags_.empty(); }

private:
    std::span<const osm::Tag> tags_;
};
// One plain space wherever the map has several or one of another sort.
std::string plain_text(std::string_view text);
// "12", "12.5 m", "40'": metres; 0 when it is none of these.
double metres_in(std::string_view text);

// What a thing is, by its tags. Only what is public is read: names of streets, places and businesses, and house numbers.
std::optional<Way> way_from(const Tags& tags, WayGaps& gaps);  // without its points; turned round if one-way against them
bool runs_backwards(const Tags& tags);
std::optional<Building> building_from(const Tags& tags, double area);
std::optional<Area> area_from(const Tags& tags);
std::optional<MapLine> line_from(const Tags& tags);
std::optional<Pole> pole_from(const Tags& tags);
std::optional<Spot> spot_from(const Tags& tags);
std::string growth_of(const Tags& tags, AreaKind kind);  // AreaNote::detail; empty: the map does not say
std::optional<Spot> nameless_from(const Tags& tags);

struct ImportOptions {
    std::filesystem::path osm, heights, city, tiles;  // without `city`, only the map is used
    std::optional<std::array<int, 4>> regions;        // first and last region: x0, z0, x1, z1
    std::optional<std::array<Degrees, 2>> window;     // south-west and north-east; else what the file says it covers.
                                                      // Only its regions are made, but what reaches into them is whole
    Line round;                                       // longitude and minus latitude: nothing outside is read. Empty: all is
    std::string state;                                // only regions in this state
    double nearest = 0, furthest = 1e9;               // only regions whose middle lies this far from 0, 0, in metres
    // Only these regions, and those with coast in them or within so many regions of them; neither given: all.
    std::set<std::array<int, 2>> list;
    int near_coast = -1;
    bool keep = false;                                // leave tiles that are newer than the map as they are
    std::uintmax_t room_kept = 0;                     // stop before the disk has less room than this, in bytes
    bool only_nature = false;                         // write the files of nature and leave all others
    bool only_lines = false;                          // write the files of lines and leave the tiles
    int threads = 8;
};

MapData read_map(const ImportOptions& options);
// Puts the City of Melbourne's files over the map.
void add_city(MapData& map, const std::filesystem::path& folder);
// Merges what stands twice, hands addresses to buildings and fills what the map leaves open.
void tidy(MapData& map);

class TileMaker {
public:
    // Knows enough to make the given regions. What lies on the edge of `bounds`, the first and last region of the whole map, is
    // smoothed otherwise than in the middle of it, so runs that make parts of one map have to give the same bounds.
    TileMaker(MapData map, const std::filesystem::path& heights, const std::vector<std::array<int, 2>>& regions, std::optional<std::array<int, 4>> bounds = {});
    Tile make(int region_x, int region_z) const;
    TileLines lines(int region_x, int region_z) const;
    TileNature nature(int region_x, int region_z) const;
    // The sea in a region, with so many blocks round it: 0 or kSeaMargin.
    static constexpr double kSeaMargin = kMargin + 64;  // the sea is cut off this far outside a region, well beyond the tile
    std::vector<Outline> sea(int region_x, int region_z, double margin) const;
    const MapData& map() const { return map_; }
    const Land& land() const { return *land_; }

private:
    void find_sea();
    void look(LandHints& hints) const;
    void find_stacks();
    void find_line_ground(const std::vector<std::array<int, 2>>& regions);
    void find_levels(const std::vector<std::array<int, 2>>& regions);

    MapData map_;
    std::vector<std::pair<Outline, float>> stacks_;  // rocks in the sea that the height files are too coarse for, and their tops
    std::array<int, 4> regions_;              // the first and last
    CellMap cells_;
    std::unique_ptr<Land> land_;
    Finder ways_, buildings_, areas_, spots_, nameless_, rules_, coasts_, lines_, poles_;
    std::vector<double> sizes_;               // of the areas, whole
    std::vector<std::uint8_t> all_sea_;       // by region, with one more on each side: what it is without coast; 1: alone, 2: with its margin
};

// Every region that the map covers completely, neighbours close together.
std::vector<std::array<int, 2>> regions_in(const MapData& map, const ImportOptions& options);

// The whole way: reads, merges, writes every tile. Returns the counts and problems.
MapData import_map(const ImportOptions& options, std::ostream& log);

}  // namespace real
