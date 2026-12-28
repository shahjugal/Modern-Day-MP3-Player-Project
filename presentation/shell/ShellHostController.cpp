#include "shell/ShellHostController.hpp"

#include <algorithm>
#include <ctime>

namespace player::presentation {
namespace {

bool HandleVolumeInput(ShellHostBindings& bindings, const platform::InputEvent inputEvent) {
    if (bindings.app == nullptr || bindings.settings == nullptr) {
        return true;
    }
    const auto& cfg = bindings.settings->Get();
    const VolumeStepResult result = ComputeAdjustedVolume(
        bindings.app->State().volumePercent, inputEvent, cfg.volume_step, cfg.max_volume_cap);
    bindings.app->SetVolume(result.nextPercent);
    if (bindings.settingsPresenter != nullptr) {
        bindings.settingsPresenter->OnExternalVolumeChanged(result.nextPercent);
    }
    if (bindings.onVolumeChanged) {
        bindings.onVolumeChanged(result.nextPercent, result.atLimit);
    }
    return true;
}

bool HandleMediaInput(ShellHostBindings& bindings, const platform::InputEvent inputEvent) {
    if (bindings.onMediaKey) {
        bindings.onMediaKey(inputEvent);
    }
    if (bindings.mediaRouter != nullptr && bindings.settings != nullptr) {
        const int seekMs = static_cast<int>(bindings.settings->Get().music_seek_step_seconds) * 1000;
        return bindings.mediaRouter->Dispatch(inputEvent, seekMs);
    }
    return true;
}

bool HandleServiceInputEvent(ShellHostBindings& bindings, const platform::InputEvent inputEvent) {
    if (!bindings.handleInputEvents) {
        return false;
    }
    using platform::InputEvent;
    const bool isVolume = (inputEvent == InputEvent::VolUp || inputEvent == InputEvent::VolDown ||
                           inputEvent == InputEvent::VolUpLong ||
                           inputEvent == InputEvent::VolDownLong);
    if (isVolume) {
        return HandleVolumeInput(bindings, inputEvent);
    }
    const bool isMedia = (inputEvent == InputEvent::PlayPause || inputEvent == InputEvent::Next ||
                          inputEvent == InputEvent::Prev || inputEvent == InputEvent::NextLong ||
                          inputEvent == InputEvent::PrevLong);
    if (isMedia) {
        return HandleMediaInput(bindings, inputEvent);
    }
    if (bindings.onForwardInput) {
        bindings.onForwardInput(inputEvent);
    }
    return false;
}

bool HandleSafetyInputEvent(ShellHostBindings& bindings, const platform::InputEvent inputEvent) {
    using platform::InputEvent;
    if (inputEvent == InputEvent::PowerShort && bindings.power != nullptr) {
        bindings.power->ToggleDisplay();
        const bool displayOn = bindings.power->IsDisplayOn();
        if (bindings.app != nullptr) {
            bindings.app->SetDisplayOn(displayOn);
        }
        if (bindings.musicState != nullptr) {
            bindings.musicState->displayAwake = displayOn;
        }
        bindings.bus->SetDisplayAwake(displayOn);
        if (bindings.onPowerToggled) {
            bindings.onPowerToggled(displayOn);
        }
        return true;
    }
    if (inputEvent == InputEvent::PowerLong) {
        if (bindings.onShutdownRequested) {
            bindings.onShutdownRequested();
        }
        return true;
    }
    if (bindings.power != nullptr && !bindings.power->IsDisplayOn()) {
        if (bindings.onSleepIgnoredKey) {
            bindings.onSleepIgnoredKey(inputEvent);
        }
        return true;
    }
    if (bindings.power != nullptr) {
        bindings.power->NotifyUserActivity();
    }
    return false;
}

void HandleSdInsertedUi(ShellHostBindings& bindings, IStatusBar* bar) {
    const bool mounted = bindings.isSdMounted ? bindings.isSdMounted() : bindings.bus->State().sdMounted;
    if (!mounted) {
        return;
    }
    if (bar != nullptr) {
        bar->SetSdMounted(true);
    }
    if (bindings.onSdMountedUi) {
        bindings.onSdMountedUi();
    }
}

void HandleHeadphoneServicePolicy(const bool connected, const ShellHostBindings& bindings,
                                  bool& outPausedOnUnplug) {
    outPausedOnUnplug = false;
    if (bindings.settings == nullptr || bindings.musicPresenter == nullptr ||
        bindings.musicState == nullptr) {
        return;
    }
    const bool paused = ApplyHeadphonePlugPolicy(connected, bindings.settings->Get(),
                                                 *bindings.musicPresenter, *bindings.musicState);
    if (!connected) {
        outPausedOnUnplug = paused;
    }
}

void StartPlaybackFromStopped(MusicPresenter& musicPresenter, const MusicViewState& musicState) {
    if (musicPresenter.TotalTrackCount() == 0U) {
        return;
    }
    if (musicState.isPagedLibrary) {
        musicPresenter.PlayPagedTrackAt(0U);
        return;
    }
    musicPresenter.PlaySubset({0}, 0, /*shuffleNow=*/false);
}

}  // namespace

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

VolumeStepResult ComputeAdjustedVolume(const uint8_t currentPercent,
                                       const platform::InputEvent inputEvent,
                                       const uint8_t stepPercent, const uint8_t maxVolumeCap) {
    const int step = std::max<int>(1, static_cast<int>(stepPercent));
    const int cap = std::clamp<int>(static_cast<int>(maxVolumeCap), 10, 100);
    const bool isLong = (inputEvent == platform::InputEvent::VolUpLong ||
                         inputEvent == platform::InputEvent::VolDownLong);
    const bool isUp = (inputEvent == platform::InputEvent::VolUp ||
                       inputEvent == platform::InputEvent::VolUpLong);
    const int delta = (isUp ? 1 : -1) * step * (isLong ? 2 : 1);
    const int nextPercent = std::clamp<int>(static_cast<int>(currentPercent) + delta, 0, cap);
    return VolumeStepResult{static_cast<uint8_t>(nextPercent),
                            nextPercent == static_cast<int>(currentPercent)};
}

std::string FormatShellClockText(const int64_t epochSecUtc, const core::UserSettings& cfg,
                                 const int16_t localTzOffsetMin) {
    if (epochSecUtc <= 1700000000LL) {
        return "--:--";
    }
    const int16_t tzMin = (cfg.clock_timezone == core::ClockTimezone::Local)
                              ? localTzOffsetMin
                              : core::ClockTimezoneOffsetMinutes(cfg.clock_timezone);
    const int64_t shiftedSec =
        epochSecUtc + static_cast<int64_t>(tzMin + cfg.clock_manual_offset_min) * 60LL;
    const std::time_t adjustedTime = static_cast<std::time_t>(shiftedSec);
    std::tm utcTm{};
#if defined(_WIN32)
    if (gmtime_s(&utcTm, &adjustedTime) != 0) {
        return "--:--";
    }
#else
    if (gmtime_r(&adjustedTime, &utcTm) == nullptr) {
        return "--:--";
    }
#endif
    return core::FormatClockFromHm(static_cast<uint8_t>(utcTm.tm_hour),
                                   static_cast<uint8_t>(utcTm.tm_min), cfg.clock_24h);
}

bool ApplyHeadphonePlugPolicy(const bool connected, const core::UserSettings& cfg,
                              MusicPresenter& musicPresenter, const MusicViewState& musicState) {
    if (!connected) {
        const bool isPlaying = musicPresenter.PlaybackState() == core::PlaybackState::Playing;
        if (cfg.music_pause_on_unplug && isPlaying) {
            musicPresenter.TogglePlayPause();
            return true;
        }
        return false;
    }
    if (!cfg.music_autoplay_on_headphones) {
        return false;
    }
    const core::PlaybackState playbackState = musicPresenter.PlaybackState();
    if (playbackState == core::PlaybackState::Paused) {
        musicPresenter.TogglePlayPause();
    } else if (playbackState == core::PlaybackState::Stopped) {
        StartPlaybackFromStopped(musicPresenter, musicState);
    }
    return false;
}

void SyncStatusBarFromSystemState(const core::events::SystemStateSnapshot& snapshot,
                                  IStatusBar& bar) {
    bar.SetSdMounted(snapshot.sdMounted);
    bar.SetHeadphonesConnected(snapshot.headphonesConnected);
    bar.SetBatteryCharging(snapshot.charging);
    bar.SetBatteryPercent(snapshot.batteryPercent);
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

bool ShellHostController::OnSafetyEvent(const core::events::SystemEvent& event, void* userCtx) {
    auto* self = static_cast<ShellHostController*>(userCtx);
    ShellHostBindings& bindings = self->b_;
    using core::events::SystemEventKind;

    if (event.kind == SystemEventKind::SdRemoving) {
        if (bindings.onBeforeSdUnmount) {
            bindings.onBeforeSdUnmount();
        }
        return false;
    }
    if (event.kind == SystemEventKind::Input && bindings.handleInputEvents) {
        return HandleSafetyInputEvent(bindings, event.data.input.event);
    }
    return false;
}

bool ShellHostController::OnServiceEvent(const core::events::SystemEvent& event, void* userCtx) {
    auto* self = static_cast<ShellHostController*>(userCtx);
    ShellHostBindings& bindings = self->b_;
    using core::events::SystemEventKind;

    switch (event.kind) {
        case SystemEventKind::SdInserted: {
            const bool mounted =
                bindings.isSdMounted ? bindings.isSdMounted() : bindings.bus->State().sdMounted;
            if (!mounted && bindings.onRequestSdMount) {
                bindings.onRequestSdMount();
            } else if (mounted && bindings.musicPresenter != nullptr) {
                bindings.musicPresenter->RescanLibrary();
            }
            return false;
        }
        case SystemEventKind::SdRemoved:
            if (bindings.musicPresenter != nullptr) {
                bindings.musicPresenter->SyncFromPlayback();
            }
            return false;
        case SystemEventKind::SdStatusChanged:
            if (bindings.onSdStatusChanged) {
                bindings.onSdStatusChanged(event.data.sdStatus.readOnly, event.data.sdStatus.full);
            }
            return false;
        case SystemEventKind::HeadphonesInserted:
            HandleHeadphoneServicePolicy(true, bindings, self->lastPausedOnUnplug_);
            return false;
        case SystemEventKind::HeadphonesRemoved:
            HandleHeadphoneServicePolicy(false, bindings, self->lastPausedOnUnplug_);
            return false;
        case SystemEventKind::ClockSynced:
            if (bindings.onClockSynced) {
                bindings.onClockSynced(event.data.clock.epochSecUtc, event.data.clock.tzOffsetMin);
            }
            return false;
        case SystemEventKind::Input:
            return HandleServiceInputEvent(bindings, event.data.input.event);
        default:
            return false;
    }
}

bool ShellHostController::OnUiEvent(const core::events::SystemEvent& event, void* userCtx) {
    auto* self = static_cast<ShellHostController*>(userCtx);
    ShellHostBindings& bindings = self->b_;
    using core::events::SystemEventKind;

    if (bindings.onSysEventLogged) {
        bindings.onSysEventLogged(event);
    }
    IStatusBar* bar = (bindings.activeBarPtr != nullptr) ? *bindings.activeBarPtr : nullptr;
    switch (event.kind) {
        case SystemEventKind::SdInserted:
            HandleSdInsertedUi(bindings, bar);
            break;
        case SystemEventKind::SdRemoved:
            if (bar != nullptr) bar->SetSdMounted(false);
            if (bindings.onSdRemovedUi) bindings.onSdRemovedUi();
            break;
        case SystemEventKind::HeadphonesInserted:
            if (bar != nullptr) bar->SetHeadphonesConnected(true);
            if (bindings.onHeadphonesChanged) bindings.onHeadphonesChanged(true, false);
            break;
        case SystemEventKind::HeadphonesRemoved:
            if (bar != nullptr) bar->SetHeadphonesConnected(false);
            if (bindings.onHeadphonesChanged) {
                bindings.onHeadphonesChanged(false, self->lastPausedOnUnplug_);
            }
            break;
        case SystemEventKind::ChargingStarted:
            if (bar != nullptr) bar->SetBatteryCharging(true);
            if (bindings.onChargingChanged) {
                bindings.onChargingChanged(true, bindings.bus->State().batteryPercent);
            }
            break;
        case SystemEventKind::ChargingStopped:
            if (bar != nullptr) bar->SetBatteryCharging(false);
            if (bindings.onChargingChanged) {
                bindings.onChargingChanged(false, bindings.bus->State().batteryPercent);
            }
            break;
        case SystemEventKind::BatteryChanged:
            if (bar != nullptr) bar->SetBatteryPercent(event.data.battery.percent);
            if (bindings.onBatteryChanged) bindings.onBatteryChanged(event.data.battery.percent);
            break;
        case SystemEventKind::LowBattery:
            if (bar != nullptr) bar->SetBatteryPercent(event.data.battery.percent);
            if (bindings.onLowBattery) bindings.onLowBattery(event.data.battery.percent);
            break;
        default:
            break;
    }
    return false;
}

}  // namespace player::presentation
