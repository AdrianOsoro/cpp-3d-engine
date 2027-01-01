include_guard(GLOBAL)
# The compiler's own nm also reads what is to be optimised as a whole (the preset "ship"). CMake knows only the ar beside it.
string(REGEX REPLACE "ar$" "nm" nm "${CMAKE_CXX_COMPILER_AR}")
if(NOT EXISTS "${nm}")
  set(nm ${CMAKE_NM})
endif()
set_property(GLOBAL PROPERTY ENGINE_NM ${nm})
# That `program` holds nothing of engine/voxel, and `planted`, the same with a stranger, does. HOLDS: names with commas between them that are in both if their
# libraries are linked whole.
function(engine_no_cells_test name program planted holds)
  get_property(nm GLOBAL PROPERTY ENGINE_NM)
  add_test(NAME ${name} COMMAND ${CMAKE_COMMAND} -DROOT=${ENGINE_ROOT} -DNM=${nm} -DPROGRAM=$<TARGET_FILE:${program}>
    -DPLANTED=$<TARGET_FILE:${planted}> -DHOLDS=${holds} "-DOBJECTS=$<FILTER:$<TARGET_OBJECTS:engine>,INCLUDE,/voxel/>" -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/no_cells.cmake)
  set_tests_properties(${name} PROPERTIES LABELS engine_alone)
endfunction()
