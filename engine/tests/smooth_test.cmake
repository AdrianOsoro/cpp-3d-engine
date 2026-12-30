if(NOT TARGET engine_card)
  return()
endif()
engine_test(smooth_test ON_CARD LINK render engine_measure)
