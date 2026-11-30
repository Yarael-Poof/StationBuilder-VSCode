# The test suites: one console program per area (tests/<area>_test.cpp), each printing PASS/FAIL lines and ending with a
# summary line, exiting non-zero on a failure. Not part of the normal build:
#   cmake --build build/debug --target all_tests        (or a single one: --target terrain_test)
#   ctest --test-dir build/debug -L suite --output-on-failure
# On Linux with no screen (a cloud session), run them under xvfb-run: some use SFML render textures.
# test_content.cpp is linked into each: it loads the game's content files before main() runs.

file(GLOB SB_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp)
set(SB_TEST_WORK ${CMAKE_CURRENT_BINARY_DIR}/work)
file(MAKE_DIRECTORY ${SB_TEST_WORK})

add_custom_target(all_tests)
foreach(source ${SB_TEST_SOURCES})
    get_filename_component(name ${source} NAME_WE)
    add_executable(${name} EXCLUDE_FROM_ALL ${source} ${CMAKE_CURRENT_SOURCE_DIR}/test_content.cpp)
    target_link_libraries(${name} PRIVATE stationCode)
    target_compile_definitions(${name} PRIVATE SB_GAME_DIR="${SRC_DIR}" SB_WORK_DIR="${SB_TEST_WORK}")
    if(WIN32)
        # SFML's DLLs beside it, as the game has them
        add_custom_command(TARGET ${name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:${name}> $<TARGET_FILE_DIR:${name}>
            COMMAND_EXPAND_LISTS)
    endif()
    add_dependencies(all_tests ${name})
    add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${SB_TEST_WORK})
    set_tests_properties(${name} PROPERTIES LABELS suite)
endforeach()
