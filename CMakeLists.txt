cmake_minimum_required(VERSION 3.20)
project(mdpp LANGUAGES CXX)

# The whole version: 1, 2, 3 and so on. Release tags are v1, v2, v3.
set(MDPP_VERSION 1)
add_compile_definitions(MDPP_VERSION=${MDPP_VERSION})

# The C++ runtime is built in, so a fresh Windows needs nothing installed for it.
# The policy also covers cmark-gfm, which asks for an old CMake.
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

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
    src/library/mdp.cpp
    src/library/safe_html.cpp
    src/markdown/gfm.cpp
    src/markdown/math.cpp
    src/markup/document_tree.cpp
    src/markup/markup.cpp
    src/markup/mixed.cpp
    src/markup/read_bbcode.cpp
    src/markup/read_mediawiki.cpp
    src/markup/read_restructuredtext.cpp
    src/markup/read_textile.cpp
    src/markup/read_xml.cpp
    src/markup/write_mdp.cpp
    src/markup/xml.cpp
    src/mdp/data_block.cpp
    src/mdp/document_type.cpp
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
    add_executable(mdp-core src/library/mdp.cpp)
    target_link_libraries(mdp-core PRIVATE mdpp_core)
    target_link_options(mdp-core PRIVATE
        -sMODULARIZE -sEXPORT_ES6 -sSINGLE_FILE -sALLOW_MEMORY_GROWTH
        -sENVIRONMENT=web,worker,node -sEXPORTED_FUNCTIONS=_malloc,_free
        -sEXPORTED_RUNTIME_METHODS=HEAPU8 --closure=0
        --extern-pre-js "${CMAKE_CURRENT_SOURCE_DIR}/src/web/notice.js")
    return()
endif()

include(vendor/editor.cmake)

# Converters between MDP and the other markup formats. App licence, not MIT.
add_library(mdpp_formats STATIC
    src/convert/bbcode.cpp
    src/convert/carry.cpp
    src/convert/formats.cpp
    src/convert/docx.cpp
    src/convert/odt.cpp
    src/convert/print_page.cpp
    src/convert/rich_text.cpp
    src/convert/zip.cpp
    src/convert/light_markup.cpp
    src/convert/markdown_variants.cpp
    src/convert/mediawiki.cpp
    src/convert/native_format.cpp
    src/convert/restructuredtext.cpp
    src/convert/rtf.cpp
    src/convert/textile.cpp)

# Lessons, without the window that shows them. App licence too.
add_library(mdpp_learn STATIC src/learn/courses.cpp src/learn/data_text.cpp src/learn/lessons.cpp)
target_link_libraries(mdpp_learn PUBLIC mdpp_formats)
if(MSVC)
    target_compile_options(mdpp_learn PRIVATE /W4 /utf-8 /permissive-)
endif()

# Programming languages and what the editor adds while someone types. No window, app licence.
add_library(mdpp_code STATIC src/editor/folding.cpp src/editor/languages.cpp src/editor/tables.cpp src/editor/typing.cpp)
target_link_libraries(mdpp_code PUBLIC lexilla)
target_compile_definitions(mdpp_code PRIVATE NOMINMAX)
if(MSVC)
    target_compile_options(mdpp_code PRIVATE /W4 /utf-8 /permissive-)
endif()

# Windows-only building blocks, testable without the app window.
add_library(mdpp_platform STATIC
    src/editor/change_set.cpp
    src/editor/compare.cpp
    src/editor/file_search.cpp
    src/editor/file_watcher.cpp
    src/editor/markdown_edits.cpp
    src/editor/markup_colors.cpp
    src/editor/prose.cpp
    src/editor/spell_checker.cpp
    src/editor/text_file.cpp
    src/history/diff.cpp
    src/history/log.cpp
    src/history/recorder.cpp
    src/mcp/json.cpp
    src/mcp/pipe.cpp
    src/mcp/protocol.cpp
    src/platform/clipboard_picture.cpp
    src/platform/spelling.cpp
    src/platform/win32.cpp
    src/setup/edit_menu.cpp
    src/setup/file_types.cpp
    src/setup/install.cpp
    src/update/update.cpp)
target_compile_definitions(mdpp_platform PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(mdpp_platform PUBLIC mdpp_core advapi32 shell32 ole32 bcrypt shlwapi version winhttp crypt32 wintrust runtimeobject oleaut32)
if(MSVC)
    target_compile_options(mdpp_platform PUBLIC /W4 /utf-8 /permissive-)
endif()

add_executable(mdp2md src/tools/mdp2md.cpp)
target_compile_definitions(mdp2md PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(mdp2md PRIVATE mdpp_core)
if(MSVC)
    target_compile_options(mdp2md PRIVATE /W4 /utf-8)
endif()

# Started by AI applications to reach the open app.
add_executable(mdpp-mcp src/tools/mdpp_mcp.cpp)
target_link_libraries(mdpp-mcp PRIVATE mdpp_platform)

target_link_libraries(mdpp_formats PUBLIC mdpp_platform mdpp_core)

# The editor's text on glass, drawn by the graphics card.
add_library(mdpp_gpu STATIC src/editor/gpu_surface.cpp src/editor/gpu_tint.hlsl src/editor/gpu_vertex.hlsl)
set(MDPP_SHADERS "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${MDPP_SHADERS}")
set_source_files_properties(src/editor/gpu_tint.hlsl PROPERTIES VS_SHADER_TYPE Pixel VS_SHADER_VARIABLE_NAME kTintShader VS_SHADER_OUTPUT_HEADER_FILE "${MDPP_SHADERS}/gpu_tint.h")
set_source_files_properties(src/editor/gpu_vertex.hlsl PROPERTIES VS_SHADER_TYPE Vertex VS_SHADER_VARIABLE_NAME kVertexShader VS_SHADER_OUTPUT_HEADER_FILE "${MDPP_SHADERS}/gpu_vertex.h")
set_source_files_properties(src/editor/gpu_tint.hlsl src/editor/gpu_vertex.hlsl PROPERTIES VS_SHADER_MODEL 4.0 VS_SHADER_ENTRYPOINT main)
target_include_directories(mdpp_gpu PRIVATE "${MDPP_SHADERS}")
target_link_libraries(mdpp_gpu PUBLIC mdpp_platform d3d11 dcomp dxgi)

add_executable(mdpp WIN32
    src/main.cpp
    src/mdpp.manifest
    src/editor/editor_view.cpp
    src/ui/attachments_window.cpp
    src/ui/background.cpp
    src/ui/command_deck.cpp
    src/ui/command_finder.cpp
    src/ui/command_layers.cpp
    src/ui/command_search.cpp
    src/ui/quick_commands.cpp
    src/ui/dialog.cpp
    src/ui/field.cpp
    src/ui/file_types_window.cpp
    src/ui/glass.cpp
    src/ui/history_window.cpp
    src/ui/icons.cpp
    src/ui/key_bubble.cpp
    src/ui/lesson_panel.cpp
    src/ui/import_export.cpp
    src/ui/main_window.cpp
    src/ui/main_window_ai.cpp
    src/ui/main_window_code.cpp
    src/ui/main_window_panes.cpp
    src/ui/main_window_side.cpp
    src/ui/main_window_spelling.cpp
    src/ui/main_window_words.cpp
    src/ui/side_bar.cpp
    src/ui/main_window_learn.cpp
    src/ui/print_window.cpp
    src/ui/main_window_mixed.cpp
    src/ui/main_window_tour.cpp
    src/ui/main_window_update.cpp
    src/ui/tour.cpp
    src/ui/menu_style.cpp
    src/ui/mode_switch.cpp
    src/ui/painter.cpp
    src/ui/picker.cpp
    src/ui/session.cpp
    src/ui/settings.cpp
    src/ui/settings_window.cpp
    src/ui/status_bar.cpp
    src/ui/tab_strip.cpp
    src/ui/theme.cpp
    src/ui/title_bar.cpp
    src/ui/web_view.cpp
    src/mdpp.rc)
target_include_directories(mdpp PRIVATE vendor/webview2)
target_link_libraries(mdpp PRIVATE mdpp_code mdpp_learn mdpp_formats mdpp_gpu scintilla lexilla comctl32 comdlg32 dwmapi gdiplus shlwapi user32 uxtheme)
# The rendered view's page is compiled in; rebuild when any part changes.
set_source_files_properties(src/mdpp.rc PROPERTIES OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ui/view/view.html;${CMAKE_CURRENT_SOURCE_DIR}/src/ui/view/view.js;${CMAKE_CURRENT_SOURCE_DIR}/docs/viewer.css;${CMAKE_CURRENT_SOURCE_DIR}/docs/mdp-frame.html;${CMAKE_CURRENT_SOURCE_DIR}/docs/mdp-frame-run.html;${CMAKE_CURRENT_SOURCE_DIR}/docs/mdp-renderer.js;${CMAKE_CURRENT_SOURCE_DIR}/docs/mdp-worker.js;${CMAKE_CURRENT_SOURCE_DIR}/docs/mdp-core.js")
# "Edit with MD++" in Windows 11's right-click menu.
add_library(mdpp-menu SHARED src/shell/edit_menu.cpp)
target_compile_definitions(mdpp-menu PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(mdpp-menu PRIVATE ole32 oleaut32 runtimeobject shell32 shlwapi)
if(MSVC)
    target_compile_options(mdpp-menu PRIVATE /W4 /utf-8 /permissive- /wd4324) # 4324: in Windows' own header.
endif()
add_custom_command(TARGET mdpp-menu POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:mdpp-menu>/menu"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/src/shell/AppxManifest.xml" "${CMAKE_CURRENT_SOURCE_DIR}/src/shell/logo.png" "$<TARGET_FILE_DIR:mdpp-menu>/menu")

add_dependencies(mdpp mdpp-mcp mdpp-menu) # It is started from the same folder.
add_custom_command(TARGET mdpp POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/vendor/webview2/WebView2Loader.dll" "$<TARGET_FILE_DIR:mdpp>")

# The installer, mdpp-setup.exe, and the uninstaller inside it: one program, with
# and without the app's files.
foreach(program mdpp-uninstall mdpp-setup)
    add_executable(${program} WIN32
        src/setup/main.cpp
        src/setup/setup.rc
        src/mdpp.manifest
        src/ui/glass.cpp
        src/ui/icons.cpp
        src/ui/painter.cpp
        src/ui/theme.cpp)
    target_link_libraries(${program} PRIVATE mdpp_platform comctl32 dwmapi gdiplus user32 uxtheme)
endforeach()
set(MDPP_PAYLOAD "${CMAKE_CURRENT_BINARY_DIR}/setup/payload.zip")
file(GLOB MDPP_FONT_FILES vendor/isotherm-sans/*)
add_custom_command(OUTPUT "${MDPP_PAYLOAD}"
    COMMAND ${CMAKE_COMMAND} "-DBIN=$<TARGET_FILE_DIR:mdpp>" "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}" "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/setup"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_payload.cmake"
    DEPENDS mdpp mdpp-mcp mdpp-menu src/shell/AppxManifest.xml src/shell/logo.png mdp2md mdpp-uninstall tools/make_payload.cmake ${MDPP_FONT_FILES} LICENSE LICENSE-MIT VERBATIM)
add_custom_target(mdpp_payload DEPENDS "${MDPP_PAYLOAD}")
add_dependencies(mdpp-setup mdpp_payload)
target_compile_definitions(mdpp-setup PRIVATE MDPP_PAYLOAD)
target_include_directories(mdpp-setup PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/setup")

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
