// Tipsify: Sander, Nehab and Barczak, "Fast Triangle Reordering for Vertex Locality and Reduced Overdraw" (2007). It goes round one corner after another, and next to
// one that is still kept and will be while all its triangles are drawn. Whole numbers only, so it comes out the same everywhere.
#include "engine/render/cache_order.hpp"

#include <algorithm>
#include <utility>

#include "engine/render/corner_lists.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kNone = UINT32_MAX;

std::vector<std::uint32_t> ordered(const Shape& shape, std::size_t keeps) {
    const std::size_t corners = shape.corners.size(), triangles = shape.triangles.size() / 3;
    std::vector<std::uint32_t> left(corners, 0), first(corners + 1, 0), at(shape.triangles.size());  // how many triangles of each corner are not drawn yet, and which it has
    for (const std::uint32_t corner : shape.triangles) {
        ++left[corner];
    }
    for (std::size_t i = 0; i < corners; ++i) {
        first[i + 1] = first[i] + left[i];
    }
    std::vector<std::uint32_t> next = first;
    for (std::size_t i = 0; i < shape.triangles.size(); ++i) {
        at[next[shape.triangles[i]]++] = static_cast<std::uint32_t>(i / 3);
    }
    std::vector<std::uint64_t> came(corners, 0);  // when it was last worked out, counted in corners
    std::vector<std::uint8_t> drawn(triangles, 0);
    std::vector<std::uint32_t> out, seen, round;  // `seen`: those of the last triangles, to go back to
    out.reserve(shape.triangles.size());
    std::uint64_t now = keeps + 1;
    std::uint32_t from_start = 0;
    std::uint32_t middle = corners > 0 ? 0 : kNone;
    while (middle != kNone) {
        round.clear();
        for (std::uint32_t i = left[middle] > 0 ? first[middle] : first[middle + 1]; i < first[middle + 1]; ++i) {
            const std::uint32_t triangle = at[i];
            if (drawn[triangle] != 0) {
                continue;
            }
            drawn[triangle] = 1;
            for (std::size_t k = 0; k < 3; ++k) {
                const std::uint32_t corner = shape.triangles[3 * std::size_t{triangle} + k];
                out.push_back(corner), seen.push_back(corner), round.push_back(corner);
                --left[corner];
                if (now - came[corner] > keeps) {
                    came[corner] = now++;
                }
            }
        }
        // Of those just used the one that came first and will still be there after all of its triangles, each of which brings at most two more.
        middle = kNone;
        std::uint64_t oldest = 0;
        for (const std::uint32_t corner : round) {
            if (left[corner] > 0) {
                const std::uint64_t age = now - came[corner], good = age + 2 * std::uint64_t{left[corner]} <= keeps ? age + 1 : 1;
                if (good > oldest) {
                    oldest = good, middle = corner;
                }
            }
        }
        while (middle == kNone && !seen.empty()) {  // a dead end: back to the last one that has any left
            middle = left[seen.back()] > 0 ? seen.back() : kNone;
            seen.pop_back();
        }
        while (middle == kNone && from_start < corners) {
            middle = left[from_start] > 0 ? from_start : kNone;
            ++from_start;
        }
    }
    return out;
}

}  // namespace

OrderedShape in_cache_order(const Shape& shape, std::size_t keeps) {
    must_fit(shape);
    std::vector<std::uint32_t> triangles = ordered(shape, keeps);
    OrderedShape out{.shape = {}, .from = in_order_of_use(triangles, shape.corners.size())};
    out.shape = with_corners(shape, out.from);
    out.shape.triangles = std::move(triangles);
    return out;
}

double misses_for_each(std::span<const std::uint32_t> triangles, std::size_t keeps) {
    if (triangles.size() < 3) {
        return 0;
    }
    std::vector<std::size_t> came(std::size_t{std::ranges::max(triangles)} + 1, 0);
    std::size_t misses = 0;
    for (const std::uint32_t corner : triangles) {
        if (came[corner] == 0 || misses - came[corner] >= keeps) {
            came[corner] = ++misses;
        }
    }
    const std::size_t count = triangles.size() / 3;
    return static_cast<double>(misses) / static_cast<double>(count);
}

}  // namespace engine
