add_executable(mdp_to_markdown_test mdp_to_markdown_test.cpp)
target_link_libraries(mdp_to_markdown_test PRIVATE mdpp_core)
if(MSVC)
    target_compile_options(mdp_to_markdown_test PRIVATE /utf-8)
endif()
add_test(NAME mdp_to_markdown
    COMMAND mdp_to_markdown_test "${PROJECT_SOURCE_DIR}/vendor/cmark-gfm/test/spec.txt")
set_tests_properties(mdp_to_markdown PROPERTIES TIMEOUT 180)

# The vendored parser must pass its own published CommonMark/GFM spec suites with
# the exact compiler and options MD++ ships. MD++'s own tests join these as each
# module gains real source.
find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_test(NAME mdp2md_cli
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/mdp2md_cli_test.py" "$<TARGET_FILE:mdp2md>")

add_executable(editor_component_test editor_component_test.cpp)
target_compile_definitions(editor_component_test PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(editor_component_test PRIVATE scintilla lexilla user32)
if(MSVC)
    target_compile_options(editor_component_test PRIVATE /utf-8)
endif()
add_test(NAME editor_component COMMAND editor_component_test)

add_executable(text_file_test text_file_test.cpp)
target_link_libraries(text_file_test PRIVATE mdpp_platform)
add_test(NAME text_file COMMAND text_file_test)

add_executable(markdown_edits_test markdown_edits_test.cpp)
target_link_libraries(markdown_edits_test PRIVATE mdpp_platform)
add_test(NAME markdown_edits COMMAND markdown_edits_test)

add_executable(change_set_test change_set_test.cpp)
target_link_libraries(change_set_test PRIVATE mdpp_platform)
add_test(NAME change_set COMMAND change_set_test)

add_executable(mcp_test mcp_test.cpp)
target_link_libraries(mcp_test PRIVATE mdpp_platform)
add_test(NAME mcp COMMAND mcp_test)

add_executable(command_search_test command_search_test.cpp ../src/ui/command_search.cpp)
target_link_libraries(command_search_test PRIVATE mdpp_platform user32)
add_test(NAME command_search COMMAND command_search_test)

add_executable(quick_commands_test quick_commands_test.cpp ../src/ui/quick_commands.cpp ../src/ui/command_search.cpp)
target_link_libraries(quick_commands_test PRIVATE mdpp_formats mdpp_platform user32)
add_test(NAME quick_commands COMMAND quick_commands_test)

add_executable(print_page_test print_page_test.cpp)
target_link_libraries(print_page_test PRIVATE mdpp_formats)
add_test(NAME print_page COMMAND print_page_test)
add_executable(lessons_test lessons_test.cpp)
target_link_libraries(lessons_test PRIVATE mdpp_learn)
add_test(NAME lessons COMMAND lessons_test)

add_executable(mixed_test mixed_test.cpp)
target_link_libraries(mixed_test PRIVATE mdpp_core)
add_test(NAME mixed COMMAND mixed_test)

add_executable(markup_colors_test markup_colors_test.cpp)
target_link_libraries(markup_colors_test PRIVATE mdpp_platform)
add_test(NAME markup_colors COMMAND markup_colors_test)

add_executable(typing_test typing_test.cpp)
target_compile_definitions(typing_test PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(typing_test PRIVATE mdpp_code scintilla user32)
if(MSVC)
    target_compile_options(typing_test PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME typing COMMAND typing_test)

add_executable(formats_test formats_test.cpp)
target_link_libraries(formats_test PRIVATE mdpp_formats)
target_compile_definitions(formats_test PRIVATE MDPP_SHOWCASE="${CMAKE_SOURCE_DIR}/docs/showcase.mdp" MDPP_IMPORTS="${CMAKE_SOURCE_DIR}/tests/fixtures/import/")
add_test(NAME formats COMMAND formats_test)

add_executable(office_test office_test.cpp)
target_link_libraries(office_test PRIVATE mdpp_formats)
target_compile_definitions(office_test PRIVATE MDPP_IMPORTS="${CMAKE_SOURCE_DIR}/tests/fixtures/import/")
add_test(NAME office COMMAND office_test)

add_executable(markdown_variants_test markdown_variants_test.cpp)
target_link_libraries(markdown_variants_test PRIVATE mdpp_formats)
target_compile_definitions(markdown_variants_test PRIVATE MDPP_SHOWCASE="${CMAKE_SOURCE_DIR}/docs/showcase.mdp")
add_test(NAME markdown_variants COMMAND markdown_variants_test)

add_executable(file_search_test file_search_test.cpp)
target_link_libraries(file_search_test PRIVATE mdpp_platform)
add_test(NAME file_search COMMAND file_search_test)

add_executable(clipboard_test clipboard_test.cpp)
target_link_libraries(clipboard_test PRIVATE mdpp_platform user32)
add_test(NAME clipboard COMMAND clipboard_test)

add_executable(tables_test tables_test.cpp)
target_link_libraries(tables_test PRIVATE mdpp_code)
if(MSVC)
    target_compile_options(tables_test PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME tables COMMAND tables_test)

add_executable(math_test math_test.cpp)
target_link_libraries(math_test PRIVATE mdpp_core)
if(MSVC)
    target_compile_options(math_test PRIVATE /W4 /utf-8 /permissive-)
endif()
add_test(NAME math COMMAND math_test)

add_executable(compare_test compare_test.cpp)
target_link_libraries(compare_test PRIVATE mdpp_platform)
add_test(NAME compare COMMAND compare_test)

add_executable(prose_test prose_test.cpp)
target_link_libraries(prose_test PRIVATE mdpp_platform)
add_test(NAME prose COMMAND prose_test)

add_executable(history_test history_test.cpp)
target_link_libraries(history_test PRIVATE mdpp_platform)
add_test(NAME history COMMAND history_test)

enable_language(C) # library_test.c proves that the library's header is plain C.
add_executable(library_test library_test.cpp library_test.c)
target_link_libraries(library_test PRIVATE mdpp_core)
if(MSVC)
    target_compile_options(library_test PRIVATE /W4 /utf-8)
endif()
add_test(NAME library COMMAND library_test)

# Drives the real app window, so it needs a signed-in desktop.
add_test(NAME app
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/app_test.py" "$<TARGET_FILE:mdpp>")
set_tests_properties(app PROPERTIES TIMEOUT 900)

# Tests the committed web build in docs/.
add_test(NAME web_renderer
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/web_renderer_test.py" "$<TARGET_FILE:mdp2md>")
set_tests_properties(web_renderer PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 180)

# The guide says what the menus, keys and command deck really are.
add_test(NAME guide COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/guide_test.py")

add_test(NAME count_mdp COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/count_mdp_test.py")

find_program(NODE_EXECUTABLE node)
if(NODE_EXECUTABLE)
    add_test(NAME npm_package_made COMMAND Python3::Interpreter "${PROJECT_SOURCE_DIR}/tools/make_npm_package.py" "${PROJECT_BINARY_DIR}/npm")
    set_tests_properties(npm_package_made PROPERTIES FIXTURES_SETUP npm_package)
    add_test(NAME npm_package COMMAND ${NODE_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/node_test.mjs" "${PROJECT_BINARY_DIR}/npm")
    set_tests_properties(npm_package PROPERTIES FIXTURES_REQUIRED npm_package)
endif()

set(CMARK_TEST_DIR "${PROJECT_SOURCE_DIR}/vendor/cmark-gfm/test")
set(GFM_EXTENSIONS "table strikethrough autolink tagfilter footnotes tasklist")

# cmark-gfm is EXCLUDE_FROM_ALL, so ask for its CLI explicitly.
add_custom_target(mdpp_test_tools ALL)
add_dependencies(mdpp_test_tools cmark-gfm)

function(add_cmark_spec_test name script spec)
    add_test(NAME ${name}
        COMMAND Python3::Interpreter "${CMARK_TEST_DIR}/${script}"
            --spec "${CMARK_TEST_DIR}/${spec}"
            --program "$<TARGET_FILE:cmark-gfm>"
            ${ARGN})
endfunction()

add_cmark_spec_test(gfm_spec spec_tests.py spec.txt --no-normalize)
add_cmark_spec_test(gfm_extensions spec_tests.py extensions.txt
    --no-normalize --extensions "${GFM_EXTENSIONS}")
add_cmark_spec_test(gfm_regressions spec_tests.py regression.txt --no-normalize)

# Generates its own hostile inputs, so it takes no --spec.
add_test(NAME gfm_pathological
    COMMAND Python3::Interpreter -W ignore "${CMARK_TEST_DIR}/pathological_tests.py"
        --program "$<TARGET_FILE:cmark-gfm>")

add_executable(glass_test glass_test.cpp ${CMAKE_SOURCE_DIR}/src/ui/glass.cpp)
target_link_libraries(glass_test PRIVATE mdpp_gpu dwmapi user32 advapi32)
add_test(NAME glass COMMAND glass_test)

add_executable(document_type_test document_type_test.cpp)
target_link_libraries(document_type_test PRIVATE mdpp_core)
add_test(NAME document_type COMMAND document_type_test)

add_executable(update_test update_test.cpp)
target_link_libraries(update_test PRIVATE mdpp_platform)
add_test(NAME update COMMAND update_test)

add_executable(setup_test setup_test.cpp)
target_link_libraries(setup_test PRIVATE mdpp_platform)
add_dependencies(setup_test mdpp-setup)
add_test(NAME setup COMMAND setup_test $<TARGET_FILE:mdpp-setup>)

# Not a test of its own: it runs until something breaks. See fuzz_app.cpp.
option(MDPP_FUZZ "Build fuzz_app, with MSVC's address checks. Build only that target" OFF)
if(MSVC AND MDPP_FUZZ)
    foreach(part mdpp_core mdpp_formats mdpp_platform libcmark-gfm_static libcmark-gfm-extensions_static)
        target_compile_options(${part} PRIVATE /fsanitize=address /fsanitize=fuzzer /Z7)
    endforeach()
    add_executable(fuzz_app EXCLUDE_FROM_ALL fuzz_app.cpp ../src/ui/session.cpp)
    target_compile_options(fuzz_app PRIVATE /fsanitize=address /fsanitize=fuzzer /Z7)
    target_link_options(fuzz_app PRIVATE /DEBUG /INCREMENTAL:NO)
    target_link_libraries(fuzz_app PRIVATE mdpp_formats)
endif()

# Changes this PC while it runs, so it is only run by hand.
add_executable(edit_menu_live edit_menu_live.cpp)
target_link_libraries(edit_menu_live PRIVATE mdpp_platform)
add_dependencies(edit_menu_live mdpp-menu)
