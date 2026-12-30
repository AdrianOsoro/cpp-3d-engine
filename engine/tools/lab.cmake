if(NOT TARGET engine_app)
  return()
endif()
engine_tool(lab LINK engine_app engine_rigid engine_panel)
