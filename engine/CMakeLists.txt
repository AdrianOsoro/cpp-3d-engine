# The game engine. The library `engine` stands on the standard library alone; `engine_replica` is the one bridge to the
# generator. tests/layers.cmake makes sure that it stays so in both directions.
find_package(Threads REQUIRED)

file(GLOB engine_sources CONFIGURE_DEPENDS base/*.cpp voxel/*.cpp things/*.cpp change/*.cpp view/*.cpp draw/*.cpp)
add_library(engine ${engine_sources})
target_include_directories(engine PUBLIC ${CMAKE_SOURCE_DIR})  # so that every path begins with engine/
target_link_libraries(engine PUBLIC Threads::Threads)

add_library(engine_replica adapter/replica.cpp)
target_link_libraries(engine_replica PUBLIC engine generator render)

add_test(NAME engine_layers COMMAND ${CMAKE_COMMAND} -DROOT=${CMAKE_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/layers.cmake)

foreach(test base_test region_file_test mesh_test view_test)
  add_executable(engine_${test} tests/${test}.cpp)
  target_link_libraries(engine_${test} PRIVATE engine)
  add_test(NAME engine_${test} COMMAND engine_${test})
endforeach()

add_executable(engine_replica_test tests/replica_test.cpp)
target_link_libraries(engine_replica_test PRIVATE engine_replica real)
target_compile_definitions(engine_replica_test PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME engine_replica_test COMMAND engine_replica_test)

# engine_export makes region files from the map, the others only read those files.
add_executable(engine_export tools/export.cpp)
target_link_libraries(engine_export PRIVATE engine_replica real)
foreach(tool bench look anatomy)
  add_executable(engine_${tool} tools/${tool}.cpp)
  target_link_libraries(engine_${tool} PRIVATE engine_replica)
  target_compile_definitions(engine_${tool} PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")
endforeach()

# Things that move, and changes to the world.
foreach(test things_test model_test)
  add_executable(engine_${test} tests/${test}.cpp)
  target_link_libraries(engine_${test} PRIVATE engine)
  add_test(NAME engine_${test} COMMAND engine_${test})
endforeach()
add_executable(engine_things_bench tools/things_bench.cpp)
target_link_libraries(engine_things_bench PRIVATE engine)
