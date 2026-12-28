#include "DesktopInputPolicy.hpp"

namespace player::desktop {

bool IsWakeNavigationKey(player::platform::InputEvent event) {
    using player::platform::InputEvent;
    return event == InputEvent::RotateCW || event == InputEvent::RotateCCW ||
           event == InputEvent::Select || event == InputEvent::SelectLong ||
           event == InputEvent::Back || event == InputEvent::BackLong;
}

bool IsTransportOrVolumeEvent(player::platform::InputEvent event) {
    using player::platform::InputEvent;
    return event == InputEvent::PlayPause || event == InputEvent::Next ||
           event == InputEvent::Prev || event == InputEvent::NextLong ||
           event == InputEvent::PrevLong || event == InputEvent::VolUp ||
           event == InputEvent::VolUpLong || event == InputEvent::VolDown ||
           event == InputEvent::VolDownLong;
}

bool IsVolumeEvent(player::platform::InputEvent event) {
    using player::platform::InputEvent;
    return event == InputEvent::VolUp || event == InputEvent::VolUpLong ||
           event == InputEvent::VolDown || event == InputEvent::VolDownLong;
}

bool InterceptPowerAndWake(player::platform::InputEvent event,
                           player::platform::WindowsPowerManager& power, player::core::App& app,
                           bool pocketKeyLock, PendingUiTasks& pending) {
    using player::platform::InputEvent;
    using player::platform::PowerState;
    if (power.State() == PowerState::Off) {
        if (event == InputEvent::PowerLong) {
            pending.powerOn = true;
        }
        return true;
    }
    if (event == InputEvent::PowerShort) {
        power.ToggleDisplay();
        app.SetDisplayOn(power.IsDisplayOn());
        return true;
    }
    if (event == InputEvent::PowerLong) {
        power.RequestShutdown();
        app.SetDisplayOn(false);
        pending.powerOff = true;
        return true;
    }
    if (!IsWakeNavigationKey(event)) {
        return false;
    }
    const bool wasAsleep = !power.IsDisplayOn();
    if (wasAsleep && pocketKeyLock) {
        return true;
    }
    power.NotifyUserActivity();
    app.SetDisplayOn(power.IsDisplayOn());
    return wasAsleep;
}

void HandleGlobalTransport(player::platform::InputEvent event,
                           player::presentation::MediaSessionRouter& mediaRouter,
                           const player::core::SettingsManager& settingsManager,
                           player::presentation::IStatusBar& activeBar) {
    const int64_t seekMs =
        static_cast<int64_t>(settingsManager.Get().music_seek_step_seconds) * 1000;
    mediaRouter.Dispatch(event, seekMs);
    const player::presentation::IMediaSession* session = mediaRouter.ActiveSession();
    activeBar.SetPlaying(session != nullptr && session->IsPlaying());
}

}  // namespace player::desktop
