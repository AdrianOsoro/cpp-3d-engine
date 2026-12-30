if(NOT TARGET engine_card)
  return()
endif()
engine_test(shadow_edge_test ON_CARD LINK render)
