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

include("${ROOT}/cmake/PlayerSources.cmake")

set(CORE_SRCS ${PLAYER_CORE_SRCS})
list(TRANSFORM CORE_SRCS PREPEND "${ROOT}/core/")

set(PRES_SRCS ${PLAYER_PRESENTATION_MODEL_SRCS} ${PLAYER_PRESENTATION_UI_SRCS})
list(TRANSFORM PRES_SRCS PREPEND "${ROOT}/presentation/")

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
