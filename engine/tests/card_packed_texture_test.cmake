if(NOT TARGET engine_card)
  return()
endif()
# Not by engine_test(), see card_faults_test.cmake.
add_executable(engine_card_packed_texture_test tests/card_packed_texture_test.cpp)
target_link_libraries(engine_card_packed_texture_test PRIVATE engine_card SDL3::SDL3)
include(${CMAKE_CURRENT_LIST_DIR}/refusing_card.cmake)
engine_refuse_card(engine_card_packed_texture_test)
add_test(NAME engine_card_packed_texture_test COMMAND engine_card_packed_texture_test)
set_tests_properties(engine_card_packed_texture_test PROPERTIES SKIP_RETURN_CODE 77 FAIL_REGULAR_EXPRESSION "${ENGINE_CHECKS_SPEAK}"
  ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
