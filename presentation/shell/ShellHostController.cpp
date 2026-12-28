#include "shell/ShellHostController.hpp"

#include <algorithm>
#include <ctime>

namespace player::presentation {

void SyncWorkoutPrefsFromSettings(const core::UserSettings& cfg,
                                  core::WorkoutService& workoutService) {
    core::WorkoutPrefs prefs{};
    prefs.defaultRestSec = cfg.workout_rest_seconds;
    prefs.restAdjustStepSec = cfg.workout_rest_adjust_step_sec;
    prefs.useMetricUnits = cfg.workout_unit_metric;
    prefs.preferCsvExport = (cfg.workout_export_format == core::WorkoutExportFormat::Csv);
    prefs.autoStartRest = cfg.workout_auto_start_rest;
    prefs.restCuesEnabled = cfg.workout_rest_cues_enabled;
    prefs.weightStepKgX10 = cfg.workout_weight_step_kg_x10;
    prefs.weightStepLbX10 = cfg.workout_weight_step_lb_x10;
    workoutService.SetPrefs(prefs);
}

VolumeStepResult ComputeAdjustedVolume(uint8_t currentPercent, platform::InputEvent ev,
                                       uint8_t stepPercent, uint8_t maxVolumeCap) {
    const int step = std::max<int>(1, static_cast<int>(stepPercent));
    const int cap = std::clamp<int>(static_cast<int>(maxVolumeCap), 10, 100);
    const bool isLong =
        (ev == platform::InputEvent::VolUpLong || ev == platform::InputEvent::VolDownLong);
    const bool isUp =
        (ev == platform::InputEvent::VolUp || ev == platform::InputEvent::VolUpLong);
    const int delta = (isUp ? 1 : -1) * step * (isLong ? 2 : 1);
    const int next = std::clamp<int>(static_cast<int>(currentPercent) + delta, 0, cap);
    return VolumeStepResult{static_cast<uint8_t>(next), next == static_cast<int>(currentPercent)};
}

std::string FormatShellClockText(int64_t epochSecUtc, const core::UserSettings& cfg,
                                 int16_t localTzOffsetMin) {
    if (epochSecUtc <= 1700000000LL) {
        return "--:--";
    }
    const int16_t tzMin = (cfg.clock_timezone == core::ClockTimezone::Local)
                              ? localTzOffsetMin
                              : core::ClockTimezoneOffsetMinutes(cfg.clock_timezone);
    const int64_t shifted =
        epochSecUtc + static_cast<int64_t>(tzMin + cfg.clock_manual_offset_min) * 60LL;
    const std::time_t adj = static_cast<std::time_t>(shifted);
    std::tm dt{};
#if defined(_WIN32)
    if (gmtime_s(&dt, &adj) != 0) {
        return "--:--";
    }
#else
    if (gmtime_r(&adj, &dt) == nullptr) {
        return "--:--";
    }
#endif
    return core::FormatClockFromHm(static_cast<uint8_t>(dt.tm_hour),
                                   static_cast<uint8_t>(dt.tm_min), cfg.clock_24h);
}

bool ApplyHeadphonePlugPolicy(bool connected, const core::UserSettings& cfg,
                              MusicPresenter& musicPresenter, const MusicViewState& musicState) {
    if (connected) {
        if (cfg.music_autoplay_on_headphones) {
            const auto st = musicPresenter.PlaybackState();
            if (st == core::PlaybackState::Paused) {
                musicPresenter.TogglePlayPause();
            } else if (st == core::PlaybackState::Stopped &&
                       musicPresenter.TotalTrackCount() > 0U) {
                if (musicState.isPagedLibrary) {
                    musicPresenter.PlayPagedTrackAt(0U);
                } else {
                    musicPresenter.PlaySubset({0}, 0, /*shuffleNow=*/false);
                }
            }
        }
        return false;
    }
    if (cfg.music_pause_on_unplug && musicPresenter.PlaybackState() == core::PlaybackState::Playing) {
        musicPresenter.TogglePlayPause();
        return true;
    }
    return false;
}

void SyncStatusBarFromSystemState(const core::events::SystemStateSnapshot& st, IStatusBar& bar) {
    bar.SetSdMounted(st.sdMounted);
    bar.SetHeadphonesConnected(st.headphonesConnected);
    bar.SetBatteryCharging(st.charging);
    bar.SetBatteryPercent(st.batteryPercent);
}

ShellHostController::~ShellHostController() {
    Detach();
}

void ShellHostController::Attach(ShellHostBindings bindings) {
    Detach();
    b_ = std::move(bindings);
    if (b_.bus == nullptr) {
        return;
    }
    using namespace core::events;
    uint32_t safetyMask = EventBit(SystemEventKind::SdRemoving);
    uint32_t serviceMask = kEventMaskSd | kEventMaskHeadphones | kEventMaskPower | kEventMaskClock;
    if (b_.handleInputEvents) {
        safetyMask |= kEventMaskInput;
        serviceMask |= kEventMaskInput;
    }
    const uint32_t uiMask =
        kEventMaskSd | kEventMaskHeadphones | kEventMaskPower | kEventMaskClock;

    safetyHandle_ = b_.bus->Subscribe(EventPriority::Safety, safetyMask, &OnSafetyEvent, this);
    serviceHandle_ = b_.bus->Subscribe(EventPriority::Service, serviceMask, &OnServiceEvent, this);
    uiHandle_ = b_.bus->Subscribe(EventPriority::Ui, uiMask, &OnUiEvent, this);
}

void ShellHostController::Detach() {
    if (b_.bus != nullptr) {
        b_.bus->Unsubscribe(safetyHandle_);
        b_.bus->Unsubscribe(serviceHandle_);
        b_.bus->Unsubscribe(uiHandle_);
    }
    safetyHandle_ = 0U;
    serviceHandle_ = 0U;
    uiHandle_ = 0U;
    b_ = ShellHostBindings{};
}

bool ShellHostController::OnSafetyEvent(const core::events::SystemEvent& ev, void* user) {
    auto* self = static_cast<ShellHostController*>(user);
    auto& b = self->b_;
    using core::events::SystemEventKind;
    using platform::InputEvent;

    if (ev.kind == SystemEventKind::SdRemoving) {
        if (b.onBeforeSdUnmount) {
            b.onBeforeSdUnmount();
        }
        return false;
    }
    if (ev.kind == SystemEventKind::Input && b.handleInputEvents) {
        const InputEvent ie = ev.data.input.event;
        if (ie == InputEvent::PowerShort && b.power != nullptr) {
            b.power->ToggleDisplay();
            const bool on = b.power->IsDisplayOn();
            if (b.app != nullptr) {
                b.app->SetDisplayOn(on);
            }
            if (b.musicState != nullptr) {
                b.musicState->displayAwake = on;
            }
            b.bus->SetDisplayAwake(on);
            if (b.onPowerToggled) {
                b.onPowerToggled(on);
            }
            return true;
        }
        if (ie == InputEvent::PowerLong) {
            if (b.onShutdownRequested) {
                b.onShutdownRequested();
            }
            return true;
        }
        if (b.power != nullptr && !b.power->IsDisplayOn()) {
            if (b.onSleepIgnoredKey) {
                b.onSleepIgnoredKey(ie);
            }
            return true;
        }
        if (b.power != nullptr) {
            b.power->NotifyUserActivity();
        }
    }
    return false;
}

bool ShellHostController::OnServiceEvent(const core::events::SystemEvent& ev, void* user) {
    auto* self = static_cast<ShellHostController*>(user);
    auto& b = self->b_;
    using core::events::SystemEventKind;
    using platform::InputEvent;

    switch (ev.kind) {
        case SystemEventKind::SdInserted: {
            const bool mounted = b.isSdMounted ? b.isSdMounted() : b.bus->State().sdMounted;
            if (!mounted) {
                if (b.onRequestSdMount) {
                    b.onRequestSdMount();
                }
            } else if (b.musicPresenter != nullptr) {
                b.musicPresenter->RescanLibrary();
            }
            return false;
        }
        case SystemEventKind::SdRemoved:
            if (b.musicPresenter != nullptr) {
                b.musicPresenter->SyncFromPlayback();
            }
            return false;
        case SystemEventKind::SdStatusChanged:
            if (b.onSdStatusChanged) {
                b.onSdStatusChanged(ev.data.sdStatus.readOnly, ev.data.sdStatus.full);
            }
            return false;
        case SystemEventKind::HeadphonesInserted:
            self->lastPausedOnUnplug_ = false;
            if (b.settings != nullptr && b.musicPresenter != nullptr && b.musicState != nullptr) {
                ApplyHeadphonePlugPolicy(true, b.settings->Get(), *b.musicPresenter, *b.musicState);
            }
            return false;
        case SystemEventKind::HeadphonesRemoved:
            self->lastPausedOnUnplug_ = false;
            if (b.settings != nullptr && b.musicPresenter != nullptr && b.musicState != nullptr) {
                self->lastPausedOnUnplug_ = ApplyHeadphonePlugPolicy(
                    false, b.settings->Get(), *b.musicPresenter, *b.musicState);
            }
            return false;
        case SystemEventKind::ClockSynced:
            if (b.onClockSynced) {
                b.onClockSynced(ev.data.clock.epochSecUtc, ev.data.clock.tzOffsetMin);
            }
            return false;
        case SystemEventKind::Input: {
            if (!b.handleInputEvents) {
                return false;
            }
            const InputEvent ie = ev.data.input.event;
            if (ie == InputEvent::VolUp || ie == InputEvent::VolDown ||
                ie == InputEvent::VolUpLong || ie == InputEvent::VolDownLong) {
                if (b.app != nullptr && b.settings != nullptr) {
                    const auto& cfg = b.settings->Get();
                    const VolumeStepResult res = ComputeAdjustedVolume(
                        b.app->State().volumePercent, ie, cfg.volume_step, cfg.max_volume_cap);
                    b.app->SetVolume(res.nextPercent);
                    if (b.settingsPresenter != nullptr) {
                        b.settingsPresenter->OnExternalVolumeChanged(res.nextPercent);
                    }
                    if (b.onVolumeChanged) {
                        b.onVolumeChanged(res.nextPercent, res.atLimit);
                    }
                }
                return true;
            }
            if (ie == InputEvent::PlayPause || ie == InputEvent::Next || ie == InputEvent::Prev ||
                ie == InputEvent::NextLong || ie == InputEvent::PrevLong) {
                if (b.onMediaKey) {
                    b.onMediaKey(ie);
                }
                if (b.mediaRouter != nullptr && b.settings != nullptr) {
                    const int seekMs =
                        static_cast<int>(b.settings->Get().music_seek_step_seconds) * 1000;
                    return b.mediaRouter->Dispatch(ie, seekMs);
                }
                return true;
            }
            if (b.onForwardInput) {
                b.onForwardInput(ie);
            }
            return false;
        }
        default:
            return false;
    }
}

bool ShellHostController::OnUiEvent(const core::events::SystemEvent& ev, void* user) {
    auto* self = static_cast<ShellHostController*>(user);
    auto& b = self->b_;
    using core::events::SystemEventKind;

    if (b.onSysEventLogged) {
        b.onSysEventLogged(ev);
    }
    IStatusBar* bar = (b.activeBarPtr != nullptr) ? *b.activeBarPtr : nullptr;
    switch (ev.kind) {
        case SystemEventKind::SdInserted: {
            const bool mounted = b.isSdMounted ? b.isSdMounted() : b.bus->State().sdMounted;
            if (mounted) {
                if (bar != nullptr) {
                    bar->SetSdMounted(true);
                }
                if (b.onSdMountedUi) {
                    b.onSdMountedUi();
                }
            }
            break;
        }
        case SystemEventKind::SdRemoved:
            if (bar != nullptr) {
                bar->SetSdMounted(false);
            }
            if (b.onSdRemovedUi) {
                b.onSdRemovedUi();
            }
            break;
        case SystemEventKind::HeadphonesInserted:
            if (bar != nullptr) {
                bar->SetHeadphonesConnected(true);
            }
            if (b.onHeadphonesChanged) {
                b.onHeadphonesChanged(true, false);
            }
            break;
        case SystemEventKind::HeadphonesRemoved:
            if (bar != nullptr) {
                bar->SetHeadphonesConnected(false);
            }
            if (b.onHeadphonesChanged) {
                b.onHeadphonesChanged(false, self->lastPausedOnUnplug_);
            }
            break;
        case SystemEventKind::ChargingStarted:
            if (bar != nullptr) {
                bar->SetBatteryCharging(true);
            }
            if (b.onChargingChanged) {
                b.onChargingChanged(true, b.bus->State().batteryPercent);
            }
            break;
        case SystemEventKind::ChargingStopped:
            if (bar != nullptr) {
                bar->SetBatteryCharging(false);
            }
            if (b.onChargingChanged) {
                b.onChargingChanged(false, b.bus->State().batteryPercent);
            }
            break;
        case SystemEventKind::BatteryChanged:
            if (bar != nullptr) {
                bar->SetBatteryPercent(ev.data.battery.percent);
            }
            if (b.onBatteryChanged) {
                b.onBatteryChanged(ev.data.battery.percent);
            }
            break;
        case SystemEventKind::LowBattery:
            if (bar != nullptr) {
                bar->SetBatteryPercent(ev.data.battery.percent);
            }
            if (b.onLowBattery) {
                b.onLowBattery(ev.data.battery.percent);
            }
            break;
        default:
            break;
    }
    return false;
}

}  // namespace player::presentation
