cmake_minimum_required(VERSION 3.20)
project(mdpp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT WIN32)
    message(FATAL_ERROR "MD++ targets native Win32 only (see CLAUDE.md/AGENTS.md).")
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

# src/editor, src/markdown, src/convert, src/ui are not yet implemented —
# see each directory's README.md. Add `add_subdirectory()` calls for them
# here as they gain real source, rather than stubbing empty targets now.

add_executable(mdpp WIN32 src/main.cpp)
target_compile_definitions(mdpp PRIVATE UNICODE _UNICODE)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
