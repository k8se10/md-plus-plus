# The MDP core and its suites with clang on Linux or macOS: sanitizers, coverage and
# fuzzing. The app itself stays Windows only; build that from the main CMakeLists.txt.
#
#   cmake -G Ninja -B build/core -S tests/core -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang -DMDPP_CHECK=sanitize
#   cmake --build build/core && ctest --test-dir build/core --output-on-failure
cmake_minimum_required(VERSION 3.20)
project(mdpp_core_checks LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

set(MDPP_CHECK "" CACHE STRING "sanitize, coverage, fuzz, or empty for an ordinary build")
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
if(MDPP_CHECK STREQUAL "sanitize" OR MDPP_CHECK STREQUAL "fuzz")
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()
if(MDPP_CHECK STREQUAL "fuzz")
    add_compile_options(-fsanitize=fuzzer-no-link)
elseif(MDPP_CHECK STREQUAL "coverage")
    add_compile_options(-fprofile-instr-generate -fcoverage-mapping)
    add_link_options(-fprofile-instr-generate)
endif()

set(CMARK_TESTS OFF CACHE BOOL "" FORCE)
set(CMARK_SHARED OFF CACHE BOOL "" FORCE)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
add_subdirectory(${ROOT}/vendor/cmark-gfm cmark EXCLUDE_FROM_ALL)
unset(CMAKE_POLICY_VERSION_MINIMUM)
if(MDPP_CHECK STREQUAL "sanitize" OR MDPP_CHECK STREQUAL "fuzz")
    # autolink.c steps back in a string by adding a negative number as an unsigned one.
    target_compile_options(libcmark-gfm_static PRIVATE -fno-sanitize=pointer-overflow)
    target_compile_options(libcmark-gfm-extensions_static PRIVATE -fno-sanitize=pointer-overflow)
endif()

file(GLOB CORE CONFIGURE_DEPENDS ${ROOT}/src/library/*.cpp ${ROOT}/src/markdown/*.cpp ${ROOT}/src/markup/*.cpp ${ROOT}/src/mdp/*.cpp)
add_library(mdpp_core STATIC ${CORE} ${ROOT}/src/convert/mdp_to_markdown.cpp)
target_compile_options(mdpp_core PRIVATE -Wall -Wextra)
target_compile_definitions(mdpp_core PRIVATE CMARK_GFM_STATIC_DEFINE CMARK_GFM_EXTENSIONS_STATIC_DEFINE)
target_include_directories(mdpp_core PRIVATE ${ROOT}/vendor/cmark-gfm/src ${ROOT}/vendor/cmark-gfm/extensions
    ${CMAKE_CURRENT_BINARY_DIR}/cmark/src ${CMAKE_CURRENT_BINARY_DIR}/cmark/extensions)
target_link_libraries(mdpp_core PRIVATE libcmark-gfm-extensions_static libcmark-gfm_static)

if(MDPP_CHECK STREQUAL "fuzz")
    add_executable(fuzz_core fuzz_core.cpp)
    target_link_libraries(fuzz_core PRIVATE mdpp_core)
    target_link_options(fuzz_core PRIVATE -fsanitize=fuzzer)
    return()
endif()

enable_testing()
find_package(Threads REQUIRED)
set(mdp_to_markdown_arguments ${ROOT}/vendor/cmark-gfm/test/spec.txt)
set(library_sources ${ROOT}/tests/library_test.c)
set(markdown_variants_sources ${ROOT}/src/convert/markdown_variants.cpp) # Not in the core, but needs no Windows either.
foreach(suite mdp_to_markdown mixed document_type library markdown_variants)
    add_executable(${suite}_test ${ROOT}/tests/${suite}_test.cpp ${${suite}_sources})
    target_link_libraries(${suite}_test PRIVATE mdpp_core Threads::Threads)
    target_compile_definitions(${suite}_test PRIVATE MDPP_SHOWCASE="${ROOT}/docs/showcase.mdp")
    if(MDPP_CHECK STREQUAL "sanitize")
        target_compile_definitions(${suite}_test PRIVATE MDPP_SLOWNESS=20)
    endif()
    add_test(NAME ${suite} COMMAND ${suite}_test ${${suite}_arguments})
    set_tests_properties(${suite} PROPERTIES TIMEOUT 1800)
endforeach()
