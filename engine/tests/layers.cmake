# Who may include what. Run as a test: cmake -DROOT=... -P layers.cmake
#   engine/base                      only itself: it knows no cells, blocks or cities
#   engine/voxel                     base and itself
#   engine/things, change            base, voxel and themselves, not each other
#   engine/view, platform, draw      other parts of engine/, but never the adapter
#   engine/adapter, tests, tools     everything
#   src, tests, plugin               nothing of engine/
function(find_strangers files allowed result)
  set(found "")
  foreach(file ${files})
    file(STRINGS ${file} lines REGEX "^[ \t]*#[ \t]*include[ \t]*\"")
    foreach(line ${lines})
      string(REGEX REPLACE "^[^\"]*\"([^\"]*)\".*$" "\\1" path "${line}")
      if(NOT path MATCHES "${allowed}")
        list(APPEND found "${file} includes ${path}")
      endif()
    endforeach()
  endforeach()
  set(${result} "${found}" PARENT_SCOPE)
endfunction()

function(files_in result)
  set(globs "")
  foreach(folder ${ARGN})
    list(APPEND globs ${folder}/*.cpp ${folder}/*.hpp)
  endforeach()
  file(GLOB_RECURSE files ${globs})
  set(${result} "${files}" PARENT_SCOPE)
endfunction()

set(failed "")
function(check allowed)
  files_in(files ${ARGN})
  if(NOT files)
    message(FATAL_ERROR "no files in ${ARGN}: the check would prove nothing")
  endif()
  find_strangers("${files}" "${allowed}" found)
  set(failed "${failed};${found}" PARENT_SCOPE)
endfunction()

check("^engine/base/" ${ROOT}/engine/base)
check("^engine/(base|voxel)/" ${ROOT}/engine/voxel)
check("^engine/(base|voxel|things)/" ${ROOT}/engine/things)
if(EXISTS ${ROOT}/engine/change)
  check("^engine/(base|voxel|change)/" ${ROOT}/engine/change)
endif()
foreach(part view platform draw)
  if(EXISTS ${ROOT}/engine/${part})
    check("^engine/(base|voxel|things|change|view|platform|draw)/" ${ROOT}/engine/${part})
  endif()
endforeach()
check("^([^e]|e[^n]|en[^g])" ${ROOT}/src ${ROOT}/tests)

# The check itself has to notice a stranger.
set(planted ${CMAKE_CURRENT_BINARY_DIR}/planted.hpp)
file(WRITE ${planted} "#pragma once\n  # include \"core/grid.hpp\"\n#include \"engine/base/ints.hpp\"\n")
find_strangers("${planted}" "^engine/base/" noticed)
file(REMOVE ${planted})
if(NOT noticed MATCHES "core/grid.hpp" OR noticed MATCHES "ints.hpp")
  message(FATAL_ERROR "the check does not notice a wrong include")
endif()

# The libraries say the same: engine links nothing of the generator.
file(READ ${ROOT}/engine/CMakeLists.txt engine_lists)
if(NOT engine_lists MATCHES "target_link_libraries\\(engine PUBLIC Threads::Threads\\)")
  message(FATAL_ERROR "the library engine links more than threads")
endif()

list(REMOVE_ITEM failed "")
if(failed)
  string(REPLACE ";" "\n  " failed "${failed}")
  message(FATAL_ERROR "wrong includes:\n  ${failed}")
endif()
