# Builds the vendored Scintilla and Lexilla sources (see README.md) as static
# libraries. Kept outside their folders so those stay byte-exact.
file(GLOB SCINTILLA_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/scintilla/src/*.cxx"
    "${CMAKE_CURRENT_LIST_DIR}/scintilla/win32/*.cxx")
list(FILTER SCINTILLA_SOURCES EXCLUDE REGEX "ScintillaDLL\\.cxx$")
add_library(scintilla STATIC ${SCINTILLA_SOURCES})
target_include_directories(scintilla
    PUBLIC "${CMAKE_CURRENT_LIST_DIR}/scintilla/include"
    PRIVATE "${CMAKE_CURRENT_LIST_DIR}/scintilla/src")
target_link_libraries(scintilla PUBLIC gdi32 imm32 ole32 oleaut32 advapi32)

file(GLOB LEXILLA_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/lexilla/src/*.cxx"
    "${CMAKE_CURRENT_LIST_DIR}/lexilla/lexlib/*.cxx"
    "${CMAKE_CURRENT_LIST_DIR}/lexilla/lexers/*.cxx")
add_library(lexilla STATIC ${LEXILLA_SOURCES})
target_include_directories(lexilla
    PUBLIC "${CMAKE_CURRENT_LIST_DIR}/lexilla/include" "${CMAKE_CURRENT_LIST_DIR}/scintilla/include"
    PRIVATE "${CMAKE_CURRENT_LIST_DIR}/lexilla/lexlib")

foreach(library scintilla lexilla)
    target_compile_definitions(${library} PRIVATE UNICODE _UNICODE)
    if(MSVC)
        target_compile_options(${library} PRIVATE /utf-8 /MP)
    endif()
endforeach()
