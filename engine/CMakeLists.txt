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
set(loading_parts drive slow_machine little_memory cover_and_seams edge_and_damage all_at_once threads slow_looks)
foreach(part ${loading_parts})
  add_test(NAME engine_loading_${part} COMMAND engine_loading_test ${part})
endforeach()
add_test(NAME engine_loading_complete COMMAND engine_loading_test complete ${loading_parts})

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
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  # What is forgiven must be the driver's alone: a leak of our own has to appear in the report.
  add_test(NAME engine_leaks_are_noticed COMMAND engine_card_test leak)
  set_tests_properties(engine_leaks_are_noticed PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" PASS_REGULAR_EXPRESSION "forget_on_purpose"
    ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endif()

foreach(tool play card_bench)
  add_executable(engine_${tool} tools/${tool}.cpp)
  target_link_libraries(engine_${tool} PRIVATE engine_card engine_replica)
  if(NOT MC_PACKAGE OR NOT tool STREQUAL "play")
    target_compile_definitions(engine_${tool} PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")
  endif()
endforeach()
if(MC_PACKAGE)
  # What others get. It asks where it lies itself, since no path of this computer means anything there.
  target_compile_options(engine_play PRIVATE -include ${CMAKE_CURRENT_SOURCE_DIR}/package/program_folder.hpp)
  target_compile_definitions(engine_play PRIVATE PROJECT_DIR=engine::package::program_folder\(\))
  # The check of the processor must itself run on every processor. Options of a file come last, so this -march wins.
  target_sources(engine_play PRIVATE package/processor_check.cpp)
  set_source_files_properties(package/processor_check.cpp PROPERTIES COMPILE_OPTIONS "-march=x86-64")
  set_target_properties(engine_play PROPERTIES INSTALL_RPATH "$ORIGIN")
  install(TARGETS engine_play RUNTIME DESTINATION . COMPONENT play)
endif()
