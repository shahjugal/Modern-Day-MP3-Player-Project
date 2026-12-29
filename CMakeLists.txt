cmake_minimum_required(VERSION 3.21)

project(modern_player LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PLAYER_BUILD_SIMULATOR "Build desktop simulator dependencies and targets" ON)
option(PLAYER_BUILD_TESTS "Build unit tests" ON)
option(PLAYER_ENABLE_DEV_SETTINGS "Show Developer section (UI Style switch) in Settings" ON)
option(PLAYER_APP_WORKOUT "Build and register built-in Workout app module" ON)

add_compile_definitions(
    PLAYER_ENABLE_DEV_SETTINGS=$<BOOL:${PLAYER_ENABLE_DEV_SETTINGS}>
    PLAYER_APP_WORKOUT_ENABLED=$<BOOL:${PLAYER_APP_WORKOUT}>
)

if(PLAYER_BUILD_TESTS)
    enable_testing()
endif()

include(cmake/Dependencies.cmake)

add_subdirectory(platform/interfaces)
add_subdirectory(core)
add_subdirectory(presentation)

if(PLAYER_BUILD_SIMULATOR)
    add_subdirectory(platform/windows)
    add_subdirectory(simulator/desktop)
endif()

if(PLAYER_BUILD_TESTS)
    add_subdirectory(tests)
endif()
