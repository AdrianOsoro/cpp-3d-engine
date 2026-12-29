if(NOT TARGET engine_card)
  return()
endif()
engine_test(debug_picture_test ON_CARD LINK render)
