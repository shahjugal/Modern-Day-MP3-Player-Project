include(GoogleTest)

add_executable(player_unit_tests
    unit/AppTest.cpp
    unit/ArtworkPolicyTest.cpp
    unit/DisplayProfileTest.cpp
    unit/EventBusTest.cpp
    unit/LogCaptureTest.cpp
    unit/MusicLibraryTest.cpp
    unit/MusicViewStateTest.cpp
    unit/NavigationStackTest.cpp
    unit/PcmMixerTest.cpp
    unit/PlaybackServiceTest.cpp
    unit/SettingsManagerTest.cpp
    unit/SettingsViewStateTest.cpp
    unit/ThemeTokensTest.cpp
    unit/WorkoutCoreTest.cpp
    unit/WorkoutViewStateTest.cpp
)

target_link_libraries(player_unit_tests
    PRIVATE
        player_core
        player_theme_tokens
        player_presentation_models
        GTest::gtest_main
)

target_compile_features(player_unit_tests PRIVATE cxx_std_17)

if(MSVC)
    target_compile_options(player_unit_tests PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(player_unit_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()

gtest_discover_tests(player_unit_tests)

if(PLAYER_BUILD_SIMULATOR)
    # Storage tests link only player_windows_storage (zero SDL2/LVGL dependencies).
    add_executable(player_storage_tests
        unit/WindowsStorageTest.cpp
    )

    target_link_libraries(player_storage_tests
        PRIVATE
            player_windows_storage
            GTest::gtest_main
    )

    target_compile_features(player_storage_tests PRIVATE cxx_std_17)

    if(MSVC)
        target_compile_options(player_storage_tests PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(player_storage_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    gtest_discover_tests(player_storage_tests)

    # Audio pipeline tests run headless under SDL dummy audio driver (separate from pure unit tests).
    add_executable(player_audio_tests
        unit/AudioPipelineTest.cpp
    )

    target_link_libraries(player_audio_tests
        PRIVATE
            player_core
            player_platform_windows
            GTest::gtest_main
    )

    target_compile_features(player_audio_tests PRIVATE cxx_std_17)
    target_compile_definitions(player_audio_tests
        PRIVATE
            PLAYER_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
    )

    if(MSVC)
        target_compile_options(player_audio_tests PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(player_audio_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    if(WIN32)
        add_custom_command(TARGET player_audio_tests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:player_audio_tests>
                $<TARGET_FILE_DIR:player_audio_tests>
            COMMAND_EXPAND_LISTS
        )
    endif()

    gtest_discover_tests(player_audio_tests)

    if(PLAYER_APP_WORKOUT)
        add_executable(player_visual_tests
            visual/VisualRegressionTest.cpp
        )

        target_link_libraries(player_visual_tests
            PRIVATE
                player_core
                player_os_shell
                player_presentation
                player_app_music
                player_app_settings
                player_app_workout
                player_platform_windows
        )

        target_compile_features(player_visual_tests PRIVATE cxx_std_17)
        target_compile_definitions(player_visual_tests
            PRIVATE
                PLAYER_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/visual/golden"
                PLAYER_SCREENSHOT_DIR="${CMAKE_SOURCE_DIR}/build/screenshots"
        )

        if(MSVC)
            target_compile_options(player_visual_tests PRIVATE /W4 /permissive- /utf-8)
        else()
            target_compile_options(player_visual_tests PRIVATE -Wall -Wextra -Wpedantic)
        endif()

        if(WIN32)
            add_custom_command(TARGET player_visual_tests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_RUNTIME_DLLS:player_visual_tests>
                    $<TARGET_FILE_DIR:player_visual_tests>
                COMMAND_EXPAND_LISTS
            )
        endif()

        add_test(NAME VisualRegressionTests COMMAND player_visual_tests)
    endif()

    set(PLAYER_INTEGRATION_TEST_SRCS
        integration/WorkbenchFlowTest.cpp
    )
    if(PLAYER_APP_WORKOUT)
        list(APPEND PLAYER_INTEGRATION_TEST_SRCS
            integration/WorkoutFlowTest.cpp
            integration/WorkoutServiceTest.cpp
        )
    endif()

    add_executable(player_integration_tests
        ${PLAYER_INTEGRATION_TEST_SRCS}
    )

    target_link_libraries(player_integration_tests
        PRIVATE
            player_core
            player_os_shell
            player_presentation
            player_app_music
            player_app_settings
            $<$<BOOL:${PLAYER_APP_WORKOUT}>:player_app_workout>
            player_platform_windows
            player_windows_storage
            GTest::gtest_main
    )

    target_compile_features(player_integration_tests PRIVATE cxx_std_17)
    target_compile_definitions(player_integration_tests
        PRIVATE
            PLAYER_ENABLE_DEV_SETTINGS=1
            PLAYER_SCREENSHOT_DIR="${CMAKE_SOURCE_DIR}/build/screenshots"
    )

    if(MSVC)
        target_compile_options(player_integration_tests PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(player_integration_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    if(WIN32)
        add_custom_command(TARGET player_integration_tests POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_RUNTIME_DLLS:player_integration_tests>
                $<TARGET_FILE_DIR:player_integration_tests>
            COMMAND_EXPAND_LISTS
        )
    endif()

    gtest_discover_tests(player_integration_tests)
endif()
