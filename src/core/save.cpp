#include "core/save.hpp"

#include <array>
#include <concepts>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::string_view kMagic = "MCWG";
constexpr std::uint32_t kVersion = 1;
constexpr std::uint32_t kMostSections = 1U << 20;  // refuses a damaged size before it is allocated

class Output {
public:
    template <std::unsigned_integral T>
    void number(T value) {
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            bytes_.push_back(static_cast<char>(static_cast<std::uint64_t>(value) >> (8 * i) & 0xff));
        }
    }
    void text(std::string_view value) { bytes_.insert(bytes_.end(), value.begin(), value.end()); }
    const std::vector<char>& bytes() const { return bytes_; }

private:
    std::vector<char> bytes_;
};

class Input {
public:
    explicit Input(std::vector<char> bytes) : bytes_(std::move(bytes)) {}
    template <std::unsigned_integral T>
    T number() {
        std::uint64_t value = 0;
        const std::string_view raw = text(sizeof(T));
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            value |= static_cast<std::uint64_t>(static_cast<unsigned char>(raw[i])) << (8 * i);
        }
        return static_cast<T>(value);
    }
    std::string_view text(std::size_t length) {
        if (length > bytes_.size() - next_) {
            throw std::runtime_error("grid file is cut short");
        }
        const std::string_view part(bytes_.data() + next_, length);
        next_ += length;
        return part;
    }
    bool at_end() const { return next_ == bytes_.size(); }

private:
    std::vector<char> bytes_;
    std::size_t next_ = 0;
};

template <typename AnyGrid, typename Visit>
void each_section(AnyGrid& grid, Visit visit) {
    const Vec3 count = grid.sections();
    for (int z = 0; z < count.z; ++z) {
        for (int x = 0; x < count.x; ++x) {
            for (int y = 0; y < count.y; ++y) {
                visit(grid.section(x, y, z));
            }
        }
    }
}

}  // namespace

void save_grid(const std::filesystem::path& file, const Palette& palette, const Grid& grid) {
    Output out;
    out.text(kMagic);
    out.number(kVersion);
    for (const Vec3& v : {grid.origin_section(), grid.sections()}) {
        for (const int value : {v.x, v.y, v.z}) {
            out.number(static_cast<std::uint32_t>(value));
        }
    }
    out.number(static_cast<std::uint32_t>(palette.states().size()));
    for (const std::string& state : palette.states()) {
        out.number(static_cast<std::uint16_t>(state.size()));
        out.text(state);
    }
    each_section(grid, [&](ConstSection cells) {
        for (std::size_t i = 0; i < section_cells;) {
            std::size_t end = i + 1;
            while (end < section_cells && cells[end] == cells[i]) {
                ++end;
            }
            out.number(static_cast<std::uint16_t>(end - i));
            out.number(cells[i]);
            i = end;
        }
    });
    std::ofstream stream(file, std::ios::binary);
    stream.write(out.bytes().data(), static_cast<std::streamsize>(out.bytes().size()));
    stream.close();
    if (!stream) {
        throw std::runtime_error("cannot write " + file.string());
    }
}

SavedGrid load_grid(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        throw std::runtime_error("cannot read " + file.string());
    }
    Input in(std::vector<char>(std::istreambuf_iterator<char>(stream), {}));
    if (in.text(kMagic.size()) != kMagic || in.number<std::uint32_t>() != kVersion) {
        throw std::runtime_error(file.string() + " is not a version 1 grid file");
    }
    std::array<std::uint32_t, 6> n{};
    for (std::uint32_t& value : n) {
        value = in.number<std::uint32_t>();
    }
    if (n[3] == 0 || n[4] == 0 || n[5] == 0 || n[3] > kMostSections || n[4] > kMostSections / n[3] || n[5] > kMostSections / (n[3] * n[4])) {
        throw std::runtime_error("grid file has an impossible size");
    }
    const auto vec = [&](std::size_t i) { return Vec3{static_cast<int>(n[i]), static_cast<int>(n[i + 1]), static_cast<int>(n[i + 2])}; };
    SavedGrid saved{Palette(), Grid(vec(3), vec(0))};
    const auto states = in.number<std::uint32_t>();
    for (std::uint32_t i = 0; i < states; ++i) {
        const auto length = in.number<std::uint16_t>();
        if (saved.palette.add(in.text(length)) != i) {
            throw std::runtime_error("grid file names a block state twice");
        }
    }
    each_section(saved.grid, [&](Section cells) {
        for (std::size_t i = 0; i < section_cells;) {
            const auto count = in.number<std::uint16_t>();
            const auto block = in.number<std::uint16_t>();
            if (count == 0 || count > section_cells - i || (block != untouched && block >= states)) {
                throw std::runtime_error("grid file has a damaged section");
            }
            for (std::size_t end = i + count; i < end; ++i) {
                cells[i] = block;
            }
        }
    });
    if (!in.at_end()) {
        throw std::runtime_error("grid file has extra data at its end");
    }
    return saved;
}
