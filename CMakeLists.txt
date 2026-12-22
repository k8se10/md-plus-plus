cmake_minimum_required(VERSION 3.20)
project(mdpp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT WIN32 AND NOT EMSCRIPTEN)
    message(FATAL_ERROR "MD++ targets native Win32 (plus a web build of the MDP core) only (see CLAUDE.md/AGENTS.md).")
endif()

# vendor/cmark-gfm — GFM parser (locked decision, see CLAUDE.md/AGENTS.md).
# Its own CMakeLists builds both the C library and a `gfm` CLI tool; we only
# need the library. cmark-gfm defaults some options ON that MD++ doesn't
# need yet (tests, the CLI); keep the configure surface minimal.
set(CMARK_TESTS OFF CACHE BOOL "" FORCE)
set(CMARK_SHARED OFF CACHE BOOL "" FORCE)
# cmark-gfm's own CMakeLists declares `cmake_minimum_required(VERSION 3.0)`,
# which current CMake rejects outright (support for <3.5 was removed). This
# is third-party vendored source — don't patch it; scope the compatibility
# policy floor to just this add_subdirectory() call instead.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
add_subdirectory(vendor/cmark-gfm EXCLUDE_FROM_ALL)
unset(CMAKE_POLICY_VERSION_MINIMUM)

# Portable MDP/Markdown core: no Win32, no UI, so it is testable without a
# window and also builds for the web (see web/).
add_library(mdpp_core STATIC
    src/convert/mdp_to_markdown.cpp
    src/markdown/gfm.cpp
    src/mdp/data_block.cpp
    src/mdp/sha256.cpp)
target_compile_definitions(mdpp_core PRIVATE CMARK_GFM_STATIC_DEFINE CMARK_GFM_EXTENSIONS_STATIC_DEFINE)
target_include_directories(mdpp_core PRIVATE
    vendor/cmark-gfm/src vendor/cmark-gfm/extensions
    "${CMAKE_CURRENT_BINARY_DIR}/vendor/cmark-gfm/src"
    "${CMAKE_CURRENT_BINARY_DIR}/vendor/cmark-gfm/extensions")
target_link_libraries(mdpp_core PRIVATE libcmark-gfm-extensions_static libcmark-gfm_static)
if(MSVC)
    target_compile_options(mdpp_core PRIVATE /W4 /utf-8)
endif()

if(EMSCRIPTEN)
    # The renderer behind docs/index.html. See src/web/README.md to rebuild it.
    add_executable(mdp-core src/web/bindings.cpp)
    target_link_libraries(mdp-core PRIVATE mdpp_core)
    target_link_options(mdp-core PRIVATE
        -sMODULARIZE -sEXPORT_ES6 -sSINGLE_FILE -sALLOW_MEMORY_GROWTH
        -sENVIRONMENT=web -sEXPORTED_FUNCTIONS=_malloc,_free
        -sEXPORTED_RUNTIME_METHODS=HEAPU8 --closure=0
        --extern-pre-js "${CMAKE_CURRENT_SOURCE_DIR}/src/web/notice.js")
    return()
endif()

include(vendor/editor.cmake)

add_executable(mdp2md src/tools/mdp2md.cpp)
target_compile_definitions(mdp2md PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(mdp2md PRIVATE mdpp_core)
if(MSVC)
    target_compile_options(mdp2md PRIVATE /W4 /utf-8)
endif()

# src/editor and src/ui are not yet implemented — see their README.md files.

add_executable(mdpp WIN32 src/main.cpp)
target_compile_definitions(mdpp PRIVATE UNICODE _UNICODE)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
