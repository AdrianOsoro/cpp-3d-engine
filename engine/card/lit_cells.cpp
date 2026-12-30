#include "engine/card/lit_cells.hpp"

#include <algorithm>
#include <cstring>

#include "engine/base/profiler.hpp"
#include "engine/card/painter_parts.hpp"

namespace engine {

CardLitCells::CardLitCells(SDL_GPUDevice* device) : device_(device) {
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.address_mode_u = info.address_mode_v = info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    round_ = make_sampler(device, "light of the cells", info);
    make_picture({1, 1, 1});
}

void CardLitCells::make_picture(Int3 cells) {
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D_ARRAY;  // not 3D: SDL describes changes of those in a way that Vulkan's checks warn of
    info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    info.width = static_cast<Uint32>(cells.x);
    info.height = static_cast<Uint32>(cells.y);
    info.layer_count_or_depth = static_cast<Uint32>(cells.z);
    info.num_levels = 1;
    picture_ = make_texture(device_, "light of the cells", info);
}

void CardLitCells::take(const LitCellsNews& news) {
    if (const Int3 cells = news.sections * kSectionEdge; cells != cells_) {
        make_picture(cells.x == 0 ? Int3{1, 1, 1} : cells);
        cells_ = cells;
        waiting_.clear();
        to_send_.clear();
    }
    low_ = news.low * kSectionEdge;
    glow_ = news.glow;
    for (const LitSection& section : news.changed) {
        const Int3 corner = section.at * kSectionEdge, at{corner.x & (cells_.x - 1), corner.y & (cells_.y - 1), corner.z & (cells_.z - 1)};
        const auto same = std::ranges::find(waiting_, at);  // told twice before a picture: only the last counts
        if (same == waiting_.end()) {
            waiting_.push_back(at);
            to_send_.push_back(*section.texels);
        } else {
            to_send_[static_cast<std::size_t>(same - waiting_.begin())] = *section.texels;
        }
    }
}

void CardLitCells::send(SDL_GPUCommandBuffer* buffer) {
    if (waiting_.empty()) {
        return;
    }
    const Timed timed("light of the cells");
    const std::size_t bytes = to_send_.size() * sizeof(LitTexels);
    if (bytes > room_) {
        room_ = 0;  // as in Lamps::make_room()
        way_ = make_transfer(device_, "light of the cells", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, static_cast<std::uint32_t>(bytes));
        room_ = bytes;
    }
    std::memcpy(check(SDL_MapGPUTransferBuffer(device_, way_.get(), true), "the way to the graphics card"), to_send_.data(), bytes);
    SDL_UnmapGPUTransferBuffer(device_, way_.get());
    const CopyPass pass(buffer, "send light of the cells");
    for (std::size_t i = 0; i < waiting_.size(); ++i) {
        SDL_GPUTextureTransferInfo from{};
        from.transfer_buffer = way_.get();
        SDL_GPUTextureRegion to{};
        to.texture = picture_.get();
        to.x = static_cast<Uint32>(waiting_[i].x);
        to.y = static_cast<Uint32>(waiting_[i].y);
        to.w = to.h = kSectionEdge;
        to.d = 1;
        for (Uint32 z = 0; z < kSectionEdge; ++z) {
            from.offset = static_cast<Uint32>(i * sizeof(LitTexels) + z * sizeof(LitTexels) / kSectionEdge);
            to.layer = static_cast<Uint32>(waiting_[i].z) + z;
            SDL_UploadToGPUTexture(pass.get(), &from, &to, false);
        }
    }
    waiting_.clear();
    to_send_.clear();
}

void CardLitCells::bind(SDL_GPURenderPass* pass) const {
    const SDL_GPUTextureSamplerBinding read{picture_.get(), round_.get()};
    SDL_BindGPUFragmentSamplers(pass, 3, &read, 1);
}

std::array<std::array<float, 4>, 3> CardLitCells::frame(Place eye) const {
    if (cells_.x == 0) {
        return {};
    }
    const Vec3 low = Place{static_cast<double>(low_.x), static_cast<double>(low_.y), static_cast<double>(low_.z)} - eye;
    return {four(low, 1), std::array<float, 4>{static_cast<float>(low_.x & (cells_.x - 1)), static_cast<float>(low_.y & (cells_.y - 1)), static_cast<float>(low_.z & (cells_.z - 1)), 0}, four(glow_, 0)};
}

}  // namespace engine
