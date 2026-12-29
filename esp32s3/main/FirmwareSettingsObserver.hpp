#pragma once

#include <string>

#include "FirmwareContext.hpp"
#include "common/components/StatusBar.hpp"
#include "common/navigation/Navigator.hpp"
#include "common/theme/Theme.hpp"
#if PLAYER_APP_WORKOUT_ENABLED
#include "apps/WorkoutAppModule.hpp"
#endif
#include "music/MusicViewState.hpp"
#include "settings/ISettingsObserver.hpp"
#include "shell/ShellHostController.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchStatusBar.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchToast.hpp"

namespace player::firmware {

struct FirmwareSettingsObserver final : presentation::ISettingsObserver {
    FirmwareContext& ctx;
    presentation::WorkbenchTheme& wbTheme;
    presentation::Theme& classicTheme;
    presentation::WorkbenchStatusBar& wbBar;
    presentation::StatusBar& classicBar;
    presentation::WorkbenchToast& toast;
    presentation::Navigator& navigator;
    presentation::MusicViewState& musicState;
    bool hasPsram;
    bool& useModern;
    bool& styleSwitchPending;
    core::UiStyle& requestedUiStyle;
    std::string (*formatClock)(const core::UserSettings&);

    FirmwareSettingsObserver(FirmwareContext& c, presentation::WorkbenchTheme& wt,
                             presentation::Theme& ct, presentation::WorkbenchStatusBar& wb,
                             presentation::StatusBar& cb, presentation::WorkbenchToast& t,
                             presentation::Navigator& n, presentation::MusicViewState& ms,
                             bool psram, bool& modern, bool& switchPending,
                             core::UiStyle& nextStyle,
                             std::string (*clkFn)(const core::UserSettings&))
        : ctx(c),
          wbTheme(wt),
          classicTheme(ct),
          wbBar(wb),
          classicBar(cb),
          toast(t),
          navigator(n),
          musicState(ms),
          hasPsram(psram),
          useModern(modern),
          styleSwitchPending(switchPending),
          requestedUiStyle(nextStyle),
          formatClock(clkFn) {}

    void OnVolumeApplied(uint8_t volume) override { ctx.audioOutput.SetVolume(volume); }
    void OnUiStyleChanged(core::UiStyle nextStyle) override {
        requestedUiStyle = ctx.bootDiag.safeModeRecommended ? core::UiStyle::Classic : nextStyle;
        styleSwitchPending = true;
    }
    void OnLogCaptureLevelChanged(core::LogCaptureLevel level) override {
        ctx.logCapture.SetCaptureLevel(level);
    }
    void OnHomeWallpaperChanged(core::HomeWallpaper) override {}
    void OnSurfaceStyleChanged(core::SurfaceStyle style) override {
        wbTheme.SetSurfaceStyle(ctx.bootDiag.safeModeRecommended ? core::SurfaceStyle::Solid
                                                                 : style);
    }
    void OnColorModeChanged(core::ColorMode mode) override {
        wbTheme.SetColorMode(mode);
        classicTheme.SetColorMode(useModern ? mode : core::ColorMode::Dark);
        wbBar.RefreshThemeColors();
    }
    void OnAccentChanged(core::AccentColor) override { wbBar.RefreshThemeColors(); }
    void OnClockSettingsChanged() override {
        const std::string clk = formatClock(ctx.settingsManager->Get());
        wbBar.SetClockText(clk);
        classicBar.SetClockText(clk);
    }
    void OnStatusOptionsChanged() override {
        const auto& cfg = ctx.settingsManager->Get();
        wbTheme.SetStatusBarStyle(cfg.status_bar_style);
        wbBar.SetAppearance(cfg.status_bar_style, cfg.status_bar_tint);
        wbBar.SetStatusVisibility(cfg.show_status_battery_pct, cfg.show_status_sd,
                                  cfg.show_status_volume);
        classicBar.SetStatusVisibility(cfg.show_status_sd);
    }
    void OnPolicySettingsChanged() override {
        const auto& cfg = ctx.settingsManager->Get();
        ctx.hwTranslator.SetLongPressThresholdMs(cfg.long_press_ms);
        wbTheme.SetLargeText(cfg.large_text);
        classicTheme.SetLargeText(cfg.large_text);
        const bool motionOn = (useModern && !cfg.reduce_motion);
        presentation::motion::SetEnabled(motionOn);
        navigator.SetAnimationsEnabled(motionOn);
        if (ctx.fileSink) {
            ctx.fileSink->SetAutoPrune(cfg.log_auto_prune);
        }
        musicState.experimentalListThumbnails = cfg.experimental_list_thumbnails;
        if (ctx.bootDiag.safeModeRecommended || !hasPsram) {
            musicState.animatedArtworkEnabled = false;
        }
#if PLAYER_APP_WORKOUT_ENABLED
        presentation::WorkoutAppModule::SyncPrefsFromSettings(cfg, *ctx.workoutService);
#endif
    }
    void OnFactoryReset() override {
        ctx.musicLibrary->ClearCache();
        if (ctx.fileSink) {
            ctx.fileSink->ClearLogs();
        }
    }
    void OnToast(const std::string& msg, int kind) override {
        toast.Show(msg,
                   kind == 1 ? presentation::ToastKind::Success : presentation::ToastKind::Info);
    }
    void OnSaveError(const std::string& msg) override {
        ctx.logCapture.Error("Settings.Save", msg);
        toast.Show(msg, presentation::ToastKind::Error);
    }
};

}  // namespace player::firmware
