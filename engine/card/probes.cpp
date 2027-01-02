#include "engine/card/probes.hpp"

#include <algorithm>
#include <cstring>
#include <map>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "engine/base/profiler.hpp"
#include "engine/card/painter_parts.hpp"

namespace engine {

CardProbes::CardProbes(SDL_GPUDevice* device) : device_(device) {
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    mixing_ = make_sampler(device, "thrown light", info);
    make_picture({1, 1, 1});
}

void CardProbes::make_picture(const std::array<Uint32, 3>& size) {
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;  // not 3D, see CardLitCells::make_picture()
    info.format = kLightFormat;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = size[0], info.height = size[1], info.layer_count_or_depth = size[2];
    info.num_levels = 1;
    picture_ = make_texture(device_, "thrown light", info);
    size_ = size;
}

// In each picture lies what one grid has on one side at one height: first all of the fine grid, side after side, then all of the coarse one. Then come pictures that
// say for each cube of eight probes how it is read, height after height; then the trees of cuts that walls make of some cubes, each in rows of kTreeAcross points.
// Last, for each piece of a cube, and for each cube with probes that do not count, a small grid of its own, two points each way. So that is read
// as the large ones are, and the card never has to ask which of the eight count.
void CardProbes::take(const LightProbes& light) {
    if (light.probes.empty()) {
        box_ = wide_ = {};
        to_send_.clear();
        return;
    }
    const ProbeBox none{.low = {}, .counts = {}, .apart = 1}, &wide = light.wide_probes.empty() ? none : light.wide;
    const bool walled = light.walls != nullptr && !light.walls->empty();
    // Which cubes need what. A number: as ProbeWalls has them for the fine grid, with the small grids in the order in which they are found.
    struct Small {
        const ProbeBox* box;
        std::span<const Probe> probes;
        Int3 cube;
        const ProbeShares* shares;
    };
    std::vector<Small> small;
    // A tree of cuts. Its points: a plane, as long as it is far from the first point of the tree to what lies before it; what lies behind it comes next. Or a place, see
    // put_way() below. So each step takes one look.
    struct Node {
        std::int32_t number = 0;  // as ProbeWalls has them, and then as `cubes`
        float to = 0;
    };
    std::vector<std::vector<Node>> trees;
    std::array<std::vector<std::int32_t>, 2> cubes;
    constexpr std::int32_t kDead = ProbeWalls::kWhole + 1;
    const auto look_at = [&](const ProbeBox& box, std::span<const Probe> probes, std::vector<std::int32_t>& out, const ProbeWalls* walls) {
        for (std::int32_t i = 0; i < (box.counts.x - 1) * (box.counts.y - 1) * (box.counts.z - 1); ++i) {
            const std::int32_t x = box.counts.x - 1, z = box.counts.z - 1;
            const Int3 cube{i % x, i / (x * z), i / x % z};
            int count = 0;
            for (int k = 0; k < 8; ++k) {
                count += probes[static_cast<std::size_t>(((cube.y + (k >> 1 & 1)) * box.counts.z + cube.z + (k >> 2)) * box.counts.x + cube.x + (k & 1))].counts > 0 ? 1 : 0;
            }
            std::int32_t all = count == 0 ? kDead : ProbeWalls::kWhole;
            const auto add = [&](const ProbeShares* shares) {
                small.push_back({&box, probes, cube, shares});
                return ~static_cast<std::int32_t>(small.size() - 1);
            };
            if (count > 0 && count < 8) {
                all = add(nullptr);
            }
            std::map<std::int32_t, std::int32_t> pieces;
            const auto what = [&](std::int32_t number) {  // that is no cut
                if (number == ProbeWalls::kWhole) {
                    return all;
                }
                const auto [at, fresh] = pieces.try_emplace(number, 0);
                if (fresh) {
                    at->second = add(&walls->pieces()[static_cast<std::size_t>(~number)]);
                }
                return at->second;
            };
            const std::int32_t root = walls == nullptr ? ProbeWalls::kWhole : walls->cubes()[static_cast<std::size_t>(i)];
            if (root < 0) {
                out.push_back(what(root));
                continue;
            }
            std::vector<Node>& tree = trees.emplace_back(1, Node{root});
            for (std::size_t at = 0; at < tree.size(); ++at) {
                if (tree[at].number < 0) {
                    tree[at].number = what(tree[at].number);
                    continue;
                }
                const ProbeWalls::Cut& cut = walls->cuts()[static_cast<std::size_t>(tree[at].number)];
                tree[at].to = static_cast<float>(tree.size());
                tree.insert(tree.end(), {Node{cut.before}, Node{cut.behind}});
            }
            out.push_back(static_cast<std::int32_t>(trees.size() - 1));
        }
    };
    look_at(light.box, light.probes, cubes[0], walled ? light.walls : nullptr);
    if (wide.counts.x != 0) {
        look_at(wide, light.wide_probes, cubes[1], nullptr);
    }

    constexpr std::size_t kTreeAcross = 16;
    constexpr std::size_t kMostRows = 64;  // of small grids in the stack; with more of them its pictures get larger, for there is an end to how many a stack may have
    Uint32 edge = trees.empty() ? 4 : kTreeAcross;
    while (std::size_t{edge / 2} * (edge / 2) * kMostRows < small.size()) {
        edge *= 2;
    }
    const auto larger = [&](std::int32_t a, std::int32_t b) { return std::max(static_cast<Uint32>(std::max(a, b)), edge); };
    const std::size_t high = static_cast<std::size_t>(light.box.counts.y + wide.counts.y), width = larger(light.box.counts.x, wide.counts.x), deep = larger(light.box.counts.z, wide.counts.z);
    const std::size_t small_across = width / 2, small_on_one = small_across * (deep / 2);
    const std::size_t first_cube = high * kSides, first_tree = first_cube + high;
    std::vector<std::array<std::size_t, 3>> tree_at;  // one below the other, in strips
    std::array<std::size_t, 3> free{0, 0, first_tree};
    for (const std::vector<Node>& tree : trees) {
        const std::size_t rows = (tree.size() + kTreeAcross - 1) / kTreeAcross;
        if (free[1] + rows > deep) {
            free = free[0] + 2 * kTreeAcross <= width ? std::array{free[0] + kTreeAcross, std::size_t{0}, free[2]} : std::array{std::size_t{0}, std::size_t{0}, free[2] + 1};
        }
        tree_at.push_back(free);
        free[1] += rows;
    }
    const std::size_t first_small = trees.empty() ? first_tree : free[2] + 1;
    const std::array<Uint32, 3> size{static_cast<Uint32>(width), static_cast<Uint32>(deep), static_cast<Uint32>(first_small + (small.size() + small_on_one - 1) / small_on_one * 2 * kSides)};
    const std::size_t numbers = width * deep * size[2] * 4;
    if (size != size_) {
        CardTransfer way = make_transfer(device_, "thrown light", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<std::uint32_t>(numbers * sizeof(Half)));
        make_picture(size);
        way_ = std::move(way);  // only now that there are both
    }
    to_send_.assign(numbers, 0);
    const auto put = [&](std::size_t x, std::size_t y, std::size_t layer, Vec3 bright, float counts) {
        const std::size_t at = 4 * ((layer * deep + y) * width + x);
        to_send_[at] = static_cast<Half>(bright.x), to_send_[at + 1] = static_cast<Half>(bright.y), to_send_[at + 2] = static_cast<Half>(bright.z), to_send_[at + 3] = static_cast<Half>(counts);
    };
    // Where to read on: a point, and of what kind it is, see probes.glsl.
    constexpr float kInATree = 1000;  // added to the kind there, for no plane is so far away
    const auto put_way = [&](std::size_t x, std::size_t y, std::size_t layer, std::int32_t number, float more) {
        const auto place = [](std::size_t a, std::size_t b, std::size_t c) { return Vec3{static_cast<float>(a), static_cast<float>(b), static_cast<float>(c)}; };
        if (number >= 0) {
            const auto& [left, top, on] = tree_at[static_cast<std::size_t>(number)];
            put(x, y, layer, place(left, top, on), 1);
        } else if (number > kDead) {
            const auto one = static_cast<std::size_t>(~number), on_it = one % small_on_one;
            put(x, y, layer, place(on_it % small_across * 2, on_it / small_across * 2, first_small + one / small_on_one * 2 * kSides), 2 + more);
        } else {
            put(x, y, layer, {}, (number == kDead ? 3 : 0) + more);
        }
    };
    std::size_t up = 0;
    for (const auto& [box, probes, of] : {std::tuple{&light.box, light.probes, &cubes[0]}, {&wide, light.wide_probes, &cubes[1]}}) {
        const auto x = static_cast<std::size_t>(box->counts.x), z = static_cast<std::size_t>(box->counts.z), tall = static_cast<std::size_t>(box->counts.y);
        for (std::size_t i = 0; i < probes.size(); ++i) {
            for (std::size_t side = 0; side < kSides; ++side) {
                put(i % x, i / x % z, up * kSides + side * tall + i / (x * z), probes[i].light[side] * probes[i].counts, probes[i].counts);
            }
        }
        for (std::size_t i = 0; i < of->size(); ++i) {
            put_way(i % (x - 1), i / (x - 1) % (z - 1), first_cube + up + i / ((x - 1) * (z - 1)), (*of)[i], 0);
        }
        up += tall;
    }
    for (std::size_t i = 0; i < trees.size(); ++i) {
        for (std::size_t at = 0; at < trees[i].size(); ++at) {
            const Node& node = trees[i][at];
            const std::size_t left = tree_at[i][0] + at % kTreeAcross, top = tree_at[i][1] + at / kTreeAcross;
            if (node.to == 0) {
                put_way(left, top, tree_at[i][2], node.number, kInATree);
            } else {
                const ProbeWalls::Cut& cut = light.walls->cuts()[static_cast<std::size_t>(node.number)];
                put(left, top, tree_at[i][2], cut.normal * node.to, cut.far * node.to);
            }
        }
    }
    for (std::size_t i = 0; i < small.size(); ++i) {
        const auto eight = as_seen(*small[i].box, small[i].probes, small[i].cube, small[i].shares);
        const std::size_t on_it = i % small_on_one, left = on_it % small_across * 2, top = on_it / small_across * 2, first = first_small + i / small_on_one * 2 * kSides;
        for (std::size_t k = 0; eight && k < eight->size(); ++k) {
            for (std::size_t side = 0; side < kSides; ++side) {
                put(left + (k & 1), top + (k >> 2), first + 2 * side + (k >> 1 & 1), (*eight)[k].light[side], (*eight)[k].counts);
            }
        }
    }
    box_ = light.box, wide_ = wide;
}

void CardProbes::send(SDL_GPUCommandBuffer* buffer) {
    if (to_send_.empty()) {
        return;
    }
    const Timed timed("thrown light");
    const auto bytes = std::as_bytes(std::span(to_send_));
    std::memcpy(check(SDL_MapGPUTransferBuffer(device_, way_.get(), true), "the way to the graphics card"), bytes.data(), bytes.size());
    SDL_UnmapGPUTransferBuffer(device_, way_.get());
    const CopyPass pass(buffer, "send thrown light");
    for (Uint32 layer = 0; layer < size_[2]; ++layer) {
        SDL_GPUTextureTransferInfo from{};
        from.transfer_buffer = way_.get();
        from.offset = layer * size_[0] * size_[1] * 4 * static_cast<Uint32>(sizeof(Half));
        SDL_GPUTextureRegion to{};
        to.texture = picture_.get();
        to.layer = layer;
        to.w = size_[0], to.h = size_[1], to.d = 1;
        SDL_UploadToGPUTexture(pass.get(), &from, &to, false);
    }
}

void CardProbes::bind(SDL_GPURenderPass* pass, std::uint32_t slot) const {
    const SDL_GPUTextureSamplerBinding read{picture_.get(), mixing_.get()};
    SDL_BindGPUFragmentSamplers(pass, slot, &read, 1);
}

std::array<std::array<float, 4>, 4> CardProbes::frame(Place eye) const {
    if (box_.counts.x == 0) {
        return {};
    }
    const auto many = [](Int3 counts) { return Vec3{static_cast<float>(counts.x), static_cast<float>(counts.y), static_cast<float>(counts.z)}; };
    return {four(box_.low - eye, 1 / box_.apart), four(many(box_.counts), 0), four(wide_.low - eye, wide_.counts.x == 0 ? 0 : 1 / wide_.apart), four(many(wide_.counts), 0)};
}

}  // namespace engine
