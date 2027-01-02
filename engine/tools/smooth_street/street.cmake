# The street as shapes and materials, without a card, for the program and its tests; and beside it what cuts the street out of the map's files.
if(NOT TARGET engine_street)
  file(GLOB street_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/*.cpp)
  add_library(engine_street ${street_sources})
  target_link_libraries(engine_street PUBLIC engine_render)
  file(GLOB street_cut_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/cut/*.cpp)
  add_library(engine_street_cut ${street_cut_sources})
  target_link_libraries(engine_street_cut PUBLIC engine_street PRIVATE real)
endif()
