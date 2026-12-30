// Only for the .cpp files of this folder. Everything on the graphics card is made here, and nothing without a name: tools that look
// at a picture (RenderDoc) and the messages of Vulkan's own checks then say "depth" and not "image 0x5581c0". tests/named.cmake
// makes sure that nobody goes round this file. SDL passes the names on only if the card was opened as careful.
#pragma once

#include <cstdint>
#include <span>

#include "engine/card/parts.hpp"

namespace engine {

class NameTag {
public:
    NameTag(const char* kind, const char* name) : id_(check_id(SDL_CreateProperties())) { SDL_SetStringProperty(id_, kind, name); }
    ~NameTag() { SDL_DestroyProperties(id_); }
    NameTag(const NameTag&) = delete;
    NameTag& operator=(const NameTag&) = delete;
    SDL_PropertiesID id() const { return id_; }

private:
    static SDL_PropertiesID check_id(SDL_PropertiesID id) {
        check(id != 0, "no memory for a name");
        return id;
    }
    SDL_PropertiesID id_;
};

// Empty if the card has no room for it, for those who can do without.
inline CardBuffer try_buffer(SDL_GPUDevice* device, const char* name, SDL_GPUBufferUsageFlags usage, std::uint32_t bytes) {
    const NameTag tag(SDL_PROP_GPU_BUFFER_CREATE_NAME_STRING, name);
    SDL_GPUBufferCreateInfo info{};
    info.usage = usage;
    info.size = bytes;
    info.props = tag.id();
    return {SDL_CreateGPUBuffer(device, &info), {device}};
}
inline CardBuffer make_buffer(SDL_GPUDevice* device, const char* name, SDL_GPUBufferUsageFlags usage, std::uint32_t bytes) {
    CardBuffer buffer = try_buffer(device, name, usage, bytes);
    check(buffer != nullptr, "no memory on the graphics card");
    return buffer;
}
inline CardTransfer make_transfer(SDL_GPUDevice* device, const char* name, SDL_GPUTransferBufferUsage usage, std::uint32_t bytes) {
    const NameTag tag(SDL_PROP_GPU_TRANSFERBUFFER_CREATE_NAME_STRING, name);
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = usage;
    info.size = bytes;
    info.props = tag.id();
    return {check(SDL_CreateGPUTransferBuffer(device, &info), "no memory for the way to the graphics card"), {device}};
}
inline CardTexture make_texture(SDL_GPUDevice* device, const char* name, SDL_GPUTextureCreateInfo info) {
    const NameTag tag(SDL_PROP_GPU_TEXTURE_CREATE_NAME_STRING, name);
    info.props = tag.id();
    return {check(SDL_CreateGPUTexture(device, &info), "no memory for a picture on the graphics card"), {device}};
}
inline CardSampler make_sampler(SDL_GPUDevice* device, const char* name, SDL_GPUSamplerCreateInfo info) {
    const NameTag tag(SDL_PROP_GPU_SAMPLER_CREATE_NAME_STRING, name);
    info.props = tag.id();
    return {check(SDL_CreateGPUSampler(device, &info), "a sampler of the graphics card"), {device}};
}
inline CardShader make_shader(SDL_GPUDevice* device, const char* name, SDL_GPUShaderCreateInfo info) {
    const NameTag tag(SDL_PROP_GPU_SHADER_CREATE_NAME_STRING, name);
    info.props = tag.id();
    return {check(SDL_CreateGPUShader(device, &info), "a program for the graphics card"), {device}};
}
inline CardPipeline make_pipeline(SDL_GPUDevice* device, const char* name, SDL_GPUGraphicsPipelineCreateInfo info) {
    const NameTag tag(SDL_PROP_GPU_GRAPHICSPIPELINE_CREATE_NAME_STRING, name);
    info.props = tag.id();
    return {check(SDL_CreateGPUGraphicsPipeline(device, &info), "a pipeline of the graphics card"), {device}};
}
inline CardComputer make_computer(SDL_GPUDevice* device, const char* name, SDL_GPUComputePipelineCreateInfo info) {
    const NameTag tag(SDL_PROP_GPU_COMPUTEPIPELINE_CREATE_NAME_STRING, name);
    info.props = tag.id();
    return {check(SDL_CreateGPUComputePipeline(device, &info), "a program that reckons on the graphics card"), {device}};
}

// A part of the work for one picture. It lasts as long as this object, and has to be over before the work is sent off.
class NamedWork {
public:
    NamedWork(SDL_GPUCommandBuffer* buffer, const char* name) : buffer_(buffer) { SDL_PushGPUDebugGroup(buffer, name); }
    ~NamedWork() { SDL_PopGPUDebugGroup(buffer_); }
    NamedWork(const NamedWork&) = delete;
    NamedWork& operator=(const NamedWork&) = delete;

private:
    SDL_GPUCommandBuffer* buffer_;
};
class RenderPass {
public:
    RenderPass(SDL_GPUCommandBuffer* buffer, const char* name, const SDL_GPUColorTargetInfo& target, const SDL_GPUDepthStencilTargetInfo* depth = nullptr)
        : RenderPass(buffer, name, std::span(&target, 1), depth) {}
    // Into several pictures of one size at once.
    RenderPass(SDL_GPUCommandBuffer* buffer, const char* name, std::span<const SDL_GPUColorTargetInfo> targets, const SDL_GPUDepthStencilTargetInfo* depth = nullptr)
        : work_(buffer, name), pass_(check(SDL_BeginGPURenderPass(buffer, targets.data(), static_cast<Uint32>(targets.size()), depth), "drawing on the graphics card")) {}
    // Only depths and no colours, for shadows.
    RenderPass(SDL_GPUCommandBuffer* buffer, const char* name, const SDL_GPUDepthStencilTargetInfo& depth)
        : work_(buffer, name), pass_(check(SDL_BeginGPURenderPass(buffer, nullptr, 0, &depth), "drawing on the graphics card")) {}
    ~RenderPass() { SDL_EndGPURenderPass(pass_); }
    RenderPass(const RenderPass&) = delete;
    RenderPass& operator=(const RenderPass&) = delete;
    SDL_GPURenderPass* get() const { return pass_; }

private:
    NamedWork work_;  // begins before the pass and ends after it
    SDL_GPURenderPass* pass_;
};
class CopyPass {
public:
    CopyPass(SDL_GPUCommandBuffer* buffer, const char* name) : work_(buffer, name), pass_(check(SDL_BeginGPUCopyPass(buffer), "copying on the graphics card")) {}
    ~CopyPass() { SDL_EndGPUCopyPass(pass_); }
    CopyPass(const CopyPass&) = delete;
    CopyPass& operator=(const CopyPass&) = delete;
    SDL_GPUCopyPass* get() const { return pass_; }

private:
    NamedWork work_;
    SDL_GPUCopyPass* pass_;
};
// Reckons, and writes into one buffer, all of which is written anew.
class ComputePass {
public:
    ComputePass(SDL_GPUCommandBuffer* buffer, const char* name, SDL_GPUBuffer* into) : work_(buffer, name) {
        SDL_GPUStorageBufferReadWriteBinding binding{};
        binding.buffer = into;
        binding.cycle = true;  // other memory, should the card still be drawing with what is there
        pass_ = check(SDL_BeginGPUComputePass(buffer, nullptr, 0, &binding, 1), "reckoning on the graphics card");
    }
    ~ComputePass() { SDL_EndGPUComputePass(pass_); }
    ComputePass(const ComputePass&) = delete;
    ComputePass& operator=(const ComputePass&) = delete;
    SDL_GPUComputePass* get() const { return pass_; }

private:
    NamedWork work_;
    SDL_GPUComputePass* pass_;
};
inline void blit(SDL_GPUCommandBuffer* buffer, const char* name, const SDL_GPUBlitInfo& info) {
    const NamedWork work(buffer, name);
    SDL_BlitGPUTexture(buffer, &info);
}

}  // namespace engine
