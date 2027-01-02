if(NOT TARGET engine_card)
  return()
endif()
engine_test(card_box_shapes_test ON_CARD LINK render)
