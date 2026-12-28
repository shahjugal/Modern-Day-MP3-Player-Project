add_library(player_core STATIC
    application/events/HardwareEventTranslator.cpp
    application/events/SystemBus.cpp
    application/logging/LogCapture.cpp
    application/logging/RotatingFileLogSink.cpp
    application/music/ArtworkPolicy.cpp
    application/music/FlacDecoder.cpp
    application/music/FlacParser.cpp
    application/music/Id3Parser.cpp
    application/music/LibraryIndexStore.cpp
    application/music/LibraryIndexWriter.cpp
    application/music/Mp3Decoder.cpp
    application/music/MultiCodecDecoder.cpp
    application/music/MusicLibraryService.cpp
    application/music/PlaybackService.cpp
    application/settings/SettingsManager.cpp
    application/workout/WorkoutDefaults.cpp
    application/workout/WorkoutJson.cpp
    application/workout/WorkoutService.cpp
    application/workout/WorkoutStore.cpp
    application/workout/WorkoutStoreCodec.cpp
    application/workout/WorkoutTransferService.cpp
    src/App.cpp
    src/DisplayProfile.cpp
)

add_library(player::core ALIAS player_core)

target_include_directories(player_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}
    SYSTEM PRIVATE
        ${dr_libs_SOURCE_DIR}
)

target_link_libraries(player_core
    PUBLIC
        player_platform_interfaces
)

target_compile_features(player_core PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(player_core PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(player_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
