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
        lvgl
)

target_compile_features(player_presentation PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(player_presentation PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(player_presentation PRIVATE -Wall -Wextra -Wpedantic)
endif()
