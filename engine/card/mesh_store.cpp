// Meshes on the card: where each one lies, and how it gets there.
#include <algorithm>
#include <bit>
#include <cstring>
#include <format>
#include <limits>
#include <optional>
#include <stdexcept>

#include "engine/base/must.hpp"
#include "engine/card/surroundings.hpp"
#include "engine/card/view_state.hpp"

namespace engine {

namespace {

constexpr std::uint32_t kRectangle = 16;       // bytes, see rectangles.glsl
constexpr std::uint32_t kBlock = 4U << 20;     // rectangles in one large buffer: 64 MB

}  // namespace

CardParts::~CardParts() {
    if (staged != nullptr) {
        SDL_UnmapGPUTransferBuffer(device, staging.get());
    }
}

void CardParts::find_room(Kept& mesh, std::uint32_t count) {
    std::optional<std::uint32_t> unused;
    for (std::uint32_t i = 0; i < blocks.size(); ++i) {
        if (!blocks[i].buffer) {
            unused = unused.value_or(i);
        } else if (const auto place = blocks[i].room.take(count)) {
            mesh.block = i;
            mesh.first = *place;
            mesh_bytes += std::size_t{count} * kRectangle;
            return;
        }
    }
    const std::uint32_t size = std::max(count, kBlock);
    CardBuffer buffer = try_buffer(device, "meshes", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, size * kRectangle);
    if (!buffer) {
        throw NoRoom(std::string("the graphics card has no room for more: ") + SDL_GetError());
    }
    if (!unused) {
        unused = static_cast<std::uint32_t>(blocks.size());
        blocks.emplace_back();
    }
    mesh.block = *unused;
    blocks[mesh.block] = {std::move(buffer), Room(size)};
    mesh.first = *blocks[mesh.block].room.take(count);
    reserved_bytes += std::size_t{size} * kRectangle;
    mesh_bytes += std::size_t{count} * kRectangle;
}

void CardParts::give_back(const Kept& mesh) {
    const std::uint32_t count = mesh.taken;
    if (count == 0) {
        return;
    }
    Block& block = blocks[mesh.block];
    block.room.give_back(mesh.first, count);
    mesh_bytes -= std::size_t{count} * kRectangle;
    if (block.room.used() == 0) {
        reserved_bytes -= std::size_t{block.room.size()} * kRectangle;
        std::erase_if(copies, [&](const Copy& copy) { return copy.block == mesh.block; });
        block.buffer.reset();
    }
}

std::byte* CardParts::stage(std::uint32_t block, std::uint32_t to, std::uint32_t bytes) {
    if (staged_bytes + bytes > kStaging) {
        flush(nullptr);
    }
    if (staged == nullptr) {
        if (!staging) {
            staging = make_transfer(device, "meshes on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, kStaging);
        }
        // `true`: other memory, should the card still be fetching from this one. But not if something in it was called off with a picture and has to go along with the next.
        staged = static_cast<std::byte*>(check(SDL_MapGPUTransferBuffer(device, staging.get(), staged_bytes == 0), "the way to the graphics card"));
    }
    // Neighbours here and there go in one copy.
    if (!copies.empty() && copies.back().block == block && copies.back().to + copies.back().bytes == to) {
        copies.back().bytes += bytes;
    } else {
        copies.push_back({block, staged_bytes, to, bytes});
    }
    staged_bytes += bytes;
    return staged + (staged_bytes - bytes);
}

void CardParts::flush(SDL_GPUCommandBuffer* with) {
    if (copies.empty()) {
        staged_bytes = 0;  // all that lay there has been forgotten
        return;
    }
    if (staged != nullptr) {
        SDL_UnmapGPUTransferBuffer(device, staging.get());
        staged = nullptr;
    }
    std::optional<Commands> own;
    if (with == nullptr) {
        with = own.emplace(device).get();
    }
    {
        const CopyPass pass(with, "send meshes");
        for (const Copy& copy : copies) {
            const SDL_GPUTransferBufferLocation from{staging.get(), copy.from};
            const SDL_GPUBufferRegion to{blocks[copy.block].buffer.get(), copy.to, copy.bytes};
            SDL_UploadToGPUBuffer(pass.get(), &from, &to, false);
        }
    }
    if (own) {
        own->hand_in("the graphics card took no meshes");
        meshes_handed_in();
    }
}

void CardParts::meshes_handed_in() {
    copies.clear();
    staged_bytes = 0;
}

// One list of corners serves all rectangles; it only has to be as long as the longest mesh.
void CardParts::index_up_to(std::uint32_t rectangles) {
    if (rectangles <= index_rectangles) {
        return;
    }
    const std::uint32_t longer = std::bit_ceil(std::max(rectangles, 16384U));
    std::vector<std::uint32_t> list;
    list.reserve(std::size_t{longer} * 6);
    for (std::uint32_t i = 0; i < longer; ++i) {
        for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
            list.push_back(4 * i + corner);
        }
    }
    indices = filled(device, "corners of rectangles", SDL_GPU_BUFFERUSAGE_INDEX, std::as_bytes(std::span(list)));
    index_rectangles = longer;  // only now: if there was no memory, the old list is still the one in use
}

// A new buffer with this content, for what seldom changes.
CardBuffer filled(SDL_GPUDevice* device, const char* name, SDL_GPUBufferUsageFlags usage, std::span<const std::byte> bytes) {
    if (bytes.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument(std::format("{}: {} bytes are more than the graphics card takes at once, which is 4 GiB", name, bytes.size()));
    }
    const auto size = static_cast<std::uint32_t>(bytes.size());
    CardBuffer buffer = make_buffer(device, name, usage, size);
    fill(device, name, buffer.get(), 0, bytes);
    return buffer;
}

void fill(SDL_GPUDevice* device, const char* name, SDL_GPUBuffer* there, std::uint32_t at, std::span<const std::byte> bytes) {
    const auto size = static_cast<std::uint32_t>(bytes.size());
    const CardTransfer way = make_transfer(device, name, SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size);
    std::memcpy(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the way to the graphics card"), bytes.data(), bytes.size());
    SDL_UnmapGPUTransferBuffer(device, way.get());
    Commands list(device);
    const SDL_GPUTransferBufferLocation from{way.get(), 0};
    const SDL_GPUBufferRegion to{there, at, size};
    SDL_UploadToGPUBuffer(CopyPass(list.get(), name).get(), &from, &to, false);
    list.hand_in("the graphics card took no data");
}

}  // namespace engine
