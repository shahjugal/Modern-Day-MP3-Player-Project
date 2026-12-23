add_library(player_platform_interfaces INTERFACE)
add_library(player::platform_interfaces ALIAS player_platform_interfaces)

target_include_directories(player_platform_interfaces
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_features(player_platform_interfaces INTERFACE cxx_std_17)
