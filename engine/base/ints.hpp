// Whole-number positions, and division that rounds down so that places left of zero work like all others.
#pragma once

#include <compare>
#include <cstddef>

namespace engine {

struct Int3 {
    int x = 0, y = 0, z = 0;
    friend constexpr auto operator<=>(const Int3&, const Int3&) = default;
    friend constexpr Int3 operator+(Int3 a, Int3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    friend constexpr Int3 operator-(Int3 a, Int3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    friend constexpr Int3 operator*(Int3 a, int by) { return {a.x * by, a.y * by, a.z * by}; }
};

// -1 / 32 is 0 in C++, but the place one metre west of zero lies in section -1.
constexpr int floor_div(int value, int by) { return value / by - (value % by < 0 ? 1 : 0); }
constexpr int ceil_div(int value, int by) { return -floor_div(-value, by); }
constexpr Int3 floor_div(Int3 v, int by) { return {floor_div(v.x, by), floor_div(v.y, by), floor_div(v.z, by)}; }
constexpr Int3 ceil_div(Int3 v, int by) { return {ceil_div(v.x, by), ceil_div(v.y, by), ceil_div(v.z, by)}; }

// A box of whole-number places laid out in one plain array: y fastest, then x, then z, so a column lies together.
struct Box3 {
    Int3 low, count;
    constexpr bool contains(Int3 p) const {
        const Int3 d = p - low;
        return d.x >= 0 && d.y >= 0 && d.z >= 0 && d.x < count.x && d.y < count.y && d.z < count.z;
    }
    constexpr std::size_t size() const {
        return static_cast<std::size_t>(count.x) * static_cast<std::size_t>(count.y) * static_cast<std::size_t>(count.z);
    }
    constexpr std::size_t index(Int3 p) const {
        const Int3 d = p - low;
        return (static_cast<std::size_t>(d.z) * static_cast<std::size_t>(count.x) + static_cast<std::size_t>(d.x)) *
                   static_cast<std::size_t>(count.y) + static_cast<std::size_t>(d.y);
    }
    constexpr Int3 place(std::size_t index) const {
        const auto i = static_cast<int>(index);
        return low + Int3{i / count.y % count.x, i % count.y, i / count.y / count.x};
    }
};

}  // namespace engine
