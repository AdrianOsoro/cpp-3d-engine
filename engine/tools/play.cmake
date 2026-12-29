if(NOT TARGET engine_card)
  return()
endif()
engine_tool(play PROJECT_DIR LINK engine_card engine_replica)

# The number stands on the screen with F3, and a --test says at its end where the memory was asked for.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(count_heap ON)
else()
  set(count_heap OFF)
endif()
option(ENGINE_COUNT_HEAP "The game counts how often its frames ask the heap for memory (engine/measure)" ${count_heap})
if(ENGINE_COUNT_HEAP)
  target_link_libraries(engine_play PRIVATE engine_measure)
  target_compile_definitions(engine_play PRIVATE ENGINE_COUNT_HEAP=1)
  # What is true today, with the keys on the screen. Whoever saves a request lowers it. 77: no graphics card.
  add_test(NAME engine_play_requests COMMAND engine_play ${CMAKE_SOURCE_DIR}/build/city-regions --view 256 --settings ${CMAKE_CURRENT_BINARY_DIR}/play_requests.txt
    --test 5,960,600 ${CMAKE_CURRENT_BINARY_DIR}/play_requests.png --most-requests 0.5)
  set_tests_properties(engine_play_requests PROPERTIES SKIP_RETURN_CODE 77 FAIL_REGULAR_EXPRESSION "${ENGINE_CHECKS_SPEAK}"
    ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
endif()
