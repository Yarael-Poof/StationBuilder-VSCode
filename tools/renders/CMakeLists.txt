# Render programs: each draws parts of the game with its own drawing code into a hidden window and saves PNG
# screenshots, to check how something looks without playing (no input). Not part of the normal build:
#   cmake --build build/debug --target all_renders      (or one: --target terrain_render)
# Run one from the game's folder (it loads content/ and tiles/ from there), giving where to put its pictures:
#   cd StationBuilder && ../build/debug/tools/renders/terrain_render /tmp/shots/terrain
# It saves /tmp/shots/terrain_<view>.png for each view it draws. On Linux with no screen (a cloud session) run it under
# xvfb-run -a (and Mesa's software OpenGL: scripts/cloud-setup.sh installs both).

file(GLOB SB_RENDER_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*_render.cpp)
set(SB_RENDER_WORK ${CMAKE_CURRENT_BINARY_DIR}/work)
file(MAKE_DIRECTORY ${SB_RENDER_WORK})

add_custom_target(all_renders)
foreach(source ${SB_RENDER_SOURCES})
    get_filename_component(name ${source} NAME_WE)
    add_executable(${name} EXCLUDE_FROM_ALL ${source} ${CMAKE_SOURCE_DIR}/tests/test_content.cpp)
    target_link_libraries(${name} PRIVATE stationCode)
    target_compile_definitions(${name} PRIVATE SB_GAME_DIR="${SRC_DIR}" SB_WORK_DIR="${SB_RENDER_WORK}")
    if(WIN32)
        add_custom_command(TARGET ${name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:${name}> $<TARGET_FILE_DIR:${name}>
            COMMAND_EXPAND_LISTS)
    endif()
    add_dependencies(all_renders ${name})
endforeach()
