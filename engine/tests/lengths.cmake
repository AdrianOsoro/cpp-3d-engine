# No file of ours grows until it does several jobs. Run as a test: cmake -DROOT=... -P lengths.cmake
# A file that is too long is best split along its jobs, as view/world_loader*.cpp is. Where one is long and still does one job, it gets a
# line below with its reason and a limit of its own. Tests may be long, and files that others wrote stay as they came.
set(limit 500)  # lines. Most files have fewer than 300
set(longer
  "engine/rigid/world.cpp|700|one step of the physics, whose parts World::step() names in order. As separate files its innermost loops could be slower"
  "engine/tools/convert/gltf.cpp|600|one file format, read from its beginning to its end")

# The lines of `path` go to `result`. Counted by their ends: CMake's own lists stumble over ; and [ in the code.
function(count_lines path result)
  file(READ ${path} text)
  string(REGEX REPLACE "[^\n]+" "" ends "${text}")
  string(LENGTH "${ends}" lines)
  set(${result} ${lines} PARENT_SCOPE)
endfunction()

function(find_long files result)
  set(found "")
  foreach(file ${files})
    set(most ${limit})
    foreach(one ${longer})
      string(REPLACE "|" ";" one "${one}")
      list(GET one 0 path)
      if(file STREQUAL "${ROOT}/${path}")
        list(GET one 1 most)
      endif()
    endforeach()
    count_lines(${file} lines)
    if(lines GREATER most)
      list(APPEND found "${file} has ${lines} lines, and ${most} are allowed")
    endif()
  endforeach()
  set(${result} "${found}" PARENT_SCOPE)
endfunction()

set(globs "")
foreach(kind cpp hpp glsl vert frag)
  list(APPEND globs ${ROOT}/engine/*.${kind})
endforeach()
file(GLOB_RECURSE files ${globs})
list(FILTER files EXCLUDE REGEX "^${ROOT}/engine/(tests|panel/imgui|tools/convert/stb|tools/convert/cgltf|card/fsr1)/")
list(LENGTH files many)
if(many LESS 200)
  message(FATAL_ERROR "only ${many} files: the check would prove nothing")
endif()
find_long("${files}" failed)

# The check itself has to notice a file that is one line too long, and to let one pass that is just as long as allowed.
set(planted ${CMAKE_CURRENT_BINARY_DIR}/planted_long.cpp)
string(REPEAT "int a[2]; // ;\n" ${limit} text)
file(WRITE ${planted} "${text}")
find_long("${planted}" just)
file(APPEND ${planted} "\n")
find_long("${planted}" noticed)
file(REMOVE ${planted})
if(just OR NOT noticed)
  message(FATAL_ERROR "the check does not notice a file that is too long, or complains about one that is not")
endif()

if(failed)
  string(REPLACE ";" "\n  " failed "${failed}")
  message(FATAL_ERROR "too long:\n  ${failed}\nSplit it by its jobs, or give it a line in tests/lengths.cmake with a reason.")
endif()
