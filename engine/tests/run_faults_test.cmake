if(NOT TARGET engine_app)
  return()
endif()
# Not by engine_test(), as in card_faults_test.cmake.
add_executable(engine_run_faults_test tests/run_faults_test.cpp)
target_link_libraries(engine_run_faults_test PRIVATE engine_app SDL3::SDL3)
include(${CMAKE_CURRENT_LIST_DIR}/refusing_card.cmake)
engine_refuse_card(engine_run_faults_test)
foreach(part once for_ever)
  add_test(NAME engine_run_faults_${part} COMMAND engine_run_faults_test ${part})
  set_tests_properties(engine_run_faults_${part} PROPERTIES SKIP_RETURN_CODE 77 FAIL_REGULAR_EXPRESSION "${ENGINE_CHECKS_SPEAK}"
    ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endforeach()
