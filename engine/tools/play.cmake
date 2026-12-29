if(NOT TARGET engine_card)
  return()
endif()
engine_tool(play PROJECT_DIR LINK engine_card engine_replica)
# A game is written down and played again. Needs the regions that scripts/fly.sh makes, and a graphics card.
add_test(NAME engine_recorded COMMAND ${CMAKE_COMMAND} -DPLAY=$<TARGET_FILE:engine_play> -DCARD=$<TARGET_FILE:engine_card_test> -DREGIONS=${CMAKE_SOURCE_DIR}/build/city-regions
  -DLIST=${CMAKE_CURRENT_SOURCE_DIR}/tools/plays/recorded.txt -DFOLDER=${CMAKE_CURRENT_BINARY_DIR}/recorded -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/recorded.cmake)
set_tests_properties(engine_recorded PROPERTIES SKIP_REGULAR_EXPRESSION "skipped:" FAIL_REGULAR_EXPRESSION "${ENGINE_CHECKS_SPEAK}" ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")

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
  # What is true today, with the keys on the screen and a log open. Whoever saves a request lowers it. The second time with the
  # lines of F6 as well. 77: no graphics card.
  foreach(name play_requests play_requests_borders)
    set(files ${CMAKE_CURRENT_BINARY_DIR}/${name})
    if(name MATCHES "borders")
      set(borders --borders)
    endif()
    add_test(NAME engine_${name} COMMAND engine_play ${CMAKE_SOURCE_DIR}/build/city-regions --view 256 --settings ${files}.txt --logs ${files}_logs ${borders}
      --test 5,960,600 ${files}.png --most-requests 0.3)
    set_tests_properties(engine_${name} PROPERTIES SKIP_RETURN_CODE 77 FAIL_REGULAR_EXPRESSION "${ENGINE_CHECKS_SPEAK}"
      ENVIRONMENT "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/tests/leaks.supp")
  endforeach()
endif()
