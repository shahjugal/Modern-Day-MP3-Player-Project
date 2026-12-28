#include "DesktopMaintenance.hpp"

#include <string>

#include "DesktopShellHelpers.hpp"

namespace player::desktop {
using namespace player::presentation;
namespace {
constexpr uint64_t kTempBootStageDelayMs = 0ULL;
}  // namespace

void ExecuteCacheRebuild(player::platform::WindowsDisplay& display, player::core::App& app,
                         UiFactoryContext& uiCtx, IUiFeedback& feedback) {
    feedback.ShowLoadingIndeterminate("Scanning Library", "Reading audio metadata...",
                                      app.State().displayProfile);
    display.ForceRefresh();
    const auto status = uiCtx.musicPresenter.RescanLibrary();
    feedback.HideLoading();
    const uint32_t count = uiCtx.musicPresenter.TotalTrackCount();
    feedback.ShowToast(
        std::string("Scanned ") + std::to_string(count) + " tracks",
        status == player::core::LibraryStatus::Ok ? FeedbackKind::Success : FeedbackKind::Error);
    LogInfo("Music.Rescan", std::string("Rescan: ") + player::core::ToString(status) +
                                " | Tracks: " + std::to_string(count) +
                                " | Playlists: " +
                                std::to_string(uiCtx.musicState.playlists.size()));
}

void ExecuteLogExport(player::platform::WindowsDisplay& display, player::core::App& app,
                      player::platform::WindowsRemovableStorage& sdStorage,
                      player::core::LogCapture& logs, player::core::RotatingFileLogSink& fileSink,
                      IUiFeedback& feedback) {
    feedback.ShowLoadingProgress("Exporting Logs", "Checking previous hours...", 0,
                                 app.State().displayProfile);
    display.ForceRefresh();
    const auto res = fileSink.ExportClosedHours(
        sdStorage,
        [&feedback, &display](const player::core::LogExportProgress& p) {
            const uint8_t pct = p.totalBytes > 0U
                                    ? static_cast<uint8_t>((p.doneBytes * 100U) / p.totalBytes)
                                    : uint8_t{100U};
            feedback.UpdateLoadingProgress(pct, std::to_string(p.doneBytes / 1024U) + " / " +
                                                    std::to_string((p.totalBytes + 1023U) / 1024U) +
                                                    " KB (4 KB chunks)");
            display.ForceRefresh();
        },
        player::core::RotatingFileLogSink::kCopyChunkBytes);
    feedback.HideLoading();

    if (res.error != player::platform::StorageError::Ok) {
        const std::string msg =
            std::string("Log export failed: ") + player::platform::ToString(res.error);
        feedback.ShowToast(msg, FeedbackKind::Error);
        logs.Error("Logs.Export", msg);
        return;
    }
    if (res.exportedFiles == 0U) {
        feedback.ShowToast("No closed-hour logs yet", FeedbackKind::Info);
        logs.Info("Logs.Export", "Export skipped: 0 closed previous-hour files");
        return;
    }
    const std::string msg = "Exported " + std::to_string(res.exportedFiles) + " hour log(s) (" +
                            std::to_string(res.chunksCopied) + " chunks) to SD";
    feedback.ShowToast(msg, FeedbackKind::Success);
    logs.Info("Logs.Export", msg);
}

void ExecuteClearCache(player::core::MusicLibraryService& musicLibrary,
                       player::core::LogCapture& logs, IUiFeedback& feedback) {
    const auto err = musicLibrary.ClearCache();
    if (err != player::platform::StorageError::Ok) {
        const std::string msg =
            std::string("Clear cache failed: ") + player::platform::ToString(err);
        feedback.ShowToast(msg, FeedbackKind::Error);
        logs.Error("Cache.Clear", msg);
        return;
    }
    feedback.ShowToast("Music cache cleared", FeedbackKind::Success);
    logs.Info("Cache.Clear", "Removed SD/legacy music index cache (playlists/settings kept)");
}

void ExecuteClearLogs(player::core::RotatingFileLogSink& fileSink, IUiFeedback& feedback) {
    const std::size_t removed = fileSink.ClearLogs();
    if (removed == 0U) {
        feedback.ShowToast("Logs already empty", FeedbackKind::Info);
        return;
    }
    feedback.ShowToast("Cleared " + std::to_string(removed) + " log file(s)",
                       FeedbackKind::Success);
}

void BuildRootShell(Theme& theme, lv_obj_t*& outRoot, lv_obj_t*& outContentHost) {
    lv_obj_t* screen = lv_screen_active();
    lv_obj_add_style(screen, theme.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(screen, false);

    outRoot = lv_obj_create(screen);
    lv_obj_set_size(outRoot, LV_PCT(100), LV_PCT(100));
    lv_obj_add_style(outRoot, theme.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_style_pad_row(outRoot, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(outRoot, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(outRoot, false);

    outContentHost = lv_obj_create(outRoot);
    lv_obj_set_width(outContentHost, LV_PCT(100));
    lv_obj_set_flex_grow(outContentHost, 1);
    lv_obj_add_style(outContentHost, theme.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_style_clip_corner(outContentHost, true, LV_PART_MAIN);
    lv_obj_set_scrollable(outContentHost, false);
}


IStatusBar& ActivateUiChrome(player::core::UiStyle style, StatusBar& classicBar,
                             WorkbenchStatusBar& wbBar, Navigator& navigator) {
    const bool modern = (style == player::core::UiStyle::Modern);
    classicBar.SetVisible(!modern);
    wbBar.SetVisible(modern);
    IStatusBar& active = modern ? static_cast<IStatusBar&>(wbBar)
                                : static_cast<IStatusBar&>(classicBar);
    navigator.SetStatusBar(active);
    return active;
}



void AnimateBootStage(BootScreen* boot, player::platform::WindowsClock& clock,
                      player::platform::WindowsDisplay& display,
                      player::platform::WindowsInput* input, const char* status) {
    if (boot == nullptr) {
        return;
    }
    boot->SetStatus(status);
    display.ForceRefresh();
    if constexpr (kTempBootStageDelayMs == 0ULL) {
        return;
    } else {
        const uint64_t startMs = clock.NowMs();
        while ((clock.NowMs() - startMs) < kTempBootStageDelayMs) {
            if (input != nullptr) {
                input->PumpSdlEvents();
                // Ignore every key (including P) while booting / powering on.
                input->ClearPendingInput();
            }
            display.RenderTick();
            clock.SleepMs(16);
        }
        if (input != nullptr) {
            input->ClearPendingInput();
        }
    }
}

void ExecutePowerOnSequence(player::platform::WindowsClock& clock,
                            player::platform::WindowsDisplay& display,
                            player::platform::WindowsInput& input,
                            player::platform::WindowsPowerManager& power,
                            player::core::SettingsManager& settingsManager,
                            SettingsPresenter& settingsPresenter,
                            player::core::App& app,
                            UiFactoryContext& uiCtx,
                            player::core::LogCapture& logCapture) {
    power.PowerOn();
    app.SetDisplayOn(true);
    auto boot = std::make_unique<BootScreen>(
        lv_screen_active(), app.State().displayProfile,
        ThemeTokens::ResolveAccent(settingsManager.Get().accent).primary);
    AnimateBootStage(boot.get(), clock, display, &input, "Loading configuration...");

    settingsManager.Load();
    settingsPresenter.ApplyLoadedSettings();
    logCapture.SetCaptureLevel(settingsManager.Get().log_capture_level);

    AnimateBootStage(boot.get(), clock, display, &input, "Validating library...");
    uiCtx.musicPresenter.Initialize([&boot, &clock, &display, &input](const char* stage) {
        AnimateBootStage(boot.get(), clock, display, &input, stage);
    });

    AnimateBootStage(boot.get(), clock, display, &input, "Preparing interface...");
    boot.reset();
    input.ClearPendingInput();
    display.ForceRefresh();
    LogInfo("Power.State", "Powered ON");
}

}  // namespace player::desktop
