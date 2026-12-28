cmake_minimum_required(VERSION 3.21)

set(PLAYER_REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")
set(PLAYER_BUILD_SIMULATOR OFF CACHE BOOL "" FORCE)
set(PLAYER_BUILD_TESTS OFF CACHE BOOL "" FORCE)

# Reuse exact pinned LVGL v9.6.1 source fetched by desktop CMake (fallback to components/lvgl).
if(EXISTS "${PLAYER_REPO_ROOT}/build/windows-debug/_deps/lvgl-src/CMakeLists.txt")
    set(PLAYER_LVGL_DIR "${PLAYER_REPO_ROOT}/build/windows-debug/_deps/lvgl-src")
elseif(EXISTS "${PLAYER_REPO_ROOT}/build/windows-release/_deps/lvgl-src/CMakeLists.txt")
    set(PLAYER_LVGL_DIR "${PLAYER_REPO_ROOT}/build/windows-release/_deps/lvgl-src")
elseif(EXISTS "${CMAKE_CURRENT_LIST_DIR}/components/lvgl/CMakeLists.txt")
    set(PLAYER_LVGL_DIR "${CMAKE_CURRENT_LIST_DIR}/components/lvgl")
else()
    message(FATAL_ERROR "LVGL v9.6.1 source not found. Run a desktop CMake configure or place lvgl in esp32s3/components/lvgl.")
endif()

if(EXISTS "${PLAYER_REPO_ROOT}/build/windows-debug/_deps/dr_libs-src/dr_mp3.h")
    set(PLAYER_DR_LIBS_DIR "${PLAYER_REPO_ROOT}/build/windows-debug/_deps/dr_libs-src")
elseif(EXISTS "${PLAYER_REPO_ROOT}/build/windows-release/_deps/dr_libs-src/dr_mp3.h")
    set(PLAYER_DR_LIBS_DIR "${PLAYER_REPO_ROOT}/build/windows-release/_deps/dr_libs-src")
else()
    message(FATAL_ERROR "dr_libs source not found. Run a desktop CMake configure first.")
endif()

set(EXTRA_COMPONENT_DIRS "${PLAYER_LVGL_DIR}")
set(PROJECT_VER "0.3.0-dev")

option(PLAYER_BOARD_PROFILE_QEMU "Build firmware for QEMU 9.2.2 virtual ESP32-S3 LCD/SDMMC target" ON)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Force all components (including LVGL) to consume our single shared config/lv_conf.h.
idf_build_set_property(COMPILE_OPTIONS "-DLV_KCONFIG_IGNORE" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-DLV_CONF_INCLUDE_SIMPLE" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-I${PLAYER_REPO_ROOT}/config" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-DPLAYER_ENABLE_DEV_SETTINGS=1" APPEND)
if(PLAYER_BOARD_PROFILE_QEMU)
    idf_build_set_property(COMPILE_OPTIONS "-DPLAYER_BOARD_PROFILE_QEMU=1" APPEND)
else()
    idf_build_set_property(COMPILE_OPTIONS "-DPLAYER_BOARD_PROFILE_QEMU=0" APPEND)
endif()

project(modern_player_esp32s3)
