#include <lvgl.h>

#include <chrono>
#include <cstdio>
#include <ctime>
#include <memory>
#include <string>

#include "WindowsAudio.hpp"
#include "WindowsClock.hpp"
#include "WindowsDisplay.hpp"
#include "WindowsInput.hpp"
#include "WindowsInternalStorage.hpp"
#include "WindowsPowerManager.hpp"
#include "WindowsRemovableStorage.hpp"
#include "WindowsSystemStats.hpp"
#include "application/events/HardwareEventTranslator.hpp"
#include "application/events/SystemBus.hpp"
#include "application/logging/ConsoleLogSink.hpp"
#include "application/logging/LogCapture.hpp"
#include "application/logging/RotatingFileLogSink.hpp"
#include "application/music/MultiCodecDecoder.hpp"
#include "application/music/MusicLibraryService.hpp"
#include "application/music/PlaybackService.hpp"
#include "application/settings/SettingsManager.hpp"
#include "application/workout/WorkoutService.hpp"
#include "application/workout/WorkoutStore.hpp"
#include "application/workout/WorkoutTransferService.hpp"
#include "apps/MusicAppModule.hpp"
#include "apps/SettingsAppModule.hpp"
#include "apps/WorkoutAppModule.hpp"
#include "common/components/BootScreen.hpp"
#include "common/components/StatusBar.hpp"
#include "common/fs/LvglStorageBridge.hpp"
#include "common/navigation/Navigator.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "music/MusicLibraryScreen.hpp"
#include "music/MusicMenuScreen.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"
#include "settings/SettingsPresenter.hpp"
#include "settings/SettingsViewState.hpp"
#include "shell/AppRegistry.hpp"
#include "shell/SystemSlotProviders.hpp"
#include "workbench/UiScreenFactory.hpp"
#include "workbench/WorkbenchHomeScreen.hpp"
#include "workbench/WorkbenchLoadingOverlay.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchStatusBar.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchToast.hpp"
#include "workbench/WorkbenchUiFeedback.hpp"
#include "workbench/WorkbenchVolumeHud.hpp"
#include "workbench/workout/WorkbenchWorkoutScreens.hpp"
#include "workout/WorkoutExportScreen.hpp"
#include "workout/WorkoutHistoryScreen.hpp"
#include "workout/WorkoutHomeScreen.hpp"
#include "workout/WorkoutSessionScreen.hpp"
#include "workout/WorkoutViewState.hpp"

namespace {

using namespace player::presentation;

struct LiveStates {
    MusicViewState music{};
    WorkoutViewState workout = WorkoutViewState::CreateSeeded();
    SettingsViewState settings{};
};

struct PendingUiTasks {
    bool styleSwitch = false;
    player::core::UiStyle requestedStyle = player::core::UiStyle::Classic;
    bool rebuildCache = false;
    bool clearCache = false;
    bool exportLogs = false;
    bool clearLogs = false;
    bool exportWorkoutJson = false;
    bool exportWorkoutCsv = false;
    bool cancelWorkoutExport = false;
    bool powerOff = false;
    bool powerOn = false;
    std::string wakeToast;
};

int16_t GetLocalUtcOffsetMinutes() {
    const std::time_t now = std::time(nullptr);
    if (now <= 0) {
        return 0;
    }
    std::tm localTm{};
    std::tm utcTm{};
#if defined(_WIN32)
    if (localtime_s(&localTm, &now) != 0 || gmtime_s(&utcTm, &now) != 0) {
        return 0;
    }
#else
    if (localtime_r(&now, &localTm) == nullptr || gmtime_r(&now, &utcTm) == nullptr) {
        return 0;
    }
#endif
    const int64_t localDay = player::core::DaysFromCivil(
        localTm.tm_year + 1900, static_cast<unsigned>(localTm.tm_mon + 1),
        static_cast<unsigned>(localTm.tm_mday));
    const int64_t utcDay = player::core::DaysFromCivil(
        utcTm.tm_year + 1900, static_cast<unsigned>(utcTm.tm_mon + 1),
        static_cast<unsigned>(utcTm.tm_mday));
    const int64_t localMin = localDay * 1440LL + localTm.tm_hour * 60LL + localTm.tm_min;
    const int64_t utcMin = utcDay * 1440LL + utcTm.tm_hour * 60LL + utcTm.tm_min;
    return static_cast<int16_t>(std::clamp<int64_t>(localMin - utcMin, -840LL, 840LL));
}

constexpr const char* kUiStatePath = "app_data/ui_state.cfg";

void SaveLastTopScreen(player::platform::IInternalStorage& storage, const std::string& screenName) {
    if (screenName.empty()) {
        return;
    }
    std::vector<uint8_t> bytes(screenName.begin(), screenName.end());
    storage.WriteFileAtomic(kUiStatePath, bytes);
}

std::string LoadLastTopScreen(player::platform::IInternalStorage& storage) {
    std::vector<uint8_t> bytes;
    if (storage.ReadFile(kUiStatePath, bytes, 64U) != player::platform::StorageError::Ok) {
        return {};
    }
    return std::string(bytes.begin(), bytes.end());
}

struct SimDeviceState {
    bool headphonesConnected = false;
    bool batteryCharging = false;
    uint8_t batteryPercent = 100;
    bool batteryOverride = false;
};

uint8_t NextBatteryLevel(uint8_t current) {
    static constexpr uint8_t kLevels[] = {100, 75, 50, 25, 15, 5};
    for (std::size_t i = 0; i < 6; ++i) {
        if (current >= kLevels[i]) {
            return kLevels[(i + 1U) % 6U];
        }
    }
    return 100;
}

player::core::LogCapture* s_logCapture = nullptr;

player::core::LogTimestamp MakeWallClockTimestamp() {
    player::core::LogTimestamp ts{};
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    if (localtime_s(&local, &now) == 0) {
        ts.hasWallClock = true;
        ts.year = static_cast<uint16_t>(local.tm_year + 1900);
        ts.month = static_cast<uint8_t>(local.tm_mon + 1);
        ts.day = static_cast<uint8_t>(local.tm_mday);
        ts.hour = static_cast<uint8_t>(local.tm_hour);
        ts.minute = static_cast<uint8_t>(local.tm_min);
        ts.second = static_cast<uint8_t>(local.tm_sec);
    }
    return ts;
}

std::string FormatWallClockText(bool use24h, player::core::ClockTimezone tz,
                                int16_t manualOffsetMin) {
    const std::time_t now =
        std::time(nullptr) + static_cast<std::time_t>(manualOffsetMin) * 60;
    std::tm tmVal{};
    bool ok = false;
    if (tz == player::core::ClockTimezone::Local) {
        ok = (localtime_s(&tmVal, &now) == 0);
    } else {
        const std::time_t shifted =
            now + static_cast<std::time_t>(player::core::ClockTimezoneOffsetMinutes(tz)) * 60;
        ok = (gmtime_s(&tmVal, &shifted) == 0);
    }
    if (!ok) {
        return "--:--";
    }
    return player::core::FormatClockFromHm(static_cast<uint8_t>(tmVal.tm_hour),
                                           static_cast<uint8_t>(tmVal.tm_min), use24h);
}

void LvglLogPrintCb(lv_log_level_t level, const char* buf) {
    if (s_logCapture == nullptr || buf == nullptr) {
        return;
    }
    player::core::LogLevel mapped = player::core::LogLevel::Info;
    if (level == LV_LOG_LEVEL_ERROR) {
        mapped = player::core::LogLevel::Error;
    } else if (level == LV_LOG_LEVEL_WARN) {
        mapped = player::core::LogLevel::Warn;
    }
    std::string msg(buf);
    while (!msg.empty() && (msg.back() == '\n' || msg.back() == '\r')) {
        msg.pop_back();
    }
    s_logCapture->Log(mapped, "LVGL", msg);
}

void LogInfo(const char* tag, const std::string& msg) {
    if (s_logCapture != nullptr) {
        s_logCapture->Info(tag, msg);
    } else {
        std::printf("[%s] %s\n", tag, msg.c_str());
        std::fflush(stdout);
    }
}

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

void QueueNowPlaying(Navigator& navigator, UiFactoryContext& uiCtx) {
    auto openQueue = [&navigator, &uiCtx]() {
        navigator.QueuePush(UiScreenFactory::MakeQueueAndRate(uiCtx));
    };
    auto onBack = [&navigator]() { navigator.QueuePop(); };
    navigator.QueuePush(UiScreenFactory::MakeNowPlaying(uiCtx, openQueue, onBack));
}

void QueuePlaylistPicker(Navigator& navigator, UiFactoryContext& uiCtx) {
    auto onSaved = [&navigator]() { navigator.QueuePop(); };
    navigator.QueuePush(UiScreenFactory::MakePlaylistPicker(uiCtx, onSaved));
}

void QueueLibraryScreen(Navigator& navigator, UiFactoryContext& uiCtx, MusicCategory category,
                        const std::string& filter = {}) {
    auto openNowPlaying = [&navigator, &uiCtx]() { QueueNowPlaying(navigator, uiCtx); };
    auto openSubList = [&navigator, &uiCtx, category](const std::string& subFilter) {
        QueueLibraryScreen(navigator, uiCtx, category, subFilter);
    };
    auto openNewPlaylist = [&navigator, &uiCtx]() { QueuePlaylistPicker(navigator, uiCtx); };
    auto onBack = [&navigator]() { navigator.QueuePop(); };
    navigator.QueuePush(UiScreenFactory::MakeMusicLibrary(uiCtx, category, filter, openNowPlaying,
                                                          openSubList, openNewPlaylist, onBack));
}

void HandleMusicMenuAction(MusicMenuAction action, Navigator& navigator, UiFactoryContext& uiCtx) {
    switch (action) {
        case MusicMenuAction::NowPlaying:
            QueueNowPlaying(navigator, uiCtx);
            return;
        case MusicMenuAction::Albums:
            QueueLibraryScreen(navigator, uiCtx, MusicCategory::Albums);
            return;
        case MusicMenuAction::Artists:
            QueueLibraryScreen(navigator, uiCtx, MusicCategory::Artists);
            return;
        case MusicMenuAction::Genres:
            QueueLibraryScreen(navigator, uiCtx, MusicCategory::Genres);
            return;
        case MusicMenuAction::AllSongs:
            QueueLibraryScreen(navigator, uiCtx, MusicCategory::AllSongs);
            return;
        case MusicMenuAction::RecentlyPlayed:
            QueueLibraryScreen(navigator, uiCtx, MusicCategory::RecentlyPlayed);
            return;
        case MusicMenuAction::Playlists:
            QueueLibraryScreen(navigator, uiCtx, MusicCategory::Playlists);
            return;
        case MusicMenuAction::ShuffleAll:
            uiCtx.musicPresenter.ShuffleAll();
            QueueNowPlaying(navigator, uiCtx);
            return;
        case MusicMenuAction::RescanLibrary:
            if (uiCtx.onRebuildCache) {
                uiCtx.onRebuildCache();
            }
            return;
    }
}

void HandleWorkoutMenuAction(WorkoutMenuAction action, Navigator& navigator, Theme& theme,
                             WorkoutViewState& workoutState) {
    if (action == WorkoutMenuAction::StartOrResume) {
        auto onFinished = [&navigator]() { navigator.QueuePop(); };
        navigator.QueuePush(
            std::make_unique<WorkoutSessionScreen>(theme, workoutState, onFinished));
        return;
    }
    if (action == WorkoutMenuAction::History) {
        navigator.QueuePush(std::make_unique<WorkoutHistoryScreen>(theme, workoutState));
        return;
    }
    navigator.QueuePush(std::make_unique<WorkoutExportScreen>(theme, workoutState));
}

struct HomeTelemetryCache {
    std::string clockText = "--:--";
    std::string dateText;
    uint32_t internalUsedKb = 0U;
    uint32_t internalTotalKb = 16U * 1024U;
    uint32_t sdUsedKb = 0U;
    uint32_t sdTotalKb = 0U;
};

std::string FormatLocalDateShort() {
    const std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
#ifdef _WIN32
    if (localtime_s(&tmBuf, &now) != 0) {
        return {};
    }
#else
    if (localtime_r(&now, &tmBuf) == nullptr) {
        return {};
    }
#endif
    char buf[32]{};
    if (std::strftime(buf, sizeof(buf), "%a, %b %d", &tmBuf) == 0) {
        return {};
    }
    return buf;
}

void RefreshHomeStorageCache(const player::platform::WindowsInternalStorage& internalStorage,
                             const player::platform::WindowsRemovableStorage& sdStorage,
                             HomeTelemetryCache& cache) {
    const auto intInfo = internalStorage.GetInfo();
    cache.internalTotalKb = static_cast<uint32_t>(intInfo.total_bytes / 1024ULL);
    cache.internalUsedKb = static_cast<uint32_t>(intInfo.used_bytes / 1024ULL);
    const auto sdInfo = sdStorage.GetInfo();
    cache.sdTotalKb = sdInfo.available ? static_cast<uint32_t>(sdInfo.total_bytes / 1024ULL) : 0U;
    cache.sdUsedKb = sdInfo.available ? static_cast<uint32_t>(sdInfo.used_bytes / 1024ULL) : 0U;
}

const char* ShellEntryToAppId(player::core::ShellEntry entry) {
    switch (entry) {
        case player::core::ShellEntry::Music:
            return "music";
        case player::core::ShellEntry::Workout:
            return "workout";
        case player::core::ShellEntry::Settings:
            return "settings";
    }
    return "music";
}

void QueueAppById(const char* appId, const AppRegistry& registry, Navigator& navigator,
                  UiFactoryContext& uiCtx) {
    IAppModule* mod = registry.FindModuleById(appId);
    if (mod == nullptr) {
        return;
    }
    auto onBack = [&navigator]() { navigator.QueuePop(); };
    if (auto screen = mod->MakeRootScreen(uiCtx.style, onBack)) {
        navigator.QueuePush(std::move(screen));
    }
}

void QueueHomeEntry(player::core::ShellEntry entry, const AppRegistry& registry,
                    Navigator& navigator, UiFactoryContext& uiCtx) {
    QueueAppById(ShellEntryToAppId(entry), registry, navigator, uiCtx);
}

std::unique_ptr<IScreen> MakeHomeRootScreen(
    Navigator& navigator, UiFactoryContext& uiCtx, const AppRegistry& appRegistry,
    player::core::SettingsManager& settingsManager, player::core::LogCapture& logCapture,
    const SimDeviceState& simDevice, const HomeTelemetryCache& telemetryCache) {
    auto onSelect = [&navigator, &uiCtx, &appRegistry](player::core::ShellEntry e) {
        LogInfo("Shell.Select", std::string("Selected: ") + player::core::App::ShellEntryName(e));
        QueueHomeEntry(e, appRegistry, navigator, uiCtx);
    };
    auto onOpenNowPlaying = [&navigator, &uiCtx]() { QueueNowPlaying(navigator, uiCtx); };
    auto onShuffleSongs = [&navigator, &uiCtx]() {
        uiCtx.musicPresenter.ShuffleAll();
        QueueNowPlaying(navigator, uiCtx);
    };
    if (uiCtx.style != player::core::UiStyle::Modern) {
        return UiScreenFactory::MakeHome(uiCtx, onSelect, onOpenNowPlaying, onShuffleSongs);
    }
    WorkbenchHomeCallbacks cbs{};
    cbs.onSelectEntry = onSelect;
    cbs.onOpenNowPlaying = onOpenNowPlaying;
    cbs.onShuffleSongs = onShuffleSongs;
    cbs.onLoadCustomWallpaper = uiCtx.onLoadCustomWallpaper;
    cbs.onSelectApp = [&navigator, &uiCtx, &appRegistry](const char* appId) {
        LogInfo("Shell.Select", std::string("Selected: ") + (appId != nullptr ? appId : ""));
        QueueAppById(appId, appRegistry, navigator, uiCtx);
    };
    cbs.onCaptureLaunchOrigin = [&navigator](const LaunchRect& rect) {
        navigator.SetNextLaunchOrigin(rect);
    };
    cbs.onGetSlotProviderId = [&settingsManager](HomeSlotKey key) {
        return GetConfiguredSlotId(settingsManager.Get(), key);
    };
    cbs.onSaveSlotProviderId = [&settingsManager, &logCapture](HomeSlotKey key,
                                                               const std::string& providerId) {
        player::core::UserSettings next = settingsManager.Get();
        SetConfiguredSlotId(next, key, providerId);
        settingsManager.Update(next);
        const player::platform::StorageError err = settingsManager.Save();
        if (err != player::platform::StorageError::Ok) {
            logCapture.Error("Settings.Save",
                             std::string("Failed saving Home slot: ") +
                                 std::to_string(static_cast<int>(err)));
        }
    };
    cbs.onReadTelemetry = [&telemetryCache, &simDevice, &uiCtx]() {
        HomeTelemetrySnapshot snap{};
        snap.sdAvailable = uiCtx.musicState.sdAvailable;
        snap.batteryPercent = simDevice.batteryPercent;
        snap.batteryCharging = simDevice.batteryCharging;
        snap.clockText = telemetryCache.clockText;
        snap.dateText = telemetryCache.dateText;
        snap.internalUsedKb = telemetryCache.internalUsedKb;
        snap.internalTotalKb = telemetryCache.internalTotalKb;
        snap.sdUsedKb = telemetryCache.sdUsedKb;
        snap.sdTotalKb = telemetryCache.sdTotalKb;
        return snap;
    };
    return std::make_unique<WorkbenchHomeScreen>(uiCtx.app, uiCtx.wbTheme, uiCtx.musicState,
                                                 uiCtx.workoutState, uiCtx.settingsState,
                                                 &uiCtx.musicPresenter, std::move(cbs),
                                                 &appRegistry);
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
        // Ignore PowerShort and every other key while powered off.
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

void HandleGlobalTransport(player::platform::InputEvent event, MediaSessionRouter& mediaRouter,
                           const player::core::SettingsManager& settingsManager,
                           IStatusBar& activeBar) {
    const int64_t seekMs =
        static_cast<int64_t>(settingsManager.Get().music_seek_step_seconds) * 1000;
    mediaRouter.Dispatch(event, seekMs);
    const IMediaSession* session = mediaRouter.ActiveSession();
    activeBar.SetPlaying(session != nullptr && session->IsPlaying());
}

std::string FormatHudTitle(const player::core::App& app,
                           const player::platform::WindowsPowerManager& power,
                           const player::platform::WindowsRemovableStorage& sdStorage,
                           const SimDeviceState& simDevice,
                           const MusicPresenter& musicPresenter, player::core::UiStyle style) {
    const auto& s = app.State();
    const char* sdState =
        player::platform::WindowsRemovableStorage::FormatHudStatus(sdStorage.GetInfo());
    const char* displayText = "ON";
    if (power.State() == player::platform::PowerState::Off) {
        displayText = "OFF";
    } else if (power.State() == player::platform::PowerState::Sleep) {
        displayText = "SLEEP";
    }
    std::string title = "Modern Player [" + std::to_string(s.displayProfile.width) + "x" +
                        std::to_string(s.displayProfile.height) + " " +
                        player::core::DisplayProfile::LayoutClassName(s.displayProfile.layoutClass) +
                        " " + player::core::ToString(style) +
                        "] | Display: " + displayText +
                        " | SD: " + sdState +
                        " | HP: " + (simDevice.headphonesConnected ? "IN" : "OUT") +
                        " | BAT: " + std::to_string(simDevice.batteryPercent) + "%" +
                        (simDevice.batteryCharging ? " CHG" : "") +
                        " | Vol: " + std::to_string(s.volumePercent) + "%";
    const auto playState = musicPresenter.PlaybackState();
    if (playState == player::core::PlaybackState::Playing) {
        title += " | PLAY";
    } else if (playState == player::core::PlaybackState::Paused) {
        title += " | PAUSE";
    }
    return title;
}

// TEMPORARY preview delay so each boot stage and spinner animation can be inspected.
// Set to 0U to restore instant zero-delay boot.
constexpr uint64_t kTempBootStageDelayMs = 0ULL;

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

void SyncWorkoutPrefsFromSettings(const player::core::UserSettings& cfg,
                                  player::core::WorkoutService& workoutService) {
    player::core::WorkoutPrefs prefs{};
    prefs.defaultRestSec = cfg.workout_rest_seconds;
    prefs.restAdjustStepSec = cfg.workout_rest_adjust_step_sec;
    prefs.useMetricUnits = cfg.workout_unit_metric;
    prefs.preferCsvExport = (cfg.workout_export_format == player::core::WorkoutExportFormat::Csv);
    prefs.autoStartRest = cfg.workout_auto_start_rest;
    prefs.restCuesEnabled = cfg.workout_rest_cues_enabled;
    prefs.weightStepKgX10 = cfg.workout_weight_step_kg_x10;
    prefs.weightStepLbX10 = cfg.workout_weight_step_lb_x10;
    workoutService.SetPrefs(prefs);
}

player::core::WallClockTime MakeUtcWallClock() {
    const std::time_t now = std::time(nullptr);
    if (now <= 0) {
        return player::core::WallClockTime{false, 0U};
    }
    return player::core::WallClockTime{true, static_cast<uint64_t>(now)};
}

void QueueWorkoutRoute(WorkoutRoute route, bool pickForActive, Navigator& navigator,
                       UiFactoryContext& uiCtx, player::core::WorkoutService& workoutService,
                       player::core::WorkoutTransferService& workoutTransfer,
                       const AppRegistry& appRegistry) {
    auto makeCbs = [&navigator, &uiCtx, &workoutService, &workoutTransfer, &appRegistry](
                       bool activeOrigin) {
        WorkoutScreenCallbacks cbs{};
        cbs.onBack = [&navigator]() { navigator.QueuePop(); };
        cbs.onNavigate = [&navigator, &uiCtx, &workoutService, &workoutTransfer, &appRegistry,
                          activeOrigin](WorkoutRoute next) {
            QueueWorkoutRoute(next, activeOrigin && next == WorkoutRoute::Exercises, navigator,
                              uiCtx, workoutService, workoutTransfer, appRegistry);
        };
        cbs.onReplaceWith = [&navigator, &uiCtx, &workoutService, &workoutTransfer,
                             &appRegistry](WorkoutRoute next) {
            if (next == WorkoutRoute::Active) {
                WorkoutScreenCallbacks ac{};
                ac.onBack = [&navigator]() { navigator.QueuePop(); };
                ac.onNavigate = [&navigator, &uiCtx, &workoutService, &workoutTransfer,
                                 &appRegistry](WorkoutRoute r) {
                    QueueWorkoutRoute(r, r == WorkoutRoute::Exercises, navigator, uiCtx,
                                      workoutService, workoutTransfer, appRegistry);
                };
                navigator.QueueReplaceTop(
                    MakeWorkbenchWorkoutActiveScreen(uiCtx, workoutService, std::move(ac)));
                return;
            }
            QueueWorkoutRoute(next, false, navigator, uiCtx, workoutService, workoutTransfer,
                              appRegistry);
        };
        cbs.onEditRoutine = [&navigator, &uiCtx, &workoutService, &workoutTransfer,
                             &appRegistry](const player::core::Routine& draft) {
            WorkoutScreenCallbacks ec{};
            ec.onBack = [&navigator]() { navigator.QueuePop(); };
            ec.onNavigate = [&navigator, &uiCtx, &workoutService, &workoutTransfer,
                             &appRegistry](WorkoutRoute next) {
                QueueWorkoutRoute(next, false, navigator, uiCtx, workoutService, workoutTransfer,
                                  appRegistry);
            };
            navigator.QueuePush(MakeWorkbenchWorkoutCreateRoutineScreen(uiCtx, workoutService,
                                                                          std::move(ec), &draft));
        };
        return cbs;
    };
    switch (route) {
        case WorkoutRoute::Hub:
            QueueAppById("workout", appRegistry, navigator, uiCtx);
            return;
        case WorkoutRoute::Active:
            navigator.QueuePush(
                MakeWorkbenchWorkoutActiveScreen(uiCtx, workoutService, makeCbs(true)));
            return;
        case WorkoutRoute::CreateRoutine:
            navigator.QueuePush(
                MakeWorkbenchWorkoutCreateRoutineScreen(uiCtx, workoutService, makeCbs(false)));
            return;
        case WorkoutRoute::Routines:
            navigator.QueuePush(
                MakeWorkbenchWorkoutRoutinesScreen(uiCtx, workoutService, makeCbs(false)));
            return;
        case WorkoutRoute::Exercises:
            navigator.QueuePush(MakeWorkbenchWorkoutExercisesScreen(uiCtx, workoutService,
                                                                    pickForActive, makeCbs(false)));
            return;
        case WorkoutRoute::History:
            navigator.QueuePush(
                MakeWorkbenchWorkoutHistoryScreen(uiCtx, workoutService, makeCbs(false)));
            return;
        case WorkoutRoute::Transfer:
            navigator.QueuePush(MakeWorkbenchWorkoutTransferScreen(uiCtx, workoutService,
                                                                   workoutTransfer, makeCbs(false)));
            return;
    }
}

void RunEventLoop(player::platform::WindowsClock& clock, player::platform::WindowsDisplay& display,
                  player::platform::WindowsInput& input,
                  player::platform::WindowsPowerManager& power,
                  player::platform::WindowsInternalStorage& internalStorage,
                  player::platform::WindowsRemovableStorage& sdStorage,
                  player::core::MusicLibraryService& musicLibrary,
                  player::core::PlaybackService& playback,
                  player::core::WorkoutService& workoutService,
                  player::core::WorkoutTransferService& workoutTransfer,
                  WorkbenchLoadingOverlay& loadingOverlay,
                  player::core::SettingsManager& settingsManager,
                  SettingsPresenter& settingsPresenter,
                  player::core::LogCapture& logCapture,
                  player::core::RotatingFileLogSink& fileSink, player::core::App& app,
                  StatusBar& classicBar, WorkbenchStatusBar& wbBar, IUiFeedback& wbFeedback,
                  IUiFeedback& nullFeedback, Navigator& navigator, LiveStates& states,
                  SimDeviceState& simDevice, UiFactoryContext& uiCtx, PendingUiTasks& pending,
                  const AppRegistry& appRegistry, HomeTelemetryCache& telemetryCache) {
    IStatusBar* activeBar = &ActivateUiChrome(uiCtx.style, classicBar, wbBar, navigator);
    IUiFeedback* activeFeedback =
        (uiCtx.style == player::core::UiStyle::Modern) ? &wbFeedback : &nullFeedback;
    const player::platform::PowerStatus initialPwr = power.Status();
    simDevice.batteryPercent = initialPwr.batteryPercent;
    simDevice.batteryCharging = initialPwr.isCharging;
    std::string lastClockText = FormatWallClockText(
        settingsManager.Get().clock_24h, settingsManager.Get().clock_timezone,
        settingsManager.Get().clock_manual_offset_min);
    classicBar.SetClockText(lastClockText);
    wbBar.SetClockText(lastClockText);
    telemetryCache.clockText = lastClockText;
    telemetryCache.dateText = FormatLocalDateShort();
    RefreshHomeStorageCache(internalStorage, sdStorage, telemetryCache);
    uint64_t sleepTimerAccumMs = 0;
    uint64_t idleOffAccumMs = 0;
    bool wasDisplayOn = power.IsDisplayOn();
    activeBar->SetHeadphonesConnected(simDevice.headphonesConnected);
    activeBar->SetBatteryCharging(simDevice.batteryCharging);
    activeBar->SetBatteryPercent(simDevice.batteryPercent);
    activeBar->SetRestTimerText(workoutService.RestTimerBarText(), workoutService.IsRestPaused());
    std::string lastTitle =
        FormatHudTitle(app, power, sdStorage, simDevice, uiCtx.musicPresenter, uiCtx.style);
    display.SetTitle(lastTitle);

    // Shared 3-stage Phase 7 event pipeline (desktop parity with ESP32-S3 firmware).
    player::core::events::HardwareEventTranslator hwTranslator;
    player::core::events::SystemBus sysBus;
    hwTranslator.SetDetectDebounceMs(0U);  // SDL hotkeys are already debounced.
    hwTranslator.SeedDetectStates(sdStorage.GetInfo().available, simDevice.headphonesConnected,
                                  simDevice.batteryCharging, simDevice.batteryPercent);
    {
        player::core::events::SystemStateSnapshot snap{};
        const auto sd0 = sdStorage.GetInfo();
        snap.sdMounted = sd0.available;
        snap.sdReadOnly = sd0.read_only;
        snap.sdFull = sd0.simulated_full;
        snap.headphonesConnected = simDevice.headphonesConnected;
        snap.charging = simDevice.batteryCharging;
        snap.batteryPercent = simDevice.batteryPercent;
        snap.displayAwake = power.IsDisplayOn();
        sysBus.SeedState(snap);
    }
    struct DesktopBusCtx {
        SimDeviceState* simDevice = nullptr;
        player::core::App* app = nullptr;
        player::platform::WindowsPowerManager* power = nullptr;
        player::platform::WindowsInternalStorage* internalStorage = nullptr;
        player::platform::WindowsRemovableStorage* sdStorage = nullptr;
        player::core::SettingsManager* settingsManager = nullptr;
        MusicPresenter* musicPresenter = nullptr;
        MusicViewState* musicState = nullptr;
        IStatusBar** activeBar = nullptr;
        IUiFeedback** activeFeedback = nullptr;
        HomeTelemetryCache* telemetry = nullptr;
        bool lastPausedOnUnplug = false;
        bool pendingUnmount = false;
        bool pendingMount = false;
    } desktopBusCtx{&simDevice,      &app,         &power,          &internalStorage,
                    &sdStorage,      &settingsManager, &uiCtx.musicPresenter, &states.music,
                    &activeBar,      &activeFeedback,  &telemetryCache, false, false, false};

    sysBus.Subscribe(
        player::core::events::EventPriority::Safety,
        player::core::events::EventBit(player::core::events::SystemEventKind::SdRemoving),
        [](const player::core::events::SystemEvent& ev, void* user) -> bool {
            (void)ev;
            auto* bc = static_cast<DesktopBusCtx*>(user);
            bc->pendingUnmount = true;
            bc->musicPresenter->HandleStorageChanged();
            return false;
        },
        &desktopBusCtx);

    sysBus.Subscribe(
        player::core::events::EventPriority::Service,
        player::core::events::kEventMaskSd | player::core::events::kEventMaskHeadphones |
            player::core::events::kEventMaskPower,
        [](const player::core::events::SystemEvent& ev, void* user) -> bool {
            auto* bc = static_cast<DesktopBusCtx*>(user);
            using player::core::events::SystemEventKind;
            switch (ev.kind) {
                case SystemEventKind::SdInserted:
                    bc->pendingMount = !bc->sdStorage->GetInfo().available;
                    if (bc->sdStorage->GetInfo().available) {
                        bc->musicPresenter->HandleStorageChanged();
                        RefreshHomeStorageCache(*bc->internalStorage, *bc->sdStorage, *bc->telemetry);
                    }
                    break;
                case SystemEventKind::SdRemoved:
                    bc->musicPresenter->HandleStorageChanged();
                    RefreshHomeStorageCache(*bc->internalStorage, *bc->sdStorage, *bc->telemetry);
                    break;
                case SystemEventKind::SdStatusChanged: {
                    const auto cur = bc->sdStorage->GetInfo();
                    if (ev.data.sdStatus.readOnly != cur.read_only) {
                        bc->sdStorage->SetReadOnly(ev.data.sdStatus.readOnly);
                    }
                    if (ev.data.sdStatus.full != cur.simulated_full) {
                        bc->sdStorage->SetSimulatedFull(ev.data.sdStatus.full);
                    }
                    bc->musicPresenter->HandleStorageChanged();
                    RefreshHomeStorageCache(*bc->internalStorage, *bc->sdStorage, *bc->telemetry);
                    LogInfo("Storage.ToggleFault",
                            std::string("SD -> ") +
                                player::platform::WindowsRemovableStorage::FormatHudStatus(
                                    bc->sdStorage->GetInfo()));
                    break;
                }
                case SystemEventKind::HeadphonesInserted:
                    bc->simDevice->headphonesConnected = true;
                    if (bc->settingsManager->Get().music_autoplay_on_headphones) {
                        const auto st = bc->musicPresenter->PlaybackState();
                        if (st == player::core::PlaybackState::Paused) {
                            bc->musicPresenter->TogglePlayPause();
                        } else if (st == player::core::PlaybackState::Stopped &&
                                   bc->musicPresenter->TotalTrackCount() > 0U) {
                            if (bc->musicState->isPagedLibrary) {
                                bc->musicPresenter->PlayPagedTrackAt(0U);
                            } else {
                                bc->musicPresenter->PlaySubset({0}, 0, /*shuffleNow=*/false);
                            }
                        }
                    }
                    LogInfo("Device.Headphones", "Inserted");
                    break;
                case SystemEventKind::HeadphonesRemoved:
                    bc->simDevice->headphonesConnected = false;
                    bc->lastPausedOnUnplug =
                        bc->settingsManager->Get().music_pause_on_unplug &&
                        bc->musicPresenter->PlaybackState() == player::core::PlaybackState::Playing;
                    if (bc->lastPausedOnUnplug) {
                        bc->musicPresenter->TogglePlayPause();
                    }
                    LogInfo("Device.Headphones", "Removed");
                    break;
                case SystemEventKind::ChargingStarted:
                    bc->simDevice->batteryOverride = true;
                    bc->simDevice->batteryCharging = true;
                    LogInfo("Device.Charging", "Charging started");
                    break;
                case SystemEventKind::ChargingStopped:
                    bc->simDevice->batteryOverride = true;
                    bc->simDevice->batteryCharging = false;
                    LogInfo("Device.Charging", "Charging stopped");
                    break;
                case SystemEventKind::BatteryChanged:
                    bc->simDevice->batteryOverride = true;
                    bc->simDevice->batteryPercent = ev.data.battery.percent;
                    LogInfo("Device.Battery", std::to_string(ev.data.battery.percent) + "%");
                    break;
                default:
                    break;
            }
            return false;
        },
        &desktopBusCtx);

    sysBus.Subscribe(
        player::core::events::EventPriority::Ui,
        player::core::events::kEventMaskSd | player::core::events::kEventMaskHeadphones |
            player::core::events::kEventMaskPower,
        [](const player::core::events::SystemEvent& ev, void* user) -> bool {
            auto* bc = static_cast<DesktopBusCtx*>(user);
            using player::core::events::SystemEventKind;
            IStatusBar& bar = **bc->activeBar;
            IUiFeedback& fb = **bc->activeFeedback;
            const auto& prof = bc->app->State().displayProfile;
            switch (ev.kind) {
                case SystemEventKind::SdInserted:
                    if (bc->sdStorage->GetInfo().available) {
                        bar.SetSdMounted(true);
                        fb.ShowSdHud("microSD Mounted", "Library ready", FeedbackKind::Success, prof);
                        LogInfo("Storage.ToggleFault",
                                std::string("SD -> ") +
                                    player::platform::WindowsRemovableStorage::FormatHudStatus(
                                        bc->sdStorage->GetInfo()));
                    }
                    break;
                case SystemEventKind::SdRemoved:
                    bar.SetSdMounted(false);
                    fb.ShowSdHud("microSD Removed", "Media paused", FeedbackKind::Error, prof);
                    LogInfo("Storage.ToggleFault",
                            std::string("SD -> ") +
                                player::platform::WindowsRemovableStorage::FormatHudStatus(
                                    bc->sdStorage->GetInfo()));
                    break;
                case SystemEventKind::HeadphonesInserted:
                    bar.SetHeadphonesConnected(true);
                    fb.ShowHeadphonesHud(true, "Audio output switched", prof);
                    break;
                case SystemEventKind::HeadphonesRemoved:
                    bar.SetHeadphonesConnected(false);
                    fb.ShowHeadphonesHud(
                        false, bc->lastPausedOnUnplug ? "Playback paused" : "Speaker active", prof);
                    break;
                case SystemEventKind::ChargingStarted:
                    bar.SetBatteryCharging(true);
                    if (bc->power->IsDisplayOn()) {
                        fb.ShowChargingHud(bc->simDevice->batteryPercent,
                                           bc->settingsManager->Get().battery_saver_enabled, prof);
                    }
                    break;
                case SystemEventKind::ChargingStopped:
                    bar.SetBatteryCharging(false);
                    break;
                case SystemEventKind::BatteryChanged:
                    bar.SetBatteryPercent(ev.data.battery.percent);
                    break;
                case SystemEventKind::LowBattery:
                    if (bc->power->IsDisplayOn()) {
                        fb.ShowLowBatteryHud(ev.data.battery.percent, prof);
                    }
                    break;
                default:
                    break;
            }
            return false;
        },
        &desktopBusCtx);

    uint64_t lastTickMs = clock.NowMs();
    uint64_t lastClockPollMs = lastTickMs;
    uint64_t lastBatteryPollMs = lastTickMs;

    while (true) {
        input.PumpSdlEvents();
        if (input.ConsumeQuitRequested()) {
            if (workoutTransfer.IsExportActive()) {
                workoutTransfer.AbortExport();
                loadingOverlay.Hide();
            }
            workoutService.FlushCheckpoint();
            return;
        }

        if (pending.powerOff) {
            pending.powerOff = false;
            if (workoutTransfer.IsExportActive()) {
                workoutTransfer.AbortExport();
                loadingOverlay.Hide();
            }
            workoutService.FlushCheckpoint();
            playback.Stop();
            activeBar->SetPlaying(false);
            LogInfo("Power.State", "Powered OFF");
            fileSink.Flush();
        }
        if (pending.powerOn) {
            pending.powerOn = false;
            ExecutePowerOnSequence(clock, display, input, power, settingsManager, settingsPresenter,
                                   app, uiCtx, logCapture);
        }

        const bool isPoweredOff = (power.State() == player::platform::PowerState::Off);
        player::platform::StorageFaultToggle fault{};
        while (input.ConsumeStorageFaultToggle(fault)) {
            if (!isPoweredOff) {
                const auto cur = sdStorage.GetInfo();
                const uint64_t nowEv = clock.NowMs();
                if (fault == player::platform::StorageFaultToggle::ToggleMounted) {
                    player::core::events::RawHwEvent raw{};
                    raw.source = player::core::events::RawHwSource::SdCardDetect;
                    raw.value = cur.available ? 0 : 1;
                    raw.timestampMs = nowEv;
                    hwTranslator.Ingest(raw, sysBus);
                    hwTranslator.Tick(nowEv, sysBus);
                } else {
                    const bool nextRo =
                        (fault == player::platform::StorageFaultToggle::ToggleReadOnly)
                            ? !cur.read_only
                            : cur.read_only;
                    const bool nextFull =
                        (fault == player::platform::StorageFaultToggle::ToggleFull)
                            ? !cur.simulated_full
                            : cur.simulated_full;
                    player::core::events::RawHwEvent raw{};
                    raw.source = player::core::events::RawHwSource::SdFaultOverride;
                    raw.value = (nextRo ? 1 : 0) | (nextFull ? 2 : 0);
                    raw.timestampMs = nowEv;
                    hwTranslator.Ingest(raw, sysBus);
                    hwTranslator.Tick(nowEv, sysBus);
                    if (cur.available) {
                        if (fault == player::platform::StorageFaultToggle::ToggleReadOnly) {
                            activeFeedback->ShowSdHud(
                                nextRo ? "microSD Read-Only" : "microSD Writable",
                                nextRo ? "Exports paused" : "Ready for exports",
                                nextRo ? FeedbackKind::Warning : FeedbackKind::Success,
                                app.State().displayProfile);
                        } else {
                            activeFeedback->ShowSdHud(
                                nextFull ? "microSD Full" : "microSD Space OK",
                                nextFull ? "Free up space to export" : "Ready for exports",
                                nextFull ? FeedbackKind::Warning : FeedbackKind::Success,
                                app.State().displayProfile);
                        }
                    }
                }
                sysBus.DispatchPending();
                if (desktopBusCtx.pendingUnmount) {
                    desktopBusCtx.pendingUnmount = false;
                    sdStorage.SetMounted(false);
                    sysBus.PublishImmediate(player::core::events::SystemEvent::MakeSimple(
                        player::core::events::SystemEventKind::SdRemoved,
                        player::core::events::EventSeverity::Info, nowEv));
                }
                if (desktopBusCtx.pendingMount) {
                    desktopBusCtx.pendingMount = false;
                    sdStorage.SetMounted(true);
                    sysBus.PublishImmediate(player::core::events::SystemEvent::MakeSimple(
                        player::core::events::SystemEventKind::SdInserted,
                        player::core::events::EventSeverity::Info, nowEv));
                }
            }
        }

        player::platform::DeviceStateToggle devToggle{};
        while (input.ConsumeDeviceStateToggle(devToggle)) {
            if (!isPoweredOff) {
                const uint64_t nowEv = clock.NowMs();
                player::core::events::RawHwEvent raw{};
                raw.timestampMs = nowEv;
                if (devToggle == player::platform::DeviceStateToggle::ToggleHeadphones) {
                    raw.source = player::core::events::RawHwSource::HeadphoneDetect;
                    raw.value = simDevice.headphonesConnected ? 0 : 1;
                } else if (devToggle == player::platform::DeviceStateToggle::ToggleCharging) {
                    raw.source = player::core::events::RawHwSource::ChargeDetect;
                    raw.value = simDevice.batteryCharging ? 0 : 1;
                } else {
                    raw.source = player::core::events::RawHwSource::BatteryPercent;
                    raw.value = static_cast<int32_t>(NextBatteryLevel(simDevice.batteryPercent));
                }
                hwTranslator.Ingest(raw, sysBus);
                hwTranslator.Tick(nowEv, sysBus);
                sysBus.DispatchPending();
            }
        }

        const uint64_t dtMs = clock.NowMs() - lastTickMs;
        lastTickMs += dtMs;
        if (!isPoweredOff) {
            const auto& cfg = settingsManager.Get();
            const bool batterySaverActive =
                cfg.battery_saver_enabled && !simDevice.batteryCharging && simDevice.batteryPercent < 20U;
            power.SetBrightness(batterySaverActive ? std::min<uint8_t>(cfg.brightness, 40U)
                                                   : cfg.brightness);
            power.SetSleepTimeoutSeconds(
                (cfg.keep_awake_charging && simDevice.batteryCharging) ? 0U
                                                                       : cfg.sleep_timeout_seconds);
            states.workout.AdvanceMs(dtMs);
            workoutService.Tick(dtMs);
            power.Tick();
            const bool dispOnNow = power.IsDisplayOn();
            if (wasDisplayOn && !dispOnNow) {
                workoutService.FlushCheckpoint();
            }
            wasDisplayOn = dispOnNow;
            app.SetDisplayOn(dispOnNow);

            if (cfg.music_sleep_timer_min > 0U &&
                uiCtx.musicPresenter.PlaybackState() == player::core::PlaybackState::Playing) {
                sleepTimerAccumMs += dtMs;
                if (sleepTimerAccumMs >= static_cast<uint64_t>(cfg.music_sleep_timer_min) * 60000ULL) {
                    sleepTimerAccumMs = 0;
                    playback.Pause();
                    power.SetDisplayOn(false);
                    app.SetDisplayOn(false);
                    workoutService.FlushCheckpoint();
                    pending.wakeToast = "Sleep timer paused playback";
                }
            } else {
                sleepTimerAccumMs = 0;
            }
            // Active workout inhibits auto power-off during Display Sleep so rest timer survives.
            if (cfg.auto_power_off_min > 0U && !power.IsDisplayOn() &&
                !workoutService.HasActiveSession() &&
                uiCtx.musicPresenter.PlaybackState() != player::core::PlaybackState::Playing) {
                idleOffAccumMs += dtMs;
                if (idleOffAccumMs >= static_cast<uint64_t>(cfg.auto_power_off_min) * 60000ULL) {
                    idleOffAccumMs = 0;
                    power.RequestShutdown();
                    pending.powerOff = true;
                }
            } else {
                idleOffAccumMs = 0;
            }
        }

        if (pending.rebuildCache) {
            pending.rebuildCache = false;
            ExecuteCacheRebuild(display, app, uiCtx, *activeFeedback);
        }
        if (pending.clearCache) {
            pending.clearCache = false;
            ExecuteClearCache(musicLibrary, logCapture, *activeFeedback);
        }
        if (pending.exportLogs) {
            pending.exportLogs = false;
            ExecuteLogExport(display, app, sdStorage, logCapture, fileSink, *activeFeedback);
        }
        if (pending.clearLogs) {
            pending.clearLogs = false;
            ExecuteClearLogs(fileSink, *activeFeedback);
        }
        if (pending.cancelWorkoutExport) {
            pending.cancelWorkoutExport = false;
            if (workoutTransfer.IsExportActive()) {
                workoutTransfer.AbortExport();
                loadingOverlay.Hide();
                activeFeedback->ShowToast("Workout export cancelled", FeedbackKind::Info);
            }
        }
        if (pending.exportWorkoutJson || pending.exportWorkoutCsv) {
            const bool csv = pending.exportWorkoutCsv;
            pending.exportWorkoutJson = false;
            pending.exportWorkoutCsv = false;
            if (!workoutTransfer.IsExportActive()) {
                const auto nowUtc = MakeUtcWallClock();
                const uint64_t stamp = nowUtc.hasWallClock ? nowUtc.epochSecUtc : 0U;
                const auto begin = csv ? workoutTransfer.BeginExportCsv(
                                             stamp, workoutService.Prefs().useMetricUnits,
                                             workoutService.History())
                                       : workoutTransfer.BeginExportJson(
                                             stamp, workoutService.Exercises(),
                                             workoutService.Routines(),
                                             workoutService.History());
                if (!begin.ok) {
                    activeFeedback->ShowToast(
                        begin.errorMessage.empty()
                            ? player::core::WorkoutTransferService::FormatStorageFault(begin.error)
                            : begin.errorMessage,
                        FeedbackKind::Error);
                } else if (begin.done) {
                    activeFeedback->ShowToast("Exported: " + begin.outputPath,
                                              FeedbackKind::Success);
                } else {
                    loadingOverlay.ShowProgress(csv ? "Exporting CSV" : "Exporting Backup",
                                                "Writing to microSD...", begin.percent,
                                                app.State().displayProfile);
                }
            }
        }
        if (workoutTransfer.IsExportActive()) {
            const auto res = workoutTransfer.StepExport();
            loadingOverlay.UpdateProgress(res.percent, "Writing to microSD...");
            if (res.done) {
                loadingOverlay.Hide();
                if (res.ok) {
                    activeFeedback->ShowToast("Exported: " + res.outputPath,
                                              FeedbackKind::Success);
                } else {
                    activeFeedback->ShowToast(
                        res.errorMessage.empty()
                            ? player::core::WorkoutTransferService::FormatStorageFault(res.error)
                            : res.errorMessage,
                        FeedbackKind::Error);
                }
            }
        }
        if (pending.styleSwitch) {
            pending.styleSwitch = false;
            if (workoutTransfer.IsExportActive()) {
                workoutTransfer.AbortExport();
                loadingOverlay.Hide();
            }
            wbFeedback.HideToast();
            wbFeedback.HideVolumeHud();
            uiCtx.style = pending.requestedStyle;
            activeFeedback =
                (uiCtx.style == player::core::UiStyle::Modern) ? &wbFeedback : &nullFeedback;
            uiCtx.wbTheme.SetAccent(uiCtx.settingsState.accent);
            uiCtx.wbTheme.SetSurfaceStyle(uiCtx.settingsState.surfaceStyle);
            uiCtx.wbTheme.SetColorMode(uiCtx.settingsState.colorMode);
            uiCtx.wbTheme.SetLargeText(uiCtx.settingsState.largeText);
            uiCtx.wbTheme.ApplyLayout(app.State().displayProfile.layoutClass);
            uiCtx.classicTheme.SetColorMode(uiCtx.style == player::core::UiStyle::Modern
                                                ? uiCtx.settingsState.colorMode
                                                : player::core::ColorMode::Dark);
            uiCtx.classicTheme.SetLargeText(uiCtx.settingsState.largeText);
            uiCtx.wbTheme.SetStatusBarStyle(settingsManager.Get().status_bar_style);
            wbBar.SetAppearance(settingsManager.Get().status_bar_style,
                                settingsManager.Get().status_bar_tint);
            wbBar.RefreshThemeColors();
            activeBar = &ActivateUiChrome(uiCtx.style, classicBar, wbBar, navigator);
            activeBar->ApplyProfile(app.State().displayProfile);
            activeBar->SetHeadphonesConnected(simDevice.headphonesConnected);
            activeBar->SetBatteryCharging(simDevice.batteryCharging);
            activeBar->SetBatteryPercent(simDevice.batteryPercent);
            activeBar->SetRestTimerText(workoutService.RestTimerBarText(),
                                        workoutService.IsRestPaused());
            const bool motionOn = (uiCtx.style == player::core::UiStyle::Modern &&
                                   !settingsManager.Get().reduce_motion);
            motion::SetEnabled(motionOn);
            navigator.SetAnimationsEnabled(motionOn);
            navigator.ResetToRoot(MakeHomeRootScreen(navigator, uiCtx, appRegistry, settingsManager,
                                                     logCapture, simDevice, telemetryCache));
            LogInfo("UI.SwitchStyle",
                    std::string("Switched style -> ") + player::core::ToString(uiCtx.style));
        }

        uint16_t presetW = 0;
        uint16_t presetH = 0;
        if (input.ConsumeDisplayPreset(presetW, presetH)) {
            if (!isPoweredOff) {
                power.NotifyUserActivity();
                app.ApplyDisplayPreset(presetW, presetH);
                uiCtx.classicTheme.ApplyLayout(app.State().displayProfile.layoutClass);
                uiCtx.wbTheme.ApplyLayout(app.State().displayProfile.layoutClass);
                classicBar.ApplyProfile(app.State().displayProfile);
                wbBar.ApplyProfile(app.State().displayProfile);
                navigator.ResizeActive(app.State().displayProfile);
                LogInfo("Preset.Resize", std::to_string(app.State().displayProfile.width) + "x" +
                                             std::to_string(app.State().displayProfile.height) +
                                             " (" +
                                             player::core::DisplayProfile::LayoutClassName(
                                                 app.State().displayProfile.layoutClass) +
                                             ")");
            }
        }
        if (!pending.wakeToast.empty() && power.IsDisplayOn()) {
            const std::string msg = pending.wakeToast;
            pending.wakeToast.clear();
            activeFeedback->ShowToast(msg, FeedbackKind::Info);
        }

        const auto renderStart = std::chrono::steady_clock::now();
        const uint32_t nextWaitMs = display.RenderTickMs();
        const auto renderEnd = std::chrono::steady_clock::now();
        const double renderUs =
            std::chrono::duration<double, std::micro>(renderEnd - renderStart).count();
        static double s_emaRenderUs = 0.0;
        static uint64_t s_lastCpuUpdateMs = 0;
        s_emaRenderUs = (s_emaRenderUs == 0.0) ? renderUs : (s_emaRenderUs * 0.92 + renderUs * 0.08);
        const uint64_t nowMs = clock.NowMs();
        if (nowMs - lastClockPollMs >= 1000ULL) {
            lastClockPollMs = nowMs;
            const std::string clockText = FormatWallClockText(
                settingsManager.Get().clock_24h, settingsManager.Get().clock_timezone,
                settingsManager.Get().clock_manual_offset_min);
            if (clockText != lastClockText) {
                lastClockText = clockText;
                telemetryCache.clockText = lastClockText;
                telemetryCache.dateText = FormatLocalDateShort();
                classicBar.SetClockText(lastClockText);
                wbBar.SetClockText(lastClockText);
            }
        }
        if (nowMs - lastBatteryPollMs >= 5000ULL) {
            lastBatteryPollMs = nowMs;
            RefreshHomeStorageCache(internalStorage, sdStorage, telemetryCache);
            if (!simDevice.batteryOverride) {
                const player::platform::PowerStatus pwr = power.Status();
                const bool becameCharging = (!simDevice.batteryCharging && pwr.isCharging);
                simDevice.batteryPercent = pwr.batteryPercent;
                simDevice.batteryCharging = pwr.isCharging;
                if (becameCharging && power.IsDisplayOn()) {
                    activeFeedback->ShowChargingHud(simDevice.batteryPercent,
                                                    settingsManager.Get().battery_saver_enabled,
                                                    app.State().displayProfile);
                }
            }
        }
        if (nowMs - s_lastCpuUpdateMs >= 500ULL) {
            s_lastCpuUpdateMs = nowMs;
            const double pct = std::min(100.0, (s_emaRenderUs / 16666.0) * 100.0);
            char cpuBuf[40]{};
            std::snprintf(cpuBuf, sizeof(cpuBuf), "%.0f%% (%.1f ms/f)", pct,
                          s_emaRenderUs / 1000.0);
            states.settings.cpuRenderText = cpuBuf;
        }
        navigator.FlushPending();
        uiCtx.musicPresenter.SyncFromPlayback();
        const bool batterySaverActive =
            settingsManager.Get().battery_saver_enabled && !simDevice.batteryCharging &&
            simDevice.batteryPercent < 20U;
        states.music.animatedArtworkEnabled =
            settingsManager.Get().animated_artwork_enabled && !batterySaverActive;
        states.music.displayAwake = power.IsDisplayOn();
        wbBar.SetDisplayAwake(power.IsDisplayOn());
        uiCtx.wbTheme.SetAccent(uiCtx.settingsState.accent);
        activeBar->SetPlaying(states.music.isPlaying);
        activeBar->SetSdMounted(states.music.sdAvailable);
        activeBar->SetHeadphonesConnected(simDevice.headphonesConnected);
        activeBar->SetBatteryCharging(simDevice.batteryCharging);
        activeBar->SetBatteryPercent(simDevice.batteryPercent);
        if (uiCtx.style == player::core::UiStyle::Modern) {
            const std::string curTitle =
                navigator.Current() != nullptr ? navigator.Current()->Title() : "";
            const bool isHome = (navigator.Depth() == 1U || curTitle == "Home");
            const bool isNp = (curTitle == "Now Playing");
            const bool homeHasDarkWallpaper =
                isHome && settingsManager.Get().home_wallpaper != player::core::HomeWallpaper::None &&
                settingsManager.Get().home_wallpaper != player::core::HomeWallpaper::CustomSd;
            const bool darkStage = (isNp && states.music.sdAvailable) || homeHasDarkWallpaper;
            wbBar.SetScreenBackdropContext(isHome || isNp, darkStage);
            wbBar.ApplyFloatingState(wbBar.IsFloatingOverlay());
        } else {
            wbBar.ApplyFloatingState(false);
        }
        activeBar->SetVolumePercent(app.State().volumePercent);
        activeBar->SetRestTimerText(workoutService.RestTimerBarText(),
                                    workoutService.IsRestPaused());
        navigator.SyncActive();

        // Capture Glass backdrop strip AFTER SyncActive() so wallpaper/artwork is already loaded.
        if (uiCtx.style == player::core::UiStyle::Modern && wbBar.IsFloatingOverlay() &&
            settingsManager.Get().status_bar_style == player::core::StatusBarStyle::Glass &&
            wbBar.Root() != nullptr) {
            const std::string curTitle =
                navigator.Current() != nullptr ? navigator.Current()->Title() : "";
            const bool isHome = (navigator.Depth() == 1U || curTitle == "Home");
            uint32_t sig = 2166136261U;
            auto mix = [&sig](uint32_t v) { sig = (sig ^ v) * 16777619U; };
            mix(static_cast<uint32_t>(isHome ? 1U : 2U));
            mix(static_cast<uint32_t>(settingsManager.Get().home_wallpaper));
            mix(static_cast<uint32_t>(settingsManager.Get().color_mode));
            mix(static_cast<uint32_t>(settingsManager.Get().surface_style));
            mix(static_cast<uint32_t>(settingsManager.Get().accent));
            mix(static_cast<uint32_t>(states.music.sdAvailable ? 1U : 0U));
            mix(static_cast<uint32_t>(app.State().displayProfile.width));
            mix(static_cast<uint32_t>(app.State().displayProfile.height));
            mix(static_cast<uint32_t>(settingsManager.Get().now_playing_layout));
            mix(static_cast<uint32_t>(states.music.animatedArtworkEnabled ? 1U : 0U));
            mix(static_cast<uint32_t>(states.music.displayAwake ? 1U : 0U));
            if (!isHome && states.music.HasAnyTracks()) {
                mix(states.music.CurrentTrack().id);
            }
            lv_obj_t* shellRoot = lv_obj_get_parent(wbBar.Root());
            lv_obj_t* contentHost = nullptr;
            if (shellRoot != nullptr) {
                const uint32_t n = lv_obj_get_child_count(shellRoot);
                for (uint32_t i = 0; i < n; ++i) {
                    lv_obj_t* ch = lv_obj_get_child(shellRoot, static_cast<int32_t>(i));
                    if (ch != wbBar.Root() && lv_obj_get_style_flex_grow(ch, LV_PART_MAIN) > 0) {
                        contentHost = ch;
                        break;
                    }
                }
            }
            if (contentHost != nullptr) {
                wbBar.CaptureGlassBackdrop(contentHost, sig);
            }
        }

        const std::string title =
            FormatHudTitle(app, power, sdStorage, simDevice, uiCtx.musicPresenter, uiCtx.style);
        if (title != lastTitle) {
            lastTitle = title;
            display.SetTitle(lastTitle);
        }

        clock.SleepMs(std::clamp<uint32_t>(nextWaitMs, 1U, 5U));
    }
}

void RunSimulator(player::platform::WindowsClock& clock, player::platform::WindowsDisplay& display,
                  player::platform::WindowsInput& input,
                  player::platform::WindowsPowerManager& power,
                  player::platform::WindowsInternalStorage& internalStorage,
                  player::platform::WindowsRemovableStorage& sdStorage,
                  player::core::LogCapture& logCapture,
                  player::core::RotatingFileLogSink& fileSink,
                  player::core::SettingsManager& settingsManager,
                  player::core::MusicLibraryService& musicLibrary,
                  player::core::PlaybackService& playback,
                  player::platform::WindowsAudio& audioOutput, player::core::App& app,
                  Theme& classicTheme, WorkbenchTheme& wbTheme, lv_obj_t* root,
                  lv_obj_t* contentHost, std::unique_ptr<BootScreen> boot) {
    AnimateBootStage(boot.get(), clock, display, &input, "Preparing interface...");
    StatusBar classicBar(root, classicTheme, app.State().displayProfile);
    WorkbenchStatusBar wbBar(root, wbTheme, app.State().displayProfile);
    lv_obj_move_to_index(contentHost, 2);
    WorkbenchToast toast(lv_screen_active(), wbTheme);
    WorkbenchVolumeHud volHud(lv_screen_active(), wbTheme);
    WorkbenchLoadingOverlay loadingOverlay(lv_screen_active(), wbTheme);
    WorkbenchUiFeedback wbFeedback(toast, volHud, loadingOverlay);
    NullUiFeedback nullFeedback;

    LiveStates states;
    SimDeviceState simDevice;
    player::platform::WindowsSystemStats sysStats;
    // Declare Workout services before WorkoutAppModule & Navigator for safe reverse destruction.
    player::core::WorkoutStore workoutStore(internalStorage);
    player::core::WorkoutTransferService workoutTransfer(workoutStore, sdStorage);
    player::core::WorkoutService workoutService(
        workoutStore, &MakeUtcWallClock,
        [&audioOutput](player::platform::SfxKind k) { audioOutput.PlaySfx(k); });
    workoutService.Init();
    if (workoutService.CorruptCheckpointQuarantined()) {
        LogInfo("Workout.Recovery", "Quarantined corrupt active session checkpoint");
    }
    MusicPresenter musicPresenter(musicLibrary, playback, sdStorage, states.music);
    SettingsPresenter settingsPresenter(settingsManager, power, internalStorage, sdStorage, app,
                                        classicTheme, states.music, states.settings);
    settingsPresenter.SetSystemStats(&sysStats);

    Navigator* navPtr = nullptr;
    auto prevClickSound = std::make_shared<player::core::KeyClickSound>(
        settingsManager.Get().key_click_sound);
    auto applyPolicySettings = [&settingsManager, &input, &wbTheme, &classicTheme, &playback,
                                &fileSink, &states, &audioOutput, &workoutService, &navPtr,
                                prevClickSound]() {
        const auto& cfg = settingsManager.Get();
        input.SetLongPressThresholdMs(cfg.long_press_ms);
        wbTheme.SetLargeText(cfg.large_text);
        classicTheme.SetLargeText(cfg.large_text);
        const bool motionOn = (cfg.ui_style == player::core::UiStyle::Modern && !cfg.reduce_motion);
        motion::SetEnabled(motionOn);
        if (navPtr != nullptr) {
            navPtr->SetAnimationsEnabled(motionOn);
        }
        lv_display_t* disp = lv_display_get_default();
        if (disp != nullptr) {
            lv_display_set_rotation(disp, cfg.screen_rotated ? LV_DISPLAY_ROTATION_180
                                                             : LV_DISPLAY_ROTATION_0);
        }
        playback.SetAudioOptions(cfg.eq_preset, cfg.audio_balance, cfg.mono_audio,
                                 cfg.music_crossfade_sec);
        // Never call SetSfxEnabled(false) here — toggling any policy setting while key clicks
        // are Off must not call ResetVoicesUnsafe() and kill active Workout beeps/chimes.
        const bool keyClickOn = (cfg.key_click_sound != player::core::KeyClickSound::Off);
        if (cfg.key_click_sound != *prevClickSound && keyClickOn) {
            audioOutput.PlayKeyClick(static_cast<uint8_t>(cfg.key_click_sound));
        }
        *prevClickSound = cfg.key_click_sound;
        fileSink.SetAutoPrune(cfg.log_auto_prune);
        states.music.experimentalListThumbnails = cfg.experimental_list_thumbnails;
        states.workout.defaultRestSec = cfg.workout_rest_seconds;
        states.workout.useMetricUnits = cfg.workout_unit_metric;
        states.workout.preferCsvExport =
            (cfg.workout_export_format == player::core::WorkoutExportFormat::Csv);
        SyncWorkoutPrefsFromSettings(cfg, workoutService);
    };

    PendingUiTasks pending;
    struct ShellSettingsObserver final : ISettingsObserver {
        MusicPresenter& musicPresenter;
        player::core::LogCapture& logCapture;
        player::core::SettingsManager& settingsManager;
        player::core::MusicLibraryService& musicLibrary;
        player::core::RotatingFileLogSink& fileSink;
        player::platform::WindowsInternalStorage& internalStorage;
        WorkbenchTheme& wbTheme;
        Theme& classicTheme;
        WorkbenchStatusBar& wbBar;
        StatusBar& classicBar;
        IUiFeedback& wbFeedback;
        PendingUiTasks& pending;
        std::function<void()> applyPolicy;

        ShellSettingsObserver(MusicPresenter& mp, player::core::LogCapture& lc,
                              player::core::SettingsManager& sm,
                              player::core::MusicLibraryService& ml,
                              player::core::RotatingFileLogSink& fs,
                              player::platform::WindowsInternalStorage& is, WorkbenchTheme& wt,
                              Theme& ct, WorkbenchStatusBar& wb, StatusBar& cb, IUiFeedback& fb,
                              PendingUiTasks& p, std::function<void()> ap)
            : musicPresenter(mp),
              logCapture(lc),
              settingsManager(sm),
              musicLibrary(ml),
              fileSink(fs),
              internalStorage(is),
              wbTheme(wt),
              classicTheme(ct),
              wbBar(wb),
              classicBar(cb),
              wbFeedback(fb),
              pending(p),
              applyPolicy(std::move(ap)) {}

        void OnVolumeApplied(uint8_t volume) override { musicPresenter.SetVolume(volume); }
        void OnUiStyleChanged(player::core::UiStyle nextStyle) override {
            pending.requestedStyle = nextStyle;
            pending.styleSwitch = true;
        }
        void OnLogCaptureLevelChanged(player::core::LogCaptureLevel level) override {
            logCapture.SetCaptureLevel(level);
            LogInfo("Settings.LogLevel",
                    std::string("Capture level -> ") + player::core::ToString(level));
        }
        void OnHomeWallpaperChanged(player::core::HomeWallpaper wp) override {
            LogInfo("Settings.Wallpaper",
                    std::string("Wallpaper -> ") + player::core::ToString(wp));
        }
        void OnSurfaceStyleChanged(player::core::SurfaceStyle style) override {
            wbTheme.SetSurfaceStyle(style);
            LogInfo("Settings.Surface",
                    std::string("Surface -> ") + player::core::ToString(style));
        }
        void OnColorModeChanged(player::core::ColorMode mode) override {
            wbTheme.SetColorMode(mode);
            classicTheme.SetColorMode(settingsManager.Get().ui_style ==
                                              player::core::UiStyle::Modern
                                          ? mode
                                          : player::core::ColorMode::Dark);
            wbBar.RefreshThemeColors();
            LogInfo("Settings.ColorMode",
                    std::string("Mode -> ") + player::core::ToString(mode));
        }
        void OnAccentChanged(player::core::AccentColor) override {
            wbBar.RefreshThemeColors();
        }
        void OnClockSettingsChanged() override {
            const std::string text = FormatWallClockText(
                settingsManager.Get().clock_24h, settingsManager.Get().clock_timezone,
                settingsManager.Get().clock_manual_offset_min);
            classicBar.SetClockText(text);
            wbBar.SetClockText(text);
        }
        void OnStatusOptionsChanged() override {
            const auto& cfg = settingsManager.Get();
            wbTheme.SetStatusBarStyle(cfg.status_bar_style);
            wbBar.SetAppearance(cfg.status_bar_style, cfg.status_bar_tint);
            wbBar.SetStatusVisibility(cfg.show_status_battery_pct, cfg.show_status_sd,
                                      cfg.show_status_volume);
            classicBar.SetStatusVisibility(cfg.show_status_sd);
        }
        void OnPolicySettingsChanged() override {
            if (applyPolicy) {
                applyPolicy();
            }
        }
        void OnFactoryReset() override {
            musicLibrary.ClearCache();
            fileSink.ClearLogs();
            internalStorage.RemoveFile(kUiStatePath);
        }
        void OnToast(const std::string& msg, int kind) override {
            if (settingsManager.Get().ui_style == player::core::UiStyle::Modern) {
                wbFeedback.ShowToast(msg, kind == 1 ? FeedbackKind::Success : FeedbackKind::Info);
            }
        }
        void OnSaveError(const std::string& msg) override {
            logCapture.Error("Settings.Save", msg);
        }
    } settingsObserver(musicPresenter, logCapture, settingsManager, musicLibrary, fileSink,
                       internalStorage, wbTheme, classicTheme, wbBar, classicBar, wbFeedback,
                       pending, applyPolicySettings);

    settingsPresenter.SetObserver(&settingsObserver);
    settingsPresenter.ApplyLoadedSettings();
    applyPolicySettings();
    wbTheme.SetSurfaceStyle(settingsManager.Get().surface_style);
    wbTheme.SetColorMode(settingsManager.Get().color_mode);
    classicTheme.SetColorMode(settingsManager.Get().ui_style == player::core::UiStyle::Modern
                                  ? settingsManager.Get().color_mode
                                  : player::core::ColorMode::Dark);
    wbTheme.SetStatusBarStyle(settingsManager.Get().status_bar_style);
    wbBar.SetAppearance(settingsManager.Get().status_bar_style,
                        settingsManager.Get().status_bar_tint);
    wbBar.RefreshThemeColors();
    pending.requestedStyle = settingsManager.Get().ui_style;
    pending.styleSwitch = false;

    AnimateBootStage(boot.get(), clock, display, &input, "Validating library...");
    const player::core::LibraryStatus musicStatus =
        musicPresenter.Initialize([&boot, &clock, &display, &input](const char* stage) {
            AnimateBootStage(boot.get(), clock, display, &input, stage);
        });
    LogInfo("Settings.Load",
            std::string("Load: ") + player::core::ToString(settingsManager.LastLoadStatus()) +
                " | Accent: " + player::core::ToString(settingsManager.Get().accent) +
                " | Bright: " + std::to_string(settingsManager.Get().brightness) +
                "% | Vol: " + std::to_string(settingsManager.Get().volume) +
                "% | GIF: " + (settingsManager.Get().animated_artwork_enabled ? "ON" : "OFF") +
                " | UI: " + player::core::ToString(settingsManager.Get().ui_style) +
                " | Log: " + player::core::ToString(settingsManager.Get().log_capture_level) +
                " | WP: " + player::core::ToString(settingsManager.Get().home_wallpaper) +
                " | Surface: " + player::core::ToString(settingsManager.Get().surface_style));
    LogInfo("Music.Init", std::string("Status: ") + player::core::ToString(musicStatus) +
                              " | Tracks: " + std::to_string(musicPresenter.TotalTrackCount()) +
                              " | Paged: " + (musicPresenter.IsPagedLibrary() ? "YES" : "NO") +
                              " | Playlists: " + std::to_string(states.music.playlists.size()));

    UiFactoryContext uiCtx{settingsManager.Get().ui_style,
                           app,
                           classicTheme,
                           wbTheme,
                           toast,
                           states.music,
                           states.workout,
                           states.settings,
                           musicPresenter,
                           settingsPresenter,
                           [&pending]() { pending.rebuildCache = true; },
                           [&pending]() { pending.exportLogs = true; },
                           [&pending]() { pending.clearCache = true; },
                           [&pending]() { pending.clearLogs = true; },
                           [&sdStorage](std::vector<uint8_t>& outBytes) {
                               constexpr std::size_t kMaxBytes = 1024U * 1024U;
                               if (sdStorage.ReadFile("Wallpapers/wallpaper.jpg", outBytes,
                                                      kMaxBytes) ==
                                   player::platform::StorageError::Ok) {
                                   return true;
                               }
                               return sdStorage.ReadFile("Wallpapers/wallpaper.png", outBytes,
                                                         kMaxBytes) ==
                                      player::platform::StorageError::Ok;
                           },
                           &loadingOverlay,
                           [&pending]() { pending.exportWorkoutJson = true; },
                           [&pending]() { pending.exportWorkoutCsv = true; },
                           {},
                           &GetLocalUtcOffsetMinutes};

    // Declare router, registry, modules, and system providers BEFORE Navigator so reverse stack
    // destruction always destroys active WorkbenchHomeScreen views before any module/provider.
    HomeTelemetryCache telemetryCache{};
    MediaSessionRouter mediaRouter;
    AppRegistry appRegistry;
    MusicModuleCallbacks musicModCbs{};
    musicModCbs.onOpenNowPlaying = [&navPtr, &uiCtx]() {
        if (navPtr != nullptr) {
            QueueNowPlaying(*navPtr, uiCtx);
        }
    };
    musicModCbs.onShuffleSongs = [&navPtr, &uiCtx]() {
        uiCtx.musicPresenter.ShuffleAll();
        if (navPtr != nullptr) {
            QueueNowPlaying(*navPtr, uiCtx);
        }
    };
    musicModCbs.onMenuAction = [&navPtr, &uiCtx](MusicMenuAction action) {
        if (navPtr != nullptr) {
            HandleMusicMenuAction(action, *navPtr, uiCtx);
        }
    };
    WorkoutModuleCallbacks workoutModCbs{};
    workoutModCbs.onOpenWorkout = [&navPtr, &uiCtx, &appRegistry]() {
        if (navPtr != nullptr) {
            QueueAppById("workout", appRegistry, *navPtr, uiCtx);
        }
    };
    workoutModCbs.onMenuAction = [&navPtr, &uiCtx](WorkoutMenuAction action) {
        if (navPtr != nullptr) {
            HandleWorkoutMenuAction(action, *navPtr, uiCtx.classicTheme, uiCtx.workoutState);
        }
    };
    workoutModCbs.onNavigate = [&navPtr, &uiCtx, &workoutService, &workoutTransfer,
                                &appRegistry](WorkoutRoute route) {
        if (navPtr != nullptr) {
            QueueWorkoutRoute(route, false, *navPtr, uiCtx, workoutService, workoutTransfer,
                              appRegistry);
        }
    };
    MusicAppModule musicModule(uiCtx, std::move(musicModCbs));
    WorkoutAppModule workoutModule(uiCtx, std::move(workoutModCbs), &workoutService,
                                   &workoutTransfer);
    SettingsAppModule settingsModule(uiCtx);
    SystemSlotProviders systemProviders(wbTheme);
    appRegistry.RegisterModule(&musicModule);
    appRegistry.RegisterModule(&workoutModule);
    appRegistry.RegisterModule(&settingsModule);
    for (IHomeSlotProvider* p : systemProviders.All()) {
        appRegistry.RegisterSystemSlotProvider(p);
    }
    mediaRouter.RegisterDefault(musicModule.MediaSession());
    uiCtx.onOpenWorkoutImport = [&navPtr, &uiCtx, &workoutService, &workoutTransfer,
                                 &appRegistry]() {
        if (navPtr != nullptr) {
            QueueWorkoutRoute(WorkoutRoute::Transfer, false, *navPtr, uiCtx, workoutService,
                              workoutTransfer, appRegistry);
        }
    };

    IStatusBar& initialBar =
        (uiCtx.style == player::core::UiStyle::Modern) ? static_cast<IStatusBar&>(wbBar)
                                                       : static_cast<IStatusBar&>(classicBar);
    Navigator navigator(app, input, classicTheme, initialBar, contentHost);
    navPtr = &navigator;
    {
        const bool motionOn = (uiCtx.style == player::core::UiStyle::Modern &&
                               !settingsManager.Get().reduce_motion);
        motion::SetEnabled(motionOn);
        navigator.SetAnimationsEnabled(motionOn);
    }
    navigator.SetInputInterceptCallback([&power, &app, &loadingOverlay, &settingsManager,
                                         &workoutTransfer,
                                         &pending](player::platform::InputEvent ev) {
        if (workoutTransfer.IsExportActive() && ev == player::platform::InputEvent::Back) {
            pending.cancelWorkoutExport = true;
            return true;
        }
        if (loadingOverlay.IsVisible() &&
            (IsWakeNavigationKey(ev) || IsTransportOrVolumeEvent(ev))) {
            return true;
        }
        const bool locked = settingsManager.Get().pocket_key_lock;
        return InterceptPowerAndWake(ev, power, app, locked, pending);
    });
    navigator.SetEventLogCallback(
        [&app, &power, &pending, &mediaRouter, &settingsManager, &classicBar, &wbBar, &volHud,
         &uiCtx, &settingsPresenter, &audioOutput, &simDevice](player::platform::InputEvent ev) {
            if (power.State() == player::platform::PowerState::Off || pending.powerOff) {
                return;
            }
            const bool lockedPocket =
                !power.IsDisplayOn() && settingsManager.Get().pocket_key_lock;
            if (!lockedPocket) {
                // Decouple key-click toggle from SetSfxEnabled(false) so disabling key clicks
                // never silences active app chimes or Workout beeps.
                const bool keyClickOn =
                    settingsManager.Get().key_click_sound != player::core::KeyClickSound::Off;
                if (IsWakeNavigationKey(ev) && keyClickOn) {
                    audioOutput.PlayKeyClick(
                        static_cast<uint8_t>(settingsManager.Get().key_click_sound));
                }
                IStatusBar& bar = (uiCtx.style == player::core::UiStyle::Modern)
                                      ? static_cast<IStatusBar&>(wbBar)
                                      : static_cast<IStatusBar&>(classicBar);
                HandleGlobalTransport(ev, mediaRouter, settingsManager, bar);
                if (IsVolumeEvent(ev)) {
                    const uint8_t step = settingsManager.Get().volume_step;
                    const uint8_t cap = settingsManager.Get().max_volume_cap;
                    const uint8_t prevVol = settingsManager.Get().volume;
                    uint8_t nextVol = app.State().volumePercent;
                    if (step != 5U || ev == player::platform::InputEvent::VolUpLong ||
                        ev == player::platform::InputEvent::VolDownLong) {
                        const bool isLong = (ev == player::platform::InputEvent::VolUpLong ||
                                             ev == player::platform::InputEvent::VolDownLong);
                        const bool up = (ev == player::platform::InputEvent::VolUp ||
                                         ev == player::platform::InputEvent::VolUpLong);
                        const int mag = static_cast<int>(step) * (isLong ? 2 : 1);
                        const int delta = up ? mag : -mag;
                        nextVol = static_cast<uint8_t>(std::clamp(static_cast<int>(prevVol) + delta,
                                                                  0, static_cast<int>(cap)));
                    } else {
                        nextVol = std::min(nextVol, cap);
                    }
                    const bool atLimit = (nextVol == prevVol);
                    app.SetVolume(nextVol);
                    settingsPresenter.OnExternalVolumeChanged(nextVol);
                    if (uiCtx.style == player::core::UiStyle::Modern && power.IsDisplayOn()) {
                        volHud.ShowVolume(app.State().volumePercent, simDevice.headphonesConnected,
                                          atLimit, app.State().displayProfile);
                    }
                }
            }
            LogInfo("Input.Event", std::string(player::core::App::InputEventName(ev)) +
                                       " | Display: " + (power.IsDisplayOn() ? "ON" : "SLEEP") +
                                       " | Vol: " + std::to_string(app.State().volumePercent) +
                                       "%");
        });
    navigator.SetErrorCallback([&logCapture, &wbFeedback, &settingsManager](const std::string& msg) {
        logCapture.Error("UI.Recovery", msg);
        if (settingsManager.Get().ui_style == player::core::UiStyle::Modern) {
            wbFeedback.ShowToast("Recovered from screen error", FeedbackKind::Error);
        }
    });
    navigator.SetNavigationLogCallback([&internalStorage](const std::string& msg) {
        LogInfo("Nav.Transition", msg);
        if (msg.find("Now Playing") != std::string::npos) {
            SaveLastTopScreen(internalStorage, "NowPlaying");
        } else if (msg.find("Workout Settings") != std::string::npos ||
                   msg.find("Active Workout") != std::string::npos ||
                   msg.find("Workout Summary") != std::string::npos ||
                   msg.find("Workout Options") != std::string::npos ||
                   msg.find("Discard Workout") != std::string::npos ||
                   msg.find("Routines") != std::string::npos ||
                   msg.find("Create Routine") != std::string::npos ||
                   msg.find("New Routine") != std::string::npos ||
                   msg.find("Edit Routine") != std::string::npos ||
                   msg.find("Exercise Library") != std::string::npos ||
                   msg.find("Exercises") != std::string::npos ||
                   msg.find("Exercise PRs") != std::string::npos ||
                   msg.find("Session Detail") != std::string::npos ||
                   msg.find("Import from SD") != std::string::npos ||
                   msg.find("Import / Export") != std::string::npos ||
                   msg.find("Workout") != std::string::npos) {
            SaveLastTopScreen(internalStorage, "Workout");
        } else if (msg.find("Settings") != std::string::npos) {
            SaveLastTopScreen(internalStorage, "Settings");
        } else if (msg.find("Music") != std::string::npos) {
            SaveLastTopScreen(internalStorage, "Music");
        } else if (msg.find("Home") != std::string::npos) {
            SaveLastTopScreen(internalStorage, "Home");
        }
    });
    wbBar.SetEqClickCallback([&navigator, &uiCtx]() {
        if (uiCtx.musicState.isPlaying) {
            QueueNowPlaying(navigator, uiCtx);
        }
    });
    // Keep SFX mixer enabled from boot regardless of key_click_sound (key clicks are gated
    // at their call site so Workout beeps and chimes are never silenced on startup).
    audioOutput.SetSfxEnabled(true);

    AnimateBootStage(boot.get(), clock, display, &input, "Preloading home screen...");
    RefreshHomeStorageCache(internalStorage, sdStorage, telemetryCache);
    telemetryCache.clockText = FormatWallClockText(
        settingsManager.Get().clock_24h, settingsManager.Get().clock_timezone,
        settingsManager.Get().clock_manual_offset_min);
    telemetryCache.dateText = FormatLocalDateShort();
    navigator.Push(MakeHomeRootScreen(navigator, uiCtx, appRegistry, settingsManager, logCapture,
                                      simDevice, telemetryCache));
    const player::core::StartupScreen startup = settingsManager.Get().startup_screen;
    if (startup == player::core::StartupScreen::NowPlaying && uiCtx.musicState.sdAvailable &&
        uiCtx.musicState.HasAnyTracks()) {
        QueueNowPlaying(navigator, uiCtx);
        navigator.FlushPending();
    } else if (startup == player::core::StartupScreen::Last) {
        const std::string lastScreen = LoadLastTopScreen(internalStorage);
        if (lastScreen == "NowPlaying" && uiCtx.musicState.sdAvailable &&
            uiCtx.musicState.HasAnyTracks()) {
            QueueNowPlaying(navigator, uiCtx);
            navigator.FlushPending();
        } else if (lastScreen == "Music" && uiCtx.musicState.sdAvailable) {
            QueueAppById("music", appRegistry, navigator, uiCtx);
            navigator.FlushPending();
        } else if (lastScreen == "Workout") {
            QueueAppById("workout", appRegistry, navigator, uiCtx);
            navigator.FlushPending();
        } else if (lastScreen == "Settings") {
            QueueAppById("settings", appRegistry, navigator, uiCtx);
            navigator.FlushPending();
        }
    }
    if (boot != nullptr) {
        display.RenderTick();
        // Destroying BootScreen reveals the already-rendered Home screen with zero flash.
        boot.reset();
        input.ClearPendingInput();
    }
    RunEventLoop(clock, display, input, power, internalStorage, sdStorage, musicLibrary, playback,
                 workoutService, workoutTransfer, loadingOverlay, settingsManager,
                 settingsPresenter, logCapture, fileSink, app, classicBar, wbBar, wbFeedback,
                 nullFeedback, navigator, states, simDevice, uiCtx, pending, appRegistry,
                 telemetryCache);
}

}  // namespace

int main() {
    player::platform::WindowsInput::PrintKeymap();

    const std::filesystem::path storageRoot =
        player::platform::LocalDirectoryStorage::ResolveDefaultDeviceStorageRoot();
    player::platform::WindowsInternalStorage internalStorage(storageRoot / "internal");
    player::platform::WindowsRemovableStorage sdStorage(storageRoot / "sdcard");
    player::core::ConsoleLogSink consoleSink;
    player::core::RotatingFileLogSink fileSink(internalStorage, &MakeWallClockTimestamp);
    player::core::LogCapture logCapture(&MakeWallClockTimestamp);
    logCapture.AddSink(&consoleSink);
    logCapture.AddSink(&fileSink);
    s_logCapture = &logCapture;
    lv_log_register_print_cb(&LvglLogPrintCb);

    player::core::SettingsManager settingsManager(internalStorage);
    player::platform::WindowsClock clock;
    player::core::MusicLibraryService musicLibrary(sdStorage, internalStorage);
    player::core::MultiCodecDecoder audioDecoder;
    player::platform::WindowsAudio audioOutput;
    player::core::PlaybackService playback(sdStorage, musicLibrary, audioDecoder, audioOutput,
                                           clock);

    player::platform::WindowsDisplay display(clock, 480, 320, "Modern Player");
    if (!display.IsInitialized()) {
        logCapture.Error("Display.Init", "Failed to initialize WindowsDisplay.");
        s_logCapture = nullptr;
        return 1;
    }

    player::platform::WindowsInput input(clock);
    // Boot splash wraps real initialization work.
    auto boot = std::make_unique<BootScreen>(
        lv_screen_active(), player::core::DisplayProfile::FromDimensions(480, 320),
        ThemeTokens::ResolveAccent(AccentColor::Orange).primary);
    AnimateBootStage(boot.get(), clock, display, &input, "Booting...");
    AnimateBootStage(boot.get(), clock, display, &input, "Loading configuration...");

    settingsManager.Load();
    logCapture.SetCaptureLevel(settingsManager.Get().log_capture_level);
    logCapture.Info("Storage.Root", storageRoot.u8string());

    AnimateBootStage(boot.get(), clock, display, &input, "Mounting storage...");
    LvglStorageBridge sdBridge(sdStorage);
    sdBridge.Register();

    AnimateBootStage(boot.get(), clock, display, &input, "Determining display size...");
    player::platform::WindowsPowerManager power(clock, display);
    player::core::App app(clock, display);
    Theme classicTheme(app.State().displayProfile.layoutClass, settingsManager.Get().accent);
    WorkbenchTheme wbTheme(app.State().displayProfile.layoutClass, settingsManager.Get().accent);

    lv_obj_t* root = nullptr;
    lv_obj_t* contentHost = nullptr;
    BuildRootShell(classicTheme, root, contentHost);

    try {
        RunSimulator(clock, display, input, power, internalStorage, sdStorage, logCapture, fileSink,
                     settingsManager, musicLibrary, playback, audioOutput, app, classicTheme,
                     wbTheme, root, contentHost, std::move(boot));
    } catch (const std::exception& ex) {
        logCapture.Error("Shell.Fatal", std::string("Unhandled exception: ") + ex.what());
        fileSink.Flush();
        lv_obj_delete(root);
        s_logCapture = nullptr;
        return 1;
    } catch (...) {
        logCapture.Error("Shell.Fatal", "Unhandled unknown exception");
        fileSink.Flush();
        lv_obj_delete(root);
        s_logCapture = nullptr;
        return 1;
    }

    lv_obj_delete(root);
    s_logCapture = nullptr;
    return 0;
}
