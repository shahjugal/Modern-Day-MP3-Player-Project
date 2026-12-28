#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "FrameImage.hpp"
#include "platform/IClock.hpp"
#include "platform/IDisplay.hpp"

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;
typedef struct _lv_display_t lv_display_t;

namespace player::platform {

class WindowsDisplay final : public IDisplay {
public:
    WindowsDisplay(IClock& clock, uint16_t width, uint16_t height,
                   const std::string& title = "Modern Player", bool headless = false);
    ~WindowsDisplay() override;

    WindowsDisplay(const WindowsDisplay&) = delete;
    WindowsDisplay& operator=(const WindowsDisplay&) = delete;

    bool IsInitialized() const { return initialized_; }

    uint16_t Width() const override { return width_; }
    uint16_t Height() const override { return height_; }
    void SetDimensions(uint16_t width, uint16_t height) override;
    void SetBacklight(uint8_t levelPercent) override;
    void SetPower(bool on) override;
    void RenderTick() override;
    uint32_t RenderTickMs();

    void Resize(uint16_t width, uint16_t height);
    void SetTitle(const std::string& title);

    // Forces a synchronous LVGL refresh and returns the latest framebuffer as RGB888.
    void ForceRefresh();
    Rgb888Image CaptureFrame() const;

    // Called by the LVGL flush callback to upload dirty RGB565 pixels.
    void UpdateRect(int x, int y, int w, int h, const uint8_t* pxMap, int pitch);

private:
    bool AllocateSurfaceAndBuffers(uint16_t width, uint16_t height);
    void Present();

    static uint32_t TickCallback();

    IClock& clock_;
    uint16_t width_ = 0;
    uint16_t height_ = 0;
    uint8_t backlightPercent_ = 100;
    bool poweredOn_ = true;
    bool frameDirty_ = false;
    bool headless_ = false;
    bool sdlVideoInitialized_ = false;
    bool initialized_ = false;

    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture* texture_ = nullptr;
    lv_display_t* display_ = nullptr;
    std::vector<uint64_t> drawBuffer_;
    std::vector<uint8_t> lastRgb565_;

    static IClock* s_tickClock_;
};

}  // namespace player::platform
