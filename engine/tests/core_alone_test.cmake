# Not with engine_test(), which links the library engine too. core_alone_cells is the same program with one stranger, which the check has to see.
foreach(program core_alone_test core_alone_cells)
  add_executable(engine_${program} tests/core_alone_test.cpp)
  target_link_libraries(engine_${program} PRIVATE engine_rigid engine_scene engine_render engine_core)
  set_target_properties(engine_${program} PROPERTIES LINK_LIBRARY_OVERRIDE "WHOLE_ARCHIVE,engine_rigid,engine_scene,engine_render,engine_core" ENABLE_EXPORTS ON)  # exported, or the preset "ship" leaves out what nobody calls
  add_dependencies(engine_tests engine_${program})
endforeach()
target_compile_definitions(engine_core_alone_cells PRIVATE WITH_CELLS)
target_link_libraries(engine_core_alone_cells PRIVATE engine)
add_test(NAME engine_core_alone_test COMMAND engine_core_alone_test)
# The compiler's own nm also reads what is to be optimised as a whole (the preset "ship"). CMake knows only the ar beside it.
string(REGEX REPLACE "ar$" "nm" nm "${CMAKE_CXX_COMPILER_AR}")
if(NOT EXISTS "${nm}")
  set(nm ${CMAKE_NM})
endif()
add_test(NAME engine_core_no_cells COMMAND ${CMAKE_COMMAND} -DROOT=${ENGINE_ROOT} -DNM=${nm} -DPROGRAM=$<TARGET_FILE:engine_core_alone_test>
  -DPLANTED=$<TARGET_FILE:engine_core_alone_cells> "-DOBJECTS=$<FILTER:$<TARGET_OBJECTS:engine>,INCLUDE,/voxel/>" -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/no_cells.cmake)
set_tests_properties(engine_core_alone_test engine_core_no_cells PROPERTIES LABELS engine_alone)
