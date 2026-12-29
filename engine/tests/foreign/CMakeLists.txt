# A game in a repository of its own, as small as it can be. foreign.cmake copies it to a folder outside of this repository and
# builds it there, in both ways in which a game can get the engine.
cmake_minimum_required(VERSION 3.28)
project(tiny_game LANGUAGES CXX)
if(ENGINE_FOLDER)
  add_subdirectory(${ENGINE_FOLDER} engine)
else()
  include(FetchContent)
  FetchContent_Declare(engine GIT_REPOSITORY ${ENGINE_REPOSITORY} GIT_TAG ${ENGINE_TAG} GIT_SHALLOW ON SOURCE_SUBDIR engine)
  FetchContent_MakeAvailable(engine)
endif()
add_executable(tiny_game main.cpp)
target_link_libraries(tiny_game PRIVATE engine_app)
