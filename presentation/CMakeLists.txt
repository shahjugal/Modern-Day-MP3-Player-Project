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

# Pure non-LVGL view-state models so unit tests stay headless and zero-LVGL.
add_library(player_presentation_models STATIC
    music/MusicViewState.cpp
    settings/SettingsViewState.cpp
    workout/WorkoutViewState.cpp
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
    apps/MusicAppModule.cpp
    apps/SettingsAppModule.cpp
    apps/WorkoutAppModule.cpp
    common/components/BootScreen.cpp
    common/components/FocusList.cpp
    common/components/SentinelRing.cpp
    common/components/StatusBar.cpp
    common/fs/LvglStorageBridge.cpp
    common/navigation/Navigator.cpp
    common/theme/Theme.cpp
    shell/AppRegistry.cpp
    shell/ShellHostController.cpp
    shell/SystemSlotProviders.cpp
    home/HomeScreen.cpp
    home/layouts/HomeQvgaLayout.cpp
    home/layouts/HomeCompactLayout.cpp
    home/layouts/HomeStandardLayout.cpp
    home/layouts/HomeWideLayout.cpp
    music/CoverArtDecoder.cpp
    music/MusicMenuScreen.cpp
    music/MusicLibraryScreen.cpp
    music/MusicPresenter.cpp
    music/ThumbnailCache.cpp
    music/NowPlayingScreen.cpp
    music/PlaylistPickerScreen.cpp
    music/QueueAndRateScreen.cpp
    music/layouts/NowPlayingQvgaLayout.cpp
    music/layouts/NowPlayingCompactLayout.cpp
    music/layouts/NowPlayingStandardLayout.cpp
    music/layouts/NowPlayingWideLayout.cpp
    settings/SettingsPresenter.cpp
    settings/SettingsScreen.cpp
    settings/layouts/SettingsQvgaLayout.cpp
    settings/layouts/SettingsCompactLayout.cpp
    settings/layouts/SettingsStandardLayout.cpp
    settings/layouts/SettingsWideLayout.cpp
    workbench/UiScreenFactory.cpp
    workbench/WorkbenchGaussianBlur.cpp
    workbench/WorkbenchHomeLayouts.cpp
    workbench/WorkbenchHomeMedia.cpp
    workbench/WorkbenchHomeScreen.cpp
    workbench/WorkbenchLoadingOverlay.cpp
    workbench/WorkbenchMediaIcons.cpp
    workbench/WorkbenchMusicListHelpers.cpp
    workbench/WorkbenchMusicListScreens.cpp
    workbench/WorkbenchMusicMenuScreen.cpp
    workbench/WorkbenchPlaylistPickerScreen.cpp
    workbench/WorkbenchNowPlayingLayouts.cpp
    workbench/WorkbenchNowPlayingOverlays.cpp
    workbench/WorkbenchNowPlayingScreen.cpp
    workbench/WorkbenchSettingsPanes.cpp
    workbench/WorkbenchSettingsScreen.cpp
    workbench/WorkbenchSlotPickerCarousel.cpp
    workbench/WorkbenchSlotPickerOverlay.cpp
    workbench/WorkbenchStatusBar.cpp
    workbench/WorkbenchTheme.cpp
    workbench/WorkbenchToast.cpp
    workbench/WorkbenchVolumeHud.cpp
    workbench/WorkbenchWallpapers.cpp
    workbench/workout/WorkbenchBodyPartIcons.cpp
    workbench/workout/WorkbenchWorkoutActiveScreen.cpp
    workbench/workout/WorkbenchWorkoutExercisesScreen.cpp
    workbench/workout/WorkbenchWorkoutHistoryScreen.cpp
    workbench/workout/WorkbenchWorkoutHubScreen.cpp
    workbench/workout/WorkbenchWorkoutRoutinesScreen.cpp
    workbench/workout/WorkbenchWorkoutTransferScreen.cpp
    workout/WorkoutHomeScreen.cpp
    workout/WorkoutHistoryScreen.cpp
    workout/WorkoutExportScreen.cpp
    workout/WorkoutSessionScreen.cpp
    workout/layouts/WorkoutSessionQvgaLayout.cpp
    workout/layouts/WorkoutSessionCompactLayout.cpp
    workout/layouts/WorkoutSessionStandardLayout.cpp
    workout/layouts/WorkoutSessionWideLayout.cpp
    src/PlaceholderScreen.cpp
    src/ShellScreen.cpp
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
