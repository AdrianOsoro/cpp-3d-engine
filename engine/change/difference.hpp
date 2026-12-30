// What a save remembers of one section of a region: which cells are other than in the region file, what they hold now, and what the
// land had there before. And how that is put into the land again. The inside of WorldSave.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "engine/voxel/names.hpp"
#include "engine/voxel/region_file.hpp"

namespace engine::saved {

inline constexpr CellId kAsBefore = kUnknown;

struct Both {
    PackedSection now{kAsBefore}, before{kUnknown};  // `before`: what the land had where `now` holds something
};
struct Since {
    std::uint16_t index = 0;
    CellId now = 0, before = 0;
};
struct Difference {
    Both packed;
    std::vector<Since> since;            // what was changed since then, in order
    std::vector<std::uint16_t> misfits;  // cells of `packed` that the land does not fit, rising
    std::uint64_t merges = 0;            // how often `since` has gone into `packed`
};
// A save must hold one moment, and the frame waits while that is taken: so it takes only pointers. A difference that a save may
// be looking at is never changed again; who wants to change it puts a copy in its place.
class SharedDifference {
public:
    const Difference& operator*() const { return *difference_; }
    const Difference* operator->() const { return difference_.get(); }
    std::shared_ptr<const Difference> share() {
        shared_ = true;
        return difference_;
    }
    bool is(const std::shared_ptr<const Difference>& other) const { return difference_ == other; }
    Difference& change() {
        if (std::exchange(shared_, false)) {
            difference_ = std::make_shared<Difference>(*difference_);
        }
        return *difference_;
    }
    std::shared_ptr<const Difference> put(std::shared_ptr<Difference> fresh) {  // returns the old one
        shared_ = false;
        return std::exchange(difference_, std::move(fresh));
    }

private:
    std::shared_ptr<Difference> difference_ = std::make_shared<Difference>();
    bool shared_ = false;  // not use_count(): that may already say 1 while the last reader's work is not yet seen here
};
using Sections = std::map<Int3, SharedDifference>;
using PackedSections = std::vector<std::pair<Int3, Both>>;  // by rising place

// With all that was changed since then, packed.
Both merged(const Difference& difference);

// The misfits that are none any more, because the cell was changed again, are left out.
std::vector<std::uint16_t> left_after(const Difference& difference, std::vector<std::uint16_t> misfits);
std::vector<std::uint16_t> left_after(const Difference& difference);

// Never 0, which stands for "not known".
std::uint64_t checksum_of(const Region& region);

using Misfits = std::map<Int3, std::vector<std::uint16_t>>;  // by section

// Puts the changed cells into a region, whose names may be in another order. If the land is `another` one than that on which
// they were changed, only where it still has what they replaced. Returns the rest.
Misfits put_into(Region& region, const PackedSections& sections, const Names& names, bool another);

}  // namespace engine::saved
