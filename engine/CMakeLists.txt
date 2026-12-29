# The game engine. The library `engine` stands on the standard library alone; `engine_replica` is the one bridge to the
# generator. tests/layers.cmake makes sure that it stays so in both directions.
find_package(Threads REQUIRED)

file(GLOB engine_sources CONFIGURE_DEPENDS base/*.cpp voxel/*.cpp physics/*.cpp view/*.cpp draw/*.cpp)
add_library(engine ${engine_sources})
target_include_directories(engine PUBLIC ${CMAKE_SOURCE_DIR})  # so that every path begins with engine/
target_link_libraries(engine PUBLIC Threads::Threads)

add_library(engine_replica adapter/replica.cpp adapter/replica_feels.cpp)
target_link_libraries(engine_replica PUBLIC engine generator render)

add_test(NAME engine_layers COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/layers.cmake)

foreach(test base_test region_file_test mesh_test view_test flight_test auto_share_test cell_map_test physics_test walker_test loaded_land_test)
  add_executable(engine_${test} tests/${test}.cpp)
  target_link_libraries(engine_${test} PRIVATE engine)
  add_test(NAME engine_${test} COMMAND engine_${test})
endforeach()

# By far the longest test, so its parts run side by side.
add_executable(engine_loading_test tests/loading_test.cpp)
target_link_libraries(engine_loading_test PRIVATE engine)
set(loading_parts drive slow_machine little_memory_standing little_memory_driving cover_and_seams edge_and_damage all_at_once threads slow_looks)
foreach(part ${loading_parts})
  add_test(NAME engine_loading_${part} COMMAND engine_loading_test ${part})
endforeach()
# These two take longest, so they begin first when several run at once. The numbers only say the order.
set_tests_properties(engine_loading_little_memory_driving PROPERTIES COST 1000)
set_tests_properties(engine_loading_drive PROPERTIES COST 500)
add_test(NAME engine_loading_complete COMMAND engine_loading_test complete ${loading_parts})

# Files as the replica reads them, so this one needs src/ too, but no map: it makes its own small regions.
add_executable(engine_broken_files_test tests/broken_files_test.cpp)
target_link_libraries(engine_broken_files_test PRIVATE engine_replica)
target_compile_definitions(engine_broken_files_test PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")
set(broken_files_parts fuzz one_bad_region taken_away colours exchanged refused_memory full_painter)
foreach(part ${broken_files_parts})
  add_test(NAME engine_broken_files_${part} COMMAND engine_broken_files_test ${part})
endforeach()
add_test(NAME engine_broken_files_complete COMMAND engine_broken_files_test complete ${broken_files_parts})

# Everything so far needs neither the map nor a graphics card. Continuous integration builds the target
# engine_tests and runs the tests with this label: ctest -L engine_alone
add_custom_target(engine_tests)
get_property(alone DIRECTORY PROPERTY TESTS)
set_tests_properties(${alone} PROPERTIES LABELS engine_alone)
get_property(programs DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
list(FILTER programs INCLUDE REGEX "^engine_.*_test$")
add_dependencies(engine_tests ${programs})

add_executable(engine_replica_test tests/replica_test.cpp)
target_link_libraries(engine_replica_test PRIVATE engine_replica real)
target_compile_definitions(engine_replica_test PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME engine_replica_test COMMAND engine_replica_test)

# engine_export makes region files from the map, the others only read those files.
add_executable(engine_export tools/export.cpp)
target_link_libraries(engine_export PRIVATE engine_replica real)
foreach(tool bench look anatomy drive walk walk_bench)
  add_executable(engine_${tool} tools/${tool}.cpp)
  target_link_libraries(engine_${tool} PRIVATE engine_replica)
  target_compile_definitions(engine_${tool} PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")
endforeach()

# The window and the graphics card need SDL3 and the shader compiler glslc: from the system, or unpacked by
# scripts/get-engine-packages.sh. Without them everything above is still built.
set(ENGINE_PACKAGES ${CMAKE_SOURCE_DIR}/build/packages/root/usr CACHE PATH "Where get-engine-packages.sh has unpacked SDL3 and glslc")
find_package(SDL3 CONFIG QUIET HINTS ${ENGINE_PACKAGES})
find_program(ENGINE_GLSLC glslc HINTS ${ENGINE_PACKAGES}/bin)
if(NOT SDL3_FOUND OR NOT ENGINE_GLSLC)
  message(STATUS "engine: no window, because SDL3 or glslc is missing. scripts/get-engine-packages.sh fetches both")
  return()
endif()

set(shaders "")
file(GLOB shader_parts CONFIGURE_DEPENDS card/shaders/*.glsl card/fsr1/*.h)
file(GLOB shader_sources CONFIGURE_DEPENDS card/shaders/*.vert card/shaders/*.frag)
foreach(source ${shader_sources})
  get_filename_component(name ${source} NAME)
  set(made ${CMAKE_CURRENT_BINARY_DIR}/shaders/${name}.inc)
  # Numbers to #include, so that a program needs no files beside it.
  add_custom_command(OUTPUT ${made} COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/shaders
    COMMAND ${ENGINE_GLSLC} -O -Werror -mfmt=c -I ${CMAKE_CURRENT_SOURCE_DIR}/card/fsr1 -o ${made} ${source}
    DEPENDS ${source} ${shader_parts} VERBATIM)
  list(APPEND shaders ${made})
endforeach()
file(GLOB card_sources CONFIGURE_DEPENDS card/*.cpp)
add_library(engine_card ${card_sources} ${shaders})
target_include_directories(engine_card PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/shaders)
target_link_libraries(engine_card PUBLIC engine PRIVATE SDL3::SDL3)

foreach(test card_test window_test)
  add_executable(engine_${test} tests/${test}.cpp)
  target_link_libraries(engine_${test} PRIVATE engine_card render SDL3::SDL3)
  add_test(NAME engine_${test} COMMAND engine_${test})
  set_tests_properties(engine_${test} PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endforeach()
add_executable(engine_card_faults_test tests/card_faults_test.cpp)
target_link_libraries(engine_card_faults_test PRIVATE engine_card SDL3::SDL3)
# The test stands between the engine and these, so that they can fail.
foreach(function InitSubSystem CreateGPUDevice CreateWindow ClaimWindowForGPUDevice CreateGPUBuffer CreateGPUTexture CreateGPUTransferBuffer CreateGPUShader CreateGPUSampler
        CreateGPUGraphicsPipeline MapGPUTransferBuffer AcquireGPUCommandBuffer WaitAndAcquireGPUSwapchainTexture SubmitGPUCommandBuffer SubmitGPUCommandBufferAndAcquireFence
        WaitForGPUIdle WaitForGPUFences)
  target_link_options(engine_card_faults_test PRIVATE -Wl,--wrap=SDL_${function})
endforeach()
foreach(part nowhere sizes refusals)
  add_test(NAME engine_card_faults_${part} COMMAND engine_card_faults_test ${part})
  set_tests_properties(engine_card_faults_${part} PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endforeach()
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  # What is forgiven must be the driver's alone: a leak of our own has to appear in the report.
  add_test(NAME engine_leaks_are_noticed COMMAND engine_card_test leak)
  set_tests_properties(engine_leaks_are_noticed PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" PASS_REGULAR_EXPRESSION "forget_on_purpose"
    ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endif()

foreach(tool play card_bench)
  add_executable(engine_${tool} tools/${tool}.cpp)
  target_link_libraries(engine_${tool} PRIVATE engine_card engine_replica)
  target_compile_definitions(engine_${tool} PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")
endforeach()
