#include "shops/lamps.hpp"

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "core/block_state.hpp"

namespace shops {
namespace {

int glow_of(std::string_view name) {
    if (name == "sea_lantern" || name == "verdant_froglight" || name == "glowstone" || name == "shroomlight" || name == "beacon" || name == "lantern") {
        return 15;
    }
    return name == "torch" || name == "end_rod" ? 14 : 0;
}

// Blocks that may become a lamp: whole, plain ones that hold up whatever stands on them just as a lamp does.
bool is_plain(std::string_view name) {
    return name.ends_with("_concrete") || name.ends_with("_planks") || name.ends_with("_terracotta") || name == "smooth_stone" || name == "smooth_quartz" || name == "polished_andesite" ||
           name == "stone_bricks" || name == "bricks" || name == "quartz_bricks";
}

bool is_clear(std::string_view name) {
    return name == "air" || name.contains("glass") || name.ends_with("_carpet") || name.ends_with("_door") || name.ends_with("_fence") || name.ends_with("_bars") || name.ends_with("_chain") ||
           name.ends_with("_button") || name.contains("potted_") || name.ends_with("_leaves");
}

class Light {
public:
    Light(World& world, const Hall& hall) : w_(world), hall_(hall), width_(hall.x1 - hall.x0 + 1), depth_(hall.z1 - hall.z0 + 1) {
        for (const std::string& text : world.palette().states()) {
            const BlockState state(text);
            const std::string_view name = state.name;
            glow_.push_back(glow_of(name));
            clear_.push_back(is_clear(name));
            plain_.push_back(is_plain(name));
            leaves_.push_back(name.ends_with("_leaves"));
        }
        light_.resize(static_cast<std::size_t>(width_) * static_cast<std::size_t>(depth_) * static_cast<std::size_t>(hall.high - hall.ground + 1));
        for (int y = hall.ground; y <= hall.high; ++y) {
            for (int z = hall.z0; z <= hall.z1; ++z) {
                for (int x = hall.x0; x <= hall.x1; ++x) {
                    if (const int glow = glow_[w_.get(x, y, z)]; glow > 0) {
                        shine(x, y, z, glow);
                    }
                }
            }
        }
    }

    int fill_in() {
        const BlockId lamp = w_.id("sea_lantern");
        int count = 0;
        for (int y = hall_.ground + 1; y < hall_.high; ++y) {
            for (int z = hall_.z0; z <= hall_.z1; ++z) {
                for (int x = hall_.x0; x <= hall_.x1; ++x) {
                    if (light_[index(x, y, z)] > 0 || !clear_[w_.get(x, y, z)] || clear_[w_.get(x, y - 1, z)]) {
                        continue;
                    }
                    constexpr int kReach = 12;  // from the ceiling to the floor
                    int roof = y + 1;
                    while (roof < hall_.high && clear_[w_.get(x, roof, z)]) {
                        ++roof;
                    }
                    const bool above = roof - y <= kReach && roof < hall_.high && plain_[w_.get(x, roof, z)];
                    if (!above && (!roofed(x, y, z) || !plain_[w_.get(x, y - 1, z)])) {
                        continue;
                    }
                    const int at = above ? roof : y - 1;
                    w_.set(x, at, z, lamp);
                    shine(x, at, z, 15);
                    ++count;
                }
            }
        }
        return count;
    }

private:
    std::size_t index(int x, int y, int z) const { return static_cast<std::size_t>(((y - hall_.ground) * depth_ + (z - hall_.z0)) * width_ + (x - hall_.x0)); }

    bool roofed(int x, int y, int z) const {
        for (int h = y + 1; h <= hall_.high; ++h) {
            if (const BlockId id = w_.get(x, h, z); id != air && !leaves_[id]) {  // a tree is no roof
                return true;
            }
        }
        return false;
    }

    void shine(int x, int y, int z, int glow) {
        if (light_[index(x, y, z)] >= glow) {
            return;
        }
        light_[index(x, y, z)] = glow;
        std::vector<Vec3> wave{{x, y, z}};
        for (std::size_t n = 0; n < wave.size(); ++n) {
            const Vec3 at = wave[n];
            const int next = light_[index(at.x, at.y, at.z)] - 1;
            if (next <= 0) {
                continue;
            }
            constexpr std::array kSteps{Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, -1, 0}, Vec3{0, 0, 1}, Vec3{0, 0, -1}};
            for (const Vec3& step : kSteps) {
                const int nx = at.x + step.x, ny = at.y + step.y, nz = at.z + step.z;
                if (nx < hall_.x0 || nx > hall_.x1 || nz < hall_.z0 || nz > hall_.z1 || ny < hall_.ground || ny > hall_.high || !clear_[w_.get(nx, ny, nz)] || light_[index(nx, ny, nz)] >= next) {
                    continue;
                }
                light_[index(nx, ny, nz)] = next;
                wave.push_back({nx, ny, nz});
            }
        }
    }

    World& w_;
    Hall hall_;
    int width_, depth_;
    std::vector<int> glow_, light_;
    std::vector<bool> clear_, plain_, leaves_;
};

}  // namespace

int brighten(World& world, const Hall& hall) { return Light(world, hall).fill_in(); }

}  // namespace shops
