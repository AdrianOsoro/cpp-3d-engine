# Writes a game down and plays it again: the same on the same land; other land is noticed, and a file that is cut off is played as
# far as it goes. That another wish is noticed too is tested in replay_test.cpp.
include(${CMAKE_CURRENT_LIST_DIR}/find_card.cmake)
if(NO_CARD)
  message("skipped: no graphics card")
  return()
endif()
if(NOT EXISTS ${REGIONS}/0_-1.vox)
  message("skipped: no regions in ${REGIONS}; scripts/fly.sh makes them")
  return()
endif()
file(REMOVE_RECURSE ${FOLDER})
file(MAKE_DIRECTORY ${FOLDER}/tmp)
set(ENV{TMPDIR} ${FOLDER}/tmp)
set(record ${PLAY} ${REGIONS} --view 256 --from 61.5,12.62,-53.5,57.5,11,-53.5 --creatures 30 --test 1,480,300 ${FOLDER}/end.png --list ${LIST})

# Runs a command that has to end with `code`, and to say what `says` describes.
function(run name code says)
  execute_process(COMMAND ${ARGN} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE errors)
  message("${name}: ${output}${errors}")
  if(NOT result EQUAL ${code} OR NOT "${output}${errors}" MATCHES "${says}" OR errors MATCHES "Sanitizer")
    message(FATAL_ERROR "${name}: ${result}")
  endif()
endfunction()

run("record" 0 "the list was played to its end" ${record} --record ${FOLDER}/walk.game)
run("again" 0 "the same after each of [1-9][0-9] seconds with 30 creatures" ${PLAY} ${REGIONS} --replay ${FOLDER}/walk.game)
# Whoever has bound other keys since, and turned the mouse round, still plays the same game.
file(WRITE ${FOLDER}/other_keys.txt "control forward = key Up\ncontrol jump = key J\ncontrol use = key U\ncontrol attack = key K\ncontrol fly =\nmouse = 5\nmouse_turned = yes\n")
run("other keys" 0 "the same after each of [1-9][0-9] seconds with 30 creatures" ${PLAY} ${REGIONS} --replay ${FOLDER}/walk.game --settings ${FOLDER}/other_keys.txt)
file(GLOB left ${FOLDER}/tmp/*)
if(left)
  message(FATAL_ERROR "these were left behind: ${left}")
endif()

# On other land: the same regions but one.
file(MAKE_DIRECTORY ${FOLDER}/less)
file(GLOB regions ${REGIONS}/*.vox)
list(POP_BACK regions)
foreach(region ${regions})
  get_filename_component(name ${region} NAME)
  file(CREATE_LINK ${region} ${FOLDER}/less/${name} SYMBOLIC)
endforeach()
run("other land" 1 "are not those of the recording" ${PLAY} ${FOLDER}/less --replay ${FOLDER}/walk.game)

# A crash cuts the file off: what is whole is played.
file(SIZE ${FOLDER}/walk.game size)
math(EXPR most "${size} * 2 / 3")
execute_process(COMMAND head -c ${most} ${FOLDER}/walk.game OUTPUT_FILE ${FOLDER}/cut.game COMMAND_ERROR_IS_FATAL ANY)
run("cut off" 0 "whole seconds before that are played.*the same after each" ${PLAY} ${REGIONS} --replay ${FOLDER}/cut.game)

# Where no save can be made, nothing is written down.
set(ENV{TMPDIR} /proc)
run("no save" 1 "no place for the world of a recording" ${record} --record ${FOLDER}/none.game)
if(EXISTS ${FOLDER}/none.game)
  message(FATAL_ERROR "a recording of nothing")
endif()
run("through walls" 1 "cannot be recorded" ${record} --through-walls --record ${FOLDER}/none.game)
