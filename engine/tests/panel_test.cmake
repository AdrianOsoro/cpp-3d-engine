if(NOT TARGET engine_panel)
  return()
endif()
engine_test(panel_test ON_CARD LINK engine_panel)
