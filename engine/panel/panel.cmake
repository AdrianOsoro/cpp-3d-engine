# The library engine_panel: knobs for developers' tools. engine/CMakeLists.txt includes this file once there is an engine_card.
file(GLOB imgui CONFIGURE_DEPENDS panel/imgui/*.cpp)
add_library(engine_panel panel/panel.cpp ${imgui})
target_include_directories(engine_panel SYSTEM PRIVATE panel/imgui)  # SYSTEM: its warnings are not ours to mend
set_source_files_properties(${imgui} PROPERTIES COMPILE_OPTIONS "-w")
# It draws and takes the mouse, and nothing else: no windows of its own to explain itself, and it starts no other program.
target_compile_definitions(engine_panel PRIVATE IMGUI_DISABLE_OBSOLETE_FUNCTIONS IMGUI_DISABLE_DEMO_WINDOWS IMGUI_DISABLE_DEBUG_TOOLS IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS)
target_link_libraries(engine_panel PUBLIC engine_card PRIVATE SDL3::SDL3)
