// The bare ground of Victoria from the SRTM heights. The radar saw roofs and tree tops: these are taken off again by what the
// map says stands there, and where the City of Melbourne measured the foot of its buildings, the ground is drawn through that.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "real/shapes.hpp"

namespace real {

// Cells of one second of arc, about 31 by 24 m, counted from the north and from Greenwich as the height files are.
struct Cell {
    double column = 0, row = 0;
};
Cell to_cell(Degrees place);
// From blocks to cells, quickly and good to a centimetre: exact at the corners of the regions, even between them.
class CellMap {
public:
    CellMap(int region_x0, int region_z0, int region_x1, int region_z1);  // the last ones included
    Cell at(Metres p) const;

private:
    int x0_, z0_, wide_, high_;
    std::vector<Cell> corners_;
};

inline constexpr int kChunk = 256;  // cells
// What stands on the land, for a square of cells; the rows run along the columns.
struct LandHints {
    int column0 = 0, row0 = 0, side = 0;
    std::vector<float> roofs;   // metres of roof above the ground, averaged over the cell
    std::vector<float> trees;   // share of the cell under forest
    std::vector<float> sea;     // share of the cell that is sea
    std::vector<float> river;   // share under water that has no single level
    std::vector<float> pit;     // above 0 in quarries and mines, the only dry ground that may lie below the sea
    std::vector<float> mapped;  // above 0 where the map says whether there is sea
};
struct Foot {  // measured ground
    Cell at;
    float height;
};

class Land {
public:
    // `look` fills in the hints for a square; it is asked from several threads.
    Land(std::filesystem::path heights, std::vector<Foot> feet, std::function<void(LandHints&)> look);
    enum Sheet : std::size_t { ground, bed, river, kSheets };
    // Metres above the sea. The ground is dry land (never below kShore, but down to kPitFloor in a quarry), the bed the sea's floor (always below 0), river the
    // surface of running water.
    float at(Sheet sheet, Cell cell) const;
    // The same for every block column of a tile, rows along x.
    std::vector<float> sheet(Sheet sheet, const CellMap& map, int region_x, int region_z) const;
    // How far the SRTM ground lies above the measured feet before it is drawn through them: mean and spread.
    std::pair<double, double> error_at_feet() const;

    // As the radar measured it, or where that is not known, a depth of kDeep.
    float raw(int column, int row) const;

    // One file, by its south-west corner: 3601 rows from the north of 3601 heights each; empty where there is none.
    std::shared_ptr<const std::vector<std::int16_t>> degree(int lat, int lon) const;
    static constexpr float kDeep = -25;
    static constexpr float kShore = 0.5f;
    static constexpr float kPitFloor = -44;  // an open cut can lie below the sea; why no deeper: Tile::land

private:
    struct Chunk {
        std::vector<float> sheets[kSheets];
    };
    std::shared_ptr<const Chunk> chunk(int column, int row) const;

    std::shared_ptr<const Chunk> work_out(int column, int row) const;

    std::filesystem::path heights_;
    std::vector<Foot> feet_;
    std::function<void(LandHints&)> look_;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> feet_in_;  // by chunk
    mutable std::mutex lock_;
    mutable std::unordered_map<std::uint64_t, std::shared_ptr<const Chunk>> chunks_;
    mutable std::list<std::uint64_t> order_;
    mutable std::mutex file_lock_;
    mutable std::list<std::pair<int, std::shared_ptr<const std::vector<std::int16_t>>>> degrees_;
    mutable double error_sum_ = 0, error_squares_ = 0, error_count_ = 0;
};

}  // namespace real
