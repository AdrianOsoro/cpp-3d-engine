// Meshes on the card: where each one lies, and how it gets there.
#include <algorithm>
#include <bit>
#include <cstring>
#include <optional>

#include "engine/card/painter_parts.hpp"

namespace engine {

namespace {

struct Rectangle {  // see world.vert
    std::uint32_t place = 0, look = 0, size = 0, cells = 0;
};
static_assert(sizeof(Rectangle) == 16);
constexpr std::uint32_t kRectangle = sizeof(Rectangle);
constexpr std::uint32_t kLayer = ShadingCells::kLayer * 4 / kRectangle;  // as many rectangles as a layer of shading cells takes
static_assert(kLayer == 10 && ShadingCells::kLayer * 4 % kRectangle == 0);  // corners.glsl counts on it
constexpr std::uint32_t kNoCells = 0xffffffff;

constexpr std::uint32_t kBlock = 4U << 20;     // rectangles in one large buffer: 64 MB
constexpr std::uint32_t kStaging = 16U << 20;  // bytes on their way to the card at once

int along(const Vertex& v, int axis) { return axis == 0 ? v.x() : axis == 1 ? v.y() : v.z(); }

// The first corner is the lowest and the third the highest, whichever way the four go round.
Rectangle to_rectangle(const Vertex* corners, std::uint32_t cells) {
    const Side side = corners[0].side();
    const auto size = [&](int axis) { return static_cast<std::uint32_t>(along(corners[2], axis) - along(corners[0], axis) - 1); };
    return {corners[0].place, corners[0].look, size(u_axis_of(side)) | size(v_axis_of(side)) << 9, cells};
}

}  // namespace

CardPainter::Parts::~Parts() {
    if (staged != nullptr) {
        SDL_UnmapGPUTransferBuffer(device, staging.get());
    }
}

void CardPainter::Parts::find_room(Kept& mesh, std::uint32_t count) {
    std::optional<std::uint32_t> unused;
    for (std::uint32_t i = 0; i < blocks.size(); ++i) {
        if (!blocks[i].buffer) {
            unused = unused.value_or(i);
        } else if (const auto place = blocks[i].room.take(count)) {
            mesh.block = i;
            mesh.first = *place;
            return;
        }
    }
    const std::uint32_t size = std::max(count, kBlock);
    CardBuffer buffer = make_buffer(device, "meshes", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, size * kRectangle);
    if (!unused) {
        unused = static_cast<std::uint32_t>(blocks.size());
        blocks.emplace_back();
    }
    mesh.block = *unused;
    blocks[mesh.block] = {std::move(buffer), Room(size)};
    mesh.first = *blocks[mesh.block].room.take(count);
    numbers.reserved_bytes += std::size_t{size} * kRectangle;
}

std::byte* CardPainter::Parts::stage(std::uint32_t block, std::uint32_t to, std::uint32_t bytes) {
    if (staged_bytes + bytes > kStaging) {
        flush(nullptr);
    }
    if (staged == nullptr) {
        if (!staging) {
            staging = make_transfer(device, "meshes on their way", SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, kStaging);
        }
        // `true`: other memory, should the card still be fetching from this one.
        staged = static_cast<std::byte*>(check(SDL_MapGPUTransferBuffer(device, staging.get(), true), "the way to the graphics card"));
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

void CardPainter::Parts::flush(SDL_GPUCommandBuffer* with) {
    if (staged == nullptr) {
        return;
    }
    SDL_UnmapGPUTransferBuffer(device, staging.get());
    staged = nullptr;
    staged_bytes = 0;
    SDL_GPUCommandBuffer* const buffer = with != nullptr ? with : check(SDL_AcquireGPUCommandBuffer(device), "the graphics card");
    {
        const CopyPass pass(buffer, "send meshes");
        for (const Copy& copy : copies) {
            const SDL_GPUTransferBufferLocation from{staging.get(), copy.from};
            const SDL_GPUBufferRegion to{blocks[copy.block].buffer.get(), copy.to, copy.bytes};
            SDL_UploadToGPUBuffer(pass.get(), &from, &to, false);
        }
    }
    copies.clear();
    if (with == nullptr) {
        check(SDL_SubmitGPUCommandBuffer(buffer), "the graphics card took no meshes");
    }
}

// One list of corners serves all rectangles; it only has to be as long as the longest mesh.
void CardPainter::Parts::index_up_to(std::uint32_t rectangles) {
    if (rectangles <= index_rectangles) {
        return;
    }
    index_rectangles = std::bit_ceil(std::max(rectangles, 16384U));
    std::vector<std::uint32_t> list;
    list.reserve(std::size_t{index_rectangles} * 6);
    for (std::uint32_t i = 0; i < index_rectangles; ++i) {
        for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
            list.push_back(4 * i + corner);
        }
    }
    indices = filled("corners of rectangles", SDL_GPU_BUFFERUSAGE_INDEX, std::as_bytes(std::span(list)));
}

// A new buffer with this content, for what seldom changes.
CardBuffer CardPainter::Parts::filled(const char* name, SDL_GPUBufferUsageFlags usage, std::span<const std::byte> bytes) const {
    const auto size = static_cast<std::uint32_t>(bytes.size());
    CardBuffer buffer = make_buffer(device, name, usage, size);
    const CardTransfer way = make_transfer(device, name, SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size);
    std::memcpy(check(SDL_MapGPUTransferBuffer(device, way.get(), false), "the way to the graphics card"), bytes.data(), bytes.size());
    SDL_UnmapGPUTransferBuffer(device, way.get());
    SDL_GPUCommandBuffer* const list = check(SDL_AcquireGPUCommandBuffer(device), "the graphics card");
    const SDL_GPUTransferBufferLocation from{way.get(), 0};
    const SDL_GPUBufferRegion to{buffer.get(), 0, size};
    SDL_UploadToGPUBuffer(CopyPass(list, name).get(), &from, &to, false);
    check(SDL_SubmitGPUCommandBuffer(list), "the graphics card took no data");
    return buffer;
}

void CardPainter::use_materials(std::span<const Material> materials) {
    std::vector<std::array<float, 4>> list;
    list.reserve(materials.size());
    for (const Material& m : materials) {
        list.push_back({m.red, m.green, m.blue, m.opacity + (m.glows ? 2.0F : 0.0F)});
    }
    if (!list.empty()) {
        parts_->materials = parts_->filled("materials", SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, std::as_bytes(std::span(list)));
    }
}

MeshHandle CardPainter::keep(const Mesh& mesh) {
    Parts& p = *parts_;
    Parts::Kept kept;
    const auto each = [&](auto what) {
        const auto part = [&](std::span<const Vertex> corners, std::size_t to, bool by_side) {
            for (std::size_t i = 0; i < corners.size(); i += 4) {
                what(to + (by_side ? index_of(corners[i].side()) : 0), corners.data() + i);
            }
        };
        part(mesh.layer(Layer::solid), Parts::kSolid, true);
        part(mesh.layer(Layer::cut_out), Parts::kCutOut, true);
        part(mesh.layer(Layer::see_through), Parts::kGlass, false);
        for (const Side side : kSides) {
            part(mesh.skirt(side), Parts::kSkirts + index_of(side), false);
        }
    };
    // Count each part first; then every rectangle can go straight to its place.
    std::array<std::uint32_t, Parts::kMeshParts> next{};
    each([&](std::size_t part, const Vertex*) { ++next[part]; });
    for (std::size_t i = 0; i < Parts::kMeshParts; ++i) {
        kept.starts[i + 1] = kept.starts[i] + next[i];
        next[i] = kept.starts[i];
    }
    if (const std::uint32_t count = kept.starts.back(); count > 0) {
        const std::span<const std::uint32_t> cells = mesh.shading.words();
        kept.taken = count + static_cast<std::uint32_t>(cells.size_bytes()) / kRectangle;
        p.find_room(kept, kept.taken);
        // Where y = -1 would be. If that is before the buffer's start, it comes out right again when the card adds y.
        const std::uint32_t lowest_cells = cells.empty() ? kNoCells : kept.first + count - static_cast<std::uint32_t>(mesh.shading.low() + 1) * kLayer;
        p.index_up_to(count);
        // Memory shared with the card is quick to write from front to back, but slow to jump about in: so sort beside it.
        thread_local std::vector<Rectangle> sorted;
        sorted.resize(count);
        each([&](std::size_t part, const Vertex* corners) { sorted[next[part]++] = to_rectangle(corners, lowest_cells); });
        for (std::uint32_t done = 0; done < count;) {
            const std::uint32_t now = std::min(count - done, kStaging / kRectangle);
            std::memcpy(p.stage(kept.block, (kept.first + done) * kRectangle, now * kRectangle), sorted.data() + done, now * kRectangle);
            done += now;
        }
        if (!cells.empty()) {
            std::memcpy(p.stage(kept.block, (kept.first + count) * kRectangle, static_cast<std::uint32_t>(cells.size_bytes())), cells.data(), cells.size_bytes());
        }
        p.numbers.mesh_bytes += std::size_t{kept.taken} * kRectangle;
    }
    if (p.free_handles.empty()) {
        p.kept.push_back(kept);
        return static_cast<MeshHandle>(p.kept.size() - 1);
    }
    const std::uint32_t handle = p.free_handles.back();
    p.free_handles.pop_back();
    p.kept[handle] = kept;
    return static_cast<MeshHandle>(handle);
}

// The card may still be drawing pictures with this mesh. That is safe: it does everything in the order in which it was
// asked, so whatever is written to this place later waits for them.
void CardPainter::forget(MeshHandle mesh) {
    Parts& p = *parts_;
    const auto handle = static_cast<std::uint32_t>(mesh);
    Parts::Kept& kept = p.kept.at(handle);
    if (kept.taken > 0) {
        Parts::Block& block = p.blocks[kept.block];
        block.room.give_back(kept.first, kept.taken);
        p.numbers.mesh_bytes -= std::size_t{kept.taken} * kRectangle;
        if (block.room.used() == 0) {
            p.numbers.reserved_bytes -= std::size_t{block.room.size()} * kRectangle;
            std::erase_if(p.copies, [&](const Parts::Copy& copy) { return copy.block == kept.block; });
            block.buffer.reset();
        }
    }
    kept = {};
    p.free_handles.push_back(handle);
}

}  // namespace engine
