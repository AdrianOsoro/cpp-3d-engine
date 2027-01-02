if(NOT TARGET engine_card)
  return()
endif()
engine_test(card_levels_test ON_CARD LINK engine_measure)
