# The game engine. The library `engine` stands on the standard library alone; `engine_replica` is the one bridge to the
# generator. tests/layers.cmake makes sure that it stays so in both directions.
find_package(Threads REQUIRED)

file(GLOB engine_sources CONFIGURE_DEPENDS base/*.cpp voxel/*.cpp change/*.cpp physics/*.cpp hands/*.cpp view/*.cpp draw/*.cpp menu/*.cpp)
add_library(engine ${engine_sources})
target_include_directories(engine PUBLIC ${CMAKE_SOURCE_DIR})  # so that every path begins with engine/
target_link_libraries(engine PUBLIC Threads::Threads)

add_library(engine_replica adapter/replica.cpp adapter/replica_feels.cpp adapter/replica_play.cpp adapter/replica_rules.cpp)
target_link_libraries(engine_replica PUBLIC engine generator render)

add_test(NAME engine_layers COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/layers.cmake)
add_test(NAME engine_named COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/named.cmake)

foreach(test base_test region_file_test mesh_test view_test flight_test flat_test menu_test auto_share_test cell_map_test physics_test walker_test hands_test player_state_test loaded_land_test change_test world_save_test land_changes_test)
  add_executable(engine_${test} tests/${test}.cpp)
  target_link_libraries(engine_${test} PRIVATE engine)
  add_test(NAME engine_${test} COMMAND engine_${test})
endforeach()

# By far the longest test, so its parts run side by side.
add_executable(engine_loading_test tests/loading_test.cpp)
target_link_libraries(engine_loading_test PRIVATE engine)
set(loading_parts drive slow_machine little_memory cover_and_seams edge_and_damage all_at_once threads slow_looks)
foreach(part ${loading_parts})
  add_test(NAME engine_loading_${part} COMMAND engine_loading_test ${part})
endforeach()
add_test(NAME engine_loading_complete COMMAND engine_loading_test complete ${loading_parts})

add_executable(engine_replica_test tests/replica_test.cpp)
target_link_libraries(engine_replica_test PRIVATE engine_replica real)
target_compile_definitions(engine_replica_test PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME engine_replica_test COMMAND engine_replica_test)

add_executable(engine_replica_play_test tests/replica_play_test.cpp)
target_link_libraries(engine_replica_play_test PRIVATE engine_replica)
add_test(NAME engine_replica_play_test COMMAND engine_replica_play_test)

add_executable(engine_replica_rules_test tests/replica_rules_test.cpp)
target_link_libraries(engine_replica_rules_test PRIVATE engine_replica)
add_test(NAME engine_replica_rules_test COMMAND engine_replica_rules_test)

add_executable(engine_row_pictures_test tests/row_pictures_test.cpp tools/row_pictures.cpp)
target_link_libraries(engine_row_pictures_test PRIVATE engine_replica)
target_compile_definitions(engine_row_pictures_test PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME engine_row_pictures_test COMMAND engine_row_pictures_test)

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
# Debug builds let Vulkan check every call. Its checks lie in a folder where Vulkan does not look, so it gets a description
# that names the full path. A release build knows nothing of all this.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  target_compile_definitions(engine_card PRIVATE ENGINE_DEBUG)
  set(checks ${ENGINE_PACKAGES}/lib64/libVkLayer_khronos_validation.so)
  set(described ${ENGINE_PACKAGES}/share/vulkan/explicit_layer.d/VkLayer_khronos_validation.json)
  if(EXISTS ${checks} AND EXISTS ${described})
    file(READ ${described} description)
    string(REPLACE "\"libVkLayer_khronos_validation.so\"" "\"${checks}\"" description "${description}")
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/vulkan_checks/VkLayer_khronos_validation.json "${description}")
    target_compile_definitions(engine_card PRIVATE ENGINE_CHECKS_DESCRIBED="${CMAKE_CURRENT_BINARY_DIR}/vulkan_checks" ENGINE_CHECKS_NEED="${ENGINE_PACKAGES}/lib64")
    set(ENGINE_HAS_CHECKS ON)
  else()
    message(STATUS "engine: no checks by Vulkan in this debug build. scripts/get-engine-packages.sh --checks fetches them")
  endif()
endif()
# A test fails when Vulkan's checks have anything to say, whatever it is.
set(ENGINE_CHECKS_SPEAK "Validation (Error|Warning|Performance|Information)|VUID-|UNASSIGNED-|SYNC-HAZARD")

foreach(test card_test window_test)
  add_executable(engine_${test} tests/${test}.cpp)
  target_link_libraries(engine_${test} PRIVATE engine_card render SDL3::SDL3)
  add_test(NAME engine_${test} COMMAND engine_${test})
  set_tests_properties(engine_${test} PROPERTIES SKIP_RETURN_CODE 77 FAIL_REGULAR_EXPRESSION "${ENGINE_CHECKS_SPEAK}" ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endforeach()
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  # What is forgiven must be the driver's alone: a leak of our own has to appear in the report.
  add_test(NAME engine_leaks_are_noticed COMMAND engine_card_test leak)
  set_tests_properties(engine_leaks_are_noticed PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" PASS_REGULAR_EXPRESSION "forget_on_purpose"
    ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endif()
if(ENGINE_HAS_CHECKS)
  # The checks have to be on, and have to know our names: a fault on purpose is reported with the name of the buffer.
  add_test(NAME engine_faults_are_noticed COMMAND engine_card_test fault)
  set_tests_properties(engine_faults_are_noticed PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" PASS_REGULAR_EXPRESSION "VUID-vkCmdCopyBuffer.*a buffer too small"
    ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endif()

foreach(tool play card_bench change_bench)
  add_executable(engine_${tool} tools/${tool}.cpp)
  target_link_libraries(engine_${tool} PRIVATE engine_card engine_replica)
  target_compile_definitions(engine_${tool} PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")
endforeach()
target_sources(engine_play PRIVATE tools/play_list.cpp tools/row_pictures.cpp)

# The whole game by written lists. story: a new world, a stair, a door, saving, and all still there after a new start. trouble:
# something goes wrong in the middle of the game, and nothing is lost. They need the regions that scripts/fly.sh makes, and a graphics card.
foreach(story story:first_evening:next_day trouble:trouble:after_trouble)
  string(REPLACE ":" ";" story ${story})
  list(POP_FRONT story name first second)
  add_test(NAME engine_${name} COMMAND ${CMAKE_COMMAND} -DPLAY=$<TARGET_FILE:engine_play> -DREGIONS=${CMAKE_SOURCE_DIR}/build/city -DLISTS=${CMAKE_CURRENT_SOURCE_DIR}/tools/plays
    -DFIRST=${first} -DSECOND=${second} -DFOLDER=${CMAKE_CURRENT_BINARY_DIR}/${name} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/story.cmake)
  set_tests_properties(engine_${name} PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" FAIL_REGULAR_EXPRESSION "${ENGINE_CHECKS_SPEAK}" ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endforeach()
