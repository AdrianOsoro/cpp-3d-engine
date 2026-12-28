#include "detail/street_light.hpp"

#include <algorithm>
#include <format>
#include <string>
#include <string_view>

namespace {

constexpr int kFarthestWall = 16;     // as in FIND_BLOCKS of PROTOCOL.md
constexpr int kStrength = 11;         // of a light block: soft enough to leave the lamps their pools of light
constexpr int kAboveFeet = 3;         // out of everybody's way

int glow_of(std::string_view state) {
    const std::string_view name = state.substr(0, state.find('['));
    const auto has = [&](std::string_view word) { return name.contains(word); };
    if (state.contains("lit=false")) {
        return 0;
    }
    if (name == "light") {
        const auto level = state.find("level=");
        return level == state.npos ? 15 : std::stoi(std::string(state.substr(level + 6)));
    }
    if (has("soul_lantern") || has("soul_torch") || has("soul_campfire")) {
        return 10;
    }
    if (has("lantern") || has("glowstone") || has("froglight") || has("shroomlight") || has("campfire") || name == "beacon" || name == "lava" || has("redstone_lamp") || has("copper_bulb")) {
        return 15;
    }
    return has("redstone_torch") ? 7 : has("torch") || name == "end_rod" ? 14 : 0;
}

// Only full blocks stop light.
bool lets_light_through(std::string_view state) {
    const std::string_view name = state.substr(0, state.find('['));
    if (name.ends_with("grass_block") || name == "sea_lantern" || name == "bedrock") {
        return false;
    }
    if (name == "air" || name == "light" || name == "water" || name == "glass") {
        return true;
    }
    static constexpr std::array<std::string_view, 40> kThin{"_glass", "_pane", "_bars", "fence", "_wall", "slab", "stairs", "door", "carpet", "leaves", "lantern", "torch", "rail", "sign", "banner", "button", "lever", "chain", "candle", "pot",
                                                            "flower", "grass", "fern", "bush", "sapling", "vine", "ladder", "_rod", "_bed", "campfire", "_head", "chest", "hopper", "cauldron", "scaffolding", "bell", "plate", "tulip", "poppy", "daisy"};
    return !state.contains("type=double") && std::ranges::any_of(kThin, [&](std::string_view word) { return name.contains(word); });
}

bool is_paved(std::string_view name) {
    static constexpr std::array<std::string_view, 15> kSoft{"grass_block", "dirt", "podzol", "mycelium", "moss", "mud", "sand", "gravel", "water", "leaves", "farmland", "snow", "ice", "hay", "clay"};
    return name.contains("sandstone") || std::ranges::none_of(kSoft, [&](std::string_view word) { return name.contains(word); });
}

}  // namespace

NightLight::NightLight(const World& world) : world_(world), light_(static_cast<std::size_t>(region_size) * region_size * (top_y - bottom_y), 0) {
    for (const std::string& state : world.palette().states()) {
        const std::string_view name = std::string_view(state).substr(state.find(':') + 1);
        open_.push_back(lets_light_through(name));
        glows_.push_back(glow_of(name));
        leaves_.push_back(name.contains("leaves"));
        empty_.push_back(name == "air" || name.starts_with("light["));
    }
    Queue queue;
    for (int y = bottom_y; y < top_y; ++y) {
        for (int z = world.z0(); z < world.z0() + region_size; ++z) {
            for (int x = world.x0(); x < world.x0() + region_size; ++x) {
                const int glow = glows_[world.get(x, y, z)];
                if (glow > 0 && !in_room(x, y, z)) {
                    light_[index(x, y, z)] = static_cast<std::uint8_t>(glow);
                    queue[static_cast<std::size_t>(glow)].push_back({x, y, z});
                    ++lamps_;
                }
            }
        }
    }
    spread(queue);
}

void NightLight::add(Vec3 lamp, int strength) {
    if (at(lamp.x, lamp.y, lamp.z) >= strength) {
        return;
    }
    light_[index(lamp.x, lamp.y, lamp.z)] = static_cast<std::uint8_t>(strength);
    Queue queue;
    queue[static_cast<std::size_t>(strength)].push_back(lamp);
    spread(queue);
    ++lamps_;
}

bool NightLight::in_room(int x, int y, int z) const {
    int roof = y + 1;
    while (roof < top_y && (empty_[world_.get(x, roof, z)] || leaves_[world_.get(x, roof, z)])) {
        ++roof;
    }
    const int level = empty_[world_.get(x, y - 1, z)] ? y - 1 : y;
    return roof < top_y && std::ranges::all_of(all_dirs, [&](Dir d) {
               for (int away = 1; away <= kFarthestWall; ++away) {
                   if (!empty_[world_.get(x + dx(d) * away, level, z + dz(d) * away)]) {
                       return true;
                   }
               }
               return false;
           });
}

void NightLight::spread(Queue& queue) {
    static constexpr std::array<Vec3, 6> kSteps{{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
    for (std::size_t level = 15; level > 1; --level) {
        for (std::size_t i = 0; i < queue[level].size(); ++i) {
            const Vec3 from = queue[level][i];
            if (light_[index(from.x, from.y, from.z)] != level) {
                continue;  // something brighter came by
            }
            for (const Vec3& step : kSteps) {
                const Vec3 to{from.x + step.x, from.y + step.y, from.z + step.z};
                if (world_.inside(to.x, to.y, to.z) && is_open(to.x, to.y, to.z) && light_[index(to.x, to.y, to.z)] + 1U < level) {
                    light_[index(to.x, to.y, to.z)] = static_cast<std::uint8_t>(level - 1);
                    queue[level - 1].push_back(to);
                }
            }
        }
    }
}

int light_up_paving(World& world, const std::function<int(int, int)>& ground) {
    const BlockId lamp = world.id(std::format("light[level={},waterlogged=false]", kStrength));
    std::vector<bool> paved;
    for (const std::string& state : world.palette().states()) {
        paved.push_back(is_paved(std::string_view(state).substr(state.find(':') + 1)));
    }
    NightLight light(world);
    int needed = 0;
    // Every other place first, then what is still dark: so the lights stand apart.
    for (const int every : {4, 1}) {
        for (int z = world.z0(); z < world.z0() + region_size; z += every) {
            for (int x = world.x0(); x < world.x0() + region_size; x += every) {
                const int y = ground(x, z);
                if (y < bottom_y || y + kAboveFeet + 1 >= top_y || light.is_open(x, y, z) || !paved[world.get(x, y, z)] || !light.is_open(x, y + 1, z)) {
                    continue;
                }
                if (std::max(light.at(x, y + 1, z), light.at(x, y + 2, z)) >= kLeastStreetLight || light.in_room(x, y + 1, z)) {
                    continue;
                }
                // As high as there is room, straight above.
                int up = 0;
                while (up < kAboveFeet && world.get(x, y + 2 + up, z) == air) {
                    ++up;
                }
                if (up > 0) {
                    const Vec3 at{x, y + 1 + up, z};
                    world.set(at.x, at.y, at.z, lamp);
                    light.add(at, kStrength);
                    ++needed;
                }
            }
        }
    }
    return needed;
}
