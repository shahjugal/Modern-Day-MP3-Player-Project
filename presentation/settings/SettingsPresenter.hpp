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
#include "settings/ISettingsObserver.hpp"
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
    void OnCycleStatusBarStyle();
    void OnCycleStatusBarTint();
    void OnCycleNowPlayingLayout();
    void OnToggleExperimentalGaussianBlur();
    void OnToggleExperimentalListThumbnails();
    void OnToggleClock24h();
    void OnCycleClockTimezone();
    void OnStepClockManualOffset();
    void OnToggleLargeText();
    void OnToggleReduceMotion();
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
    void OnCycleWorkoutRestAdjustStep();
    void OnToggleWorkoutUnit();
    void OnToggleWorkoutExportFormat();
    void OnToggleWorkoutAutoStartRest();
    void OnToggleWorkoutRestCues();
    void OnCycleWorkoutWeightStepKg();
    void OnCycleWorkoutWeightStepLb();

    // Returns true if live storage info or save toast changed since last sync.
    bool RefreshLiveTelemetry();

    void SetObserver(ISettingsObserver* observer) { observer_ = observer; }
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
    ISettingsObserver* observer_ = nullptr;
};

}  // namespace player::presentation
