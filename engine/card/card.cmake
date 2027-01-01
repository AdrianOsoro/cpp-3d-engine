# The libraries engine_card_core and engine_card, if they can be built here. engine/CMakeLists.txt includes this file.
# The window and the graphics card need SDL3 and the shader compiler glslc: from the system, or unpacked by
# scripts/get-engine-packages.sh. Without them everything above is still built.
set(ENGINE_PACKAGES ${ENGINE_ROOT}/build/packages/root/usr CACHE PATH "Where get-engine-packages.sh has unpacked SDL3 and glslc")
find_package(SDL3 CONFIG QUIET HINTS ${ENGINE_PACKAGES})
find_program(ENGINE_GLSLC glslc HINTS ${ENGINE_PACKAGES}/bin)
if(NOT SDL3_FOUND OR NOT ENGINE_GLSLC)
  message(STATUS "engine: no window, because SDL3 or glslc is missing. scripts/get-engine-packages.sh fetches both")
  return()  # from this file, not from the engine's
endif()

set(shaders "")
file(GLOB shader_parts CONFIGURE_DEPENDS card/shaders/*.glsl card/fsr1/*.h)
file(GLOB shader_sources CONFIGURE_DEPENDS card/shaders/*.vert card/shaders/*.frag card/shaders/*.comp)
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
# The card for games of any kind: card_renderer.hpp, and all that CardPainter shares with it. It links nothing of engine/voxel.
set(card_of_cells card_painter cell_meshes sdl_window sdl_input)
list(JOIN card_of_cells "|" card_of_cells)
set(card_cell_sources ${card_sources})
list(FILTER card_cell_sources INCLUDE REGEX "/(${card_of_cells})\\.cpp$")
list(FILTER card_sources EXCLUDE REGEX "/(${card_of_cells})\\.cpp$")
add_library(engine_card_core ${card_sources} ${shaders})
target_include_directories(engine_card_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/shaders)
target_link_libraries(engine_card_core PUBLIC engine_render PRIVATE SDL3::SDL3)
# With the Painter for worlds made of cells, and the window.
add_library(engine_card ${card_cell_sources})
target_link_libraries(engine_card PUBLIC engine_card_core engine PRIVATE SDL3::SDL3)
# What a game links: it opens all of this and runs the main loop.
add_library(engine_app app/run.cpp)
target_link_libraries(engine_app PUBLIC engine_card)
# Debug builds let Vulkan check every call. Its checks lie in a folder where Vulkan does not look, so it gets a description
# that names the full path. A release build knows nothing of all this.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  target_compile_definitions(engine_card_core PRIVATE ENGINE_DEBUG)
  set(checks ${ENGINE_PACKAGES}/lib64/libVkLayer_khronos_validation.so)
  set(described ${ENGINE_PACKAGES}/share/vulkan/explicit_layer.d/VkLayer_khronos_validation.json)
  if(EXISTS ${checks} AND EXISTS ${described})
    file(READ ${described} description)
    string(REPLACE "\"libVkLayer_khronos_validation.so\"" "\"${checks}\"" description "${description}")
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/vulkan_checks/VkLayer_khronos_validation.json "${description}")
    target_compile_definitions(engine_card_core PRIVATE ENGINE_CHECKS_DESCRIBED="${CMAKE_CURRENT_BINARY_DIR}/vulkan_checks" ENGINE_CHECKS_NEED="${ENGINE_PACKAGES}/lib64")
    set(ENGINE_HAS_CHECKS ON)
  else()
    message(STATUS "engine: no checks by Vulkan in this debug build. scripts/get-engine-packages.sh --checks fetches them")
  endif()
endif()
# A test fails when Vulkan's checks have anything to say, whatever it is.
set(ENGINE_CHECKS_SPEAK "Validation (Error|Warning|Performance|Information)|VUID-|UNASSIGNED-|SYNC-HAZARD")
