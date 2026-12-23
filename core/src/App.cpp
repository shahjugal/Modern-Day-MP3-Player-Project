#include "core/App.hpp"

#include <algorithm>
#include <sstream>

namespace player::core {

App::App(platform::IClock& clock, platform::IDisplay& display)
    : clock_(clock), display_(display) {
    state_.displayProfile = DisplayProfile::FromDimensions(display_.Width(), display_.Height());
    (void)clock_;
}

void App::HandleInput(platform::InputEvent event) {
    using platform::InputEvent;

    switch (event) {
        case InputEvent::PowerShort:
            state_.displayOn = !state_.displayOn;
            display_.SetPower(state_.displayOn);
            state_.lastStatus = state_.displayOn ? "Display: ON" : "Display: OFF";
            break;

        case InputEvent::PowerLong:
            state_.displayOn = false;
            display_.SetPower(false);
            state_.lastStatus = "Sleep / shutdown requested";
            break;

        case InputEvent::VolUp:
            AdjustVolume(5);
            break;

        case InputEvent::VolUpLong:
            AdjustVolume(10);
            break;

        case InputEvent::VolDown:
            AdjustVolume(-5);
            break;

        case InputEvent::VolDownLong:
            AdjustVolume(-10);
            break;

        case InputEvent::RotateCW:
        case InputEvent::RotateCCW:
        case InputEvent::Select:
            // Navigation and click feedback are handled by ShellScreen via LVGL group/events.
            break;

        case InputEvent::SelectLong:
        case InputEvent::Back:
        case InputEvent::BackLong:
        case InputEvent::PlayPause:
        case InputEvent::Next:
        case InputEvent::NextLong:
        case InputEvent::Prev:
        case InputEvent::PrevLong:
            state_.lastStatus = std::string("Event: ") + InputEventName(event);
            break;
    }
}

void App::SelectEntry(ShellEntry entry) {
    state_.lastStatus = std::string("Selected: ") + ShellEntryName(entry);
}

void App::ApplyDisplayPreset(uint16_t width, uint16_t height) {
    display_.SetDimensions(width, height);
    state_.displayProfile = DisplayProfile::FromDimensions(display_.Width(), display_.Height());

    std::ostringstream oss;
    oss << "Layout: " << state_.displayProfile.width << "x" << state_.displayProfile.height << " "
        << DisplayProfile::LayoutClassName(state_.displayProfile.layoutClass);
    state_.lastStatus = oss.str();
}

void App::SetVolume(uint8_t volumePercent) {
    state_.volumePercent = std::clamp<uint8_t>(volumePercent, 0, 100);
    state_.lastStatus = "Volume: " + std::to_string(state_.volumePercent) + "%";
}

void App::SetDisplayOn(bool on) {
    state_.displayOn = on;
    state_.lastStatus = on ? "Display: ON" : "Display: SLEEP";
}

std::string App::FormatWindowTitle() const {
    std::ostringstream oss;
    oss << "Modern Player [" << state_.displayProfile.width << "x" << state_.displayProfile.height
        << " " << DisplayProfile::LayoutClassName(state_.displayProfile.layoutClass) << "]"
        << " | Display: " << (state_.displayOn ? "ON" : "OFF")
        << " | Vol: " << static_cast<int>(state_.volumePercent) << "%";
    return oss.str();
}

const char* App::ShellEntryName(ShellEntry entry) {
    switch (entry) {
        case ShellEntry::Music:
            return "Music";
        case ShellEntry::Workout:
            return "Workout";
        case ShellEntry::Settings:
            return "Settings";
    }
    return "Unknown";
}

const char* App::InputEventName(platform::InputEvent event) {
    using platform::InputEvent;

    switch (event) {
        case InputEvent::RotateCW:
            return "RotateCW";
        case InputEvent::RotateCCW:
            return "RotateCCW";
        case InputEvent::Select:
            return "Select";
        case InputEvent::SelectLong:
            return "SelectLong";
        case InputEvent::Back:
            return "Back";
        case InputEvent::BackLong:
            return "BackLong";
        case InputEvent::PlayPause:
            return "PlayPause";
        case InputEvent::Next:
            return "Next";
        case InputEvent::NextLong:
            return "NextLong";
        case InputEvent::Prev:
            return "Prev";
        case InputEvent::PrevLong:
            return "PrevLong";
        case InputEvent::PowerShort:
            return "PowerShort";
        case InputEvent::PowerLong:
            return "PowerLong";
        case InputEvent::VolUp:
            return "VolUp";
        case InputEvent::VolUpLong:
            return "VolUpLong";
        case InputEvent::VolDown:
            return "VolDown";
        case InputEvent::VolDownLong:
            return "VolDownLong";
    }
    return "Unknown";
}

void App::AdjustVolume(int delta) {
    const int updated = std::clamp(static_cast<int>(state_.volumePercent) + delta, 0, 100);
    state_.volumePercent = static_cast<uint8_t>(updated);
    state_.lastStatus = "Volume: " + std::to_string(updated) + "%";
}

}  // namespace player::core
