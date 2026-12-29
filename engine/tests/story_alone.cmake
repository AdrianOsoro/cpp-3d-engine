# Two of these tests in one folder would delete each other's world in the middle of the game. The second has to say so and stop.
file(LOCK ${FOLDER}.lock GUARD PROCESS TIMEOUT 0)
execute_process(COMMAND ${CMAKE_COMMAND} -DFOLDER=${FOLDER} -P ${CMAKE_CURRENT_LIST_DIR}/story.cmake RESULT_VARIABLE result ERROR_VARIABLE errors OUTPUT_QUIET)
if(result EQUAL 0 OR NOT errors MATCHES "is in use")
  message(FATAL_ERROR "it went on beside another one: ${result} ${errors}")
endif()
