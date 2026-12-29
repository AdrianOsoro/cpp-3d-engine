if(NOT TARGET engine_card)
  return()
endif()
engine_tool(play PROJECT_DIR LINK engine_card engine_replica)
