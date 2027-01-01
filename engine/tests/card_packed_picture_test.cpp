// The graphics card reads packed pictures as unpacked() does: the proof that the format is understood, for a card knows nothing of our code. BC7 to the byte,
// for it lays down every step in whole numbers. BC5 and BC4 lay down only sevenths and fifths, and a card may come near them as it likes: the Radeon 780M
// takes 64ths, as for BC7, and so is up to 2 of 255 beside them where the two ends of a block lie far apart.
// Blocks of pictures in all sizes, and blocks that hold anything at all.
#include <SDL3/SDL_gpu.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <print>
#include <string>
#include <vector>

#include "engine/card/card.hpp"
#include "engine/card/named.hpp"
#include "engine/tests/card_leaks.hpp"
#include "engine/tests/check.hpp"
#include "engine/tests/packed_pictures.hpp"
#include "engine/view/packed_picture.hpp"

using namespace engine;
using namespace packed_pictures;

namespace {

constexpr int kSkipped = 77;  // tells ctest that nothing was tested

SDL_GPUTextureFormat format_of(Packing packing) {
    switch (packing) {
        case Packing::colours: return SDL_GPU_TEXTUREFORMAT_BC7_RGBA_UNORM;
        case Packing::two_numbers: return SDL_GPU_TEXTUREFORMAT_BC5_RG_UNORM;
        case Packing::one_number: return SDL_GPU_TEXTUREFORMAT_BC4_R_UNORM;
    }
    return SDL_GPU_TEXTUREFORMAT_INVALID;
}

// What the card makes of each size: drawn point for point into a plain picture, and that fetched back.
std::vector<Image> read_by_card(SDL_GPUDevice* device, const PackedPicture& packed) {
    std::uint32_t bytes = 0, points = 0;
    for (const PackedSize& size : packed.sizes) {
        bytes += static_cast<std::uint32_t>(size.blocks.size());
        points += static_cast<std::uint32_t>(size.width * size.height * 4);
    }
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format_of(packed.packing);
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = static_cast<std::uint32_t>(packed.sizes[0].width);
    info.height = static_cast<std::uint32_t>(packed.sizes[0].height);
    info.layer_count_or_depth = 1;
    info.num_levels = static_cast<std::uint32_t>(packed.sizes.size());
    const CardTexture from = make_texture(device, "a packed picture", info);
    const CardTransfer up = make_transfer(device, "packed on its way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, bytes), down = make_transfer(device, "unpacked on its way", SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, points);
    auto* to = static_cast<std::uint8_t*>(check(SDL_MapGPUTransferBuffer(device, up.get(), false), "the way there"));
    for (const PackedSize& size : packed.sizes) {
        to = std::ranges::copy(size.blocks, to).out;
    }
    SDL_UnmapGPUTransferBuffer(device, up.get());
    std::vector<CardTexture> plain;
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    info.num_levels = 1;
    Commands commands(device);
    {
        const CopyPass pass(commands.get(), "send blocks");
        SDL_GPUTextureTransferInfo source{};
        source.transfer_buffer = up.get();
        for (std::uint32_t level = 0; level < packed.sizes.size(); ++level) {
            const PackedSize& size = packed.sizes[level];
            SDL_GPUTextureRegion region{};
            region.texture = from.get();
            region.mip_level = level;
            region.w = static_cast<std::uint32_t>(size.width);
            region.h = static_cast<std::uint32_t>(size.height);
            region.d = 1;
            SDL_UploadToGPUTexture(pass.get(), &source, &region, false);
            source.offset += static_cast<std::uint32_t>(size.blocks.size());
        }
    }
    for (std::uint32_t level = 0; level < packed.sizes.size(); ++level) {
        info.width = static_cast<std::uint32_t>(packed.sizes[level].width);
        info.height = static_cast<std::uint32_t>(packed.sizes[level].height);
        plain.push_back(make_texture(device, "the same unpacked", info));
        SDL_GPUBlitInfo copy{};
        copy.source.texture = from.get();
        copy.source.mip_level = level;
        copy.destination.texture = plain.back().get();
        copy.source.w = copy.destination.w = info.width;
        copy.source.h = copy.destination.h = info.height;
        copy.load_op = SDL_GPU_LOADOP_DONT_CARE;
        copy.filter = SDL_GPU_FILTER_NEAREST;
        blit(commands.get(), "unpack", copy);
    }
    {
        const CopyPass pass(commands.get(), "fetch points");
        SDL_GPUTextureTransferInfo into{};
        into.transfer_buffer = down.get();
        for (std::size_t level = 0; level < packed.sizes.size(); ++level) {
            SDL_GPUTextureRegion region{};
            region.texture = plain[level].get();
            region.w = static_cast<std::uint32_t>(packed.sizes[level].width);
            region.h = static_cast<std::uint32_t>(packed.sizes[level].height);
            region.d = 1;
            SDL_DownloadFromGPUTexture(pass.get(), &region, &into);
            into.offset += region.w * region.h * 4;
        }
    }
    SDL_GPUFence* const fence = commands.hand_in_with_fence("reading packed pictures");
    SDL_WaitForGPUFences(device, true, &fence, 1);
    SDL_ReleaseGPUFence(device, fence);
    std::vector<Image> out;
    const auto* read = static_cast<const std::uint8_t*>(check(SDL_MapGPUTransferBuffer(device, down.get(), false), "the way back"));
    for (const PackedSize& size : packed.sizes) {
        const std::size_t many = static_cast<std::size_t>(size.width) * static_cast<std::size_t>(size.height) * 4;
        out.push_back({size.width, size.height, {read, read + many}});
        read += many;
    }
    SDL_UnmapGPUTransferBuffer(device, down.get());
    return out;
}

constexpr int nearly(Packing packing) { return packing == Packing::colours ? 0 : 2; }
void same(SDL_GPUDevice* device, const std::string& what, const PackedPicture& packed, Jobs& jobs) {
    const std::vector<Image> card = read_by_card(device, packed);
    std::size_t other = 0, points = 0;
    int most = 0;
    for (std::size_t i = 0; i < card.size(); ++i) {
        const Image ours = unpacked(packed.sizes[i], packed.packing, jobs);
        for (std::size_t n = 0; n < ours.rgba.size(); ++n) {
            const int off = std::abs(ours.rgba[n] - card[i].rgba[n]);
            other += off > 0 ? 1 : 0;
            most = std::max(most, off);
        }
        points += ours.rgba.size() / 4;
    }
    std::println("{:<44} {:>7} points in {:>2} sizes: {} numbers are others, by {} at most", what, points, card.size(), other, most);
    CHECK(most <= nearly(packed.packing));
}

// Blocks that hold anything, each of the kinds that we read, so that every parting, every turn and every pair of ends comes up.
PackedPicture anything(Packing packing, int mode, int edge) {
    Dice dice{static_cast<std::uint32_t>(mode + 9)};
    PackedPicture out{packing, {{edge, edge, std::vector<std::uint8_t>(packed_bytes(packing, edge, edge))}}};
    for (std::size_t i = 0; i < out.sizes[0].blocks.size(); ++i) {
        std::uint8_t& b = out.sizes[0].blocks[i];
        b = static_cast<std::uint8_t>(dice.next(256));
        if (packing == Packing::colours && i % 16 == 0) {
            b = static_cast<std::uint8_t>(mode > 7 ? 0 : (b << (mode + 1) | 1 << mode));
        }
    }
    return out;
}

void test_card(SDL_GPUDevice* device) {
    Jobs jobs;
    const auto knows = [&](Packing packing) {
        const bool can = SDL_GPUTextureSupportsFormat(device, format_of(packing), SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_SAMPLER);
        if (!can) {
            std::println("this card cannot read {}", packing == Packing::colours ? "BC7" : packing == Packing::two_numbers ? "BC5" : "BC4");
        }
        return can;
    };
    bool any = false;
    if (knows(Packing::colours)) {
        any = true;
        for (const int mode : {1, 5, 6, 7}) {
            same(device, "BC7, anything in mode " + std::to_string(mode), anything(Packing::colours, mode, 256), jobs);
        }
        same(device, "BC7, blocks that say nothing", anything(Packing::colours, 8, 64), jobs);
        for (const auto& [name, image] : {std::pair{"paint", ramp(256)}, {"noise", noise(128)}, {"lettering", lettering(128)}, {"leaves", leaves(128)}}) {
            same(device, std::string("BC7, ") + name, pack_colours(views_of(with_smaller_ones(image)), jobs), jobs);
        }
        const Image odd = picture(37, 23, [](int x, int y) { return Point{byte(static_cast<float>(7 * x)), byte(static_cast<float>(11 * y)), 40, byte(static_cast<float>(5 * (x + y)))}; });
        same(device, "BC7, 37 x 23", pack_colours(views_of(with_smaller_ones(odd)), jobs), jobs);
    }
    const std::vector<Image> normals = with_smaller_ones(ball(128));
    if (knows(Packing::two_numbers)) {
        any = true;
        same(device, "BC5, anything", anything(Packing::two_numbers, 0, 256), jobs);
        same(device, "BC5, normals of a ball", pack_two_numbers(views_of(normals), 0, 1, jobs), jobs);
    }
    if (knows(Packing::one_number)) {
        any = true;
        same(device, "BC4, anything", anything(Packing::one_number, 0, 256), jobs);
        same(device, "BC4, height of a ball", pack_one_number(views_of(normals), 2, jobs), jobs);
    }
    if (!any) {
        std::println("skipped: this card reads none of these formats");
        std::exit(kSkipped);
    }
}

}  // namespace

int main() {
    std::string why;
    const std::unique_ptr<Card> card = Card::open(Desktop::none, why, true);
    if (card == nullptr) {
        std::println("skipped: {}", why);
        return kSkipped;
    }
    keep_driver_loaded();
    std::println("{}", card->name());
    test_card(card->device());
    std::println("packed pictures on the card: all good");
}
