/**
 * @file lv_conf.h
 * Shared LVGL v9.6.1 configuration for Modern Player (Windows simulator & ESP32-S3).
 */

/* clang-format off */
#if 1

#ifndef LV_CONF_H
#define LV_CONF_H

/*============================================================================
 * MEMORY AND STANDARD LIBRARY
 *============================================================================*/
#define LV_USE_STDLIB_MALLOC LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_STRING LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_BUILTIN

#if LV_USE_STDLIB_MALLOC == LV_STDLIB_BUILTIN
    /* Sized for RGB565 GIF canvas (~307 KB @ 480x320) + cover decode buffers within PSRAM budget. */
    #ifndef LV_MEM_SIZE
        #define LV_MEM_SIZE (4 * 1024 * 1024U)
    #endif
#endif

/*============================================================================
 * HAL / COLOR / DISPLAY
 *============================================================================*/
/* LVGL v9.6 selects RGB565 via LV_COLOR_FORMAT_DEFAULT. */
#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_RGB565
#define LV_DRAW_SW_SUPPORT_RGB565 1
#define LV_DEF_REFR_PERIOD 16
#define LV_DPI_DEF 130

/* Keep LVGL's built-in SDL backend disabled; we use a thin custom SDL2 display bridge. */
#define LV_USE_SDL 0
#define LV_USE_OS LV_OS_NONE

#if defined(ESP_PLATFORM)
    /* On ESP32-S3, route LVGL's heap to Octal PSRAM when enabled so internal SRAM stays DMA-free. */
    #undef LV_USE_STDLIB_MALLOC
    #define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#endif

/*============================================================================
 * LOGGING
 *============================================================================*/
#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 1
#define LV_LOG_USE_TIMESTAMP 1
#define LV_LOG_USE_FILE_LINE 1

/*============================================================================
 * FONTS
 *============================================================================*/
#define LV_FONT_MONTSERRAT_10 1
#define LV_FONT_MONTSERRAT_12 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_18 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_22 1
#define LV_FONT_MONTSERRAT_24 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_32 1
#define LV_FONT_DEFAULT LV_FONT_DEFAULT_MONTSERRAT_14

/*============================================================================
 * CORE FEATURES, LAYOUTS, THEMES & WIDGETS
 *============================================================================*/
#define LV_USE_FLEX 1
#define LV_USE_GRID 1
#define LV_USE_OBSERVER 1
#define LV_USE_THEME_DEFAULT 1
#define LV_USE_THEME_SIMPLE 1

#define LV_USE_ARC 1
#define LV_USE_BAR 1
#define LV_USE_BUTTON 1
#define LV_USE_BUTTONMATRIX 1
#define LV_USE_GIF 1
#if defined(PLAYER_BOARD_PROFILE_QEMU) && PLAYER_BOARD_PROFILE_QEMU
    /* Non-PSRAM QEMU has ~336 KB SRAM total; keep GIF decode cache off there only. */
    #define LV_GIF_CACHE_DECODE_DATA 0
#else
    #define LV_GIF_CACHE_DECODE_DATA 1
#endif
#define LV_USE_IMAGE 1
#define LV_USE_LABEL 1
#define LV_USE_LIST 1
#define LV_USE_SLIDER 1
#define LV_USE_SNAPSHOT 1
#define LV_USE_SPINNER 1

#define LV_USE_TJPGD 1
#define LV_USE_LODEPNG 1
#define LV_USE_FS_MEMFS 1
#define LV_FS_MEMFS_LETTER 'M'

/*============================================================================
 * OPTIONAL MODULES
 *============================================================================*/
#define LV_USE_THORVG 0
#define LV_BUILD_EXAMPLES 0
#define LV_BUILD_DEMOS 0

#endif /* LV_CONF_H */

#endif /* End of "Content enable" */
