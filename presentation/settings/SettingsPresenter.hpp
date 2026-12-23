#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "application/settings/SettingsManager.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "music/MusicViewState.hpp"
#include "platform/IInternalStorage.hpp"
#include "platform/IPowerManager.hpp"
#include "platform/IRemovableStorage.hpp"
#include "platform/ISystemStats.hpp"
#include "settings/SettingsViewState.hpp"

namespace player::presentation {

// Coordinates SettingsScreen with persistent SettingsManager, IPowerManager,
// storage telemetry (IInternalStorage / IRemovableStorage), Theme, and MusicViewState.
class SettingsPresenter {
public:
    SettingsPresenter(core::SettingsManager& manager, platform::IPowerManager& power,
                      platform::IInternalStorage& internalStorage,
                      platform::IRemovableStorage& removableStorage, core::App& app, Theme& theme,
                      MusicViewState& musicState, SettingsViewState& viewState);

    // Pushes loaded UserSettings out to live hardware/UI components.
    void ApplyLoadedSettings();

    void OnBrightnessChanged(uint8_t percent);
    void OnVolumeChanged(uint8_t percent);
    void OnExternalVolumeChanged(uint8_t percent);
    void OnSleepTimeoutCycled();
    void OnToggleDisplayPower();
    void OnCycleAccent();
    void OnSetAccent(AccentColor accent);
    void OnToggleAnimatedArtwork();
    void OnToggleUiStyle();
    void OnCycleLogCaptureLevel();
    void OnCycleHomeWallpaper();
    void OnToggleSurfaceStyle();
    void OnToggleColorMode();
    void OnCycleNowPlayingLayout();
    void OnToggleExperimentalGaussianBlur();
    void OnToggleExperimentalListThumbnails();
    void OnToggleClock24h();
    void OnCycleClockTimezone();
    void OnStepClockManualOffset();
    void OnToggleLargeText();
    void OnToggleScreenRotated();
    void OnToggleShowStatusBatteryPct();
    void OnToggleShowStatusSd();
    void OnToggleShowStatusVolume();
    void OnCycleMaxVolumeCap();
    void OnCycleVolumeStep();
    void OnCycleEqPreset();
    void OnStepAudioBalance();
    void OnToggleMonoAudio();
    void OnCycleKeyClickSound();
    void OnToggleBatterySaver();
    void OnToggleKeepAwakeCharging();
    void OnCycleMusicSleepTimer();
    void OnCycleAutoPowerOff();
    void OnCycleLongPressMs();
    void OnTogglePocketKeyLock();
    void OnCycleStartupScreen();
    void OnToggleLogAutoPrune();
    void OnToggleMusicPauseOnUnplug();
    void OnCycleMusicCrossfade();
    void OnResetSettings();
    void OnFactoryReset();
    void OnCycleMusicSeekStep();
    void OnToggleMusicAutoPlayHeadphones();
    void OnCycleWorkoutRestSeconds();
    void OnToggleWorkoutUnit();
    void OnToggleWorkoutExportFormat();

    // Returns true if live storage info or save toast changed since last sync.
    bool RefreshLiveTelemetry();

    void SetVolumeAppliedCallback(std::function<void(uint8_t)> cb) {
        onVolumeApplied_ = std::move(cb);
    }
    void SetUiStyleChangedCallback(std::function<void(core::UiStyle)> cb) {
        onUiStyleChanged_ = std::move(cb);
    }
    void SetLogCaptureLevelChangedCallback(std::function<void(core::LogCaptureLevel)> cb) {
        onLogLevelChanged_ = std::move(cb);
    }
    void SetHomeWallpaperChangedCallback(std::function<void(core::HomeWallpaper)> cb) {
        onHomeWallpaperChanged_ = std::move(cb);
    }
    void SetSurfaceStyleChangedCallback(std::function<void(core::SurfaceStyle)> cb) {
        onSurfaceStyleChanged_ = std::move(cb);
    }
    void SetColorModeChangedCallback(std::function<void(core::ColorMode)> cb) {
        onColorModeChanged_ = std::move(cb);
    }
    void SetClockSettingsChangedCallback(std::function<void()> cb) {
        onClockSettingsChanged_ = std::move(cb);
    }
    void SetStatusOptionsChangedCallback(std::function<void()> cb) {
        onStatusOptionsChanged_ = std::move(cb);
    }
    void SetPolicySettingsChangedCallback(std::function<void()> cb) {
        onPolicySettingsChanged_ = std::move(cb);
    }
    void SetFactoryResetCallback(std::function<void()> cb) {
        onFactoryReset_ = std::move(cb);
    }
    void SetToastCallback(std::function<void(const std::string&, int)> cb) {
        onToast_ = std::move(cb);
    }
    void SetSaveErrorCallback(std::function<void(const std::string&)> cb) {
        onSaveError_ = std::move(cb);
    }
    void SetSystemStats(const platform::ISystemStats* stats) { systemStats_ = stats; }

    const std::string& LastSaveToast() const { return viewState_.saveToast; }

private:
    void PersistAndRecordToast();
    static std::string FormatBytesPair(uint64_t used, uint64_t total);
    static const char* FormatSdStatus(const platform::StorageInfo& info);

    core::SettingsManager& manager_;
    platform::IPowerManager& power_;
    platform::IInternalStorage& internalStorage_;
    platform::IRemovableStorage& removableStorage_;
    core::App& app_;
    Theme& theme_;
    MusicViewState& musicState_;
    SettingsViewState& viewState_;
    const platform::ISystemStats* systemStats_ = nullptr;

    std::string lastSnapshotKey_;
    std::function<void(uint8_t)> onVolumeApplied_;
    std::function<void(core::UiStyle)> onUiStyleChanged_;
    std::function<void(core::LogCaptureLevel)> onLogLevelChanged_;
    std::function<void(core::HomeWallpaper)> onHomeWallpaperChanged_;
    std::function<void(core::SurfaceStyle)> onSurfaceStyleChanged_;
    std::function<void(core::ColorMode)> onColorModeChanged_;
    std::function<void()> onClockSettingsChanged_;
    std::function<void()> onStatusOptionsChanged_;
    std::function<void()> onPolicySettingsChanged_;
    std::function<void()> onFactoryReset_;
    std::function<void(const std::string&, int)> onToast_;
    std::function<void(const std::string&)> onSaveError_;
};

}  // namespace player::presentation
