if(NOT TARGET engine_card)
  return()
endif()
engine_tool(change_bench PROJECT_DIR LINK engine_card engine_replica)
