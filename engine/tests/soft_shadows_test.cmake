if(NOT TARGET engine_card)
  return()
endif()
engine_test(soft_shadows_test ON_CARD LINK engine_still_core)
