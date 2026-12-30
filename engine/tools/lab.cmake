if(NOT TARGET engine_app)
  return()
endif()
engine_tool(lab LINK engine_app engine_rigid engine_panel)
# The person that some scenes show, made from its glTF as a game would do it.
set(person ${CMAKE_CURRENT_BINARY_DIR}/models/person.shape)
add_custom_command(OUTPUT ${person} COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/models
  COMMAND engine_convert ${CMAKE_CURRENT_SOURCE_DIR}/tests/models/person.glb ${person}
  DEPENDS engine_convert ${CMAKE_CURRENT_SOURCE_DIR}/tests/models/person.glb VERBATIM)
target_sources(engine_lab PRIVATE ${person})
set_source_files_properties(${person} PROPERTIES HEADER_FILE_ONLY ON GENERATED ON)
target_compile_definitions(engine_lab PRIVATE LAB_PERSON="${person}")
