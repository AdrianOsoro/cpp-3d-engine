#include "engine/change/changes_file.hpp"

#include <map>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace engine::saved {

Bytes to_bytes(int x, int z, std::uint64_t land, const PackedSections& sections, const Names& names) {
    // Only the names that occur, so that a small change makes a small file.
    std::map<CellId, CellId> numbers;
    ByteWriter list;
    for (const auto& [place, both] : sections) {
        for (const PackedSection* section : {&both.now, &both.before}) {
            for (const CellId id : section->kinds()) {
                if (id != kUnknown && numbers.try_emplace(id, static_cast<CellId>(numbers.size())).second) {
                    list.text(names.name(id));
                }
            }
        }
    }
    std::vector<CellId> new_ids(names.size());
    for (const auto& [id, number] : numbers) {
        new_ids[id] = number;
    }
    ByteWriter out;
    out.signed_number(x);
    out.signed_number(z);
    out.number(land);
    out.number(static_cast<std::uint32_t>(numbers.size()));
    out.bytes(list.view());
    out.number(static_cast<std::uint32_t>(sections.size()));
    for (const auto& [place, both] : sections) {
        out.signed_number(place.x);
        out.signed_number(place.y);
        out.signed_number(place.z);
        for (const PackedSection* section : {&both.now, &both.before}) {
            const PackedSection written = section->renumbered(new_ids);
            out.number(static_cast<std::uint32_t>(written.bytes().size()));
            if (written.same_everywhere()) {
                out.number(written.everywhere());
            } else {
                out.bytes(written.bytes());
            }
        }
    }
    return out.take();
}

namespace {

PackedSection section_from(ByteReader& in, std::span<const CellId> own) {
    const auto length = in.number<std::uint32_t>();
    if (length == 0) {
        const auto id = in.number<std::uint16_t>();
        if (id >= own.size() && id != kUnknown) {
            throw std::runtime_error("it uses a number without a name");
        }
        return PackedSection(id).renumbered(own);
    }
    const ByteView raw = in.bytes(length);
    return PackedSection::from_bytes(Bytes(raw.begin(), raw.end()), own.size()).renumbered(own);
}

}  // namespace

ReadChanges from_bytes(ByteView bytes, int x, int z, int region_sections, Names& names) {
    ByteReader in(bytes);
    if (in.signed_number() != x || in.signed_number() != z) {
        throw std::runtime_error("it belongs to another region");
    }
    ReadChanges out;
    out.land = in.number<std::uint64_t>();
    std::vector<CellId> own;
    for (auto left = in.number<std::uint32_t>(); left > 0; --left) {
        own.push_back(names.number(in.text()));
    }
    for (auto left = in.number<std::uint32_t>(); left > 0; --left) {
        Int3 place;
        place.x = in.signed_number();
        place.y = in.signed_number();
        place.z = in.signed_number();
        Both both;
        both.now = section_from(in, own);
        both.before = section_from(in, own);
        if (floor_div(place.x, region_sections) != x || floor_div(place.z, region_sections) != z) {
            throw std::runtime_error("it holds cells of another region");
        }
        out.sections[place].change().packed = std::move(both);
    }
    return out;
}

}  // namespace engine::saved
