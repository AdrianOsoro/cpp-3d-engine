engine_test(hair_light_test)
# No shader uses the card's file yet, so here the real compiler of shaders reads it as well.
if(ENGINE_GLSLC)
  set(made ${CMAKE_CURRENT_BINARY_DIR}/hair_light_compiles.spv)
  add_custom_command(OUTPUT ${made} COMMAND ${ENGINE_GLSLC} -O -Werror -I ${CMAKE_CURRENT_SOURCE_DIR}/card/shaders -o ${made} ${CMAKE_CURRENT_SOURCE_DIR}/tests/hair_light_compiles.comp
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/hair_light_compiles.comp ${CMAKE_CURRENT_SOURCE_DIR}/card/shaders/hair_light.glsl VERBATIM)
  add_custom_target(engine_hair_light_compiles DEPENDS ${made})
  add_dependencies(engine_hair_light_test engine_hair_light_compiles)
endif()
