include(${CMAKE_SOURCE_DIR}/cmake/PlayerSources.cmake)

add_library(player_core STATIC
    ${PLAYER_CORE_SRCS}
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
