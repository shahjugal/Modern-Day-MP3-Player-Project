set(ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")

if(EXISTS "${ROOT}/build/windows-debug/_deps/lvgl-src/CMakeLists.txt")
    set(PLAYER_LVGL_DIR "${ROOT}/build/windows-debug/_deps/lvgl-src")
elseif(EXISTS "${ROOT}/build/windows-release/_deps/lvgl-src/CMakeLists.txt")
    set(PLAYER_LVGL_DIR "${ROOT}/build/windows-release/_deps/lvgl-src")
else()
    set(PLAYER_LVGL_DIR "${CMAKE_CURRENT_LIST_DIR}/../components/lvgl")
endif()

if(EXISTS "${ROOT}/build/windows-debug/_deps/dr_libs-src/dr_mp3.h")
    set(PLAYER_DR_LIBS_DIR "${ROOT}/build/windows-debug/_deps/dr_libs-src")
else()
    set(PLAYER_DR_LIBS_DIR "${ROOT}/build/windows-release/_deps/dr_libs-src")
endif()

set(CORE_SRCS
    "${ROOT}/core/application/events/HardwareEventTranslator.cpp"
    "${ROOT}/core/application/events/SystemBus.cpp"
    "${ROOT}/core/application/logging/LogCapture.cpp"
    "${ROOT}/core/application/logging/RotatingFileLogSink.cpp"
    "${ROOT}/core/application/music/ArtworkPolicy.cpp"
    "${ROOT}/core/application/music/FlacDecoder.cpp"
    "${ROOT}/core/application/music/FlacParser.cpp"
    "${ROOT}/core/application/music/Id3Parser.cpp"
    "${ROOT}/core/application/music/LibraryIndexStore.cpp"
    "${ROOT}/core/application/music/LibraryIndexWriter.cpp"
    "${ROOT}/core/application/music/Mp3Decoder.cpp"
    "${ROOT}/core/application/music/MultiCodecDecoder.cpp"
    "${ROOT}/core/application/music/MusicLibraryService.cpp"
    "${ROOT}/core/application/music/PlaybackService.cpp"
    "${ROOT}/core/application/settings/SettingsManager.cpp"
    "${ROOT}/core/application/workout/WorkoutDefaults.cpp"
    "${ROOT}/core/application/workout/WorkoutJson.cpp"
    "${ROOT}/core/application/workout/WorkoutService.cpp"
    "${ROOT}/core/application/workout/WorkoutStore.cpp"
    "${ROOT}/core/application/workout/WorkoutStoreCodec.cpp"
    "${ROOT}/core/application/workout/WorkoutTransferService.cpp"
    "${ROOT}/core/src/App.cpp"
    "${ROOT}/core/src/DisplayProfile.cpp"
)

set(PRES_SRCS
    "${ROOT}/presentation/apps/MusicAppModule.cpp"
    "${ROOT}/presentation/apps/SettingsAppModule.cpp"
    "${ROOT}/presentation/apps/WorkoutAppModule.cpp"
    "${ROOT}/presentation/common/components/BootScreen.cpp"
    "${ROOT}/presentation/common/components/FocusList.cpp"
    "${ROOT}/presentation/common/components/SentinelRing.cpp"
    "${ROOT}/presentation/common/components/StatusBar.cpp"
    "${ROOT}/presentation/common/fs/LvglStorageBridge.cpp"
    "${ROOT}/presentation/common/navigation/Navigator.cpp"
    "${ROOT}/presentation/common/theme/Theme.cpp"
    "${ROOT}/presentation/shell/AppRegistry.cpp"
    "${ROOT}/presentation/shell/ShellHostController.cpp"
    "${ROOT}/presentation/shell/SystemSlotProviders.cpp"
    "${ROOT}/presentation/home/HomeScreen.cpp"
    "${ROOT}/presentation/home/layouts/HomeQvgaLayout.cpp"
    "${ROOT}/presentation/home/layouts/HomeCompactLayout.cpp"
    "${ROOT}/presentation/home/layouts/HomeStandardLayout.cpp"
    "${ROOT}/presentation/home/layouts/HomeWideLayout.cpp"
    "${ROOT}/presentation/music/CoverArtDecoder.cpp"
    "${ROOT}/presentation/music/MusicMenuScreen.cpp"
    "${ROOT}/presentation/music/MusicLibraryScreen.cpp"
    "${ROOT}/presentation/music/MusicPresenter.cpp"
    "${ROOT}/presentation/music/MusicViewState.cpp"
    "${ROOT}/presentation/music/ThumbnailCache.cpp"
    "${ROOT}/presentation/music/NowPlayingScreen.cpp"
    "${ROOT}/presentation/music/PlaylistPickerScreen.cpp"
    "${ROOT}/presentation/music/QueueAndRateScreen.cpp"
    "${ROOT}/presentation/music/layouts/NowPlayingQvgaLayout.cpp"
    "${ROOT}/presentation/music/layouts/NowPlayingCompactLayout.cpp"
    "${ROOT}/presentation/music/layouts/NowPlayingStandardLayout.cpp"
    "${ROOT}/presentation/music/layouts/NowPlayingWideLayout.cpp"
    "${ROOT}/presentation/settings/SettingsPresenter.cpp"
    "${ROOT}/presentation/settings/SettingsScreen.cpp"
    "${ROOT}/presentation/settings/SettingsViewState.cpp"
    "${ROOT}/presentation/settings/layouts/SettingsQvgaLayout.cpp"
    "${ROOT}/presentation/settings/layouts/SettingsCompactLayout.cpp"
    "${ROOT}/presentation/settings/layouts/SettingsStandardLayout.cpp"
    "${ROOT}/presentation/settings/layouts/SettingsWideLayout.cpp"
    "${ROOT}/presentation/workbench/UiScreenFactory.cpp"
    "${ROOT}/presentation/workbench/WorkbenchGaussianBlur.cpp"
    "${ROOT}/presentation/workbench/WorkbenchHomeLayouts.cpp"
    "${ROOT}/presentation/workbench/WorkbenchHomeMedia.cpp"
    "${ROOT}/presentation/workbench/WorkbenchHomeScreen.cpp"
    "${ROOT}/presentation/workbench/WorkbenchLoadingOverlay.cpp"
    "${ROOT}/presentation/workbench/WorkbenchMediaIcons.cpp"
    "${ROOT}/presentation/workbench/WorkbenchMusicListHelpers.cpp"
    "${ROOT}/presentation/workbench/WorkbenchMusicListScreens.cpp"
    "${ROOT}/presentation/workbench/WorkbenchMusicMenuScreen.cpp"
    "${ROOT}/presentation/workbench/WorkbenchPlaylistPickerScreen.cpp"
    "${ROOT}/presentation/workbench/WorkbenchNowPlayingLayouts.cpp"
    "${ROOT}/presentation/workbench/WorkbenchNowPlayingOverlays.cpp"
    "${ROOT}/presentation/workbench/WorkbenchNowPlayingScreen.cpp"
    "${ROOT}/presentation/workbench/WorkbenchSettingsPanes.cpp"
    "${ROOT}/presentation/workbench/WorkbenchSettingsScreen.cpp"
    "${ROOT}/presentation/workbench/WorkbenchSlotPickerCarousel.cpp"
    "${ROOT}/presentation/workbench/WorkbenchSlotPickerOverlay.cpp"
    "${ROOT}/presentation/workbench/WorkbenchStatusBar.cpp"
    "${ROOT}/presentation/workbench/WorkbenchTheme.cpp"
    "${ROOT}/presentation/workbench/WorkbenchToast.cpp"
    "${ROOT}/presentation/workbench/WorkbenchVolumeHud.cpp"
    "${ROOT}/presentation/workbench/WorkbenchWallpapers.cpp"
    "${ROOT}/presentation/workbench/workout/WorkbenchBodyPartIcons.cpp"
    "${ROOT}/presentation/workbench/workout/WorkbenchWorkoutActiveScreen.cpp"
    "${ROOT}/presentation/workbench/workout/WorkbenchWorkoutExercisesScreen.cpp"
    "${ROOT}/presentation/workbench/workout/WorkbenchWorkoutHistoryScreen.cpp"
    "${ROOT}/presentation/workbench/workout/WorkbenchWorkoutHubScreen.cpp"
    "${ROOT}/presentation/workbench/workout/WorkbenchWorkoutRoutinesScreen.cpp"
    "${ROOT}/presentation/workbench/workout/WorkbenchWorkoutTransferScreen.cpp"
    "${ROOT}/presentation/workout/WorkoutHomeScreen.cpp"
    "${ROOT}/presentation/workout/WorkoutHistoryScreen.cpp"
    "${ROOT}/presentation/workout/WorkoutExportScreen.cpp"
    "${ROOT}/presentation/workout/WorkoutSessionScreen.cpp"
    "${ROOT}/presentation/workout/WorkoutViewState.cpp"
    "${ROOT}/presentation/workout/layouts/WorkoutSessionQvgaLayout.cpp"
    "${ROOT}/presentation/workout/layouts/WorkoutSessionCompactLayout.cpp"
    "${ROOT}/presentation/workout/layouts/WorkoutSessionStandardLayout.cpp"
    "${ROOT}/presentation/workout/layouts/WorkoutSessionWideLayout.cpp"
    "${ROOT}/presentation/src/PlaceholderScreen.cpp"
    "${ROOT}/presentation/src/ShellScreen.cpp"
)

set(ESP32_PLATFORM_SRCS
    "${ROOT}/platform/esp32s3/BootDiagnostics.cpp"
    "${ROOT}/platform/esp32s3/Esp32Clock.cpp"
    "${ROOT}/platform/esp32s3/Esp32Display.cpp"
    "${ROOT}/platform/esp32s3/Esp32I2sAudio.cpp"
    "${ROOT}/platform/esp32s3/Esp32Input.cpp"
    "${ROOT}/platform/esp32s3/Esp32InternalStorage.cpp"
    "${ROOT}/platform/esp32s3/Esp32PowerManager.cpp"
    "${ROOT}/platform/esp32s3/Esp32RemovableStorage.cpp"
    "${ROOT}/platform/esp32s3/Esp32SystemStats.cpp"
)

# Resolve LVGL component name from folder basename ("lvgl-src" or "lvgl").
get_filename_component(LVGL_COMP_NAME "${PLAYER_LVGL_DIR}" NAME)

set(EXTRA_BOARD_REQUIRES "")
if(PLAYER_BOARD_PROFILE_QEMU)
    list(APPEND EXTRA_BOARD_REQUIRES espressif__esp_lcd_qemu_rgb)
endif()

idf_component_register(
    SRCS
        "app_main.cpp"
        "QemuDebugBridge.cpp"
        ${CORE_SRCS}
        ${PRES_SRCS}
        ${ESP32_PLATFORM_SRCS}
    INCLUDE_DIRS
        "${ROOT}/config"
        "${ROOT}/platform/interfaces/include"
        "${ROOT}/platform/esp32s3"
        "${ROOT}/core/include"
        "${ROOT}/core"
        "${ROOT}/presentation/include"
        "${ROOT}/presentation"
        "${ROOT}/assets"
        "${PLAYER_DR_LIBS_DIR}"
        "${PLAYER_LVGL_DIR}/src/libs"
    REQUIRES
        ${LVGL_COMP_NAME}
        driver
        esp_timer
        esp_adc
        esp_pm
        sdmmc
        fatfs
        esp_hw_support
        esp_psram
        nvs_flash
        log
        joltwallet__littlefs
        esp_system
        esp_driver_gpio
        esp_driver_ledc
        esp_driver_i2s
        esp_driver_pcnt
        esp_lcd
        ${EXTRA_BOARD_REQUIRES}
)

target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu++17 -Wno-missing-field-initializers)
