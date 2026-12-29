if(NOT TARGET engine_app)
  return()
endif()
engine_test(run_test ON_CARD LINK engine_app engine_measure)
