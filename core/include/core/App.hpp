#pragma once

#include <cstdint>
#include <string>

#include "core/DisplayProfile.hpp"
#include "platform/IClock.hpp"
#include "platform/IDisplay.hpp"
#include "platform/IInput.hpp"

namespace player::core {

enum class ShellEntry {
    Music,
    Workout,
    Settings,
};

struct AppState {
    DisplayProfile displayProfile = DisplayProfile::FromDimensions(480, 320);
    bool displayOn = true;
    uint8_t volumePercent = 65;
    std::string lastStatus = "Press Enter to select";
};

class App {
public:
    App(platform::IClock& clock, platform::IDisplay& display);

    void HandleInput(platform::InputEvent event);
    void SelectEntry(ShellEntry entry);
    void ApplyDisplayPreset(uint16_t width, uint16_t height);
    void SetVolume(uint8_t volumePercent);
    void SetDisplayOn(bool on);

    const AppState& State() const { return state_; }
    std::string FormatWindowTitle() const;

    static const char* ShellEntryName(ShellEntry entry);
    static const char* InputEventName(platform::InputEvent event);

private:
    void AdjustVolume(int delta);

    platform::IClock& clock_;
    platform::IDisplay& display_;
    AppState state_;
};

}  // namespace player::core
