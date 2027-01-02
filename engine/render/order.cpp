// Numbers from many fields are packed into as few words of 64 bits as they need, nearly always one, and sorted digit by digit from the lowest ("radix
// sort"). Of each field only those bits are taken in which the instances differ: ten materials need four bits and not 32.
#include "engine/render/order.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <compare>
#include <utility>

#include "engine/base/must.hpp"

namespace engine {

namespace {

constexpr int kWordBits = 64, kDigitBits = 8;
constexpr std::size_t kDigits = kWordBits / kDigitBits, kValues = std::size_t{1} << kDigitBits;
constexpr std::uint32_t kPlaceBits = SurfaceMaterials::kPlaceBits;  // the lower bits of an id; above them how many were there before
constexpr std::uint32_t kPlaceMask = SurfaceMaterials::kPlaces - 1;

std::uint8_t packed(const DrawNeeds& n) {
    unsigned bits = 0;
    for (const bool one : {n.clear, n.holed, n.bent, n.moves, n.only_shadow, n.no_shadow, n.surrounds, n.stays}) {
        bits = bits << 1 | (one ? 1U : 0U);
    }
    return static_cast<std::uint8_t>(bits);
}
DrawNeeds unpacked(std::uint8_t bits, ViewMask shown_to) {
    const auto has = [&](int bit) { return (bits >> bit & 1) != 0; };
    return {.clear = has(7), .holed = has(6), .bent = has(5), .moves = has(4), .only_shadow = has(3), .no_shadow = has(2), .surrounds = has(1), .stays = has(0), .shown_to = shown_to};
}

// Whole numbers only, so it is the same everywhere.
constexpr std::uint64_t mixed(std::uint64_t sum, std::uint64_t value) {
    sum = (sum ^ value) * 0x9e3779b97f4a7c15U;
    return sum ^ sum >> 32;
}
// Stands for who it is where nobody says. Two places may get the same number; then same_order() decides.
std::uint64_t number_of(Place at) {
    const auto bits = std::bit_cast<std::array<std::uint64_t, 3>>(at);
    return mixed(mixed(mixed(0, bits[0]), bits[1]), bits[2]) >> 32;
}

void find_needs(const Snapshot& snapshot, const SurfaceMaterials& materials, DrawOrder::Work& work) {
    const std::size_t count = snapshot.size();
    const auto ids = snapshot.ids();
    const auto places = snapshot.places();
    const auto material = snapshot.materials();
    const auto flags = snapshot.flags();
    const auto stays = snapshot.stays();
    const auto bones = snapshot.bone_ranges();
    work.needs.resize(count);
    work.who.resize(count);
    MaterialId last{};  // things of one material are often added together
    bool clear = false, holed = false;
    for (std::size_t i = 0; i < count; ++i) {
        if (material[i] != last) {
            last = material[i];
            const SurfaceMaterial* const found = materials.find(last);
            const float holes = found == nullptr ? 0 : !found->maps ? found->surface.holes : found->maps->alpha == SurfaceAlpha::cut ? found->maps->cut_at : 0;  // maps have words of their own for that
            clear = found != nullptr && holes == 0 && (found->surface.clear > 0 || (found->maps && found->maps->alpha == SurfaceAlpha::mixed));
            holed = holes > 0;
            ENGINE_SHOULD(found != nullptr || last == MaterialId{});
        }
        const bool bent = bones[i].count > 0, moves = ids[i] != InstanceId{};
        work.needs[i] = packed({.clear = clear, .holed = holed, .bent = bent, .moves = moves, .only_shadow = flags[i].only_shadow, .no_shadow = flags[i].no_shadow,
                                .surrounds = flags[i].surrounds, .stays = stays[i] != 0 && !bent});
        work.who[i] = moves ? static_cast<std::uint64_t>(ids[i]) : number_of(places[i]);
    }
}

// The fields of a key, the one that counts most first.
class Packer {
public:
    Packer(std::vector<std::vector<std::uint64_t>>& words, std::size_t count) : words_(words), count_(count) {}

    template <typename Value>
    void add(Value value) {  // value(i): of instance i
        std::uint64_t any = 0, all = ~std::uint64_t{0};
        for (std::size_t i = 0; i < count_; ++i) {
            any |= value(i);
            all &= value(i);
        }
        const std::uint64_t differ = any ^ all;
        if (differ == 0) {
            return;
        }
        const int width = std::bit_width(differ);
        if (used_ == 0 || bits_ + width > kWordBits) {
            if (words_.size() == used_) {
                words_.emplace_back();
            }
            words_[used_].resize(count_);
            std::ranges::fill(words_[used_], 0);
            ++used_;
            bits_ = 0;
        }
        bits_ += width;
        const std::uint64_t mask = ~std::uint64_t{0} >> std::countl_zero(differ);
        std::uint64_t* const word = words_[used_ - 1].data();
        for (std::size_t i = 0; i < count_; ++i) {
            word[i] = (width == kWordBits ? 0 : word[i] << width) | (value(i) & mask);
        }
    }
    std::size_t used() const { return used_; }

private:
    std::vector<std::vector<std::uint64_t>>& words_;
    std::size_t count_, used_ = 0;
    int bits_ = 0;  // in the last of them
};

// Between two whose keys are equal. Bits and not numbers, for 0 and -0 are not the same to the card either.
bool same_order(const Snapshot& s, std::uint32_t a, std::uint32_t b) {
    using Three = std::array<std::uint64_t, 3>;
    using ThreeHalves = std::array<std::uint32_t, 3>;
    using Four = std::array<std::uint32_t, 4>;
    using Twelve = std::array<std::uint32_t, 12>;
    std::strong_ordering is = std::bit_cast<Three>(s.places()[a]) <=> std::bit_cast<Three>(s.places()[b]);
    if (std::is_eq(is)) {
        is = std::bit_cast<Four>(s.turns()[a]) <=> std::bit_cast<Four>(s.turns()[b]);
    }
    if (std::is_eq(is)) {
        is = std::bit_cast<ThreeHalves>(s.sizes()[a]) <=> std::bit_cast<ThreeHalves>(s.sizes()[b]);
    }
    if (std::is_eq(is)) {
        is = s.stays()[a] <=> s.stays()[b];
    }
    if (std::is_eq(is)) {
        const auto of_a = s.bones_of(a), of_b = s.bones_of(b);
        is = std::lexicographical_compare_three_way(of_a.begin(), of_a.end(), of_b.begin(), of_b.end(),
                                                    [](const Placement& x, const Placement& y) { return std::bit_cast<Twelve>(x.m) <=> std::bit_cast<Twelve>(y.m); });
    }
    return std::is_lt(is);
}

void sort_equal_ones(const Snapshot& snapshot, std::size_t words, DrawOrder& into) {
    const auto equal = [&](std::uint32_t a, std::uint32_t b) {
        for (std::size_t word = 0; word < words; ++word) {
            if (into.work.words[word][a] != into.work.words[word][b]) {
                return false;
            }
        }
        return true;
    };
    std::vector<std::uint32_t>& all = into.instances;
    for (std::size_t from = 0; from < all.size();) {
        std::size_t to = from + 1;
        while (to < all.size() && equal(all[from], all[to])) {
            ++to;
        }
        if (to - from > 1) {
            into.by_place = true;
            std::sort(all.begin() + static_cast<std::ptrdiff_t>(from), all.begin() + static_cast<std::ptrdiff_t>(to),
                      [&](std::uint32_t a, std::uint32_t b) { return same_order(snapshot, a, b); });
        }
        from = to;
    }
}

void find_runs(const Snapshot& snapshot, DrawOrder& into) {
    const auto material = snapshot.materials();
    const auto mesh = snapshot.meshes();
    const auto stays = snapshot.stays();
    const auto parts = snapshot.parts();
    const auto flags = snapshot.flags();
    into.runs.clear();
    std::uint8_t needs = 0;
    for (std::uint32_t k = 0; k < into.instances.size(); ++k) {
        const std::uint32_t i = into.instances[k];
        if (k == 0 || into.work.needs[i] != needs || flags[i].shown_to != into.runs.back().needs.shown_to || material[i] != into.runs.back().material || mesh[i] != into.runs.back().mesh) {
            needs = into.work.needs[i];
            into.runs.push_back({.needs = unpacked(needs, flags[i].shown_to), .material = material[i], .mesh = mesh[i], .first = k});
        }
        DrawRun& run = into.runs.back();
        ++run.count;
        if (run.needs.stays) {
            run.stays = mixed(mixed(run.stays, into.work.who[i] ^ std::uint64_t{parts[i]} << 32), stays[i]) | 1;  // never 0
        }
    }
}

}  // namespace

void sort_by_key(std::vector<DrawOrder::Record>& records, std::vector<DrawOrder::Record>& other) {
    if (records.empty()) {
        return;
    }
    std::array<std::array<std::uint32_t, kValues>, kDigits> many{};
    for (const DrawOrder::Record& one : records) {
        for (std::size_t digit = 0; digit < kDigits; ++digit) {
            ++many[digit][one.key >> (digit * kDigitBits) & (kValues - 1)];
        }
    }
    other.resize(records.size());
    for (std::size_t digit = 0; digit < kDigits; ++digit) {
        const std::size_t shift = digit * kDigitBits;
        if (many[digit][records.front().key >> shift & (kValues - 1)] == records.size()) {
            continue;  // all have the same one
        }
        std::uint32_t next = 0;
        for (std::uint32_t& place : many[digit]) {
            next += std::exchange(place, next);
        }
        for (const DrawOrder::Record& one : records) {
            other[many[digit][one.key >> shift & (kValues - 1)]++] = one;
        }
        std::swap(records, other);
    }
}

void order(const Snapshot& snapshot, const SurfaceMaterials& materials, DrawOrder& into) {
    const std::size_t count = snapshot.size();
    into.instances.resize(count);
    into.runs.clear();
    into.by_place = std::ranges::contains(snapshot.ids(), InstanceId{});
    if (count == 0) {
        return;
    }
    DrawOrder::Work& work = into.work;
    find_needs(snapshot, materials, work);

    Packer packer(work.words, count);
    const auto add_id = [&](auto ids) {
        packer.add([ids](std::size_t i) { return std::uint64_t{static_cast<std::uint32_t>(ids[i]) >> kPlaceBits}; });
        packer.add([ids](std::size_t i) { return std::uint64_t{static_cast<std::uint32_t>(ids[i]) & kPlaceMask}; });
    };
    packer.add([needs = work.needs.data()](std::size_t i) { return std::uint64_t{needs[i]}; });
    packer.add([flags = snapshot.flags()](std::size_t i) { return std::uint64_t{flags[i].shown_to}; });  // nearly always all alike, and then no part of the key
    add_id(snapshot.materials());
    add_id(snapshot.meshes());
    packer.add([who = work.who.data()](std::size_t i) { return who[i]; });
    packer.add([parts = snapshot.parts()](std::size_t i) { return std::uint64_t{parts[i]}; });

    // The word that counts least comes first; the sort keeps what is equal in the order it had.
    work.records.resize(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        work.records[i].instance = i;
    }
    for (std::size_t word = packer.used(); word-- > 0;) {
        for (DrawOrder::Record& one : work.records) {
            one.key = work.words[word][one.instance];
        }
        sort_by_key(work.records, work.other);
    }
    for (std::size_t i = 0; i < count; ++i) {
        into.instances[i] = work.records[i].instance;
    }
    sort_equal_ones(snapshot, packer.used(), into);
    find_runs(snapshot, into);
}

}  // namespace engine
