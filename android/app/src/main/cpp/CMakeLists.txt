cmake_minimum_required(VERSION 3.22.1)
project(ps3recomp_android LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Pull in the shared ps3rt runtime from the repo root.
set(PS3RECOMP_BUILD_HOST OFF CACHE BOOL "" FORCE)
set(PS3RECOMP_BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../../../.. ps3recomp_build)

find_library(ANDROID_LIB android)
find_library(LOG_LIB log)

add_library(ps3game_native SHARED
    native_main.cpp
)

target_link_libraries(ps3game_native PRIVATE
    ps3rt
    ${ANDROID_LIB}
    ${LOG_LIB}
)
