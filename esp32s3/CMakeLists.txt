cmake_minimum_required(VERSION 3.21)

set(PLAYER_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
set(PLAYER_BUILD_SIMULATOR OFF CACHE BOOL "" FORCE)
set(PLAYER_BUILD_TESTS OFF CACHE BOOL "" FORCE)

# Reuse exact pinned LVGL v9.6.1 and dr_libs sources fetched by desktop CMake.
include("${CMAKE_CURRENT_LIST_DIR}/resolve_deps.cmake")

set(EXTRA_COMPONENT_DIRS "${PLAYER_LVGL_DIR}")
set(PROJECT_VER "0.3.0-dev")

option(PLAYER_BOARD_PROFILE_QEMU "Build firmware for QEMU 9.2.2 virtual ESP32-S3 LCD/SDMMC target" ON)
option(PLAYER_APP_WORKOUT "Build and register built-in Workout app module" ON)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Force all components (including LVGL) to consume our single shared config/lv_conf.h.
idf_build_set_property(COMPILE_OPTIONS "-DLV_KCONFIG_IGNORE" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-DLV_CONF_INCLUDE_SIMPLE" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-I${PLAYER_REPO_ROOT}/config" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-DPLAYER_ENABLE_DEV_SETTINGS=1" APPEND)
if(PLAYER_APP_WORKOUT)
    idf_build_set_property(COMPILE_OPTIONS "-DPLAYER_APP_WORKOUT_ENABLED=1" APPEND)
else()
    idf_build_set_property(COMPILE_OPTIONS "-DPLAYER_APP_WORKOUT_ENABLED=0" APPEND)
endif()
if(PLAYER_BOARD_PROFILE_QEMU)
    idf_build_set_property(COMPILE_OPTIONS "-DPLAYER_BOARD_PROFILE_QEMU=1" APPEND)
else()
    idf_build_set_property(COMPILE_OPTIONS "-DPLAYER_BOARD_PROFILE_QEMU=0" APPEND)
endif()

project(modern_player_esp32s3)
