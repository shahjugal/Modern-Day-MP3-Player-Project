add_executable(modern_player_sim
    main.cpp
    DesktopEventLoop.cpp
    DesktopEventLoopActions.cpp
    DesktopInputPolicy.cpp
    DesktopMaintenance.cpp
    DesktopNavRouting.cpp
    DesktopShellHelpers.cpp
)

target_link_libraries(modern_player_sim
    PRIVATE
        player_core
        player_os_shell
        player_presentation
        player_app_music
        player_app_settings
        $<$<BOOL:${PLAYER_APP_WORKOUT}>:player_app_workout>
        player_platform_windows
)

target_compile_features(modern_player_sim PRIVATE cxx_std_17)

if(MSVC)
    target_compile_options(modern_player_sim PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(modern_player_sim PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    target_sources(modern_player_sim PRIVATE modern_player.rc)
    add_custom_command(TARGET modern_player_sim POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:modern_player_sim>
            $<TARGET_FILE_DIR:modern_player_sim>
        COMMAND_EXPAND_LISTS
    )
endif()
