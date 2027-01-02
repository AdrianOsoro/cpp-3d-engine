# What a renderer or a store cannot do it has to say: no call of these interfaces has a body of its own, for who forgot one would draw less in silence.
# Run as a test: cmake -DROOT=... -P pure_calls.cmake
# Painter still has such calls; it goes when nobody draws with it any more.
cmake_minimum_required(VERSION 3.28)

# Every virtual call in `path` that is not pure, a destructor apart, goes to `result`, and how many calls there are to `count`.
function(find_bodies path result count)
  file(READ ${path} text)
  string(REGEX REPLACE "//[^\n]*" "" text "${text}")
  string(REPLACE ";" "@" text "${text}")
  string(REGEX MATCHALL "virtual[^@{]*[@{]" calls "${text}")
  list(FILTER calls EXCLUDE REGEX "^virtual ~[A-Za-z]+\\(\\) = default@$")
  list(LENGTH calls many)
  list(FILTER calls EXCLUDE REGEX "= 0@$")
  set(${result} "${calls}" PARENT_SCOPE)
  set(${count} ${many} PARENT_SCOPE)
endfunction()

foreach(header render/renderer cells/cell_store)
  find_bodies(${ROOT}/engine/${header}.hpp bodies many)
  if(many LESS 5)
    message(FATAL_ERROR "only ${many} calls in ${header}.hpp: the check would prove nothing")
  endif()
  if(bodies)
    message(FATAL_ERROR "engine/${header}.hpp has calls that are not pure: ${bodies}")
  endif()
endforeach()

set(planted ${CMAKE_CURRENT_BINARY_DIR}/planted_calls.hpp)
file(WRITE ${planted} "virtual ~A() = default;\nvirtual void a() = 0;  // {}\nvirtual void b(int) {}\nvirtual int c()\n    const;\n")
find_bodies(${planted} bodies many)
file(REMOVE ${planted})
list(LENGTH bodies found)
if(NOT many EQUAL 3 OR NOT found EQUAL 2)
  message(FATAL_ERROR "the check does not notice a call with a body")
endif()
