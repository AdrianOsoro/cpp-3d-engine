#include "engine/voxel/region_file.hpp"

#include <algorithm>
#include <stdexcept>
#include <string_view>

namespace engine {

namespace {

constexpr std::string_view kMagic = "VOXR";
constexpr std::uint32_t kVersion = 1;
constexpr std::size_t kFixedPart = 4 + 4 + 4 + 8;
constexpr int kFarthest = 1 << 29;       // cells from the middle; keeps every sum below within an int
// These refuse a damaged size before memory is asked for it.
constexpr std::size_t kMostSections = 1U << 20;
constexpr std::size_t kLongestHead = 1U << 25, kLongestNotes = 1U << 25;  // bytes
constexpr std::size_t kLongestSection = 4 + 5 * kSectionCells;            // as many kinds as cells, and each a run of its own

bool possible(Int3 low, Int3 high) {
    for (const auto& [a, b] : {std::pair{low.x, high.x}, {low.y, high.y}, {low.z, high.z}}) {
        if (a < -kFarthest || b > kFarthest || a >= b || b - a > kSectionEdge * static_cast<int>(kMostSections)) {
            return false;
        }
    }
    const Int3 n = Region::sections_between(low, high).count;
    const auto x = static_cast<std::size_t>(n.x), y = static_cast<std::size_t>(n.y), z = static_cast<std::size_t>(n.z);
    return x * y <= kMostSections && x * y * z <= kMostSections;
}

}  // namespace

void save_region(const std::filesystem::path& path, const Region& region) {
    if (!possible(region.low, region.high) || region.sections.size() != region.box().size() || region.names.size() > kUnknown) {
        throw std::runtime_error("cannot save " + path.string() + ": the region does not fit together");
    }
    ByteWriter head;
    for (const Int3 v : {region.low, region.high}) {
        head.signed_number(v.x);
        head.signed_number(v.y);
        head.signed_number(v.z);
    }
    head.number(static_cast<std::uint32_t>(region.names.size()));
    for (const std::string& name : region.names) {
        head.text(name);
    }
    for (const PackedSection& section : region.sections) {
        head.number(static_cast<std::uint32_t>(section.bytes().size()));
        head.number(section.same_everywhere() ? std::uint64_t{section.everywhere()} : checksum(section.bytes()));
    }
    ByteWriter notes;
    notes.number(static_cast<std::uint32_t>(region.notes.size()));
    for (const Note& note : region.notes) {
        notes.signed_number(note.at.x);
        notes.signed_number(note.at.y);
        notes.signed_number(note.at.z);
        notes.number(static_cast<std::uint32_t>(note.what.size()));
        notes.bytes(note.what);
    }
    head.number(static_cast<std::uint32_t>(notes.size()));
    head.number(checksum(notes.view()));
    if (head.size() > kLongestHead || notes.size() > kLongestNotes) {
        throw std::runtime_error("cannot save " + path.string() + ": too many names or notes");
    }

    ByteWriter out;
    for (const char c : kMagic) {
        out.number(static_cast<std::uint8_t>(c));
    }
    out.number(kVersion);
    out.number(static_cast<std::uint32_t>(head.size()));
    out.number(checksum(head.view()));
    out.bytes(head.view());
    for (const PackedSection& section : region.sections) {
        out.bytes(section.bytes());
    }
    out.bytes(notes.view());
    write_file(path, out.view());
}

RegionFile::RegionFile(const std::filesystem::path& path) : file_(path) {
    const auto refuse = [&](const std::string& why) { throw std::runtime_error(path.string() + " " + why); };
    const Bytes fixed = file_.read(0, std::min<std::size_t>(kFixedPart, file_.size()));
    ByteReader start(fixed);
    if (fixed.size() < kFixedPart || !std::ranges::equal(start.bytes(kMagic.size()), kMagic, {}, {}, [](char c) { return static_cast<std::uint8_t>(c); })) {
        refuse("is not a region file");
    }
    if (const auto version = start.number<std::uint32_t>(); version != kVersion) {
        refuse("is of version " + std::to_string(version) + ", but this program reads version " + std::to_string(kVersion));
    }
    const auto head_size = start.number<std::uint32_t>();
    if (head_size > kLongestHead) {
        refuse("is damaged at its start");
    }
    const Bytes head = file_.read(kFixedPart, head_size);
    if (checksum(head) != start.number<std::uint64_t>()) {
        refuse("is damaged at its start");
    }
    ByteReader in(head);
    for (Int3* v : {&low_, &high_}) {
        v->x = in.signed_number();
        v->y = in.signed_number();
        v->z = in.signed_number();
    }
    if (!possible(low_, high_)) {
        refuse("has an impossible size");
    }
    box_ = Region::sections_between(low_, high_);
    const auto names = in.number<std::uint32_t>();
    if (names > kUnknown) {
        refuse("has too many names");
    }
    for (std::uint32_t i = 0; i < names; ++i) {
        names_.emplace_back(in.text());
    }
    std::uint64_t from = kFixedPart + head_size;
    const auto next_part = [&] {
        Part part{from, in.number<std::uint32_t>(), 0};
        part.sum = in.number<std::uint64_t>();
        from += part.length;
        return part;
    };
    for (std::size_t i = 0; i < box_.size(); ++i) {
        parts_.push_back(next_part());
        if (parts_.back().length > kLongestSection) {
            refuse("has a section that is too long");
        }
        if (parts_.back().length == 0 && parts_.back().sum >= names && parts_.back().sum != kUnknown) {
            refuse("uses a number without a name");
        }
    }
    notes_ = next_part();
    if (in.left() != 0 || from != file_.size() || notes_.length > kLongestNotes) {
        refuse("has the wrong length");
    }
}

Bytes RegionFile::read(const Part& part, const char* what) const {
    Bytes bytes = file_.read(part.from, part.length);
    if (checksum(bytes) != part.sum) {
        throw std::runtime_error(file_.path().string() + " is damaged: " + what);
    }
    return bytes;
}

PackedSection RegionFile::section(Int3 place) const {
    if (!box_.contains(place)) {
        throw std::out_of_range("the region file has no such section");
    }
    const Part& part = parts_[box_.index(place)];
    if (part.length == 0) {
        return PackedSection(static_cast<CellId>(part.sum));
    }
    return PackedSection::from_bytes(read(part, "a section"), names_.size());
}

std::vector<Note> RegionFile::notes() const {
    const Bytes bytes = read(notes_, "the notes");
    ByteReader in(bytes);
    std::vector<Note> notes;
    for (auto left = in.number<std::uint32_t>(); left > 0; --left) {
        Note& note = notes.emplace_back();
        note.at.x = in.signed_number();
        note.at.y = in.signed_number();
        note.at.z = in.signed_number();
        const ByteView what = in.bytes(in.number<std::uint32_t>());
        note.what.assign(what.begin(), what.end());
    }
    return notes;
}

Region RegionFile::everything() const {
    Region region{low_, high_, names_, {}, notes()};
    region.sections.reserve(box_.size());
    for (std::size_t i = 0; i < box_.size(); ++i) {
        region.sections.push_back(section(box_.place(i)));
    }
    return region;
}

}  // namespace engine
