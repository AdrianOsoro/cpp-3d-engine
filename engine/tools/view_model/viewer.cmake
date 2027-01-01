# What engine_view_model does besides card and window: a library, because the program and its tests both need it. Nothing in it has cells, see tests/layers.cmake.
if(NOT TARGET engine_viewer)
  include(${CMAKE_CURRENT_LIST_DIR}/../convert/convert.cmake)
  file(GLOB viewer_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/*.cpp)
  add_library(engine_viewer ${viewer_sources})
  target_link_libraries(engine_viewer PUBLIC engine_scene engine_render engine_gltf)
endif()
