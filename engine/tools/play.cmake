if(NOT TARGET engine_card)
  return()
endif()
engine_tool(play PROJECT_DIR LINK engine_card engine_replica)
# A game is written down and played again. Needs the regions that scripts/fly.sh makes, and a graphics card.
add_test(NAME engine_recorded COMMAND ${CMAKE_COMMAND} -DPLAY=$<TARGET_FILE:engine_play> -DCARD=$<TARGET_FILE:engine_card_test> -DREGIONS=${CMAKE_SOURCE_DIR}/build/city-regions
  -DLIST=${CMAKE_CURRENT_SOURCE_DIR}/tools/plays/recorded.txt -DFOLDER=${CMAKE_CURRENT_BINARY_DIR}/recorded -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/recorded.cmake)
set_tests_properties(engine_recorded PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" FAIL_REGULAR_EXPRESSION "${ENGINE_CHECKS_SPEAK}" ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
