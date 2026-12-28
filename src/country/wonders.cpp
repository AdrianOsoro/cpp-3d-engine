#include "country/wonders.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <tuple>

namespace {

constexpr int kBlock = 3;        // regions along each side of a block
constexpr int kLength = 188;     // of a wonder's land, which is square
constexpr int kUnevenness = 64;  // of the land before it is levelled
constexpr int kHighest = 130;    // above this, the sky is too near for a tower or a peak

// The region that Melbourne fills, for every seed: aussie::kMelbourneX and kMelbourneZ.
constexpr int kMelbourneX = -2, kMelbourneZ = 0;

// The builders in site order. Neighbouring blocks always get different ones.
constexpr std::array kWonders{SiteKind::space_centre, SiteKind::mountain_temple, SiteKind::palace, SiteKind::observatory, SiteKind::great_statue};

int block_of(int region) { return static_cast<int>(std::floor((region + 1) / static_cast<double>(kBlock))); }

std::optional<Site> find(const Atlas& atlas, int bx, int bz) {
    const std::uint64_t own = hash_at(stream_seed(atlas.seed(), "wonders"), bx, 0, bz);
    std::array<std::pair<std::uint64_t, int>, static_cast<std::size_t>(kBlock) * kBlock> order;
    for (int i = 0; i < kBlock * kBlock; ++i) {
        order[static_cast<std::size_t>(i)] = {hash_at(own, i, 1, 0), i};
    }
    std::ranges::sort(order);
    for (const auto& [draw, i] : order) {
        const int rx = bx * kBlock - 1 + i % kBlock, rz = bz * kBlock - 1 + i / kBlock;
        if (beside_melbourne(rx, rz)) {
            continue;
        }
        if (std::optional<Site> site = roomiest(atlas, rx, rz, kLength, kLength, kUnevenness); site && site->ground <= kHighest) {
            const auto shift = static_cast<int>(stream_seed(atlas.seed(), "first wonder") % kWonders.size());
            const int count = static_cast<int>(kWonders.size()), turn = ((bx + 2 * bz + shift) % count + count) % count;
            site->kind = kWonders[static_cast<std::size_t>(turn)];
            site->seed = own;
            return site;
        }
    }
    return {};
}

// Finding one means measuring several regions, and every region of a block asks. The answer depends on the seed and the
// block alone, so remembering it changes nothing but the time.
const std::optional<Site>& wonder_of_block(const Atlas& atlas, int bx, int bz) {
    thread_local std::map<std::tuple<std::uint64_t, int, int>, std::optional<Site>> known;
    const auto key = std::tuple{atlas.seed(), bx, bz};
    const auto found = known.find(key);
    return found != known.end() ? found->second : known.emplace(key, find(atlas, bx, bz)).first->second;
}

}  // namespace

bool beside_melbourne(int region_x, int region_z) { return std::abs(region_x - kMelbourneX) <= 1 && std::abs(region_z - kMelbourneZ) <= 1; }

bool is_wonder(SiteKind kind) { return std::ranges::contains(kWonders, kind); }

std::optional<Site> wonder_of_region(const Atlas& atlas, int region_x, int region_z) {
    const std::optional<Site>& site = wonder_of_block(atlas, block_of(region_x), block_of(region_z));
    if (site && site->x0 >= region_x * region_size && site->x0 < (region_x + 1) * region_size && site->z0 >= region_z * region_size &&
        site->z0 < (region_z + 1) * region_size) {
        return site;
    }
    return {};
}

std::vector<Wonder> nearest_wonders(const Atlas& atlas, double x, double z, std::size_t most) {
    constexpr int kAround = 2;
    const int bx = block_of(static_cast<int>(std::floor(x / region_size))), bz = block_of(static_cast<int>(std::floor(z / region_size)));
    std::vector<Wonder> found;
    for (int oz = -kAround; oz <= kAround; ++oz) {
        for (int ox = -kAround; ox <= kAround; ++ox) {
            if (const std::optional<Site>& site = wonder_of_block(atlas, bx + ox, bz + oz)) {
                const double mx = (site->x0 + site->x1) / 2.0, mz = (site->z0 + site->z1) / 2.0;
                found.push_back({site->kind, static_cast<int>(std::floor(mx / region_size)), static_cast<int>(std::floor(mz / region_size)), mx, mz,
                                 site->road_x, site->road_z, std::hypot(mx - x, mz - z)});
            }
        }
    }
    std::ranges::stable_sort(found, {}, &Wonder::distance);
    if (found.size() > most) {
        found.resize(most);
    }
    return found;
}
