if(NOT TARGET engine_app)
  return()
endif()
engine_test(record_card_test ON_CARD LINK engine_app)
