# Pure Win32/local-filesystem storage target with zero SDL2/LVGL dependencies.
add_library(player_windows_storage STATIC
    LocalDirectoryStorage.cpp
    LocalDirectoryStorageStreams.cpp
    WindowsInternalStorage.cpp
    WindowsRemovableStorage.cpp
)

target_include_directories(player_windows_storage
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(player_windows_storage
    PUBLIC
        player_platform_interfaces
)

target_compile_features(player_windows_storage PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(player_windows_storage PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(player_windows_storage PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_library(player_platform_windows STATIC
    FrameImage.cpp
    WindowsAudio.cpp
    WindowsClock.cpp
    WindowsDisplay.cpp
    WindowsInput.cpp
    WindowsPowerManager.cpp
    WindowsSystemStats.cpp
)

add_library(player::platform_windows ALIAS player_platform_windows)

target_include_directories(player_platform_windows
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(player_platform_windows
    PUBLIC
        player_platform_interfaces
        player_windows_storage
        SDL2::SDL2
        lvgl
)

target_compile_features(player_platform_windows PUBLIC cxx_std_17)
target_compile_definitions(player_platform_windows PUBLIC SDL_MAIN_HANDLED)

if(MSVC)
    target_compile_options(player_platform_windows PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(player_platform_windows PRIVATE -Wall -Wextra -Wpedantic)
endif()
