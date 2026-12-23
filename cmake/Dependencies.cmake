include(FetchContent)

# --- LVGL v9.6.1 (MIT) ---
# Configured via a single shared config/lv_conf.h across desktop and future ESP32 builds.
set(LV_BUILD_CONF_PATH "${CMAKE_SOURCE_DIR}/config/lv_conf.h" CACHE PATH "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
set(LV_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
set(LV_BUILD_TESTS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    lvgl
    GIT_REPOSITORY https://github.com/lvgl/lvgl.git
    GIT_TAG v9.6.1
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(lvgl)

# --- dr_mp3 (mackron/dr_libs, Public Domain / MIT-0) ---
# Chosen over FFmpeg/libmpg123: single zero-dep header, MIT-0/Public Domain,
# streaming read/seek callbacks, and minimal embedded footprint.
FetchContent_Declare(
    dr_libs
    GIT_REPOSITORY https://github.com/mackron/dr_libs.git
    GIT_TAG dfbebc36e7a17a0f9511798c1bd77d96f0e74413
)
FetchContent_MakeAvailable(dr_libs)

# --- SDL2 release-2.30.11 (zlib) — Windows simulator backend only ---
if(PLAYER_BUILD_SIMULATOR)
    set(SDL_SHARED ON CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
        SDL2
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-2.30.11
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(SDL2)
endif()

# --- GoogleTest v1.15.2 (BSD-3-Clause) — unit tests only ---
if(PLAYER_BUILD_TESTS)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.15.2
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(googletest)
endif()
