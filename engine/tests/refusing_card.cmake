# Lets the program refuse what the engine asks of SDL: tests/refusing_card.hpp. The functions here are the ones that it stands before.
function(engine_refuse_card program)
  foreach(function InitSubSystem CreateGPUDeviceWithProperties CreateWindow ClaimWindowForGPUDevice CreateProperties CreateGPUBuffer CreateGPUTexture CreateGPUTransferBuffer CreateGPUShader
          CreateGPUSampler CreateGPUGraphicsPipeline CreateGPUComputePipeline BeginGPUComputePass MapGPUTransferBuffer AcquireGPUCommandBuffer BeginGPURenderPass BeginGPUCopyPass WaitAndAcquireGPUSwapchainTexture
          SubmitGPUCommandBuffer SubmitGPUCommandBufferAndAcquireFence WaitForGPUIdle WaitForGPUFences GPUTextureSupportsSampleCount GPUTextureSupportsFormat)
    target_link_options(${program} PRIVATE -Wl,--wrap=SDL_${function})
  endforeach()
endfunction()
