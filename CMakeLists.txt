cmake_minimum_required(VERSION 3.28)
project(mc_world LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()
add_compile_options(-Wall -Wextra -Wpedantic -Wconversion -Wshadow)
add_compile_options("$<$<CONFIG:Debug>:-fsanitize=address,undefined;-fno-sanitize-recover=all>")
add_link_options("$<$<CONFIG:Debug>:-fsanitize=address,undefined>")

add_library(net src/net/wire.cpp src/net/bridge.cpp)
target_include_directories(net PUBLIC src)

add_executable(set_block src/net/set_block.cpp)
target_link_libraries(set_block PRIVATE net)

enable_testing()
add_executable(wire_test tests/wire_test.cpp)
target_link_libraries(wire_test PRIVATE net)
add_test(NAME wire COMMAND wire_test)
