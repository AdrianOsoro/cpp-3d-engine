if(NOT TARGET engine_card)
  return()
endif()
engine_test(card_test ON_CARD LINK render)
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  # What is forgiven must be the driver's alone: a leak of our own has to appear in the report.
  add_test(NAME engine_leaks_are_noticed COMMAND engine_card_test leak)
  set_tests_properties(engine_leaks_are_noticed PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" PASS_REGULAR_EXPRESSION "forget_on_purpose"
    ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endif()
if(ENGINE_HAS_CHECKS)
  # The checks have to be on, and have to know our names: a fault on purpose is reported with the name of the buffer.
  add_test(NAME engine_faults_are_noticed COMMAND engine_card_test fault)
  set_tests_properties(engine_faults_are_noticed PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" PASS_REGULAR_EXPRESSION "VUID-vkCmdCopyBuffer.*a buffer too small"
    ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endif()
