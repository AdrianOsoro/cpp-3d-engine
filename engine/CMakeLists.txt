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

# One to a line and in order, so that two branches that each add a test do not collide.
foreach(test
  auto_share_test
  base_test
  cell_map_test
  change_test
  disk_order_test
  errands_test
  flat_test
  flight_test
  frame_pace_test
  hands_test
  killed_save_test
  loaded_land_test
  menu_test
  mesh_test
  physics_test
  player_state_test
  region_file_test
  save_steps_test
  view_test
  walker_test
  world_save_test
)
  add_executable(engine_${test} tests/${test}.cpp)
  target_link_libraries(engine_${test} PRIVATE engine)
  add_test(NAME engine_${test} COMMAND engine_${test})
endforeach()

if(CMAKE_BUILD_TYPE STREQUAL "Threads")
  add_test(NAME engine_races_are_noticed COMMAND engine_errands_test race)
  set_tests_properties(engine_races_are_noticed PROPERTIES PASS_REGULAR_EXPRESSION "data race.*race_on_purpose")
endif()

# Counts what each thread asks of the heap, in those programs alone that link it: its new and delete take the place of the
# usual ones. An object library, or the linker would leave out what nobody calls by name. std::stacktrace is in stdc++exp, a part
# of GCC's standard library.
foreach(library engine_measure engine_measure_refusing)  # the second can also refuse memory, for tests: measure/heap_refuse.hpp
  add_library(${library} OBJECT measure/heap_count.cpp measure/heap_places.cpp measure/symbols.cpp)
  target_include_directories(${library} PUBLIC ${CMAKE_SOURCE_DIR})
  target_link_libraries(${library} PUBLIC stdc++exp)
endforeach()
target_compile_definitions(engine_measure_refusing PRIVATE ENGINE_HEAP_REFUSES)
foreach(test heap_count_test steady_frame_test)
  add_executable(engine_${test} tests/${test}.cpp)
  target_link_libraries(engine_${test} PRIVATE engine engine_measure)
  add_test(NAME engine_${test} COMMAND engine_${test})
endforeach()

# The longest tests: their parts run side by side, see tests/parts.hpp.
foreach(long "loading:drive slow_machine little_memory_standing little_memory_driving cover_and_seams edge_and_damage all_at_once threads slow_looks"
        "land_changes:one_change all_together like_loaded_anew like_loaded_anew_threads full_painter overfull_painter refused_memory fingerprint leaving")
  string(REGEX REPLACE ":.*" "" name "${long}")
  string(REGEX REPLACE "^[^:]*:" "" parts "${long}")
  separate_arguments(parts)
  add_executable(engine_${name}_test tests/${name}_test.cpp)
  target_link_libraries(engine_${name}_test PRIVATE engine)
  foreach(part ${parts})
    add_test(NAME engine_${name}_${part} COMMAND engine_${name}_test ${part})
  endforeach()
  add_test(NAME engine_${name}_complete COMMAND engine_${name}_test complete ${parts})
endforeach()
target_link_libraries(engine_land_changes_test PRIVATE engine_measure_refusing)
# These take longest, so they begin first when several run at once. The numbers only say the order.
set_tests_properties(engine_loading_little_memory_standing engine_loading_little_memory_driving PROPERTIES COST 1000)
set_tests_properties(engine_loading_drive engine_land_changes_like_loaded_anew engine_land_changes_like_loaded_anew_threads PROPERTIES COST 500)

# Files as the replica reads them, so this one needs src/ too, but no map: it makes its own small regions.
add_executable(engine_broken_files_test tests/broken_files_test.cpp)
target_link_libraries(engine_broken_files_test PRIVATE engine_replica engine_measure_refusing)
target_compile_definitions(engine_broken_files_test PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")
set(broken_files_parts fuzz one_bad_region taken_away changed_region colours exchanged refused_memory full_painter)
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

add_executable(engine_replica_play_test tests/replica_play_test.cpp)
target_link_libraries(engine_replica_play_test PRIVATE engine_replica)
add_test(NAME engine_replica_play_test COMMAND engine_replica_play_test)

add_executable(engine_replica_rules_test tests/replica_rules_test.cpp)
target_link_libraries(engine_replica_rules_test PRIVATE engine_replica)
add_test(NAME engine_replica_rules_test COMMAND engine_replica_rules_test)

add_executable(engine_row_pictures_test tests/row_pictures_test.cpp tools/row_pictures.cpp)
target_link_libraries(engine_row_pictures_test PRIVATE engine_replica engine_measure)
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

add_executable(engine_save_bench tools/save_bench.cpp)
target_link_libraries(engine_save_bench PRIVATE engine)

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
add_library(engine_names_heard MODULE tests/names_heard.cpp)
add_test(NAME engine_names_arrive COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_SOURCE_DIR} -DHEARD=$<TARGET_FILE:engine_names_heard> -DCARD=$<TARGET_FILE:engine_card_test>
  "-DPROGRAMS=$<TARGET_FILE:engine_card_test>;$<TARGET_FILE:engine_window_test>" -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/names_arrive.cmake)
set_tests_properties(engine_names_arrive PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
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

add_executable(engine_save_copy_bench tools/save_copy_bench.cpp)
target_link_libraries(engine_save_copy_bench PRIVATE engine)

foreach(tool play card_bench change_bench)
  add_executable(engine_${tool} tools/${tool}.cpp)
  target_link_libraries(engine_${tool} PRIVATE engine_card engine_replica)
  target_compile_definitions(engine_${tool} PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")
endforeach()
target_sources(engine_play PRIVATE tools/play_list.cpp tools/row_pictures.cpp)
# The number stands on the screen with F3, and a --test says at its end where the memory was asked for.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(count_heap ON)
else()
  set(count_heap OFF)
endif()
option(ENGINE_COUNT_HEAP "The game counts how often its frames ask the heap for memory (engine/measure)" ${count_heap})
if(ENGINE_COUNT_HEAP)
  target_link_libraries(engine_play PRIVATE engine_measure)
  target_compile_definitions(engine_play PRIVATE ENGINE_COUNT_HEAP=1)
  # What is true today, with the keys on the screen. Whoever saves a request lowers it. 77: no graphics card.
  add_test(NAME engine_play_requests COMMAND engine_play ${CMAKE_SOURCE_DIR}/build/city-regions --view 256 --settings ${CMAKE_CURRENT_BINARY_DIR}/play_requests.txt
    --test 5,960,600 ${CMAKE_CURRENT_BINARY_DIR}/play_requests.png --most-requests 0.5)
  set_tests_properties(engine_play_requests PROPERTIES SKIP_RETURN_CODE 77 FAIL_REGULAR_EXPRESSION "${ENGINE_CHECKS_SPEAK}"
    ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endif()

# The whole game by written lists. story: a new world, a stair, a door, saving, and all still there after a new start. trouble:
# something goes wrong in the middle of the game, and nothing is lost. They need the regions that scripts/fly.sh makes, and a graphics card.
foreach(story story:first_evening:next_day trouble:trouble:after_trouble)
  string(REPLACE ":" ";" story ${story})
  list(POP_FRONT story name first second)
  add_test(NAME engine_${name} COMMAND ${CMAKE_COMMAND} -DPLAY=$<TARGET_FILE:engine_play> -DCARD=$<TARGET_FILE:engine_card_test> -DREGIONS=${CMAKE_SOURCE_DIR}/build/city-regions -DLISTS=${CMAKE_CURRENT_SOURCE_DIR}/tools/plays
    -DFIRST=${first} -DSECOND=${second} -DFOLDER=${CMAKE_CURRENT_BINARY_DIR}/${name} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/story.cmake)
  set_tests_properties(engine_${name} PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" FAIL_REGULAR_EXPRESSION "${ENGINE_CHECKS_SPEAK}" ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endforeach()
