cmake_minimum_required(VERSION 3.16)
project(f1ux-tui LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(f1ux-tui
    src/main.cpp
    src/terminal.cpp
    src/syntax.cpp
    src/editor.cpp
    src/file_tree.cpp
    src/runner.cpp
    src/project.cpp
    src/toolchain.cpp
    src/i18n.cpp
    src/ide.cpp
)

target_include_directories(f1ux-tui PRIVATE src)

if(WIN32)
    target_compile_definitions(f1ux-tui PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MSVC)
        target_compile_options(f1ux-tui PRIVATE /W4 /utf-8 /EHsc)
    else()
        target_compile_options(f1ux-tui PRIVATE -Wall -Wextra -Wpedantic)
    endif()
else()
    find_package(Threads REQUIRED)
    target_link_libraries(f1ux-tui PRIVATE Threads::Threads)
    target_compile_options(f1ux-tui PRIVATE -Wall -Wextra -Wpedantic)
endif()
