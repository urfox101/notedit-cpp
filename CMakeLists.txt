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
)

target_include_directories(notedit_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_compile_features(notedit_core PUBLIC cxx_std_20)
target_link_libraries(notedit_core PRIVATE notedit_warnings notedit_sanitizers)

if(WIN32)
    add_executable(notedit WIN32
        src/main.cpp
        src/win32_gui.cpp
        src/win32_shell.cpp
        src/win32_ai.cpp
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
        shell32
        dwmapi
        advapi32
        user32
        ole32
        winhttp
        crypt32
    )
    if(MINGW)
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
    find_package(GTest REQUIRED)

    add_executable(notedit_tests
        tests/unit/notedit_core_test.cpp
    )
    target_compile_features(notedit_tests PRIVATE cxx_std_20)
    target_link_libraries(notedit_tests PRIVATE
        notedit_core
        notedit_warnings
        notedit_sanitizers
        GTest::gtest
        GTest::gmock
        GTest::gtest_main
    )

    include(GoogleTest)
    gtest_discover_tests(notedit_tests)
endif()
