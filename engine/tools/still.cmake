# The slow pictures: needs no card, but the scenes of the lab, the reader of models and the writer of PNG.
include(${CMAKE_CURRENT_LIST_DIR}/lab/scenes.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/view_model/viewer.cmake)
add_executable(engine_still ${CMAKE_CURRENT_LIST_DIR}/still.cpp)
target_link_libraries(engine_still PRIVATE engine_lab_scenes engine_viewer engine_still_cells render)
