// The bare ground of Victoria from the SRTM heights. The radar saw roofs and tree tops: these are taken off again by what the
// map says stands there, and where the City of Melbourne measured the foot of its buildings, the ground is drawn through that.
#pragma once

#include <cstdint>
#include <filesystem>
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
// A sparse map of small numbers over the cells.
class CellLayer {
public:
    void add(int column, int row, float amount);
    float at(int column, int row) const;

private:
    std::unordered_map<std::uint64_t, std::unique_ptr<std::vector<float>>> chunks_;
};

struct LandHints {
    CellLayer roofs;   // metres of roof above the ground, averaged over the cell
    CellLayer trees;   // share of the cell under forest
    CellLayer sea;     // share of the cell that is sea
    CellLayer river;   // share under water that has no single level
    CellLayer mapped;  // above 0 where the map says whether there is sea
    struct Foot {      // measured ground
        Cell at;
        float height;
    };
    std::vector<Foot> feet;
};

class Land {
public:
    Land(std::filesystem::path heights, LandHints hints);
    enum Sheet : std::size_t { ground, bed, river, kSheets };
    // Metres above the sea. The ground is dry land (never below kShore), the bed the sea's floor (always below 0), river the
    // surface of running water.
    float at(Sheet sheet, Cell cell) const;
    // The same for every block column of a tile, rows along x.
    std::vector<float> sheet(Sheet sheet, const CellMap& map, int region_x, int region_z) const;
    // How far the SRTM ground lies above the measured feet before it is drawn through them: mean and spread.
    std::pair<double, double> error_at_feet() const;

    static constexpr float kShore = 0.5f;

private:
    struct Chunk {
        std::vector<float> sheets[kSheets];
    };
    std::shared_ptr<const Chunk> chunk(int column, int row) const;
    std::shared_ptr<const std::vector<std::int16_t>> degree(int lat, int lon) const;
    std::shared_ptr<const Chunk> work_out(int column, int row) const;

    std::filesystem::path heights_;
    LandHints hints_;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> feet_in_;  // by chunk
    mutable std::mutex lock_;
    mutable std::unordered_map<std::uint64_t, std::shared_ptr<const Chunk>> chunks_;
    mutable std::list<std::uint64_t> order_;
    mutable std::mutex file_lock_;
    mutable std::list<std::pair<int, std::shared_ptr<const std::vector<std::int16_t>>>> degrees_;
    mutable double error_sum_ = 0, error_squares_ = 0, error_count_ = 0;
};

}  // namespace real
