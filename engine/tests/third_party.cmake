# What others made is unchanged, has its licence, and stands in THIRD_PARTY.md with its version. Run as a test: cmake -DROOT=... -P third_party.cmake
# After an update on purpose: the number this test then complains of goes in here, the new version there.
cmake_minimum_required(VERSION 3.28)  # a script has to say so itself, or IN_LIST means nothing to it before CMake 4

set(copies  # folder | version | SHA-256 over those of its files, one after another in the order of their names
  "engine/card/fsr1|1.20210629|dc1419908b75244a063573c0dc730ad924b4f178c09ca4bc4daa78f60ce35914"
  "engine/panel/imgui|1.93.1|618db60c28e2efdc26b08920a20915eb6e79e09cedc4865279e0211ec4749fa3"
  "engine/tools/convert/cgltf|1.15|8b8535c95c6f3443aa85d0804d5af01e235f99f5f54ca52815306956f70adf2e"
  "engine/tools/convert/stb|2.34|7eda582a759f5c913aea82a0a8337b70349e07b9e25b192d4a65011cbe4364e4")

file(READ ${ROOT}/THIRD_PARTY.md told)
set(failed "")

set(folders "")
foreach(copy ${copies})
  string(REPLACE "|" ";" copy ${copy})
  list(GET copy 0 folder)
  list(GET copy 1 version)
  list(GET copy 2 must)
  list(APPEND folders ${folder})
  file(GLOB files ${ROOT}/${folder}/*)
  list(FILTER files EXCLUDE REGEX "README\\.md$")  # that one is ours
  list(SORT files)
  set(all "")
  set(licence FALSE)
  foreach(file ${files})
    file(SHA256 ${file} one)
    string(APPEND all ${one})
    if(file MATCHES "/(LICENSE|license\\.txt)$")
      set(licence TRUE)
    endif()
  endforeach()
  string(SHA256 all "${all}")
  if(NOT all STREQUAL must)
    string(APPEND failed "\n  ${folder} is not version ${version} as it was released: ${all}")
  endif()
  if(NOT licence)
    string(APPEND failed "\n  ${folder} has no licence")
  endif()
  string(FIND "${told}" "| ${version} |" row)
  string(FIND "${told}" "`${folder}`" where)
  if(row EQUAL -1 OR where EQUAL -1)
    string(APPEND failed "\n  THIRD_PARTY.md does not tell of ${folder}, version ${version}")
  endif()
endforeach()

# A licence in a folder of its own means that something came in from outside.
file(GLOB_RECURSE licences RELATIVE ${ROOT} ${ROOT}/engine/*LICENSE* ${ROOT}/engine/*icense.txt ${ROOT}/engine/*COPYING*)
foreach(licence ${licences})
  get_filename_component(folder ${licence} DIRECTORY)
  if(NOT folder IN_LIST folders)
    string(APPEND failed "\n  ${folder} has a licence, but no line in tests/third_party.cmake")
  endif()
endforeach()

file(STRINGS ${ROOT}/scripts/engine-packages.txt packages REGEX "^[^#]")
list(LENGTH packages many)
if(many LESS 3)
  message(FATAL_ERROR "scripts/engine-packages.txt names ${many} packages: the check would prove nothing")
endif()
foreach(package ${packages})
  if(NOT package MATCHES "^[^ ]+ [^ ]+ ([^ ]+) [^ ]+ [0-9a-f]+( checks)?$")
    string(APPEND failed "\n  not understood in scripts/engine-packages.txt: ${package}")
    continue()
  endif()
  set(version ${CMAKE_MATCH_1})
  string(FIND "${told}" "| ${version} |" row)
  if(row EQUAL -1)
    string(APPEND failed "\n  THIRD_PARTY.md does not tell of version ${version}: ${package}")
  endif()
endforeach()

if(failed)
  message(FATAL_ERROR "from others:${failed}")
endif()
