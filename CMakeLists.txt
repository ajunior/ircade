cmake_minimum_required(VERSION 3.21)
project(ircade VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(IRCADE_BUILD_APP   "Build the QML application" ON)
option(IRCADE_BUILD_TESTS "Build unit tests" ON)
option(IRCADE_FUZZ        "Build libFuzzer targets (requires clang)" OFF)
option(IRCADE_ASAN        "Build with Address+UB sanitizers" OFF)

set(MAHINA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../mahina" CACHE PATH "Path to the Mahina source tree")

# Hardening (security.md §8)
add_compile_options(-Wall -Wextra -fstack-protector-strong)
add_compile_definitions($<$<NOT:$<CONFIG:Debug>>:_FORTIFY_SOURCE=2>)

if(IRCADE_ASAN)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Network Gui DBus)
qt_standard_project_setup(REQUIRES 6.5)

add_subdirectory(core)
add_subdirectory(script)
add_subdirectory(app/src)
add_subdirectory(tools/probe)

if(IRCADE_BUILD_APP)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Quick)
    add_subdirectory("${MAHINA_DIR}" mahina)
    add_subdirectory(app)
endif()

if(IRCADE_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()

if(IRCADE_FUZZ)
    add_subdirectory(fuzz)
endif()
