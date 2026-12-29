// Only for the .cpp files of this folder: what belongs to the card is given back by itself, and errors become exceptions.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace engine {

template <auto Release>
struct GiveBack {
    SDL_GPUDevice* device = nullptr;
    template <typename Thing>
    void operator()(Thing* thing) const {
        Release(device, thing);
    }
};
using CardBuffer = std::unique_ptr<SDL_GPUBuffer, GiveBack<SDL_ReleaseGPUBuffer>>;
using CardTexture = std::unique_ptr<SDL_GPUTexture, GiveBack<SDL_ReleaseGPUTexture>>;
using CardTransfer = std::unique_ptr<SDL_GPUTransferBuffer, GiveBack<SDL_ReleaseGPUTransferBuffer>>;
using CardShader = std::unique_ptr<SDL_GPUShader, GiveBack<SDL_ReleaseGPUShader>>;
using CardSampler = std::unique_ptr<SDL_GPUSampler, GiveBack<SDL_ReleaseGPUSampler>>;
using CardPipeline = std::unique_ptr<SDL_GPUGraphicsPipeline, GiveBack<SDL_ReleaseGPUGraphicsPipeline>>;

[[noreturn]] inline void fail(const char* what) { throw std::runtime_error(std::string(what) + ": " + SDL_GetError()); }
inline void check(bool done, const char* what) {
    if (!done) {
        fail(what);
    }
}
template <typename Thing>
Thing* check(Thing* thing, const char* what) {
    if (thing == nullptr) {
        fail(what);
    }
    return thing;
}

inline CardBuffer make_buffer(SDL_GPUDevice* device, SDL_GPUBufferUsageFlags usage, std::uint32_t bytes) {
    SDL_GPUBufferCreateInfo info{};
    info.usage = usage;
    info.size = bytes;
    return {check(SDL_CreateGPUBuffer(device, &info), "no memory on the graphics card"), {device}};
}
inline CardTransfer make_transfer(SDL_GPUDevice* device, SDL_GPUTransferBufferUsage usage, std::uint32_t bytes) {
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = usage;
    info.size = bytes;
    return {check(SDL_CreateGPUTransferBuffer(device, &info), "no memory for the way to the graphics card"), {device}};
}

// What the card is asked to do. If something goes wrong before it is handed in, it is forgotten, not lost.
class Commands {
public:
    explicit Commands(SDL_GPUDevice* device) : buffer_(check(SDL_AcquireGPUCommandBuffer(device), "the graphics card")) {}
    ~Commands() {
        if (buffer_ != nullptr) {
            SDL_CancelGPUCommandBuffer(buffer_);
        }
    }
    Commands(const Commands&) = delete;
    Commands& operator=(const Commands&) = delete;

    SDL_GPUCommandBuffer* get() const { return buffer_; }
    void hand_in(const char* what) { check(SDL_SubmitGPUCommandBuffer(std::exchange(buffer_, nullptr)), what); }
    SDL_GPUFence* hand_in_with_fence(const char* what) { return check(SDL_SubmitGPUCommandBufferAndAcquireFence(std::exchange(buffer_, nullptr)), what); }

private:
    SDL_GPUCommandBuffer* buffer_;
};

}  // namespace engine
