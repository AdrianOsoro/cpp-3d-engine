#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

#include "core/block_state.hpp"
#include "validate/validate.hpp"

namespace {

constexpr int kHalves = 2 * (top_y - bottom_y);
constexpr int kBodyHalves = 4;   // 1.8 blocks, rounded up
constexpr int kJumpHalves = 2;   // a player can jump up one block
constexpr int kDropHalves = 6;   // and drop three without being hurt

enum Shape : std::uint8_t { kEmpty = 0, kLower = 1, kUpper = 2, kFull = 3, kNoStanding = 4, kLadder = 8 };

bool name_has(std::string_view name, std::initializer_list<std::string_view> parts) {
    return std::ranges::any_of(parts, [&](std::string_view part) { return name.contains(part); });
}

std::uint8_t shape_of(const BlockState& state) {
    const std::string_view name = state.name;
    if (name == "ladder") {
        return kLadder;
    }
    if (name == "air" || name == "cave_air") {
        return kEmpty;  // by the whole name: "stairs" has "air" in it too
    }
    if (name == "snow") {
        const std::string_view layers = state.get("layers", "1");  // thin snow is walked over, deep snow is a step
        return layers <= "2" ? kEmpty : layers <= "5" ? kLower : kFull;
    }
    if (name == "water" || name == "lava") {
        return kFull | kNoStanding;
    }
    if (state.ends_with("_slab")) {
        const auto type = state.get("type", "bottom");
        return type == "bottom" ? kLower : type == "top" ? kUpper : kFull;
    }
    if (state.ends_with("_trapdoor")) {
        return state.get("open") == "true" ? kEmpty : state.get("half", "bottom") == "top" ? kUpper : kLower;
    }
    if (state.ends_with("_stairs")) {
        return kFull;  // not "air", although the name contains it
    }
    if (state.ends_with("_door") || state.ends_with("_fence_gate") || state.ends_with("_carpet") || state.ends_with("_sign") || state.ends_with("_button") ||
        state.ends_with("_banner") || state.ends_with("_plate") || state.ends_with("torch") || state.ends_with("_tulip") ||
        name_has(name, {"vine", "short_grass", "tall_grass", "fern", "poppy", "dandelion", "cornflower", "daisy", "bluet", "allium", "lichen",
                        "petals", "wildflowers", "rail", "sugar_cane", "wheat", "carrots", "potatoes", "beetroots", "roots", "litter", "bush"})) {
        return kEmpty;
    }
    if (state.ends_with("_fence") || state.ends_with("_wall") || state.ends_with("_pane") || state.ends_with("_bars") || state.ends_with("chain")) {
        return kFull | kNoStanding;
    }
    if (name_has(name, {"lantern", "candle", "potted_", "flower_pot", "lightning_rod"}) && name != "sea_lantern") {
        return kLower | kNoStanding;
    }
    if (state.ends_with("_bed")) {
        return kLower;
    }
    return kFull;
}

}  // namespace

Walker::Walker(const World& world) : world_(world), visited_(static_cast<std::size_t>(region_size) * region_size * kHalves) {
    for (const std::string& text : world.palette().states()) {
        shape_.push_back(shape_of(BlockState(text)));
    }
    shape_[air] = kEmpty;
}

std::size_t Walker::index(int x, int half, int z) const {
    return (static_cast<std::size_t>(z - world_.z0()) * region_size + static_cast<std::size_t>(x - world_.x0())) * kHalves + static_cast<std::size_t>(half);
}

bool Walker::filled(int x, int half, int z) const {
    if (half < 0) {
        return true;
    }
    return (shape_[world_.get(x, bottom_y + half / 2, z)] & (half % 2 == 0 ? kLower : kUpper)) != 0;
}

bool Walker::free_between(int x, int z, int from, int to) const {
    for (int half = from; half < to; ++half) {
        if (filled(x, half, z)) {
            return false;
        }
    }
    return true;
}

bool Walker::climbable(int x, int half, int z) const { return (shape_[world_.get(x, bottom_y + half / 2, z)] & kLadder) != 0; }

bool Walker::can_stand(int x, int half, int z) const {
    if (half < 1 || half + kBodyHalves >= kHalves || !free_between(x, z, half, half + kBodyHalves)) {
        return false;
    }
    if (climbable(x, half, z)) {
        return true;
    }
    return filled(x, half - 1, z) && (shape_[world_.get(x, bottom_y + (half - 1) / 2, z)] & kNoStanding) == 0;
}

void Walker::explore_from(int x, int y, int z) {
    std::vector<Vec3> queue;
    const auto visit = [&](int nx, int half, int nz) {
        const std::size_t i = index(nx, half, nz);
        if (!visited_[i]) {
            visited_[i] = true;
            queue.push_back({nx, half, nz});
        }
    };
    for (int half = 2 * (y - bottom_y); half <= 2 * (y - bottom_y) + 3; ++half) {
        if (can_stand(x, half, z)) {
            visit(x, half, z);
            break;
        }
    }
    while (!queue.empty()) {
        const Vec3 at = queue.back();
        queue.pop_back();
        for (const int step : {-1, 1}) {
            if ((climbable(at.x, at.y, at.z) || climbable(at.x, std::max(0, at.y + step), at.z)) && can_stand(at.x, at.y + step, at.z)) {
                visit(at.x, at.y + step, at.z);
            }
        }
        for (const Dir d : all_dirs) {
            const int nx = at.x + dx(d), nz = at.z + dz(d);
            if (!world_.inside(nx, bottom_y, nz)) {
                continue;
            }
            for (int half = at.y + kJumpHalves; half >= std::max(1, at.y - kDropHalves); --half) {
                if (!can_stand(nx, half, nz)) {
                    continue;
                }
                const bool open = half > at.y ? free_between(at.x, at.z, at.y, half + kBodyHalves) : free_between(nx, nz, half, at.y + kBodyHalves);
                if (open) {
                    visit(nx, half, nz);
                }
            }
        }
    }
}

bool Walker::reached_half(int x, int half, int z) const { return visited_[index(x, half, z)]; }

bool Walker::reached(int x, int y, int z) const {
    const int half = 2 * (y - bottom_y);
    return world_.inside(x, y, z) && (visited_[index(x, half, z)] || visited_[index(x, half + 1, z)]);
}
