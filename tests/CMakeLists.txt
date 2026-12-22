# The vendored parser must pass its own published CommonMark/GFM spec suites with
# the exact compiler and options MD++ ships. MD++'s own tests join these as each
# module gains real source.
find_package(Python3 REQUIRED COMPONENTS Interpreter)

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
