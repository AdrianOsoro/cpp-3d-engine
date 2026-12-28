#include "real/land.hpp"

#include <zlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <stdexcept>

namespace real {
namespace {

constexpr int kSecond = 3600;  // cells to a degree
constexpr int kApron = 64;     // cells beside a chunk that its heights depend on: more than all filters together reach
constexpr int kSide = kChunk + 2 * kApron;
constexpr std::size_t kCells = static_cast<std::size_t>(kSide) * kSide;
constexpr std::size_t kChunksKept = 200;
constexpr std::size_t kDegreesKept = 12;
constexpr float kCanopy = 5;  // metres that the radar stands above the ground in a forest: a guess for open eucalypt forest
// Garden and street trees, fences and cars: among buildings the radar stands this much higher still, whether they are dense
// or not. Measured against 40,000 feet of buildings in the City of Melbourne; on the open airfields of Moorabbin and Point
// Cook it agrees with the published heights to half a metre.
constexpr float kAmongHouses = 3.6f;
constexpr float kLowShore = 8;  // metres: a shore below this is a beach, one of twice this a cliff
constexpr float kBuiltUp = 0.7f;  // metres of roof, averaged over the neighbourhood, from which on that holds

using Field = std::vector<float>;

std::uint64_t key_of(int column, int row) { return static_cast<std::uint64_t>(static_cast<std::uint32_t>(row)) << 32 | static_cast<std::uint32_t>(column); }
int chunk_of(int cell) { return cell >= 0 ? cell / kChunk : -((-cell + kChunk - 1) / kChunk); }

// Smooths by a bell curve this many cells wide, in both directions; beyond the edges there is nothing.
Field smooth(const Field& in, double wide) {
    const int reach = static_cast<int>(std::ceil(wide * 2.5));
    std::vector<float> bell(static_cast<std::size_t>(2 * reach + 1));
    float sum = 0;
    for (int i = -reach; i <= reach; ++i) {
        sum += bell[static_cast<std::size_t>(i + reach)] = static_cast<float>(std::exp(-0.5 * i * i / (wide * wide)));
    }
    for (float& b : bell) {
        b /= sum;
    }
    Field across(kCells), out(kCells);
    for (int row = 0; row < kSide; ++row) {
        const float* from = &in[static_cast<std::size_t>(row) * kSide];
        float* to = &across[static_cast<std::size_t>(row) * kSide];
        for (int i = -reach; i <= reach; ++i) {
            const float b = bell[static_cast<std::size_t>(i + reach)];
            for (int c = std::max(0, -i); c < std::min(kSide, kSide - i); ++c) {
                to[c] += b * from[c + i];
            }
        }
    }
    for (int row = 0; row < kSide; ++row) {
        float* to = &out[static_cast<std::size_t>(row) * kSide];
        for (int i = std::max(-reach, -row); i <= std::min(reach, kSide - 1 - row); ++i) {
            const float b = bell[static_cast<std::size_t>(i + reach)];
            const float* from = &across[static_cast<std::size_t>(row + i) * kSide];
            for (int c = 0; c < kSide; ++c) {
                to[c] += b * from[c];
            }
        }
    }
    return out;
}

// The mean of the values by their weights in a bell curve round each cell, and the weight there.
struct Mean {
    Field value, weight;
};
Mean mean(const Field& value, const Field& weight, double wide) {
    Field product(kCells);
    for (std::size_t i = 0; i < kCells; ++i) {
        product[i] = value[i] * weight[i];
    }
    Mean out{smooth(product, wide), smooth(weight, wide)};
    for (std::size_t i = 0; i < kCells; ++i) {
        out.value[i] = out.weight[i] > 1e-6f ? out.value[i] / out.weight[i] : 0;
    }
    return out;
}

float between(const Field& field, double column, double row) {  // straight between four cells
    const int c = std::clamp(static_cast<int>(std::floor(column)), 0, kSide - 2), r = std::clamp(static_cast<int>(std::floor(row)), 0, kSide - 2);
    const auto u = static_cast<float>(column - c), v = static_cast<float>(row - r);
    const std::size_t i = static_cast<std::size_t>(r) * kSide + static_cast<std::size_t>(c);
    return (field[i] * (1 - u) + field[i + 1] * u) * (1 - v) + (field[i + kSide] * (1 - u) + field[i + kSide + 1] * u) * v;
}

// Catmull-Rom weights: a smooth curve through the cells' own values.
std::array<float, 4> curve(float t) {
    return {((-t + 2) * t - 1) * t / 2, ((3 * t - 5) * t * t + 2) / 2, ((-3 * t + 4) * t + 1) * t / 2, (t - 1) * t * t / 2};
}

}  // namespace

Cell to_cell(Degrees place) { return {place.lon * kSecond, (90 - place.lat) * kSecond}; }

CellMap::CellMap(int region_x0, int region_z0, int region_x1, int region_z1)
    // One region more on each side for what reaches over the edge.
    : x0_(region_x0 - 1), z0_(region_z0 - 1), wide_(region_x1 - region_x0 + 4), high_(region_z1 - region_z0 + 4) {
    corners_.reserve(static_cast<std::size_t>(wide_) * static_cast<std::size_t>(high_));
    for (int z = 0; z < high_; ++z) {
        for (int x = 0; x < wide_; ++x) {
            corners_.push_back(to_cell(Projection::to_degrees({static_cast<double>(x0_ + x) * region_size, static_cast<double>(z0_ + z) * region_size})));
        }
    }
}

Cell CellMap::at(Metres p) const {
    const double x = p.x / region_size - x0_, z = p.z / region_size - z0_;
    if (x < 0 || z < 0 || x >= wide_ - 1 || z >= high_ - 1) {
        return to_cell(Projection::to_degrees(p));
    }
    const auto c = static_cast<std::size_t>(x), r = static_cast<std::size_t>(z);
    const double u = x - static_cast<double>(c), v = z - static_cast<double>(r);
    const auto wide = static_cast<std::size_t>(wide_);
    const Cell a = corners_[r * wide + c], b = corners_[r * wide + c + 1], d = corners_[(r + 1) * wide + c], e = corners_[(r + 1) * wide + c + 1];
    const auto mix = [&](double p0, double p1, double p2, double p3) { return (p0 * (1 - u) + p1 * u) * (1 - v) + (p2 * (1 - u) + p3 * u) * v; };
    return {mix(a.column, b.column, d.column, e.column), mix(a.row, b.row, d.row, e.row)};
}

Land::Land(std::filesystem::path heights, std::vector<Foot> feet, std::function<void(LandHints&)> look)
    : heights_(std::move(heights)), feet_(std::move(feet)), look_(std::move(look)) {
    for (std::uint32_t i = 0; i < feet_.size(); ++i) {
        const Cell at = feet_[i].at;
        feet_in_[key_of(chunk_of(static_cast<int>(at.column)), chunk_of(static_cast<int>(at.row)))].push_back(i);
    }
}

float Land::raw(int column, int row) const {
    const auto file = degree(89 - row / kSecond, column / kSecond);  // the south-west corner names the file
    if (file->empty()) {
        return kDeep;
    }
    const float h = (*file)[static_cast<std::size_t>(row % kSecond) * (kSecond + 1) + static_cast<std::size_t>(column % kSecond)];
    return h < -500 ? kDeep : h;  // -32768 stands for a gap; in Victoria's files only the open sea has them
}

std::shared_ptr<const std::vector<std::int16_t>> Land::degree(int lat, int lon) const {
    const std::lock_guard guard(file_lock_);
    const int key = lat * 1000 + lon;
    for (auto it = degrees_.begin(); it != degrees_.end(); ++it) {
        if (it->first == key) {
            degrees_.splice(degrees_.begin(), degrees_, it);
            return degrees_.front().second;
        }
    }
    constexpr std::size_t kSamples = static_cast<std::size_t>(kSecond + 1) * (kSecond + 1);
    auto heights = std::make_shared<std::vector<std::int16_t>>();
    const auto path = heights_ / std::format("{}{:02}{}{:03}.hgt.gz", lat < 0 ? 'S' : 'N', std::abs(lat), lon < 0 ? 'W' : 'E', std::abs(lon));
    if (std::filesystem::exists(path)) {  // where there is no file there is only sea
        std::vector<std::uint8_t> bytes(kSamples * 2);
        const std::unique_ptr<gzFile_s, int (*)(gzFile)> file(gzopen(path.c_str(), "rb"), gzclose);
        if (!file || gzread(file.get(), bytes.data(), static_cast<unsigned>(bytes.size())) != static_cast<int>(bytes.size())) {
            throw std::runtime_error("cannot read " + path.string());
        }
        heights->resize(kSamples);
        for (std::size_t i = 0; i < kSamples; ++i) {
            (*heights)[i] = static_cast<std::int16_t>(bytes[2 * i] << 8 | bytes[2 * i + 1]);
        }
    }
    degrees_.emplace_front(key, heights);
    if (degrees_.size() > kDegreesKept) {
        degrees_.pop_back();
    }
    return heights;
}

std::shared_ptr<const Land::Chunk> Land::work_out(int chunk_column, int chunk_row) const {
    const int column0 = chunk_column * kChunk - kApron, row0 = chunk_row * kChunk - kApron;
    Field raw(kCells), bare(kCells), trust(kCells), roofs(kCells), trees(kCells), sea(kCells), running(kCells);
    LandHints hints{column0, row0, kSide, Field(kCells), Field(kCells), Field(kCells), Field(kCells), Field(kCells), Field(kCells)};
    look_(hints);
    std::shared_ptr<const std::vector<std::int16_t>> file;
    int file_lat = 999, file_lon = 999;
    for (int r = 0; r < kSide; ++r) {
        for (int c = 0; c < kSide; ++c) {
            const int column = column0 + c, row = row0 + r;
            const std::size_t i = static_cast<std::size_t>(r) * kSide + static_cast<std::size_t>(c);
            const int lon = column / kSecond, lat = 89 - row / kSecond;  // the south-west corner names the file
            if (lat != file_lat || lon != file_lon) {
                file = degree(lat, lon), file_lat = lat, file_lon = lon;
            }
            float h = file->empty() ? kDeep : (*file)[static_cast<std::size_t>(row % kSecond) * (kSecond + 1) + static_cast<std::size_t>(column % kSecond)];
            h = h < -500 ? kDeep : h;
            raw[i] = h;
            roofs[i] = hints.roofs[i];
            trees[i] = std::min(1.0f, hints.trees[i]);
            running[i] = std::min(1.0f, hints.river[i]);
            sea[i] = hints.mapped[i] > 0 ? std::min(1.0f, hints.sea[i]) : (h < 0 && h != kDeep ? 1.0f : 0.0f);  // kDeep: not known, as beyond the last file in the north
        }
    }
    // The radar's own picture is about as blurred as this.
    const Field houses = smooth(roofs, 3.0);
    const Field pits = smooth(hints.pit, 0.4);
    roofs = smooth(roofs, 1.0), trees = smooth(trees, 1.0);
    // How high the land stands beside the sea: at a low shore it runs down to the water, but a cliff keeps its height up to
    // the edge. The sea's own cells must not drag it down there.
    Field dry(kCells), high(kCells);
    for (std::size_t i = 0; i < kCells; ++i) {
        dry[i] = raw[i] == kDeep ? 0 : 1 - sea[i], high[i] = std::max(raw[i], 0.0f);
    }
    const Mean shore = mean(high, dry, 1.5);
    for (std::size_t i = 0; i < kCells; ++i) {
        const float above = roofs[i] + kCanopy * trees[i] * (1 - std::min(1.0f, roofs[i]));
        const bool wet = sea[i] > 0.5f;
        const float cliff = std::clamp((shore.value[i] - kLowShore) / kLowShore, 0.0f, 1.0f);
        bare[i] = wet ? 0 : raw[i] - above - kAmongHouses * std::min(1.0f, houses[i] / kBuiltUp);
        trust[i] = wet ? 1 - cliff : raw[i] == kDeep ? 0 : 1 / (1 + (above / 6) * (above / 6));  // among towers it knows nothing of the ground
        if (wet && cliff > 0 && raw[i] > 0) {  // a stack or a point, smaller than half a cell but higher than the sea
            bare[i] = raw[i] * cliff, trust[i] = std::max(trust[i], 0.3f);
        }
    }
    const Mean fine = mean(bare, trust, 0.9), middle = mean(bare, trust, 3), coarse = mean(bare, trust, 8);
    // On flat land the radar's noise of two or three metres is more than the land's own shape; on slopes it is not. The crest
    // of a ridge and the floor of a valley are level themselves, so the slopes round a place count as well as its own.
    Field slope(kCells);
    for (int r = 0; r < kSide; ++r) {
        for (int c = 0; c < kSide; ++c) {
            const std::size_t i = static_cast<std::size_t>(r) * kSide + static_cast<std::size_t>(c);
            const std::size_t west = c > 0 ? i - 1 : i, east = c + 1 < kSide ? i + 1 : i;
            const std::size_t north = r > 0 ? i - kSide : i, south = r + 1 < kSide ? i + kSide : i;
            slope[i] = std::hypot((middle.value[east] - middle.value[west]) / 49, (middle.value[south] - middle.value[north]) / 62);
        }
    }
    const Field round = smooth(slope, 3);
    Field surface(kCells);
    for (std::size_t i = 0; i < kCells; ++i) {
        const float steep = std::clamp((std::max(slope[i], round[i]) - 0.03f) / 0.09f, 0.0f, 1.0f);
        const float known = middle.weight[i] / (middle.weight[i] + 0.1f);
        // A tower's cells know less than those round it and lean on them. In a forest all know equally little, and the ridges
        // stay as sharp as the radar has them.
        const float own = std::min(1.0f, fine.weight[i] / (middle.weight[i] + 1e-3f));
        surface[i] = std::lerp(std::lerp(coarse.value[i], middle.value[i], known), fine.value[i], steep * own);
    }

    // Draw the surface through the measured feet of buildings, and lean on them near by.
    std::unordered_map<std::uint64_t, std::vector<float>> errors;
    for (int r = chunk_row - 1; r <= chunk_row + 1; ++r) {
        for (int c = chunk_column - 1; c <= chunk_column + 1; ++c) {
            if (const auto found = feet_in_.find(key_of(c, r)); found != feet_in_.end()) {
                for (const std::uint32_t f : found->second) {
                    const auto& foot = feet_[f];
                    const double column = foot.at.column - column0, row = foot.at.row - row0;
                    if (column < 0 || row < 0 || column >= kSide - 1 || row >= kSide - 1) {
                        continue;
                    }
                    const float error = foot.height - between(surface, column, row);
                    errors[key_of(static_cast<int>(std::lround(column)), static_cast<int>(std::lround(row)))].push_back(error);
                    if (r == chunk_row && c == chunk_column) {
                        const std::lock_guard guard(lock_);
                        error_sum_ -= error, error_squares_ += error * error, error_count_ += 1;
                    }
                }
            }
        }
    }
    if (!errors.empty()) {
        Field error(kCells), count(kCells);
        for (auto& [key, list] : errors) {  // each touches its own cell only, so their order does not matter
            std::ranges::sort(list);
            const std::size_t i = static_cast<std::size_t>(key >> 32) * kSide + static_cast<std::size_t>(key & 0xffffffff);
            error[i] = list[list.size() / 2];  // one odd building does not count
            count[i] = 1;
        }
        const Mean near = mean(error, count, 0.8), wider = mean(error, count, 2.5), far = mean(error, count, 9);
        for (std::size_t i = 0; i < kCells; ++i) {
            const float a = near.weight[i] / (near.weight[i] + 0.05f), b = wider.weight[i] / (wider.weight[i] + 0.03f);
            const float d = far.weight[i] / (far.weight[i] + 0.01f);
            surface[i] += std::lerp(std::lerp(far.value[i] * d, wider.value[i], b), near.value[i], a);
        }
    }

    // Water runs at the lowest land round it, and evenly.
    Field low(kCells), wet(kCells), below(kCells);
    for (int r = 0; r < kSide; ++r) {
        for (int c = 0; c < kSide; ++c) {
            const std::size_t i = static_cast<std::size_t>(r) * kSide + static_cast<std::size_t>(c);
            low[i] = surface[i];
            for (int dr = -1; dr <= 1; ++dr) {
                for (int dc = -1; dc <= 1; ++dc) {
                    if (r + dr >= 0 && r + dr < kSide && c + dc >= 0 && c + dc < kSide) {
                        low[i] = std::min(low[i], surface[static_cast<std::size_t>(r + dr) * kSide + static_cast<std::size_t>(c + dc)]);
                    }
                }
            }
            wet[i] = running[i] + 1e-4f;  // beside the water too, for the map and the cells never agree exactly
            below[i] = sea[i] > 0.5f && raw[i] < 0 ? 1.0f : 0.0f;
        }
    }
    const Mean stream = mean(low, wet, 2), floor = mean(raw, below, 2.5);
    auto chunk = std::make_shared<Chunk>();
    for (auto& sheet : chunk->sheets) {
        sheet.resize(static_cast<std::size_t>(kChunk) * kChunk);
    }
    for (int r = 0; r < kChunk; ++r) {
        for (int c = 0; c < kChunk; ++c) {
            const std::size_t to = static_cast<std::size_t>(r) * kChunk + static_cast<std::size_t>(c);
            const std::size_t i = static_cast<std::size_t>(r + kApron) * kSide + static_cast<std::size_t>(c + kApron);
            const bool pit = pits[i] > 0;
            chunk->sheets[Land::ground][to] = std::max(surface[i], pit ? kPitFloor : kShore);
            chunk->sheets[Land::river][to] = std::max(stream.value[i], pit ? kPitFloor : 0.0f);
            // Shallow at the shore.
            chunk->sheets[Land::bed][to] = std::lerp(-1.0f, floor.value[i], floor.weight[i] / (floor.weight[i] + 0.1f));
        }
    }
    return chunk;
}

std::shared_ptr<const Land::Chunk> Land::chunk(int column, int row) const {
    const std::uint64_t key = key_of(column, row);
    {
        const std::lock_guard guard(lock_);
        if (const auto found = chunks_.find(key); found != chunks_.end()) {
            return found->second;
        }
    }
    const auto made = work_out(column, row);  // two threads may do this at once; both get the same
    const std::lock_guard guard(lock_);
    if (chunks_.emplace(key, made).second) {
        order_.push_back(key);
        if (order_.size() > kChunksKept) {
            chunks_.erase(order_.front());
            order_.pop_front();
        }
    }
    return made;
}

namespace {
// `low` is the lowest of the cells that h was drawn from: only pits have cells below 0, the bed apart.
float hold(Land::Sheet sheet, float h, float low) {
    h = sheet == Land::bed ? std::min(h, -1.0f) : low < 0 ? std::max(h, Land::kPitFloor) : sheet == Land::river ? std::max(h, 0.0f) : std::max(h, Land::kShore);
    return std::round(h * 32) / 32;  // the step in which tiles keep heights
}
}  // namespace

float Land::at(Sheet sheet, Cell cell) const {
    const int c = static_cast<int>(std::floor(cell.column)), r = static_cast<int>(std::floor(cell.row));
    const auto across = curve(static_cast<float>(cell.column - c)), down = curve(static_cast<float>(cell.row - r));
    float sum = 0, low = 0;
    std::shared_ptr<const Chunk> now;
    int now_column = 0, now_row = 0;
    for (int dr = 0; dr < 4; ++dr) {
        for (int dc = 0; dc < 4; ++dc) {
            const int column = c + dc - 1, row = r + dr - 1;
            if (!now || chunk_of(column) != now_column || chunk_of(row) != now_row) {
                now_column = chunk_of(column), now_row = chunk_of(row);
                now = chunk(now_column, now_row);
            }
            const float h = now->sheets[sheet][static_cast<std::size_t>(row - now_row * kChunk) * kChunk + static_cast<std::size_t>(column - now_column * kChunk)];
            sum += across[static_cast<std::size_t>(dc)] * down[static_cast<std::size_t>(dr)] * h;
            low = std::min(low, h);
        }
    }
    return hold(sheet, sum, low);
}

std::vector<float> Land::sheet(Sheet sheet, const CellMap& map, int region_x, int region_z) const {
    const Box box = tile_box(region_x, region_z);
    Box cells;
    for (const Metres p : {Metres{box.x0, box.z0}, {box.x1, box.z0}, {box.x0, box.z1}, {box.x1, box.z1}}) {
        const Cell cell = map.at(p);
        cells.take({cell.column, cell.row});
    }
    const int column0 = static_cast<int>(cells.x0) - 2, row0 = static_cast<int>(cells.z0) - 2;
    const int wide = static_cast<int>(cells.x1) + 4 - column0, high = static_cast<int>(cells.z1) + 4 - row0;
    std::vector<float> window;
    window.reserve(static_cast<std::size_t>(wide) * static_cast<std::size_t>(high));
    std::unordered_map<std::uint64_t, std::shared_ptr<const Chunk>> held;
    for (int r = row0; r < row0 + high; ++r) {
        for (int c = column0; c < column0 + wide; ++c) {
            auto& from = held[key_of(chunk_of(c), chunk_of(r))];
            if (!from) {
                from = chunk(chunk_of(c), chunk_of(r));
            }
            window.push_back(from->sheets[sheet][static_cast<std::size_t>(r - chunk_of(r) * kChunk) * kChunk + static_cast<std::size_t>(c - chunk_of(c) * kChunk)]);
        }
    }
    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(kTileSide) * kTileSide);
    for (int z = 0; z < kTileSide; ++z) {
        for (int x = 0; x < kTileSide; ++x) {
            const Cell cell = map.at({box.x0 + x + 0.5, box.z0 + z + 0.5});  // the middle of the block
            const int c = static_cast<int>(std::floor(cell.column)), r = static_cast<int>(std::floor(cell.row));
            const auto across = curve(static_cast<float>(cell.column - c)), down = curve(static_cast<float>(cell.row - r));
            float sum = 0, low = 0;
            for (int dr = 0; dr < 4; ++dr) {
                const float* row = &window[static_cast<std::size_t>(r + dr - 1 - row0) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(c - 1 - column0)];
                for (std::size_t dc = 0; dc < 4; ++dc) {
                    sum += across[dc] * down[static_cast<std::size_t>(dr)] * row[dc];
                    low = std::min(low, row[dc]);
                }
            }
            out.push_back(hold(sheet, sum, low));
        }
    }
    return out;
}

std::pair<double, double> Land::error_at_feet() const {
    const std::lock_guard guard(lock_);
    if (error_count_ == 0) {
        return {};
    }
    const double middle = error_sum_ / error_count_;
    return {middle, std::sqrt(std::max(0.0, error_squares_ / error_count_ - middle * middle))};
}

}  // namespace real
