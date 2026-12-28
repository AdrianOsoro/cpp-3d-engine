#include "core/save.hpp"

#include <array>
#include <concepts>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {

constexpr std::string_view kMagic = "MCWG";
constexpr std::uint32_t kVersion = 2;
constexpr std::uint32_t kOldest = 1;  // the same without signs, banners and books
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

enum class ExtraKind : std::uint8_t { sign = 1, banner = 2, book = 3 };

void put_text(Output& out, std::string_view text) {
    out.number(static_cast<std::uint16_t>(text.size()));
    out.text(text);
}

void put_extra(Output& out, const PlacedExtra& extra) {
    if (const auto problem = problem_with(extra.what); !problem.empty()) {
        throw std::runtime_error(std::string(problem));
    }
    for (const int value : {extra.at.x, extra.at.y, extra.at.z}) {
        out.number(static_cast<std::uint32_t>(value));
    }
    const auto kind = [&](ExtraKind k) { out.number(static_cast<std::uint8_t>(k)); };
    if (const auto* sign = std::get_if<SignText>(&extra.what)) {
        kind(ExtraKind::sign);
        for (const SignSide* side : {&sign->front, &sign->back}) {
            out.number(static_cast<std::uint8_t>(side->ink));
            out.number(static_cast<std::uint8_t>(side->glowing));
            for (const std::string& line : side->lines) {
                put_text(out, line);
            }
        }
    } else if (const auto* cloth = std::get_if<BannerCloth>(&extra.what)) {
        kind(ExtraKind::banner);
        out.number(static_cast<std::uint8_t>(cloth->patterns.size()));
        for (const BannerPattern& pattern : cloth->patterns) {
            put_text(out, pattern.shape);
            out.number(static_cast<std::uint8_t>(pattern.colour));
        }
    } else if (const auto* book = std::get_if<Book>(&extra.what)) {
        kind(ExtraKind::book);
        put_text(out, book->title);
        put_text(out, book->author);
        out.number(static_cast<std::uint8_t>(book->pages.size()));
        for (const std::string& page : book->pages) {
            put_text(out, page);
        }
    }
}

std::string take_text(Input& in) {
    const auto length = in.number<std::uint16_t>();
    return std::string(in.text(length));
}

Dye take_dye(Input& in) {
    const auto value = in.number<std::uint8_t>();
    if (value >= kDyes) {
        throw std::runtime_error("grid file has an unknown colour");
    }
    return static_cast<Dye>(value);
}

PlacedExtra take_extra(Input& in) {
    PlacedExtra extra{};
    for (int* value : {&extra.at.x, &extra.at.y, &extra.at.z}) {
        *value = static_cast<int>(in.number<std::uint32_t>());
    }
    switch (static_cast<ExtraKind>(in.number<std::uint8_t>())) {
        case ExtraKind::sign: {
            SignText sign;
            for (SignSide* side : {&sign.front, &sign.back}) {
                side->ink = take_dye(in);
                side->glowing = in.number<std::uint8_t>() != 0;
                for (std::string& line : side->lines) {
                    line = take_text(in);
                }
            }
            extra.what = std::move(sign);
            break;
        }
        case ExtraKind::banner: {
            BannerCloth cloth;
            for (int left = in.number<std::uint8_t>(); left > 0; --left) {
                std::string shape = take_text(in);
                cloth.patterns.push_back({std::move(shape), take_dye(in)});
            }
            extra.what = std::move(cloth);
            break;
        }
        case ExtraKind::book: {
            Book book;
            book.title = take_text(in);
            book.author = take_text(in);
            for (int left = in.number<std::uint8_t>(); left > 0; --left) {
                book.pages.push_back(take_text(in));
            }
            extra.what = std::move(book);
            break;
        }
        default: throw std::runtime_error("grid file has an unknown kind of extra");
    }
    if (const auto problem = problem_with(extra.what); !problem.empty()) {
        throw std::runtime_error("grid file: " + std::string(problem));
    }
    return extra;
}

}  // namespace

void save_grid(const std::filesystem::path& file, const Palette& palette, const Grid& grid, std::span<const PlacedExtra> extras) {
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
    out.number(static_cast<std::uint32_t>(extras.size()));
    for (const PlacedExtra& extra : extras) {
        put_extra(out, extra);
    }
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
    if (in.text(kMagic.size()) != kMagic) {
        throw std::runtime_error(file.string() + " is not a grid file");
    }
    const auto version = in.number<std::uint32_t>();
    if (version < kOldest || version > kVersion) {
        throw std::runtime_error(file.string() + " has a version this program does not know");
    }
    std::array<std::uint32_t, 6> n{};
    for (std::uint32_t& value : n) {
        value = in.number<std::uint32_t>();
    }
    if (n[3] == 0 || n[4] == 0 || n[5] == 0 || n[3] > kMostSections || n[4] > kMostSections / n[3] || n[5] > kMostSections / (n[3] * n[4])) {
        throw std::runtime_error("grid file has an impossible size");
    }
    const auto vec = [&](std::size_t i) { return Vec3{static_cast<int>(n[i]), static_cast<int>(n[i + 1]), static_cast<int>(n[i + 2])}; };
    SavedGrid saved{Palette(), Grid(vec(3), vec(0)), {}};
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
    if (version >= 2) {
        for (auto left = in.number<std::uint32_t>(); left > 0; --left) {
            saved.extras.push_back(take_extra(in));
        }
    }
    if (!in.at_end()) {
        throw std::runtime_error("grid file has extra data at its end");
    }
    return saved;
}
