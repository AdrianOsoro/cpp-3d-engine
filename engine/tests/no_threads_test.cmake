if(NOT TARGET engine_app)
  return()
endif()
engine_test(no_threads_test ON_CARD LINK engine_app)
