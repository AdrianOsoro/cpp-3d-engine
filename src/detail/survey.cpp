#include "detail/survey.hpp"

#include <algorithm>
#include <array>
#include <string_view>

#include "core/block_state.hpp"

namespace jobs {

namespace {

constexpr int kBody = 4;  // 1.8 blocks, rounded up to halves

template <std::size_t N>
bool any_of(std::string_view name, const std::array<std::string_view, N>& parts) {
    return std::ranges::any_of(parts, [&](std::string_view part) { return name.contains(part); });
}

std::uint16_t traits_of(const BlockState& state) {
    using enum Survey::Trait;
    const std::string_view name = state.name;
    const auto ends = [&](std::string_view suffix) { return state.ends_with(suffix); };
    static constexpr std::array<std::string_view, 7> kEmpty{"air", "cave_air", "snow", "short_grass", "tall_grass", "fern", "large_fern"};
    if (std::ranges::find(kEmpty, name) != kEmpty.end()) {
        return 0;
    }
    if (ends("_door") || ends("_fence_gate")) {
        return kDoor;
    }
    if (ends("_stairs")) {
        return state.get("half", "bottom") == "top" ? kHigh | kLow | kNoFeet : kLow | kStair;
    }
    if (ends("_slab")) {
        const auto type = state.get("type", "bottom");
        return type == "bottom" ? kLow : type == "top" ? kLow | kHigh | kCounter : kLow | kHigh;
    }
    if (ends("_trapdoor")) {
        return state.get("open") == "true" ? 0 : state.get("half", "bottom") == "top" ? kHigh | kNoFeet : 0;
    }
    if (ends("leaves")) {
        return kLow | kHigh | kNoFeet | kFoliage;
    }
    static constexpr std::array<std::string_view, 12> kThin{"_carpet", "_sign", "_button", "_banner", "_plate", "torch", "_coral", "_coral_fan", "_sapling", "rail", "_tulip", "_wire"};
    static constexpr std::array<std::string_view, 22> kPlants{"vine", "poppy", "dandelion", "cornflower", "daisy", "bluet", "allium", "lichen", "petals", "wildflowers", "sugar_cane", "wheat",
                                                              "carrots", "potatoes", "beetroots", "_roots", "litter", "bush", "orchid", "lilac", "peony", "lily"};
    if (name.starts_with("potted_") || name == "flower_pot" || ends("candle") || ends("candle_cake") || (name.ends_with("lantern") && name != "sea_lantern" && name != "jack_o_lantern")) {
        return kLow | kNoFeet;
    }
    if (name == "ladder" || name == "lever" || name == "tripwire_hook") {
        return 0;
    }
    if (std::ranges::any_of(kThin, [&](std::string_view suffix) { return ends(suffix); }) || (any_of(name, kPlants) && !name.contains("mangrove"))) {
        return name.contains("azalea") || name == "sweet_berry_bush" ? kLow | kHigh | kNoFeet : 0;
    }
    static constexpr std::array<std::string_view, 34> kThings{
        "water", "lava", "_fence", "_wall", "_pane", "_bars", "chain", "chest", "bookshelf", "smoker", "furnace", "crafting_table", "_table", "anvil", "grindstone", "stonecutter", "loom",
        "lectern", "jukebox", "note_block", "cauldron", "composter", "brewing_stand", "bell", "hopper", "campfire", "cactus", "magma", "melon", "pumpkin", "_bed", "cake", "decorated_pot", "_head"};
    if (any_of(name, kThings)) {
        return kLow | (ends("_bed") || name == "cake" || name.contains("campfire") ? 0 : kHigh) | kNoFeet;
    }
    if (name == "barrel") {
        return kLow | kHigh | kNoFeet | kCounter;
    }
    if (name == "hay_block" || name == "scaffolding" || ends("_wool") || name == "azalea" || name == "flowering_azalea") {
        return kLow | kHigh | (name == "scaffolding" ? 0 : kNoFeet);
    }
    std::uint16_t traits = kLow | kHigh;
    static constexpr std::array<std::string_view, 5> kPaint{"gray_concrete", "black_concrete", "white_concrete", "yellow_concrete", "cyan_terracotta"};
    if (std::ranges::find(kPaint, name) != kPaint.end()) {
        traits |= kRoadway;
    }
    static constexpr std::array<std::string_view, 14> kEarth{"grass_block", "dirt", "coarse_dirt", "rooted_dirt", "podzol", "moss_block", "sand", "red_sand", "gravel", "dirt_path", "snow_block", "mud", "farmland", "mycelium"};
    if (std::ranges::find(kEarth, name) != kEarth.end()) {
        traits |= kNatural;
    }
    if (name == "grass_block" || name == "moss_block" || name == "podzol") {
        traits |= kGreen;
    }
    return traits;
}

}  // namespace

Survey::Survey(const World& world) : world_(world), roof_(static_cast<std::size_t>(region_size) * region_size, bottom_y), reached_(static_cast<std::size_t>(region_size) * region_size * kHalves) {
    learn();
    // From the top down, a layer at a time, which is how sections lie in memory.
    std::size_t open = roof_.size();
    for (int y = top_y - 1; y >= bottom_y && open > 0; --y) {
        for (int z = 0; z < region_size; ++z) {
            for (int x = 0; x < region_size; ++x) {
                std::int16_t& roof = roof_[static_cast<std::size_t>(z) * region_size + static_cast<std::size_t>(x)];
                if (roof == bottom_y && (traits(world.get(world.x0() + x, y, world.z0() + z)) & (kLow | kHigh)) != 0 &&
                    (traits(world.get(world.x0() + x, y, world.z0() + z)) & kFoliage) == 0) {
                    roof = static_cast<std::int16_t>(y);
                    --open;
                }
            }
        }
    }
}

void Survey::learn() const {
    const auto& states = world_.palette().states();
    for (std::size_t i = traits_.size(); i < states.size(); ++i) {
        traits_.push_back(i == air ? std::uint16_t{0} : traits_of(BlockState(states[i])));
    }
}

bool Survey::filled(int x, int half, int z) const { return (traits(world_.get(x, bottom_y + half / 2, z)) & (half % 2 == 0 ? kLow : kHigh)) != 0; }

bool Survey::can_stand(int x, int half, int z) const {
    if (half < 1 || half + kBody >= kHalves || !world_.inside(x, bottom_y, z) || !filled(x, half - 1, z)) {
        return false;
    }
    if ((traits(world_.get(x, bottom_y + (half - 1) / 2, z)) & kNoFeet) != 0) {
        return false;
    }
    for (int h = half; h < half + kBody; ++h) {
        if (filled(x, h, z)) {
            return false;
        }
    }
    return true;
}

bool Survey::reached(int x, int half, int z) const { return world_.inside(x, bottom_y, z) && half > 0 && half < kHalves && reached_[cell(x, half, z)]; }

int Survey::feet_near(int x, int half, int z, int away, bool inside) const {
    for (int d = 0; d <= away; ++d) {
        for (const int h : {half - d, half + d}) {
            if (inside ? reached(x, h, z) : can_stand(x, h, z)) {
                return h;
            }
        }
    }
    return 0;
}

void Survey::explore_from(int x, int half, int z) {
    struct At {
        int x, half, z;
    };
    std::vector<At> queue;
    const auto visit = [&](int nx, int h, int nz) {
        if (!reached_[cell(nx, h, nz)]) {
            reached_[cell(nx, h, nz)] = true;
            queue.push_back({nx, h, nz});
        }
    };
    if (world_.inside(x, bottom_y, z) && can_stand(x, half, z)) {
        visit(x, half, z);
    }
    const auto natural = [&](int cx, int h, int cz) { return (traits(world_.get(cx, bottom_y + (h - 1) / 2, cz)) & kNatural) != 0; };
    while (!queue.empty()) {
        const At at = queue.back();
        queue.pop_back();
        const bool on_earth = natural(at.x, at.half, at.z);
        for (const Dir d : all_dirs) {
            const int nx = at.x + dx(d), nz = at.z + dz(d);
            if (!world_.inside(nx, bottom_y, nz)) {
                continue;
            }
            for (const int step : {0, 1, -1, 2, -2}) {
                const int h = at.half + step;
                if (h < 1 || !can_stand(nx, h, nz) || (std::abs(step) == 2 && !on_earth && !natural(nx, h, nz))) {
                    continue;
                }
                // Headroom over the edge.
                const int low_x = step > 0 ? at.x : nx, low_z = step > 0 ? at.z : nz, top = std::max(h, at.half) + kBody - 1;
                if (top < kHalves && !(step != 0 && filled(low_x, top, low_z))) {
                    visit(nx, h, nz);
                    break;
                }
            }
        }
    }
}

}  // namespace jobs
