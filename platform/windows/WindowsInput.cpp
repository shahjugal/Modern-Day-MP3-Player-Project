#include "WindowsInput.hpp"

#include <SDL.h>

#include <cstdio>

namespace player::platform {

namespace {

bool MapLongPressKey(SDL_Keycode key, InputEvent& shortEvent, InputEvent& longEvent) {
    switch (key) {
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            shortEvent = InputEvent::Select;
            longEvent = InputEvent::SelectLong;
            return true;

        case SDLK_ESCAPE:
        case SDLK_BACKSPACE:
            shortEvent = InputEvent::Back;
            longEvent = InputEvent::BackLong;
            return true;

        case SDLK_LEFTBRACKET:
            shortEvent = InputEvent::Prev;
            longEvent = InputEvent::PrevLong;
            return true;

        case SDLK_RIGHTBRACKET:
            shortEvent = InputEvent::Next;
            longEvent = InputEvent::NextLong;
            return true;

        case SDLK_MINUS:
        case SDLK_KP_MINUS:
            shortEvent = InputEvent::VolDown;
            longEvent = InputEvent::VolDownLong;
            return true;

        case SDLK_EQUALS:
        case SDLK_KP_PLUS:
            shortEvent = InputEvent::VolUp;
            longEvent = InputEvent::VolUpLong;
            return true;

        case SDLK_p:
            shortEvent = InputEvent::PowerShort;
            longEvent = InputEvent::PowerLong;
            return true;

        default:
            return false;
    }
}

}  // namespace

WindowsInput::WindowsInput(IClock& clock) : clock_(clock) {}

void WindowsInput::PumpSdlEvents() {
    SDL_Event event{};
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_QUIT:
                quitRequested_ = true;
                break;
            case SDL_WINDOWEVENT:
                HandleWindowEvent(event.window.event);
                break;
            case SDL_MOUSEWHEEL:
                HandleMouseWheel(event.wheel.y);
                break;
            case SDL_KEYDOWN:
                HandleKeyDown(static_cast<int32_t>(event.key.keysym.sym), event.key.repeat != 0);
                break;
            case SDL_KEYUP:
                HandleKeyUp(static_cast<int32_t>(event.key.keysym.sym));
                break;
            default:
                break;
        }
    }

    UpdateHeldKeys();
}

void WindowsInput::ClearPendingInput() {
    queue_.clear();
    faultQueue_.clear();
    deviceQueue_.clear();
    heldKeys_.clear();
    hasPendingPreset_ = false;
    pendingWidth_ = 0;
    pendingHeight_ = 0;
}

void WindowsInput::HandleWindowEvent(uint8_t windowEvent) {
    if (windowEvent == SDL_WINDOWEVENT_CLOSE) {
        quitRequested_ = true;
    } else if (windowEvent == SDL_WINDOWEVENT_FOCUS_LOST) {
        heldKeys_.clear();
    }
}

void WindowsInput::HandleMouseWheel(int32_t wheelY) {
    if (wheelY < 0) {
        queue_.push_back(InputEvent::RotateCW);
    } else if (wheelY > 0) {
        queue_.push_back(InputEvent::RotateCCW);
    }
}

void WindowsInput::HandleKeyDown(int32_t key, bool isRepeat) {
    if (isRepeat) {
        return;
    }
    InputEvent shortEv{};
    InputEvent longEv{};
    if (MapLongPressKey(static_cast<SDL_Keycode>(key), shortEv, longEv)) {
        heldKeys_[key] = HeldKeyState{shortEv, longEv, clock_.NowMs(), false};
        return;
    }
    HandleInstantKey(key);
}

void WindowsInput::HandleInstantKey(int32_t key) {
    switch (static_cast<SDL_Keycode>(key)) {
        case SDLK_UP:
        case SDLK_RIGHT:
            queue_.push_back(InputEvent::RotateCW);
            break;
        case SDLK_DOWN:
        case SDLK_LEFT:
            queue_.push_back(InputEvent::RotateCCW);
            break;
        case SDLK_SPACE:
            queue_.push_back(InputEvent::PlayPause);
            break;
        case SDLK_F1:
            hasPendingPreset_ = true;
            pendingWidth_ = 320;
            pendingHeight_ = 240;
            break;
        case SDLK_F2:
            hasPendingPreset_ = true;
            pendingWidth_ = 320;
            pendingHeight_ = 480;
            break;
        case SDLK_F3:
            hasPendingPreset_ = true;
            pendingWidth_ = 480;
            pendingHeight_ = 320;
            break;
        case SDLK_F4:
            hasPendingPreset_ = true;
            pendingWidth_ = 800;
            pendingHeight_ = 480;
            break;
        case SDLK_F5:
            faultQueue_.push_back(StorageFaultToggle::ToggleMounted);
            break;
        case SDLK_F6:
            faultQueue_.push_back(StorageFaultToggle::ToggleReadOnly);
            break;
        case SDLK_F7:
            faultQueue_.push_back(StorageFaultToggle::ToggleFull);
            break;
        case SDLK_F8:
            deviceQueue_.push_back(DeviceStateToggle::ToggleHeadphones);
            break;
        case SDLK_F9:
            deviceQueue_.push_back(DeviceStateToggle::ToggleCharging);
            break;
        case SDLK_F10:
            deviceQueue_.push_back(DeviceStateToggle::CycleBatteryLevel);
            break;
        default:
            break;
    }
}

void WindowsInput::HandleKeyUp(int32_t key) {
    const auto it = heldKeys_.find(key);
    if (it == heldKeys_.end()) {
        return;
    }
    if (!it->second.longFired) {
        queue_.push_back(it->second.shortEvent);
    }
    heldKeys_.erase(it);
}

void WindowsInput::SetLongPressThresholdMs(uint64_t ms) {
    longPressThresholdMs_ = (ms < 200ULL) ? 200ULL : ((ms > 2000ULL) ? 2000ULL : ms);
}

void WindowsInput::UpdateHeldKeys() {
    const uint64_t now = clock_.NowMs();
    for (auto& [key, state] : heldKeys_) {
        (void)key;
        if (!state.longFired && (now - state.pressedAtMs) >= longPressThresholdMs_) {
            queue_.push_back(state.longEvent);
            state.longFired = true;
        }
    }
}

bool WindowsInput::PollEvent(InputEvent& out) {
    if (queue_.empty()) {
        return false;
    }
    out = queue_.front();
    queue_.pop_front();
    return true;
}

bool WindowsInput::ConsumeQuitRequested() {
    const bool requested = quitRequested_;
    quitRequested_ = false;
    return requested;
}

bool WindowsInput::ConsumeDisplayPreset(uint16_t& outWidth, uint16_t& outHeight) {
    if (!hasPendingPreset_) {
        return false;
    }
    outWidth = pendingWidth_;
    outHeight = pendingHeight_;
    hasPendingPreset_ = false;
    return true;
}

bool WindowsInput::ConsumeStorageFaultToggle(StorageFaultToggle& out) {
    if (faultQueue_.empty()) {
        return false;
    }
    out = faultQueue_.front();
    faultQueue_.pop_front();
    return true;
}

bool WindowsInput::ConsumeDeviceStateToggle(DeviceStateToggle& out) {
    if (deviceQueue_.empty()) {
        return false;
    }
    out = deviceQueue_.front();
    deviceQueue_.pop_front();
    return true;
}

void WindowsInput::PrintKeymap() {
    std::puts("========================================================");
    std::puts(" Modern Player - Windows Simulator Keymap");
    std::puts("--------------------------------------------------------");
    std::puts(" Up / Right / Wheel Down : RotateCW  (next item)");
    std::puts(" Down / Left / Wheel Up  : RotateCCW (previous item)");
    std::puts(" Enter                   : Select        (hold 600ms: SelectLong)");
    std::puts(" Esc / Backspace         : Back          (hold 600ms: BackLong)");
    std::puts(" Space                   : PlayPause");
    std::puts(" [ / ]                   : Prev / Next   (hold 600ms: Long)");
    std::puts(" - / =                   : VolDown / Up  (hold 600ms: Long)");
    std::puts(" P                       : Sleep toggle  (hold 600ms: Power Off / On)");
    std::puts(" F1                      : 320x240 (QVGA)");
    std::puts(" F2                      : 320x480 (Compact)");
    std::puts(" F3                      : 480x320 (Standard - default)");
    std::puts(" F4                      : 800x480 (Wide)");
    std::puts(" F5                      : Toggle microSD Inserted/Removed");
    std::puts(" F6                      : Toggle microSD Read-Only");
    std::puts(" F7                      : Toggle microSD Storage Full");
    std::puts(" F8                      : Toggle Headphones Inserted/Removed");
    std::puts(" F9                      : Toggle Battery Charging ON/OFF");
    std::puts(" F10                     : Cycle Battery Level (100/75/50/25/15/5%)");
    std::puts("========================================================");
    std::fflush(stdout);
}

}  // namespace player::platform
