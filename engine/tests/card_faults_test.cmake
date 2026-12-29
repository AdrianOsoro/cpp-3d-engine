if(NOT TARGET engine_card)
  return()
endif()
# Not by engine_test(): the test stands between the engine and SDL, and the other programs that draw are also run without words.
add_executable(engine_card_faults_test tests/card_faults_test.cpp)
target_link_libraries(engine_card_faults_test PRIVATE engine_card SDL3::SDL3)
# So that these can fail.
foreach(function InitSubSystem CreateGPUDevice CreateWindow ClaimWindowForGPUDevice CreateProperties CreateGPUBuffer CreateGPUTexture CreateGPUTransferBuffer CreateGPUShader
        CreateGPUSampler CreateGPUGraphicsPipeline MapGPUTransferBuffer AcquireGPUCommandBuffer BeginGPURenderPass BeginGPUCopyPass WaitAndAcquireGPUSwapchainTexture
        SubmitGPUCommandBuffer SubmitGPUCommandBufferAndAcquireFence WaitForGPUIdle WaitForGPUFences)
  target_link_options(engine_card_faults_test PRIVATE -Wl,--wrap=SDL_${function})
endforeach()
foreach(part nowhere sizes full once_1 once_2 once_3 for_ever watch)
  add_test(NAME engine_card_faults_${part} COMMAND engine_card_faults_test ${part})
  set_tests_properties(engine_card_faults_${part} PROPERTIES SKIP_RETURN_CODE 77 FAIL_REGULAR_EXPRESSION "${ENGINE_CHECKS_SPEAK}"
    ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endforeach()
