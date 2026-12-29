# Pure non-LVGL design tokens so unit tests stay headless and fast.
add_library(player_theme_tokens INTERFACE)
add_library(player::theme_tokens ALIAS player_theme_tokens)

target_include_directories(player_theme_tokens
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(player_theme_tokens
    INTERFACE
        player_core
)

target_compile_features(player_theme_tokens INTERFACE cxx_std_17)

include(${CMAKE_SOURCE_DIR}/cmake/PlayerSources.cmake)

# Pure non-LVGL view-state models so unit tests stay headless and zero-LVGL.
add_library(player_presentation_models STATIC
    ${PLAYER_PRESENTATION_MODEL_SRCS}
)

target_include_directories(player_presentation_models
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(player_presentation_models
    PUBLIC
        player_core
        player_theme_tokens
)

target_compile_features(player_presentation_models PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(player_presentation_models PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(player_presentation_models PRIVATE -Wall -Wextra -Wpedantic)
endif()

# OS shell contracts, static registry, media session router, and SystemBus host controller.
# Zero dependencies on Music, Workout, or Settings app modules.
add_library(player_os_shell STATIC
    ${PLAYER_OS_SHELL_SRCS}
)

add_library(player::os_shell ALIAS player_os_shell)

target_include_directories(player_os_shell
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(player_os_shell
    PUBLIC
        player_core
        player_theme_tokens
        lvgl
)

target_compile_features(player_os_shell PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(player_os_shell PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(player_os_shell PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Shared presentation base (common widgets, navigation, theme, Home shell, blur/artwork helpers).
add_library(player_presentation STATIC
    ${PLAYER_PRESENTATION_UI_SRCS}
)

add_library(player::presentation ALIAS player_presentation)

target_include_directories(player_presentation
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE
        ${CMAKE_SOURCE_DIR}/assets
    SYSTEM PRIVATE
        ${lvgl_SOURCE_DIR}/src/libs
)

target_link_libraries(player_presentation
    PUBLIC
        player_core
        player_theme_tokens
        player_presentation_models
        player_os_shell
        lvgl
)

target_compile_features(player_presentation PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(player_presentation PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(player_presentation PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Built-in Music app module library.
add_library(player_app_music STATIC
    ${PLAYER_APP_MUSIC_SRCS}
)

add_library(player::app_music ALIAS player_app_music)

target_include_directories(player_app_music
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE
        ${CMAKE_SOURCE_DIR}/assets
)

target_link_libraries(player_app_music
    PUBLIC
        player_presentation
)

target_compile_features(player_app_music PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(player_app_music PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(player_app_music PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Built-in Settings app module library.
add_library(player_app_settings STATIC
    ${PLAYER_APP_SETTINGS_SRCS}
)

add_library(player::app_settings ALIAS player_app_settings)

target_include_directories(player_app_settings
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE
        ${CMAKE_SOURCE_DIR}/assets
)

target_link_libraries(player_app_settings
    PUBLIC
        player_presentation
)

target_compile_features(player_app_settings PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(player_app_settings PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(player_app_settings PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Optional built-in Workout app module library (toggle via -DPLAYER_APP_WORKOUT=OFF).
if(PLAYER_APP_WORKOUT)
    add_library(player_app_workout STATIC
        ${PLAYER_APP_WORKOUT_SRCS}
    )

    add_library(player::app_workout ALIAS player_app_workout)

    target_include_directories(player_app_workout
        PUBLIC
            ${CMAKE_CURRENT_SOURCE_DIR}/include
            ${CMAKE_CURRENT_SOURCE_DIR}
        PRIVATE
            ${CMAKE_SOURCE_DIR}/assets
    )

    target_link_libraries(player_app_workout
        PUBLIC
            player_presentation
    )

    target_compile_features(player_app_workout PUBLIC cxx_std_17)

    if(MSVC)
        target_compile_options(player_app_workout PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(player_app_workout PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()
