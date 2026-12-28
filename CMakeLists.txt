cmake_minimum_required(VERSION 3.28)
project(mc_world LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra -Wpedantic -Wconversion -Wshadow)
# Tuned for this CPU. Fused multiply-add stays off so a seed gives the same city on every machine.
add_compile_options("$<$<CONFIG:Release>:-O3;-march=native;-ffp-contract=off>")
add_compile_options("$<$<CONFIG:Debug>:-O1;-ffp-contract=off;-fno-omit-frame-pointer;-fsanitize=address,undefined;-fno-sanitize-recover=all>")
add_link_options("$<$<CONFIG:Debug>:-fsanitize=address,undefined>")

add_library(core INTERFACE)
target_include_directories(core INTERFACE src)

add_library(net src/net/wire.cpp src/net/bridge.cpp src/net/send_grid.cpp src/net/life_bridge.cpp)
target_link_libraries(net PUBLIC core)

find_package(ZLIB REQUIRED)
add_library(render src/render/looks.cpp src/render/render.cpp)
target_link_libraries(render PUBLIC core PRIVATE ZLIB::ZLIB)

file(GLOB generator_sources CONFIGURE_DEPENDS
  src/core/*.cpp src/terrain/*.cpp src/city/*.cpp src/building/*.cpp src/landmarks/*.cpp src/detail/*.cpp src/validate/*.cpp src/country/*.cpp src/metro/*.cpp)
add_library(generator ${generator_sources})
target_link_libraries(generator PUBLIC core)

# What moves in the world. It knows nothing about the network.
file(GLOB life_sources CONFIGURE_DEPENDS src/life/*.cpp)
add_library(life ${life_sources})
target_link_libraries(life PUBLIC generator)

add_executable(look_at_vehicles src/app/look_at_vehicles.cpp)
target_link_libraries(look_at_vehicles PRIVATE life render)
target_compile_definitions(look_at_vehicles PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")

add_executable(city src/app/city.cpp src/app/explore.cpp src/app/live.cpp src/app/region_build.cpp)
target_include_directories(city PRIVATE src)
target_link_libraries(city PRIVATE generator life render net)
target_compile_definitions(city PRIVATE PROJECT_DIR="${CMAKE_SOURCE_DIR}")

foreach(app set_block test_shape)
  add_executable(${app} src/app/${app}.cpp)
  target_link_libraries(${app} PRIVATE net)
endforeach()

add_executable(test_life src/app/test_life.cpp)
target_link_libraries(test_life PRIVATE life net)

enable_testing()
foreach(test wire_test grid_test)
  add_executable(${test} tests/${test}.cpp)
  target_link_libraries(${test} PRIVATE net)
  add_test(NAME ${test} COMMAND ${test})
endforeach()
add_executable(world_test tests/world_test.cpp)
target_link_libraries(world_test PRIVATE generator)
add_test(NAME world_test COMMAND world_test)
add_executable(life_test tests/life_test.cpp)
target_link_libraries(life_test PRIVATE life)
add_test(NAME life_test COMMAND life_test)
add_executable(arrival_test tests/arrival_test.cpp)
target_link_libraries(arrival_test PRIVATE generator)
add_test(NAME arrival_test COMMAND arrival_test)
add_executable(still_world_test tests/still_world_test.cpp)
target_link_libraries(still_world_test PRIVATE generator)
add_test(NAME still_world_test COMMAND still_world_test)
add_executable(life_ground_test tests/life_ground_test.cpp)
target_link_libraries(life_ground_test PRIVATE life)
add_test(NAME life_ground_test COMMAND life_ground_test)
