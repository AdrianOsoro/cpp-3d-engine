# A model from a file, the whole way: engine_convert makes a .shape from the glTF of a lamp, and of a crate that wears a
# picture, and of a chair and a chest with bumps that Blender made, and of a person with bones, who breathes; and the lab shows them, the same twice and as approved.
# A file that is missing, damaged or something else ends the lab in words. To approve a new picture, after looking at it
# (the same for the others):
#   build/engine/engine_convert engine/tests/models/lamp.gltf build/lamp.shape
#   build/engine/engine_lab --model build/lamp.shape --steps 200 --picture build/lamp.ppm --approve engine/tests/models/lamp.ppm
include(${CMAKE_CURRENT_LIST_DIR}/find_card.cmake)
if(NO_CARD)
  message("skipped: no graphics card")
  return()
endif()
file(REMOVE_RECURSE ${FOLDER})
file(MAKE_DIRECTORY ${FOLDER})
set(models ${CMAKE_CURRENT_LIST_DIR}/models)

foreach(file lamp.gltf crate.gltf chair.glb chest.glb person.glb)
  get_filename_component(model ${file} NAME_WE)
  execute_process(COMMAND ${CONVERT} ${models}/${file} ${model}.shape WORKING_DIRECTORY ${FOLDER} RESULT_VARIABLE code OUTPUT_VARIABLE told ERROR_VARIABLE told)
  if(NOT code EQUAL 0 OR told MATCHES "left out")
    message(FATAL_ERROR "engine_convert ${model}: ${code}\n${told}")
  endif()
  foreach(number 1 2)
    execute_process(COMMAND ${LAB} --model ${model}.shape --steps 200 --picture ${model}_${number}.ppm --like ${models}/${model}.ppm WORKING_DIRECTORY ${FOLDER} RESULT_VARIABLE code OUTPUT_VARIABLE told ERROR_VARIABLE errors)
    if(NOT code EQUAL 0)
      message(FATAL_ERROR "the ${model} in the lab: ${code}\n${told}${errors}Look at the pictures in ${FOLDER}.")
    endif()
    file(SHA1 ${FOLDER}/${model}_${number}.ppm sum_${number})
  endforeach()
  if(NOT sum_1 STREQUAL sum_2)
    message(FATAL_ERROR "the pictures ${model}_1 and ${model}_2 in ${FOLDER} differ")
  endif()
endforeach()

file(WRITE ${FOLDER}/words.shape "this is no model")
file(WRITE ${FOLDER}/half.shape "SHPE")
foreach(wrong missing words half)
  execute_process(COMMAND ${LAB} --model ${wrong}.shape --steps 1 --picture no.ppm WORKING_DIRECTORY ${FOLDER} RESULT_VARIABLE code OUTPUT_VARIABLE told ERROR_VARIABLE told)
  if(NOT code EQUAL 1 OR NOT told MATCHES "${wrong}\\.shape")
    message(FATAL_ERROR "${wrong}.shape should be refused by name: ${code}\n${told}")
  endif()
endforeach()
message("the lamp, the crate, the chair, the chest and the person: twice the same, as approved; three wrong files refused")
