#include "WindowsDisplay.hpp"

#include <SDL.h>
#include <SDL_syswm.h>
#include <lvgl.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace player::platform {

namespace {

void LvglFlushCallback(lv_display_t* disp, const lv_area_t* area, uint8_t* pxMap) {
    auto* self = static_cast<WindowsDisplay*>(lv_display_get_user_data(disp));
    if (self != nullptr && area != nullptr && pxMap != nullptr) {
        const int w = area->x2 - area->x1 + 1;
        const int h = area->y2 - area->y1 + 1;
        const lv_draw_buf_t* activeBuf = lv_display_get_buf_active(disp);
        const int pitch = activeBuf != nullptr ? static_cast<int>(activeBuf->header.stride)
                                               : w * static_cast<int>(sizeof(uint16_t));
        self->UpdateRect(area->x1, area->y1, w, h, pxMap, pitch);
    }
    lv_display_flush_ready(disp);
}

}  // namespace

IClock* WindowsDisplay::s_tickClock_ = nullptr;

WindowsDisplay::WindowsDisplay(IClock& clock, uint16_t width, uint16_t height,
                               const std::string& title, bool headless)
    : clock_(clock), width_(width), height_(height), headless_(headless) {
    if (width_ == 0 || height_ == 0) {
        std::fprintf(stderr, "WindowsDisplay: invalid dimensions %ux%u\n", width_, height_);
        return;
    }

    if (headless_) {
        SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy");
    }

    SDL_SetMainReady();
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "WindowsDisplay: SDL_InitSubSystem failed: %s\n", SDL_GetError());
        return;
    }
    sdlVideoInitialized_ = true;

    const Uint32 windowFlags = headless_ ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN;
    window_ = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               width_, height_, windowFlags);
    if (window_ == nullptr) {
        std::fprintf(stderr, "WindowsDisplay: SDL_CreateWindow failed: %s\n", SDL_GetError());
        return;
    }

#if defined(_WIN32)
    if (!headless_) {
        SDL_SysWMinfo wmInfo{};
        SDL_VERSION(&wmInfo.version);
        if (SDL_GetWindowWMInfo(window_, &wmInfo) == SDL_TRUE && wmInfo.info.win.window != nullptr) {
            HINSTANCE hInst = GetModuleHandleW(nullptr);
            auto setIcon = [&wmInfo, hInst](WPARAM slot, int metric) {
                const int sz = GetSystemMetrics(metric);
                HANDLE icon = LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, sz, sz,
                                         LR_DEFAULTCOLOR | LR_SHARED);
                if (icon != nullptr) {
                    SendMessageW(wmInfo.info.win.window, WM_SETICON, slot,
                                 reinterpret_cast<LPARAM>(icon));
                }
            };
            setIcon(ICON_BIG, SM_CXICON);
            setIcon(ICON_SMALL, SM_CXSMICON);
        }
    }
#endif

    const Uint32 renderFlags =
        headless_ ? SDL_RENDERER_SOFTWARE : (SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    renderer_ = SDL_CreateRenderer(window_, -1, renderFlags);
    if (renderer_ == nullptr) {
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    }
    if (renderer_ == nullptr) {
        std::fprintf(stderr, "WindowsDisplay: SDL_CreateRenderer failed: %s\n", SDL_GetError());
        return;
    }

    if (!lv_is_initialized()) {
        lv_init();
    }
    s_tickClock_ = &clock_;
    lv_tick_set_cb(&WindowsDisplay::TickCallback);

    display_ = lv_display_create(width_, height_);
    if (display_ == nullptr) {
        std::fprintf(stderr, "WindowsDisplay: lv_display_create failed\n");
        return;
    }
    lv_display_set_color_format(display_, LV_COLOR_FORMAT_RGB565);
    lv_display_set_user_data(display_, this);
    lv_display_set_flush_cb(display_, &LvglFlushCallback);

    if (!AllocateSurfaceAndBuffers(width_, height_)) {
        return;
    }

    initialized_ = true;
}

WindowsDisplay::~WindowsDisplay() {
    if (display_ != nullptr) {
        lv_display_delete(display_);
        display_ = nullptr;
    }
    if (s_tickClock_ == &clock_) {
        lv_tick_set_cb(nullptr);
        s_tickClock_ = nullptr;
    }
    if (texture_ != nullptr) {
        SDL_DestroyTexture(texture_);
        texture_ = nullptr;
    }
    if (renderer_ != nullptr) {
        SDL_DestroyRenderer(renderer_);
        renderer_ = nullptr;
    }
    if (window_ != nullptr) {
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
    if (sdlVideoInitialized_) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        sdlVideoInitialized_ = false;
    }
}

void WindowsDisplay::SetDimensions(uint16_t width, uint16_t height) {
    if (!initialized_ || width == 0 || height == 0) {
        return;
    }
    if (width == width_ && height == height_) {
        return;
    }

    width_ = width;
    height_ = height;

    SDL_SetWindowSize(window_, width_, height_);
    SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);

    lv_display_set_resolution(display_, width_, height_);
    if (!AllocateSurfaceAndBuffers(width_, height_)) {
        return;
    }

    lv_obj_invalidate(lv_screen_active());
    frameDirty_ = true;
}

void WindowsDisplay::Resize(uint16_t width, uint16_t height) {
    SetDimensions(width, height);
}

void WindowsDisplay::SetTitle(const std::string& title) {
    if (window_ != nullptr) {
        SDL_SetWindowTitle(window_, title.c_str());
    }
}

void WindowsDisplay::SetBacklight(uint8_t levelPercent) {
    const uint8_t clamped = std::min<uint8_t>(levelPercent, 100);
    if (backlightPercent_ != clamped) {
        backlightPercent_ = clamped;
        frameDirty_ = true;
    }
}

void WindowsDisplay::SetPower(bool on) {
    if (poweredOn_ != on) {
        poweredOn_ = on;
        frameDirty_ = true;
    }
}

void WindowsDisplay::RenderTick() {
    (void)RenderTickMs();
}

uint32_t WindowsDisplay::RenderTickMs() {
    if (!initialized_) {
        return 16U;
    }
    const uint32_t waitMs = lv_timer_handler();
    if (frameDirty_) {
        Present();
        frameDirty_ = false;
    }
    return waitMs;
}

bool WindowsDisplay::AllocateSurfaceAndBuffers(uint16_t width, uint16_t height) {
    SDL_Texture* newTexture = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGB565,
                                                SDL_TEXTUREACCESS_STREAMING, width, height);
    if (newTexture == nullptr) {
        std::fprintf(stderr, "WindowsDisplay: SDL_CreateTexture(%ux%u) failed: %s\n", width,
                     height, SDL_GetError());
        return false;
    }

    if (texture_ != nullptr) {
        SDL_DestroyTexture(texture_);
    }
    texture_ = newTexture;

    const uint32_t stride = lv_draw_buf_width_to_stride(width, LV_COLOR_FORMAT_RGB565);
    const size_t bufBytes = static_cast<size_t>(stride) * height;
    drawBuffer_.assign((bufBytes + sizeof(uint64_t) - 1) / sizeof(uint64_t), 0);
    lastRgb565_.assign(static_cast<std::size_t>(width) * height * sizeof(uint16_t), 0);

    lv_display_set_buffers(display_, drawBuffer_.data(), nullptr, static_cast<uint32_t>(bufBytes),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    return true;
}

void WindowsDisplay::Present() {
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
    SDL_RenderClear(renderer_);

    if (poweredOn_ && texture_ != nullptr) {
        const Uint8 mod = static_cast<Uint8>((static_cast<uint16_t>(backlightPercent_) * 255U) / 100U);
        SDL_SetTextureColorMod(texture_, mod, mod, mod);
        SDL_RenderCopy(renderer_, texture_, nullptr, nullptr);
    }

    SDL_RenderPresent(renderer_);
}

uint32_t WindowsDisplay::TickCallback() {
    return s_tickClock_ != nullptr ? static_cast<uint32_t>(s_tickClock_->NowMs()) : 0U;
}

void WindowsDisplay::ForceRefresh() {
    if (!initialized_ || display_ == nullptr) {
        return;
    }
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(display_);
    if (frameDirty_) {
        Present();
        frameDirty_ = false;
    }
}

Rgb888Image WindowsDisplay::CaptureFrame() const {
    if (!initialized_ || width_ == 0 || height_ == 0) {
        return Rgb888Image{};
    }
    if (!poweredOn_) {
        Rgb888Image black;
        black.width = width_;
        black.height = height_;
        black.rgb.assign(static_cast<std::size_t>(width_) * height_ * 3U, 0);
        return black;
    }
    return ConvertRgb565ToRgb888(lastRgb565_.data(), width_, height_,
                                  static_cast<int>(width_ * sizeof(uint16_t)));
}

void WindowsDisplay::UpdateRect(int x, int y, int w, int h, const uint8_t* pxMap, int pitch) {
    if (texture_ == nullptr || pxMap == nullptr) {
        return;
    }
    const SDL_Rect rect{x, y, w, h};
    SDL_UpdateTexture(texture_, &rect, pxMap, pitch);

    const int copyW = std::min(w, static_cast<int>(width_) - x);
    const int copyH = std::min(h, static_cast<int>(height_) - y);
    const std::size_t dstPitch = static_cast<std::size_t>(width_) * sizeof(uint16_t);
    for (int row = 0; row < copyH; ++row) {
        const std::size_t dstOffset =
            static_cast<std::size_t>(y + row) * dstPitch + static_cast<std::size_t>(x) * 2U;
        const std::size_t srcOffset = static_cast<std::size_t>(row) * static_cast<std::size_t>(pitch);
        std::memcpy(lastRgb565_.data() + dstOffset, pxMap + srcOffset,
                    static_cast<std::size_t>(copyW) * sizeof(uint16_t));
    }

    frameDirty_ = true;
}

}  // namespace player::platform
