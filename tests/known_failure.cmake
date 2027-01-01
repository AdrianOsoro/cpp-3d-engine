# Runs a test that is known to fail, and says "KNOWN FAILURE" with the reason if it fails just as is known: ctest then lists it as skipped and not as failed,
# so that a new failure stands out. Everything else is a failure: another condition, other numbers, a crash, or that it passes, for then the mark has to go.
#   cmake -DSAYS=TEXT -DREASON=TEXT [-DMAY_PASS=ON] -P known_failure.cmake -- PROGRAM [ARGUMENTS]
# SAYS: a regular expression for all that the test printed. MAY_PASS: for a failure that depends on how fast regions are read, and so does not come each time.
# Nothing in the test itself changes, and it is run whole.
cmake_minimum_required(VERSION 3.28)
set(command "")
set(mine TRUE)
math(EXPR last "${CMAKE_ARGC} - 1")
foreach(i RANGE ${last})
  if(NOT mine)
    string(REPLACE ";" "\\;" word "${CMAKE_ARGV${i}}")  # one word, and no list
    list(APPEND command "${word}")
  elseif(CMAKE_ARGV${i} STREQUAL "--")
    set(mine FALSE)
  endif()
endforeach()
execute_process(COMMAND ${command} RESULT_VARIABLE result OUTPUT_VARIABLE said ERROR_VARIABLE complained)
message("${said}${complained}")
if(result EQUAL 77)
  message("SKIPPED by the test itself")
elseif(result EQUAL 0)
  if(NOT MAY_PASS)
    message(FATAL_ERROR "This test was known to fail and passes now. Take its mark off in CMakeLists.txt")
  endif()
  message("It passed this time; the failure that is known does not come each time")
elseif(result EQUAL 1 AND "${said}${complained}" MATCHES "${SAYS}")  # 1: a CHECK that was not true
  message("KNOWN FAILURE: ${REASON}")
else()
  message(FATAL_ERROR "It fails in another way than is known (${result}). Known is: ${REASON}")
endif()
