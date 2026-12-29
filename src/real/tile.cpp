#include "real/tile.hpp"

#include <unistd.h>
#include <zlib.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <type_traits>

#include "real/airfields.hpp"
#include "real/bytes.hpp"
#include "real/houses.hpp"
#include "real/lines.hpp"
#include "real/nature.hpp"

namespace real {
namespace {

// File: "MCRT", version, size of the content, its CRC-32, then the content packed by zlib. Numbers are little-endian.
constexpr std::uint8_t kMagic[]{'M', 'C', 'R', 'T'};
constexpr std::uint32_t kVersion = 1;
// The file of lines is made the same way.
constexpr std::uint8_t kLinesMagic[]{'M', 'C', 'R', 'L'};
constexpr std::uint32_t kLinesVersion = 1;
constexpr std::uint8_t kRailsMagic[]{'M', 'C', 'R', 'H'};
constexpr std::uint32_t kRailsVersion = 1;
constexpr std::uint8_t kHousesMagic[]{'M', 'C', 'R', 'H'};
constexpr std::uint32_t kHousesVersion = 1;
constexpr std::uint8_t kNatureMagic[]{'M', 'C', 'R', 'N'};
constexpr std::uint32_t kNatureVersion = 1;
constexpr std::size_t kHeader = 16;
constexpr std::uint32_t kMostBytes = 1U << 30;  // refuses a damaged size before memory is taken for it
constexpr double kPointSteps = 100;             // places are kept to the centimetre
constexpr double kLandSteps = 32;               // heights to 1/32 m: exact as a float
constexpr std::size_t kLandCells = static_cast<std::size_t>(kTileSide) * kTileSide;

std::filesystem::path file_of(const std::filesystem::path& tiles, int x, int z) {
    return tiles / (std::to_string(x) + "_" + std::to_string(z) + ".bin");
}

// One description of each struct serves both directions, so writing and reading cannot drift apart.
struct Writing {
    ByteWriter bytes;
    std::int64_t last_x = 0, last_z = 0, last_id = 0;

    void operator()(bool& v) { bytes.byte(v ? 1 : 0); }
    void operator()(std::uint8_t& v) { bytes.byte(v); }
    void operator()(std::int8_t& v) { bytes.whole(v); }
    void operator()(std::uint16_t& v) { bytes.count(v); }
    void operator()(std::int64_t& v) {
        bytes.whole(v - last_id);
        last_id = v;
    }
    void operator()(float& v) { bytes.real(v); }
    void operator()(std::string& v) { bytes.text(v); }
    void operator()(Metres& v) {
        const std::int64_t x = std::llround(v.x * kPointSteps), z = std::llround(v.z * kPointSteps);
        bytes.whole(x - last_x);
        bytes.whole(z - last_z);
        last_x = x, last_z = z;
    }
    template <typename Kind>
    void choice(Kind& v, Kind) { bytes.byte(static_cast<std::uint8_t>(v)); }
    template <typename T>
    std::size_t items(std::vector<T>& v) {
        bytes.count(v.size());
        return v.size();
    }
    void heights(std::vector<float>& v) {
        std::int64_t last = 0;
        bytes.count(v.size());
        for (const float h : v) {
            const std::int64_t now = std::llround(static_cast<double>(h) * kLandSteps);
            bytes.whole(now - last);
            last = now;
        }
    }
    // Each height as the difference from the plane through its three neighbours, which is nearly always 0 or 1.
    void land(std::vector<float>& v) {
        std::vector<std::int64_t> steps(v.size());
        std::ranges::transform(v, steps.begin(), [](float h) { return std::llround(static_cast<double>(h) * kLandSteps); });
        for (std::size_t i = 0; i < v.size(); ++i) {
            bytes.whole(steps[i] - foreseen(steps, i));
        }
    }
    static std::int64_t foreseen(const std::vector<std::int64_t>& steps, std::size_t i) {
        const bool has_left = i % kTileSide > 0, has_up = i >= kTileSide;
        return (has_left ? steps[i - 1] : 0) + (has_up ? steps[i - kTileSide] : 0) - (has_left && has_up ? steps[i - kTileSide - 1] : 0);
    }
};

struct Reading {
    ByteReader bytes;
    std::int64_t last_x = 0, last_z = 0, last_id = 0;

    void operator()(bool& v) { v = bytes.byte() != 0; }
    void operator()(std::uint8_t& v) { v = bytes.byte(); }
    void operator()(std::int8_t& v) { v = static_cast<std::int8_t>(bytes.whole()); }
    void operator()(std::uint16_t& v) { v = static_cast<std::uint16_t>(bytes.count()); }
    void operator()(std::int64_t& v) { v = last_id += bytes.whole(); }
    void operator()(float& v) { v = bytes.real(); }
    void operator()(std::string& v) { v = bytes.text(); }
    void operator()(Metres& v) {
        last_x += bytes.whole();
        last_z += bytes.whole();
        v = {static_cast<double>(last_x) / kPointSteps, static_cast<double>(last_z) / kPointSteps};
    }
    template <typename Kind>
    void choice(Kind& v, Kind last) {
        const std::uint8_t n = bytes.byte();
        if (n > static_cast<std::uint8_t>(last)) {
            throw std::runtime_error("an unknown kind");
        }
        v = static_cast<Kind>(n);
    }
    template <typename T>
    std::size_t items(std::vector<T>& v) {
        v.resize(bytes.items());
        return v.size();
    }
    void heights(std::vector<float>& v) {
        std::int64_t last = 0;
        v.resize(bytes.items());
        for (float& h : v) {
            last += bytes.whole();
            h = static_cast<float>(static_cast<double>(last) / kLandSteps);
        }
    }
    void land(std::vector<float>& v) {
        std::vector<std::int64_t> steps(kLandCells);
        v.resize(kLandCells);
        for (std::size_t i = 0; i < v.size(); ++i) {
            steps[i] = bytes.whole() + Writing::foreseen(steps, i);
            v[i] = static_cast<float>(static_cast<double>(steps[i]) / kLandSteps);
        }
    }
};

void describe(auto& file, Metres& v) { file(v); }
void describe(auto& file, std::int64_t& v) { file(v); }
template <typename T>
void describe(auto& file, std::vector<T>& things) {
    const std::size_t n = file.items(things);
    for (std::size_t i = 0; i < n; ++i) {
        describe(file, things[i]);
    }
}
void describe(auto& file, Outline& v) {
    describe(file, v.outer);
    describe(file, v.holes);
}
void describe(auto& file, Way& v) {
    file(v.id);
    file.choice(v.kind, WayKind::pier);
    describe(file, v.points);
    file.heights(v.ground);
    file(v.name), file(v.route), file(v.width), file(v.lanes), file(v.lanes_back);
    file(v.turn_lanes), file(v.turn_lanes_back), file(v.parking_left), file(v.parking_right);
    file(v.one_way), file(v.bridge), file(v.tunnel), file(v.roundabout), file(v.tram_inside), file(v.paved);
    file(v.footpath_left), file(v.footpath_right), file(v.layer), file(v.speed);
    describe(file, v.nodes);
}
void describe(auto& file, Building& v) {
    file(v.id);
    describe(file, v.outline);
    file(v.height), file(v.from), file(v.height_measured), file(v.storeys);
    file.choice(v.roof, RoofKind::spire);
    file(v.sort), file(v.name), file(v.house_number), file(v.street);
    file(v.material), file(v.colour), file(v.roof_colour), file(v.part);
}
void describe(auto& file, Area& v) {
    file(v.id);
    file.choice(v.kind, AreaKind::snowfield);
    describe(file, v.outline);
    file(v.name), file(v.sport), file(v.level);
}
void describe(auto& file, Spot& v) {
    file(v.id);
    file.choice(v.kind, SpotKind::place_name);
    file(v.at), file(v.name), file(v.detail), file(v.size);
}
void describe(auto& file, TurnRule& v) { file(v.from_way), file(v.node), file(v.to_way), file(v.only); }
void describe(auto& file, MapLine& v) {
    file(v.id);
    file.choice(v.kind, LineKind::street_power_line);
    describe(file, v.points);
    file.heights(v.ground);
    file(v.height), file(v.detail), file(v.name);
}
void describe(auto& file, Pole& v) {
    file(v.id);
    file.choice(v.kind, PoleKind::pole);
    file(v.at), file(v.height);
}
void describe(auto& file, TileLines& v) {
    describe(file, v.lines);
    describe(file, v.poles);
}
void describe(auto& file, TileRails::Heights& v) {
    file(v.way);
    file.heights(v.heights);
}
void describe(auto& file, TileRails& v) {
    file(v.tracks);
    describe(file, v.ways);
}
void describe(auto& file, AreaNote& v) { file(v.area), file(v.detail); }
void describe(auto& file, TileNature& v) { describe(file, v.notes), describe(file, v.spots); }
void describe(auto& file, TileHouses& v) { describe(file, v.houses); }
void describe(auto& file, Tile& v) {
    file.land(v.land);
    describe(file, v.ways);
    describe(file, v.buildings);
    describe(file, v.areas);
    describe(file, v.spots);
    describe(file, v.turn_rules);
}

template <typename T>
void save(const std::filesystem::path& path, const T& thing, const std::uint8_t (&magic)[4], std::uint32_t version) {
    Writing content;
    content.bytes.whole(thing.region_x);
    content.bytes.whole(thing.region_z);
    describe(content, const_cast<T&>(thing));  // writing changes nothing
    const auto& raw = content.bytes.bytes();
    if (raw.size() > kMostBytes) {
        throw std::runtime_error("too much for one tile: " + path.string());
    }
    uLongf size = compressBound(raw.size());
    std::vector<std::uint8_t> packed(size);
    if (compress2(packed.data(), &size, raw.data(), raw.size(), 6) != Z_OK) {
        throw std::runtime_error("cannot pack " + path.string());
    }
    ByteWriter header;
    for (const std::uint8_t b : magic) {
        header.byte(b);
    }
    header.fixed32(version);
    header.fixed32(static_cast<std::uint32_t>(raw.size()));
    header.fixed32(static_cast<std::uint32_t>(crc32(0, raw.data(), static_cast<uInt>(raw.size()))));

    // A tile that has not changed keeps its file, for whoever built from it would have to build again.
    if (std::ifstream old(path, std::ios::binary); old) {
        const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(old), {}};
        if (bytes.size() == kHeader + size && std::equal(header.bytes().begin(), header.bytes().end(), bytes.begin()) && std::equal(bytes.begin() + kHeader, bytes.end(), packed.begin())) {
            return;
        }
    }
    std::filesystem::create_directories(path.parent_path());
    // Written beside the old file and then put in its place, so nobody ever reads half a tile.
    static std::atomic<unsigned> count = 0;
    auto fresh = path;
    fresh += "." + std::to_string(getpid()) + "." + std::to_string(count++) + ".part";
    {
        std::ofstream file(fresh, std::ios::binary);
        file.write(reinterpret_cast<const char*>(header.bytes().data()), static_cast<std::streamsize>(header.bytes().size()));
        file.write(reinterpret_cast<const char*>(packed.data()), static_cast<std::streamsize>(size));
        file.close();
        if (!file) {
            std::error_code ignored;
            std::filesystem::remove(fresh, ignored);
            throw std::runtime_error("cannot write " + fresh.string());
        }
    }
    std::filesystem::rename(fresh, path);
}

template <typename T>
T load(const std::filesystem::path& path, std::ifstream& file, int region_x, int region_z, const std::uint8_t (&magic)[4], std::uint32_t version) {
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
    try {
        ByteReader header(bytes);
        if (!std::ranges::equal(header.take(4), magic)) {
            throw std::runtime_error("not a tile");
        }
        if (const auto found = header.fixed32(); found != version) {
            throw std::runtime_error("version " + std::to_string(found) + " instead of " + std::to_string(version) + ": import the map again");
        }
        const std::uint32_t size = header.fixed32(), check = header.fixed32();
        if (size > kMostBytes) {
            throw std::runtime_error("damaged size");
        }
        std::vector<std::uint8_t> raw(size);
        uLongf got = size;
        if (uncompress(raw.data(), &got, bytes.data() + kHeader, bytes.size() - kHeader) != Z_OK || got != size ||
            crc32(0, raw.data(), static_cast<uInt>(size)) != check) {
            throw std::runtime_error("damaged content");
        }
        T tile;
        Reading content{ByteReader(raw)};
        tile.region_x = static_cast<int>(content.bytes.whole());
        tile.region_z = static_cast<int>(content.bytes.whole());
        if (tile.region_x != region_x || tile.region_z != region_z) {
            throw std::runtime_error("it holds another region");
        }
        describe(content, tile);
        if (!content.bytes.done()) {
            throw std::runtime_error("more data than expected");
        }
        return tile;
    } catch (const std::runtime_error& problem) {
        throw std::runtime_error(path.string() + ": " + problem.what());
    }
}

}  // namespace

float Tile::height(int x, int z) const {
    const int column = std::clamp(x - region_x * region_size + kMargin, 0, kTileSide - 1);
    const int row = std::clamp(z - region_z * region_size + kMargin, 0, kTileSide - 1);
    return land[static_cast<std::size_t>(row) * kTileSide + static_cast<std::size_t>(column)];
}

bool has_tile(const std::filesystem::path& tiles, int region_x, int region_z) { return std::filesystem::exists(file_of(tiles, region_x, region_z)); }

bool is_current(const std::filesystem::path& tiles, int region_x, int region_z, std::filesystem::file_time_type since) {
    const auto path = file_of(tiles, region_x, region_z);
    std::error_code missing;
    const auto written = std::filesystem::last_write_time(path, missing);
    if (missing || written < since) {
        return false;
    }
    std::ifstream file(path, std::ios::binary);
    std::array<std::uint8_t, 8> start{};
    if (!file.read(reinterpret_cast<char*>(start.data()), start.size())) {
        return false;
    }
    ByteReader header(start);
    return std::ranges::equal(header.take(4), kMagic) && header.fixed32() == kVersion;
}

void save_tile(const std::filesystem::path& tiles, const Tile& tile) {
    const auto path = file_of(tiles, tile.region_x, tile.region_z);
    if (tile.land.size() != kLandCells) {
        throw std::runtime_error("no land for " + path.string());
    }
    save(path, tile, kMagic, kVersion);
}

Tile load_tile(const std::filesystem::path& tiles, int region_x, int region_z) {
    const auto path = file_of(tiles, region_x, region_z);
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("there is no tile " + path.string());
    }
    Tile tile = load<Tile>(path, file, region_x, region_z, kMagic, kVersion);
    const auto beside = rails_file(tiles, region_x, region_z);
    if (std::ifstream rails(beside, std::ios::binary); rails) {
        try {
            const TileRails known = load<TileRails>(beside, rails, region_x, region_z, kRailsMagic, kRailsVersion);
            if (known.tracks != tracks_of(tile)) {
                throw std::runtime_error(beside.string() + ": made for other tracks than the tile has; make the rail heights again");
            }
            std::map<std::int64_t, const std::vector<float>*> heights;
            for (const TileRails::Heights& way : known.ways) {
                heights[way.way] = &way.heights;
            }
            for (Way& way : tile.ways) {
                if (const auto found = heights.find(way.id); way.kind == WayKind::train && found != heights.end() && found->second->size() == way.points.size()) {
                    way.rail_height = *found->second;
                }
            }
        } catch (const std::runtime_error& problem) {
            // The rails then follow the land, as they do without the file.
            std::fprintf(stderr, "rail heights not used: %s\n", problem.what());
        }
    }
    return tile;
}

std::filesystem::path rails_file(const std::filesystem::path& tiles, int region_x, int region_z) {
    return file_of(tiles, region_x, region_z).replace_extension(".rails");
}

void save_rails(const std::filesystem::path& tiles, const TileRails& rails) {
    const auto path = rails_file(tiles, rails.region_x, rails.region_z);
    if (rails.ways.empty()) {
        std::filesystem::remove(path);
        return;
    }
    save(path, rails, kRailsMagic, kRailsVersion);
}

std::int64_t tracks_of(const Tile& tile) {
    std::uint64_t sum = 0xcbf29ce484222325;  // FNV-1a over whole numbers
    const auto add = [&](std::int64_t v) { sum = (sum ^ static_cast<std::uint64_t>(v)) * 0x100000001b3; };
    for (const Way& way : tile.ways) {
        if (way.kind != WayKind::train) {
            continue;
        }
        add(way.id);
        add(way.bridge ? 1 : way.tunnel ? 2 : 0);
        add(way.layer);
        for (const Metres& p : way.points) {
            add(std::llround(p.x * kPointSteps));
            add(std::llround(p.z * kPointSteps));
        }
        for (const std::int64_t node : way.nodes) {
            add(node);
        }
        for (const float ground : way.ground) {
            add(std::llround(static_cast<double>(ground) * kLandSteps));
        }
    }
    return static_cast<std::int64_t>(sum >> 2);  // differences of two such numbers still fit
}

std::filesystem::path lines_file(const std::filesystem::path& tiles, int region_x, int region_z) {
    return file_of(tiles, region_x, region_z).replace_extension(".lines");
}

void save_lines(const std::filesystem::path& tiles, const TileLines& lines) {
    const auto path = lines_file(tiles, lines.region_x, lines.region_z);
    if (lines.empty()) {
        std::filesystem::remove(path);
        return;
    }
    save(path, lines, kLinesMagic, kLinesVersion);
}

namespace {

std::shared_ptr<const Airfields> airfields_for(const std::filesystem::path& tiles) {
    if (std::filesystem::exists(airfields_file(tiles))) {
        return airfields_beside(tiles);
    }
    // Only until the file has come with the next exchange of the tiles.
    static const std::shared_ptr<const Airfields> built_in = airfields_of(airfield_strips());
    return built_in;
}

}  // namespace

TileLines load_lines(const std::filesystem::path& tiles, int region_x, int region_z) {
    const auto path = lines_file(tiles, region_x, region_z);
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        if (std::filesystem::exists(path)) {
            throw std::runtime_error("cannot read " + path.string());
        }
        TileLines none;
        none.region_x = region_x, none.region_z = region_z;
        none.airfields = airfields_for(tiles);
        none.grounds = airfields_beside(tiles, kGrounds);
        return none;
    }
    TileLines lines = load<TileLines>(path, file, region_x, region_z, kLinesMagic, kLinesVersion);
    lines.airfields = airfields_for(tiles);
    lines.grounds = airfields_beside(tiles, kGrounds);
    return lines;
}

std::filesystem::path houses_file(const std::filesystem::path& tiles, int region_x, int region_z) {
    return file_of(tiles, region_x, region_z).replace_extension(".houses");
}

void save_houses(const std::filesystem::path& tiles, const TileHouses& houses) {
    const auto path = houses_file(tiles, houses.region_x, houses.region_z);
    if (houses.houses.empty()) {
        std::filesystem::remove(path);
        return;
    }
    save(path, houses, kHousesMagic, kHousesVersion);
}

TileHouses load_houses(const std::filesystem::path& tiles, int region_x, int region_z) {
    const auto path = houses_file(tiles, region_x, region_z);
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        if (std::filesystem::exists(path)) {
            throw std::runtime_error("cannot read " + path.string());
        }
        TileHouses none;
        none.region_x = region_x, none.region_z = region_z;
        return none;
    }
    return load<TileHouses>(path, file, region_x, region_z, kHousesMagic, kHousesVersion);
}

std::filesystem::path nature_file(const std::filesystem::path& tiles, int region_x, int region_z) {
    return file_of(tiles, region_x, region_z).replace_extension(".nature");
}

void save_nature(const std::filesystem::path& tiles, const TileNature& nature) {
    const auto path = nature_file(tiles, nature.region_x, nature.region_z);
    if (nature.notes.empty() && nature.spots.empty()) {
        std::filesystem::remove(path);
        return;
    }
    save(path, nature, kNatureMagic, kNatureVersion);
}

TileNature load_nature(const std::filesystem::path& tiles, int region_x, int region_z) {
    const auto path = nature_file(tiles, region_x, region_z);
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        if (std::filesystem::exists(path)) {
            throw std::runtime_error("cannot read " + path.string());
        }
        TileNature none;
        none.region_x = region_x, none.region_z = region_z;
        return none;
    }
    return load<TileNature>(path, file, region_x, region_z, kNatureMagic, kNatureVersion);
}

}  // namespace real
