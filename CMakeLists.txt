cmake_minimum_required(VERSION 3.22)
project(notedit_cpp VERSION 0.7.1 LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(NOTEDIT_BUILD_TESTS "Build unit tests with GoogleTest" ON)
option(NOTEDIT_ENABLE_ASAN_UBSAN "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(NOTEDIT_ENABLE_TSAN "Enable ThreadSanitizer (incompatible with ASan)" OFF)
option(NOTEDIT_ENABLE_TUI "Enable interactive ncursesw TUI on Unix when available" ON)

add_library(notedit_warnings INTERFACE)
target_compile_options(notedit_warnings INTERFACE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic -Wconversion>
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /utf-8>
)

add_library(notedit_sanitizers INTERFACE)
if(NOTEDIT_ENABLE_ASAN_UBSAN AND NOTEDIT_ENABLE_TSAN)
    message(FATAL_ERROR "NOTEDIT_ENABLE_ASAN_UBSAN and NOTEDIT_ENABLE_TSAN cannot be enabled together")
endif()
if(NOTEDIT_ENABLE_ASAN_UBSAN)
    target_compile_options(notedit_sanitizers INTERFACE
        -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(notedit_sanitizers INTERFACE
        -fsanitize=address,undefined)
elseif(NOTEDIT_ENABLE_TSAN)
    target_compile_options(notedit_sanitizers INTERFACE
        -fsanitize=thread -fno-omit-frame-pointer)
    target_link_options(notedit_sanitizers INTERFACE
        -fsanitize=thread)
endif()

add_library(notedit_core STATIC
    src/utf8.cpp
    src/buffer.cpp
    src/bookmarks.cpp
    src/textops.cpp
    src/fmt.cpp
    src/search.cpp
    src/hex.cpp
    src/file_io.cpp
    src/workspace.cpp
    src/highlight.cpp
    src/preview.cpp
    src/settings.cpp
    src/recovery.cpp
    src/zhconv.cpp
    src/spell.cpp
    src/svg_parser.cpp
    src/icon_pack.cpp
)

target_include_directories(notedit_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_features(notedit_core PUBLIC cxx_std_20)
target_link_libraries(notedit_core PRIVATE notedit_warnings notedit_sanitizers)
if(WIN32)
    target_compile_definitions(notedit_core PUBLIC
        _WIN32_WINNT=0x0A00
        WINVER=0x0A00
        NTDDI_VERSION=0x0A000000
    )
    target_link_libraries(notedit_core PUBLIC ole32)
endif()

if(WIN32)
    enable_language(RC)
    add_executable(notedit WIN32
        src/main.cpp
        src/win32_gui.cpp
        src/win32_shell.cpp
        src/win32_ai.cpp
        src/win32_svg_icons.cpp
        src/win32_resources.rc
    )
    target_compile_definitions(notedit PRIVATE UNICODE _UNICODE)
    target_link_libraries(notedit PRIVATE
        notedit_core
        notedit_warnings
        notedit_sanitizers
        comctl32
        comdlg32
        gdi32
        gdiplus
        shell32
        dwmapi
        advapi32
        user32
        ole32
        winhttp
        crypt32
    )
    if(MINGW)
        set(_notedit_mingw_specs "${CMAKE_CURRENT_BINARY_DIR}/notedit-mingw.specs")
        execute_process(
            COMMAND ${CMAKE_CXX_COMPILER} -dumpspecs
            OUTPUT_VARIABLE _mingw_specs_raw
            RESULT_VARIABLE _mingw_specs_rc
        )
        if(_mingw_specs_rc EQUAL 0 AND _mingw_specs_raw MATCHES "default-manifest\\.o")
            string(REPLACE "%{!shared:%:if-exists(default-manifest.o%s)}" "" _mingw_specs_clean "${_mingw_specs_raw}")
            string(REGEX REPLACE "%:if-exists\\(default-manifest\\.o%s\\)" "" _mingw_specs_clean "${_mingw_specs_clean}")
            file(WRITE "${_notedit_mingw_specs}" "${_mingw_specs_clean}")
            target_link_options(notedit PRIVATE "-specs=${_notedit_mingw_specs}")
        endif()
        target_link_options(notedit PRIVATE -static -static-libgcc -static-libstdc++ -mwindows)
    endif()
else()
    add_executable(notedit
        src/main.cpp
    )
    target_link_libraries(notedit PRIVATE notedit_core notedit_warnings notedit_sanitizers)
    if(NOTEDIT_ENABLE_TUI)
        find_package(Curses QUIET)
        if(CURSES_FOUND)
            target_compile_definitions(notedit PRIVATE NOTEDIT_HAS_CURSES=1)
            target_include_directories(notedit PRIVATE ${CURSES_INCLUDE_DIRS})
            target_link_libraries(notedit PRIVATE ${CURSES_LIBRARIES})
        endif()
    endif()
endif()
target_compile_features(notedit PRIVATE cxx_std_20)

if(NOTEDIT_BUILD_TESTS)
    include(CTest)
    find_package(GTest QUIET)
    if(NOT GTest_FOUND)
        include(FetchContent)
        FetchContent_Declare(
            googletest
            GIT_REPOSITORY https://github.com/google/googletest.git
            GIT_TAG v1.15.2
        )
        set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        FetchContent_MakeAvailable(googletest)
    endif()

    add_executable(notedit_tests
        tests/unit/notedit_core_test.cpp
        tests/unit/notedit_svg_test.cpp
    )
    if(WIN32)
        target_sources(notedit_tests PRIVATE src/win32_svg_icons.cpp)
        target_compile_definitions(notedit_tests PRIVATE UNICODE _UNICODE)
        target_link_libraries(notedit_tests PRIVATE gdiplus gdi32 user32)
    endif()
    target_compile_features(notedit_tests PRIVATE cxx_std_20)
    target_compile_definitions(notedit_tests PRIVATE
        NOTEDIT_ASSETS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
    )
    target_link_libraries(notedit_tests PRIVATE
        notedit_core
        notedit_warnings
        notedit_sanitizers
        GTest::gtest
        GTest::gmock
        GTest::gtest_main
    )
    if(MINGW)
        target_link_options(notedit_tests PRIVATE -static -static-libgcc -static-libstdc++)
    endif()

    include(GoogleTest)
    gtest_discover_tests(notedit_tests)
endif()
