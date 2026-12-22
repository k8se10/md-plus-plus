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

# Tests the committed web build in docs/.
add_test(NAME web_renderer
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/web_renderer_test.py")
set_tests_properties(web_renderer PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)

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
