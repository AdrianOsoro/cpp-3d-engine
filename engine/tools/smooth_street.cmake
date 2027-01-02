# Draws with the card alone, through the renderer for snapshots. Only the reading of the map knows the city's library: what it cuts out is kept in a file of its own.
if(NOT TARGET engine_card_core OR NOT TARGET real)
  return()
endif()
include(${CMAKE_CURRENT_LIST_DIR}/smooth_street/street.cmake)
add_executable(engine_smooth_street ${CMAKE_CURRENT_LIST_DIR}/smooth_street.cpp)
target_link_libraries(engine_smooth_street PRIVATE engine_street engine_street_cut engine_viewer engine_card_core)
target_compile_definitions(engine_smooth_street PRIVATE PROJECT_DIR="${ENGINE_ROOT}")
