cmake_minimum_required(VERSION 3.21)
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Oldest macOS IRCade runs on")
project(ircade VERSION 0.45.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(IRCADE_BUILD_APP          "Build the QML application" ON)
option(IRCADE_BUILD_TESTS        "Build unit tests" ON)
option(IRCADE_FUZZ               "Build libFuzzer targets (requires clang)" OFF)
option(IRCADE_ASAN               "Build with Address+UB sanitizers" OFF)
option(IRCADE_USE_SYSTEM_MAHINA  "Use an installed Mahina package via find_package" OFF)

set(MAHINA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../mahina" CACHE PATH "Path to a local Mahina source tree")
set(MAHINA_GIT_REPOSITORY "https://github.com/ajunior/mahina.git" CACHE STRING "Mahina git repository")
set(MAHINA_GIT_TAG "main" CACHE STRING "Mahina git branch or tag for FetchContent")

# Hardening (security.md §8)
add_compile_options(-Wall -Wextra -fstack-protector-strong)
add_compile_definitions($<$<NOT:$<CONFIG:Debug>>:_FORTIFY_SOURCE=2>)

if(IRCADE_ASAN)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Network Gui)
if(UNIX AND NOT APPLE)
    find_package(Qt6 6.5 QUIET COMPONENTS DBus)
endif()
qt_standard_project_setup(REQUIRES 6.5)

add_subdirectory(core)
add_subdirectory(script)
add_subdirectory(app/src)
add_subdirectory(tools/probe)

if(IRCADE_BUILD_APP)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Quick)

    if(NOT TARGET Mahina AND NOT TARGET Mahina::Mahina)
        if(IRCADE_USE_SYSTEM_MAHINA)
            find_package(Mahina REQUIRED)
        elseif(EXISTS "${MAHINA_DIR}/CMakeLists.txt")
            add_subdirectory("${MAHINA_DIR}" mahina)
        else()
            include(FetchContent)
            FetchContent_Declare(mahina
                GIT_REPOSITORY ${MAHINA_GIT_REPOSITORY}
                GIT_TAG        ${MAHINA_GIT_TAG}
            )
            FetchContent_MakeAvailable(mahina)
        endif()
    endif()

    add_subdirectory(app)
    add_subdirectory(translations)
endif()

if(IRCADE_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()

if(IRCADE_FUZZ)
    add_subdirectory(fuzz)
endif()
