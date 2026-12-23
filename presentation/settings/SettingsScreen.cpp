#include "settings/SettingsScreen.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

#include "workbench/WorkbenchScrollHelper.hpp"

namespace player::presentation {

std::unique_ptr<ISettingsLayout> MakeSettingsQvgaLayout();
std::unique_ptr<ISettingsLayout> MakeSettingsCompactLayout();
std::unique_ptr<ISettingsLayout> MakeSettingsStandardLayout();
std::unique_ptr<ISettingsLayout> MakeSettingsWideLayout();

std::unique_ptr<ISettingsLayout> CreateSettingsLayout(core::LayoutClass layout) {
    switch (layout) {
        case core::LayoutClass::Qvga:
            return MakeSettingsQvgaLayout();
        case core::LayoutClass::Compact:
            return MakeSettingsCompactLayout();
        case core::LayoutClass::Standard:
            return MakeSettingsStandardLayout();
        case core::LayoutClass::Wide:
            return MakeSettingsWideLayout();
    }
    return MakeSettingsStandardLayout();
}

namespace {

enum DetailActionId {
    kActionSleepTimeout = 1,
    kActionDisplayPower = 2,
    kActionCycleAccent = 3,
    kActionToggleGif = 4,
    kActionToggleUiStyle = 5,
    kActionRebuildCache = 6,
    kActionClearCache = 7,
    kActionCycleLogLevel = 8,
    kActionExportLogs = 9,
    kActionClearLogs = 10,
    kActionMusicSeekStep = 11,
    kActionMusicAutoPlay = 12,
    kActionWorkoutRest = 13,
    kActionWorkoutUnit = 14,
    kActionWorkoutExportFmt = 15,
    kActionToggleClock24h = 16,
    kActionCycleTimezone = 17,
    kActionStepClockOffset = 18,
    kActionToggleLargeText = 19,
    kActionToggleRotation = 20,
    kActionToggleStatusBatPct = 21,
    kActionToggleStatusSd = 22,
    kActionCycleVolCap = 23,
    kActionCycleVolStep = 24,
    kActionCycleEq = 25,
    kActionStepBalance = 26,
    kActionToggleMono = 27,
    kActionCycleKeyClick = 28,
    kActionToggleBatSaver = 29,
    kActionToggleKeepAwakeChg = 30,
    kActionCycleSleepTimer = 31,
    kActionCycleAutoPowerOff = 32,
    kActionCycleLongPress = 33,
    kActionTogglePocketLock = 34,
    kActionCycleStartup = 35,
    kActionToggleLogAutoPrune = 36,
    kActionTogglePauseUnplug = 37,
    kActionCycleCrossfade = 38,
    kActionResetSettings = 39,
    kActionFactoryReset = 40,
    kActionToggleExpListThumbs = 41,
};

enum SliderId {
    kSliderBrightness = 1,
    kSliderVolume = 2,
};

struct ScreenIntBinding {
    SettingsScreen* screen;
    int id;
};

void CategoryClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<ScreenIntBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->screen != nullptr) {
        b->screen->SelectCategory(static_cast<std::size_t>(b->id));
    }
}

void DetailClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<ScreenIntBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->screen != nullptr) {
        b->screen->HandleDetailAction(b->id);
    }
}

void SliderValueCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_VALUE_CHANGED) {
        return;
    }
    auto* b = static_cast<ScreenIntBinding*>(lv_event_get_user_data(e));
    lv_obj_t* slider = static_cast<lv_obj_t*>(lv_event_get_target(e));
    if (b != nullptr && b->screen != nullptr && slider != nullptr) {
        b->screen->HandleSliderChanged(b->id, lv_slider_get_value(slider));
    }
}

void BindingDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<ScreenIntBinding*>(lv_event_get_user_data(e));
}

void ApplyCleanSliderStyle(Theme& theme, lv_obj_t* slider) {
    const ColorPalette& c = theme.Tokens().colors;
    lv_obj_add_style(slider, theme.ProgressTrack(), LV_PART_MAIN);
    lv_obj_add_style(slider, theme.ProgressFill(), LV_PART_INDICATOR);

    lv_obj_set_style_bg_color(slider, lv_color_hex(c.textPrimary), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 4, LV_PART_KNOB);

    lv_obj_set_style_border_color(slider, lv_color_hex(c.accent.primary),
                                  LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(slider, 2, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(slider, 0, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(slider, 0, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
}

void AdjustAppVolumeTo(core::App& app, uint8_t targetPercent) {
    int diff = static_cast<int>(targetPercent) - static_cast<int>(app.State().volumePercent);
    while (diff >= 5) {
        app.HandleInput(platform::InputEvent::VolUp);
        diff -= 5;
    }
    while (diff <= -5) {
        app.HandleInput(platform::InputEvent::VolDown);
        diff += 5;
    }
}

}  // namespace

SettingsScreen::SettingsScreen(core::App& app, Theme& theme, SettingsViewState& settings,
                               MusicViewState& musicState, SettingsCallbacks callbacks,
                               SettingsPresenter* presenter)
    : app_(app),
      theme_(theme),
      settings_(settings),
      musicState_(musicState),
      callbacks_(std::move(callbacks)),
      presenter_(presenter) {}

SettingsScreen::~SettingsScreen() {
    DestroyView();
}

void SettingsScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    profile_ = profile;
    settings_.displayOn = app_.State().displayOn;
    settings_.volumePercent = app_.State().volumePercent;
    settings_.animatedArtworkEnabled = musicState_.animatedArtworkEnabled;
    lastAppVolume_ = app_.State().volumePercent;
    lastAppDisplayOn_ = app_.State().displayOn;
    confirmFactoryReset_ = false;
    lastTelemetryKey_.clear();
    lastSaveToast_ = settings_.saveToast;
    live_ = LiveLabels{};

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    layout_ = CreateSettingsLayout(profile.layoutClass);
    layout_->Build(root, theme_, hosts_);

    BuildCategorySidebar();
    RebuildDetailPane();
    UpdateCategoryHighlights();
    SetFocusIndex(savedFocusIndex_);
}

void SettingsScreen::DestroyView() {
    savedFocusIndex_ = FocusIndex();
    layout_.reset();
    hosts_ = SettingsPaneHosts{};
    categoryBtns_.fill(nullptr);
    brightnessLabel_ = nullptr;
    volumeLabel_ = nullptr;
    volumeSlider_ = nullptr;
    live_ = LiveLabels{};
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t SettingsScreen::FocusIndex() const {
    if (group_ == nullptr) {
        return savedFocusIndex_;
    }
    lv_obj_t* focused = lv_group_get_focused(group_);
    for (std::size_t i = 0; i < categoryBtns_.size(); ++i) {
        if (categoryBtns_[i] == focused) {
            return i;
        }
    }
    return selectedCategory_;
}

void SettingsScreen::SetFocusIndex(std::size_t index) {
    savedFocusIndex_ = std::min<std::size_t>(index, categoryBtns_.size() - 1);
    if (group_ != nullptr && categoryBtns_[savedFocusIndex_] != nullptr) {
        lv_group_focus_obj(categoryBtns_[savedFocusIndex_]);
    }
}

void SettingsScreen::OnResize(const core::DisplayProfile& profile) {
    (void)profile;
}

void SettingsScreen::SyncFromState() {
    const core::AppState& appState = app_.State();
    if (appState.volumePercent != lastAppVolume_) {
        lastAppVolume_ = appState.volumePercent;
        settings_.volumePercent = lastAppVolume_;
        if (volumeSlider_ != nullptr) {
            lv_slider_set_value(volumeSlider_, lastAppVolume_, LV_ANIM_OFF);
        }
        if (volumeLabel_ != nullptr) {
            char buf[24]{};
            std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(lastAppVolume_));
            lv_label_set_text(volumeLabel_, buf);
        }
    }
    if (appState.displayOn != lastAppDisplayOn_) {
        lastAppDisplayOn_ = appState.displayOn;
        settings_.displayOn = lastAppDisplayOn_;
        if (selectedCategory_ == static_cast<std::size_t>(SettingsCategory::Display)) {
            RebuildDetailPane();
        }
    }
    if (presenter_ != nullptr) {
        presenter_->RefreshLiveTelemetry();
        if (settings_.saveToast != lastSaveToast_) {
            lastSaveToast_ = settings_.saveToast;
            RebuildDetailPane();
            return;
        }
        const std::string key = settings_.internalUsageText + "|" + settings_.sdUsageText + "|" +
                                settings_.sdStatusText + "|" + settings_.settingsLoadStatus + "|" +
                                settings_.processRamText + "|" + settings_.hostRamText + "|" +
                                settings_.processCpuText + "|" + settings_.cpuRenderText + "|" +
                                settings_.gpuUsageText;
        if (key != lastTelemetryKey_) {
            lastTelemetryKey_ = key;
            RefreshLiveLabelsInPlace();
        }
    }
}

void SettingsScreen::BuildCategorySidebar() {
    const auto& cats = SettingsViewState::AllCategories();
    const std::size_t deviceCount = cats.size();
    const bool showApps = (presenter_ != nullptr);
    const bool showDev = (presenter_ != nullptr && settings_.showDeveloperCategory);
    const std::size_t totalCount = deviceCount + (showApps ? 2U : 0U) + (showDev ? 1U : 0U);
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);
    const int16_t rowH = isQvga ? (showDev ? 26 : 34)
                                : (isWide ? (showDev ? 44 : 48) : (showDev ? 28 : 34));
    const lv_font_t* font = isQvga ? &lv_font_montserrat_12 : theme_.FontFor(FontRole::Meta);
    lv_obj_set_scroll_dir(hosts_.categoriesHost, LV_DIR_VER);
    if (presenter_ != nullptr) {
        if (profile_.layoutClass == core::LayoutClass::Compact) {
            lv_obj_set_height(hosts_.categoriesHost, 164);
        }
        lv_obj_set_scrollable(hosts_.categoriesHost, true);
        lv_obj_set_scrollable(hosts_.detailHost, true);
        EnableAutoFadeScrollbar(hosts_.categoriesHost);
        EnableAutoFadeScrollbar(hosts_.detailHost);
    } else {
        lv_obj_set_scrollbar_mode(hosts_.categoriesHost, LV_SCROLLBAR_MODE_AUTO);
    }

    for (std::size_t i = 0; i < totalCount; ++i) {
        lv_obj_t* btn = lv_button_create(hosts_.categoriesHost);
        theme_.ApplyFocusableCard(btn);
        lv_obj_set_scroll_on_focus(btn, true);
        lv_obj_set_size(btn, LV_PCT(100), rowH);
        lv_obj_set_style_pad_hor(btn, isQvga ? 8 : 12, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(btn, 0, LV_PART_MAIN);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        lv_obj_t* lbl = lv_label_create(btn);
        const char* title = "Display";
        if (i < deviceCount) {
            title = hosts_.useShortLabels ? SettingsViewState::ShortCategoryTitle(cats[i])
                                          : SettingsViewState::CategoryTitle(cats[i]);
        } else if (showApps && i == deviceCount) {
            title = "Music";
        } else if (showApps && i == deviceCount + 1U) {
            title = "Workout";
        } else {
            title = hosts_.useShortLabels ? "Dev" : "Developer";
        }
        lv_label_set_text(lbl, title);
        lv_obj_add_style(lbl, theme_.LabelPrimary(), LV_PART_MAIN);
        lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);

        auto* binding = new ScreenIntBinding{this, static_cast<int>(i)};
        lv_obj_add_event_cb(btn, &CategoryClickCb, LV_EVENT_CLICKED, binding);
        lv_obj_add_event_cb(btn, &BindingDeleteCb, LV_EVENT_DELETE, binding);

        lv_group_add_obj(group_, btn);
        categoryBtns_[i] = btn;
    }
}

void SettingsScreen::SelectCategory(std::size_t categoryIndex) {
    const std::size_t maxCats =
        SettingsViewState::AllCategories().size() + ((presenter_ != nullptr) ? 2U : 0U) +
        ((presenter_ != nullptr && settings_.showDeveloperCategory) ? 1U : 0U);
    if (categoryIndex >= maxCats) {
        return;
    }
    selectedCategory_ = categoryIndex;
    savedFocusIndex_ = categoryIndex;
    confirmFactoryReset_ = false;
    UpdateCategoryHighlights();
    RebuildDetailPane();
}

void SettingsScreen::UpdateCategoryHighlights() {
    const uint32_t accent = theme_.Tokens().colors.accent.primary;
    const uint32_t primary = theme_.Tokens().colors.textPrimary;
    for (std::size_t i = 0; i < categoryBtns_.size(); ++i) {
        if (categoryBtns_[i] == nullptr) {
            continue;
        }
        lv_obj_t* lbl = lv_obj_get_child(categoryBtns_[i], 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(i == selectedCategory_ ? accent : primary),
                                    LV_PART_MAIN);
    }
}

void SettingsScreen::RebuildDetailPane(bool keepDetailFocus) {
    int32_t savedDetailGroupIdx = -1;
    if (keepDetailFocus && group_ != nullptr) {
        lv_obj_t* cur = lv_group_get_focused(group_);
        for (uint32_t i = 0; i < lv_obj_get_child_count(hosts_.detailHost); ++i) {
            if (lv_obj_get_child(hosts_.detailHost, static_cast<int32_t>(i)) == cur) {
                savedDetailGroupIdx = static_cast<int32_t>(i);
                break;
            }
        }
    }
    brightnessLabel_ = nullptr;
    volumeLabel_ = nullptr;
    volumeSlider_ = nullptr;
    live_ = LiveLabels{};
    lv_obj_clean(hosts_.detailHost);

    // Ensure group only holds sidebar + current detail controls.
    lv_group_remove_all_objs(group_);
    for (lv_obj_t* btn : categoryBtns_) {
        if (btn != nullptr) {
            lv_group_add_obj(group_, btn);
        }
    }

    auto restoreFocus = [this, savedDetailGroupIdx]() {
        if (savedDetailGroupIdx >= 0 &&
            savedDetailGroupIdx < static_cast<int32_t>(lv_obj_get_child_count(hosts_.detailHost))) {
            lv_obj_t* target = lv_obj_get_child(hosts_.detailHost, savedDetailGroupIdx);
            if (target != nullptr && lv_obj_get_group(target) == group_) {
                lv_group_focus_obj(target);
                return;
            }
        }
        SetFocusIndex(selectedCategory_);
    };

    const std::size_t deviceCount = SettingsViewState::AllCategories().size();
    const bool showApps = (presenter_ != nullptr);
    if (showApps && selectedCategory_ == deviceCount) {
        BuildMusicDetail();
        AddSaveToastIfPresent();
        restoreFocus();
        return;
    }
    if (showApps && selectedCategory_ == deviceCount + 1U) {
        BuildWorkoutDetail();
        AddSaveToastIfPresent();
        restoreFocus();
        return;
    }
    if (selectedCategory_ >= deviceCount) {
        BuildDeveloperDetail();
        AddSaveToastIfPresent();
        restoreFocus();
        return;
    }

    const SettingsCategory cat = SettingsViewState::AllCategories()[selectedCategory_];
    switch (cat) {
        case SettingsCategory::Display:
            BuildDisplayDetail();
            break;
        case SettingsCategory::Power:
            BuildPowerDetail();
            break;
        case SettingsCategory::Audio:
            BuildAudioDetail();
            break;
        case SettingsCategory::Appearance:
            BuildAppearanceDetail();
            break;
        case SettingsCategory::Storage:
            BuildStorageDetail();
            break;
        case SettingsCategory::DeviceInfo:
            BuildDeviceInfoDetail();
            break;
    }

    AddSaveToastIfPresent();
    restoreFocus();
}

void SettingsScreen::BuildDisplayDetail() {
    AddDetailHeader("Display");
    AddSliderControl("Brightness", 10, 100, settings_.brightnessPercent, kSliderBrightness,
                     brightnessLabel_);
    AddToggleButton("Sleep Timeout", settings_.SleepTimeoutLabel(), kActionSleepTimeout);
    AddToggleButton("Time Format", settings_.ClockFormatText(), kActionToggleClock24h);
    AddToggleButton("Timezone", settings_.ClockTimezoneText(), kActionCycleTimezone);
    AddToggleButton("Clock Offset", settings_.ClockManualOffsetText(), kActionStepClockOffset);
    AddToggleButton("Text Size", settings_.largeText ? "Large" : "Normal", kActionToggleLargeText);
    AddToggleButton("Rotation", settings_.screenRotated ? "180\xC2\xB0" : "0\xC2\xB0",
                    kActionToggleRotation);
    AddToggleButton("Status: SD", settings_.showStatusSd ? "ON" : "OFF", kActionToggleStatusSd);
    AddToggleButton("Display Power", settings_.displayOn ? "ON" : "OFF", kActionDisplayPower);
}

void SettingsScreen::BuildPowerDetail() {
    AddDetailHeader("Power");
    AddToggleButton("Battery Saver", settings_.batterySaverEnabled ? "ON" : "OFF",
                    kActionToggleBatSaver);
    AddToggleButton("Awake Charge", settings_.keepAwakeCharging ? "ON" : "OFF",
                    kActionToggleKeepAwakeChg);
    AddToggleButton("Sleep Timer", settings_.MusicSleepTimerText(), kActionCycleSleepTimer);
    AddToggleButton("Auto PowerOff", settings_.AutoPowerOffText(), kActionCycleAutoPowerOff);
    AddToggleButton("Long Press", std::to_string(settings_.longPressMs) + "ms",
                    kActionCycleLongPress);
    AddToggleButton("Pocket Lock", settings_.pocketKeyLock ? "ON" : "OFF",
                    kActionTogglePocketLock);
}

void SettingsScreen::BuildAudioDetail() {
    AddDetailHeader("Audio");
    volumeSlider_ =
        AddSliderControl("Volume", 0, 100, settings_.volumePercent, kSliderVolume, volumeLabel_);
    AddToggleButton("Max Vol Cap", std::to_string(settings_.maxVolumeCap) + "%", kActionCycleVolCap);
    AddToggleButton("Vol Step", std::to_string(settings_.volumeStep) + "%", kActionCycleVolStep);
    AddToggleButton("EQ Preset", core::ToString(settings_.eqPreset), kActionCycleEq);
    AddToggleButton("Balance", settings_.AudioBalanceText(), kActionStepBalance);
    AddToggleButton("Mono Audio", settings_.monoAudio ? "ON" : "OFF", kActionToggleMono);
    AddToggleButton("Key Click", core::ToString(settings_.keyClickSound), kActionCycleKeyClick);
    AddInfoRow("Output", "I2S DAC (Sim PCM)");
}

void SettingsScreen::BuildAppearanceDetail() {
    AddDetailHeader("Appearance");
    AddToggleButton("Theme", core::ToString(settings_.uiStyle), kActionToggleUiStyle);
    AddToggleButton("Theme Accent", ThemeTokens::ResolveAccent(settings_.accent).name,
                    kActionCycleAccent);
    AddToggleButton("Animated GIF", settings_.animatedArtworkEnabled ? "ON" : "OFF (Battery)",
                    kActionToggleGif);
    AddInfoRow("Modern Options", "Switch Theme -> Modern");
}

void SettingsScreen::BuildStorageDetail() {
    AddDetailHeader("Storage");
    if (settings_.usingLiveStorage) {
        live_.internalUsage = AddUsageBarText("Internal Flash", settings_.internalUsedKb,
                                              settings_.internalTotalKb,
                                              settings_.internalUsageText);
        live_.sdUsage = AddUsageBarText("microSD Card", settings_.sdUsedKb, settings_.sdTotalKb,
                                        settings_.sdUsageText);
        live_.sdStatus = lv_obj_get_child(AddInfoRow("SD Status", settings_.sdStatusText), 1);
        if (presenter_ != nullptr) {
            AddToggleButton("Auto-Prune Logs", settings_.logAutoPrune ? "ON" : "OFF",
                            kActionToggleLogAutoPrune);
        }
        if (callbacks_.onRebuildCache) {
            AddToggleButton("Music Cache", "Rebuild", kActionRebuildCache);
        }
        if (callbacks_.onClearCache) {
            AddToggleButton("Music Cache", "Clear", kActionClearCache);
        }
        return;
    }
    AddUsageBar("Internal Flash", settings_.internalFlashUsedMb, settings_.internalFlashTotalMb,
                "MB");
    AddUsageBar("microSD Card", settings_.sdUsedGb, settings_.sdTotalGb, "GB");
}

void SettingsScreen::BuildDeviceInfoDetail() {
    AddDetailHeader("Device Info");
    AddInfoRow("Target", settings_.targetName);
    lv_mem_monitor_t mon{};
    lv_mem_monitor(&mon);
    char heapBuf[48]{};
    std::snprintf(heapBuf, sizeof(heapBuf), "%u / %u KB (UI)",
                  static_cast<unsigned>((mon.total_size - mon.free_size) / 1024U),
                  static_cast<unsigned>(mon.total_size / 1024U));
    live_.infoMem = lv_obj_get_child(AddInfoRow("Memory", heapBuf), 1);
    live_.infoPerf = lv_obj_get_child(AddInfoRow("Performance", settings_.cpuRenderText), 1);
    char preset[48]{};
    std::snprintf(preset, sizeof(preset), "%ux%u %s", profile_.width, profile_.height,
                  core::DisplayProfile::LayoutClassName(profile_.layoutClass));
    AddInfoRow("Preset", preset);
    AddInfoRow("Firmware", settings_.firmwareVersion);
    if (presenter_ != nullptr) {
        AddToggleButton("Startup", core::StartupScreenLabel(settings_.startupScreen),
                        kActionCycleStartup);
        AddToggleButton("Settings", "Reset Defaults", kActionResetSettings);
        AddToggleButton("Device", confirmFactoryReset_ ? "Confirm?" : "Factory Reset",
                        kActionFactoryReset);
    }
}

void SettingsScreen::BuildMusicDetail() {
    AddDetailHeader("Music");
    AddToggleButton("Seek Step", std::to_string(settings_.musicSeekStepSeconds) + "s",
                    kActionMusicSeekStep);
    AddToggleButton("Headphone Play", settings_.musicAutoPlayHeadphones ? "ON" : "OFF",
                    kActionMusicAutoPlay);
    AddToggleButton("Pause Unplug", settings_.musicPauseOnUnplug ? "ON" : "OFF",
                    kActionTogglePauseUnplug);
    AddToggleButton("Crossfade", settings_.MusicCrossfadeText(), kActionCycleCrossfade);
}

void SettingsScreen::BuildWorkoutDetail() {
    AddDetailHeader("Workout");
    AddToggleButton("Default Rest", std::to_string(settings_.workoutRestSeconds) + "s",
                    kActionWorkoutRest);
    AddToggleButton("Weight Unit", settings_.workoutUnitMetric ? "kg" : "lbs", kActionWorkoutUnit);
    AddToggleButton("Export Format", core::ToString(settings_.workoutExportFormat),
                    kActionWorkoutExportFmt);
}

void SettingsScreen::BuildDeveloperDetail() {
    AddDetailHeader("Developer");
    AddToggleButton("UI Style", core::ToString(settings_.uiStyle), kActionToggleUiStyle);
    AddToggleButton("Exp. List Thumbs", settings_.experimentalListThumbnails ? "ON" : "OFF",
                    kActionToggleExpListThumbs);
    AddToggleButton("Log Capture", settings_.LogCaptureLevelText(), kActionCycleLogLevel);
    if (callbacks_.onExportLogs) {
        AddToggleButton("Logs (SD)", "Export", kActionExportLogs);
    }
    if (callbacks_.onClearLogs) {
        AddToggleButton("Logs", "Clear", kActionClearLogs);
    }
    if (settings_.usingLiveStorage) {
        live_.devSettingsStatus =
            lv_obj_get_child(AddInfoRow("Settings", settings_.settingsLoadStatus), 1);
    }
    AddInfoRow("Build Flag", "DEV_SETTINGS=ON");
    live_.devInternalRam = lv_obj_get_child(AddInfoRow("Internal SRAM", settings_.internalRamText), 1);
    live_.devPsram = lv_obj_get_child(AddInfoRow("PSRAM", settings_.psramText), 1);
    live_.devProcRam = lv_obj_get_child(AddInfoRow("App RAM (Sim)", settings_.processRamText), 1);
    live_.devHostRam = lv_obj_get_child(AddInfoRow("Host RAM", settings_.hostRamText), 1);
    lv_mem_monitor_t mon{};
    lv_mem_monitor(&mon);
    char heapBuf[48]{};
    std::snprintf(heapBuf, sizeof(heapBuf), "%u / %u KB (%u%% frag)",
                  static_cast<unsigned>((mon.total_size - mon.free_size) / 1024U),
                  static_cast<unsigned>(mon.total_size / 1024U),
                  static_cast<unsigned>(mon.frag_pct));
    live_.devLvglHeap = lv_obj_get_child(AddInfoRow("LVGL Heap", heapBuf), 1);
    live_.devProcCpu = lv_obj_get_child(AddInfoRow("CPU (Proc)", settings_.processCpuText), 1);
    live_.devUiCpu = lv_obj_get_child(AddInfoRow("CPU (UI)", settings_.cpuRenderText), 1);
    live_.devGpu = lv_obj_get_child(AddInfoRow("GPU", settings_.gpuUsageText), 1);
}

void SettingsScreen::RefreshLiveLabelsInPlace() {
    if (live_.internalUsage != nullptr && settings_.usingLiveStorage) {
        lv_label_set_text(live_.internalUsage, settings_.internalUsageText.c_str());
    }
    if (live_.sdUsage != nullptr && settings_.usingLiveStorage) {
        lv_label_set_text(live_.sdUsage, settings_.sdUsageText.c_str());
    }
    if (live_.sdStatus != nullptr && settings_.usingLiveStorage) {
        lv_label_set_text(live_.sdStatus, settings_.sdStatusText.c_str());
    }
    if (live_.devSettingsStatus != nullptr) {
        lv_label_set_text(live_.devSettingsStatus, settings_.settingsLoadStatus.c_str());
    }
    if (live_.devInternalRam != nullptr) {
        lv_label_set_text(live_.devInternalRam, settings_.internalRamText.c_str());
    }
    if (live_.devPsram != nullptr) {
        lv_label_set_text(live_.devPsram, settings_.psramText.c_str());
    }
    if (live_.devProcRam != nullptr) {
        lv_label_set_text(live_.devProcRam, settings_.processRamText.c_str());
    }
    if (live_.devHostRam != nullptr) {
        lv_label_set_text(live_.devHostRam, settings_.hostRamText.c_str());
    }
    if (live_.devProcCpu != nullptr) {
        lv_label_set_text(live_.devProcCpu, settings_.processCpuText.c_str());
    }
    if (live_.devUiCpu != nullptr) {
        lv_label_set_text(live_.devUiCpu, settings_.cpuRenderText.c_str());
    }
    if (live_.devGpu != nullptr) {
        lv_label_set_text(live_.devGpu, settings_.gpuUsageText.c_str());
    }
    if (live_.infoPerf != nullptr) {
        lv_label_set_text(live_.infoPerf, settings_.cpuRenderText.c_str());
    }
    if (live_.infoMem != nullptr || live_.devLvglHeap != nullptr) {
        lv_mem_monitor_t mon{};
        lv_mem_monitor(&mon);
        const unsigned usedKb = static_cast<unsigned>((mon.total_size - mon.free_size) / 1024U);
        const unsigned totalKb = static_cast<unsigned>(mon.total_size / 1024U);
        if (live_.infoMem != nullptr) {
            char memBuf[48]{};
            std::snprintf(memBuf, sizeof(memBuf), "%u / %u KB (UI)", usedKb, totalKb);
            lv_label_set_text(live_.infoMem, memBuf);
        }
        if (live_.devLvglHeap != nullptr) {
            char heapBuf[48]{};
            std::snprintf(heapBuf, sizeof(heapBuf), "%u / %u KB (%u%% frag)", usedKb, totalKb,
                          static_cast<unsigned>(mon.frag_pct));
            lv_label_set_text(live_.devLvglHeap, heapBuf);
        }
    }
}

lv_obj_t* SettingsScreen::AddDetailHeader(const char* text) {
    lv_obj_t* lbl = lv_label_create(hosts_.detailHost);
    lv_label_set_text(lbl, text);
    lv_obj_add_style(lbl, theme_.AccentText(), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, theme_.FontFor(FontRole::Title), LV_PART_MAIN);
    return lbl;
}

lv_obj_t* SettingsScreen::AddInfoRow(const char* label, const std::string& value) {
    lv_obj_t* row = lv_obj_create(hosts_.detailHost);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 2, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(row, false);

    lv_obj_t* k = lv_label_create(row);
    lv_label_set_text(k, label);
    lv_obj_add_style(k, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(k, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);

    lv_obj_t* v = lv_label_create(row);
    lv_label_set_text(v, value.c_str());
    lv_obj_add_style(v, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(v, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);
    return row;
}

lv_obj_t* SettingsScreen::AddToggleButton(const char* label, const std::string& value,
                                          int actionId) {
    lv_obj_t* btn = lv_button_create(hosts_.detailHost);
    theme_.ApplyFocusableCard(btn);
    lv_obj_set_scroll_on_focus(btn, true);
    lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(btn, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(btn, profile_.layoutClass == core::LayoutClass::Qvga ? 6 : 9,
                             LV_PART_MAIN);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t* k = lv_label_create(btn);
    lv_label_set_text(k, label);
    lv_obj_add_style(k, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(k, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);

    lv_obj_t* v = lv_label_create(btn);
    lv_label_set_text(v, value.c_str());
    lv_obj_add_style(v, theme_.AccentText(), LV_PART_MAIN);
    lv_obj_set_style_text_font(v, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);

    auto* binding = new ScreenIntBinding{this, actionId};
    lv_obj_add_event_cb(btn, &DetailClickCb, LV_EVENT_CLICKED, binding);
    lv_obj_add_event_cb(btn, &BindingDeleteCb, LV_EVENT_DELETE, binding);
    lv_group_add_obj(group_, btn);
    return btn;
}

lv_obj_t* SettingsScreen::AddSliderControl(const char* label, int32_t min, int32_t max,
                                           int32_t value, int sliderId, lv_obj_t*& outValueLabel) {
    lv_obj_t* top = lv_obj_create(hosts_.detailHost);
    lv_obj_set_size(top, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(top, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(top, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(top, false);

    lv_obj_t* k = lv_label_create(top);
    lv_label_set_text(k, label);
    lv_obj_add_style(k, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(k, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);

    outValueLabel = lv_label_create(top);
    char val[16]{};
    std::snprintf(val, sizeof(val), "%d%%", static_cast<int>(value));
    lv_label_set_text(outValueLabel, val);
    lv_obj_add_style(outValueLabel, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(outValueLabel, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);

    lv_obj_t* slider = lv_slider_create(hosts_.detailHost);
    lv_obj_set_scroll_on_focus(slider, true);
    lv_obj_set_width(slider, LV_PCT(100));
    lv_slider_set_range(slider, min, max);
    lv_slider_set_value(slider, value, LV_ANIM_OFF);
    ApplyCleanSliderStyle(theme_, slider);

    auto* binding = new ScreenIntBinding{this, sliderId};
    lv_obj_add_event_cb(slider, &SliderValueCb, LV_EVENT_VALUE_CHANGED, binding);
    lv_obj_add_event_cb(slider, &BindingDeleteCb, LV_EVENT_DELETE, binding);
    lv_group_add_obj(group_, slider);
    return slider;
}

void SettingsScreen::AddUsageBar(const char* label, uint32_t used, uint32_t total,
                                 const char* unit) {
    char value[48]{};
    std::snprintf(value, sizeof(value), "%u / %u %s", static_cast<unsigned>(used),
                  static_cast<unsigned>(total), unit);
    AddUsageBarText(label, used, total, value);
}

lv_obj_t* SettingsScreen::AddUsageBarText(const char* label, uint32_t used, uint32_t total,
                                          const std::string& valueText) {
    lv_obj_t* row = AddInfoRow(label, valueText);

    lv_obj_t* bar = lv_bar_create(hosts_.detailHost);
    lv_obj_set_width(bar, LV_PCT(100));
    lv_obj_add_style(bar, theme_.ProgressTrack(), LV_PART_MAIN);
    lv_obj_add_style(bar, theme_.ProgressFill(), LV_PART_INDICATOR);
    lv_bar_set_range(bar, 0, static_cast<int32_t>(std::max<uint32_t>(1, total)));
    lv_bar_set_value(bar, static_cast<int32_t>(std::min(used, total)), LV_ANIM_OFF);
    return lv_obj_get_child(row, 1);
}

void SettingsScreen::AddSaveToastIfPresent() {
    if (settings_.saveToast.empty()) {
        return;
    }
    lv_obj_t* pill = lv_obj_create(hosts_.detailHost);
    lv_obj_set_size(pill, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_add_style(pill, theme_.Pill(), LV_PART_MAIN);
    lv_obj_set_style_border_color(pill, lv_color_hex(theme_.Tokens().colors.accent.primary),
                                  LV_PART_MAIN);
    lv_obj_t* lbl = lv_label_create(pill);
    lv_label_set_text(lbl, settings_.saveToast.c_str());
    lv_obj_set_width(lbl, LV_PCT(100));
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_add_style(lbl, theme_.AccentText(), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, theme_.FontFor(FontRole::Meta), LV_PART_MAIN);
}

void SettingsScreen::DispatchPresenterAction(int actionId) {
    if (actionId == kActionSleepTimeout) {
        presenter_->OnSleepTimeoutCycled();
    } else if (actionId == kActionToggleClock24h) {
        presenter_->OnToggleClock24h();
    } else if (actionId == kActionCycleTimezone) {
        presenter_->OnCycleClockTimezone();
    } else if (actionId == kActionStepClockOffset) {
        presenter_->OnStepClockManualOffset();
    } else if (actionId == kActionToggleLargeText) {
        presenter_->OnToggleLargeText();
    } else if (actionId == kActionToggleRotation) {
        presenter_->OnToggleScreenRotated();
    } else if (actionId == kActionToggleStatusBatPct) {
        presenter_->OnToggleShowStatusBatteryPct();
    } else if (actionId == kActionToggleStatusSd) {
        presenter_->OnToggleShowStatusSd();
    } else if (actionId == kActionCycleVolCap) {
        presenter_->OnCycleMaxVolumeCap();
    } else if (actionId == kActionCycleVolStep) {
        presenter_->OnCycleVolumeStep();
    } else if (actionId == kActionCycleEq) {
        presenter_->OnCycleEqPreset();
    } else if (actionId == kActionStepBalance) {
        presenter_->OnStepAudioBalance();
    } else if (actionId == kActionToggleMono) {
        presenter_->OnToggleMonoAudio();
    } else if (actionId == kActionCycleKeyClick) {
        presenter_->OnCycleKeyClickSound();
    } else if (actionId == kActionToggleBatSaver) {
        presenter_->OnToggleBatterySaver();
    } else if (actionId == kActionToggleKeepAwakeChg) {
        presenter_->OnToggleKeepAwakeCharging();
    } else if (actionId == kActionCycleSleepTimer) {
        presenter_->OnCycleMusicSleepTimer();
    } else if (actionId == kActionCycleAutoPowerOff) {
        presenter_->OnCycleAutoPowerOff();
    } else if (actionId == kActionCycleLongPress) {
        presenter_->OnCycleLongPressMs();
    } else if (actionId == kActionTogglePocketLock) {
        presenter_->OnTogglePocketKeyLock();
    } else if (actionId == kActionCycleStartup) {
        presenter_->OnCycleStartupScreen();
    } else if (actionId == kActionToggleLogAutoPrune) {
        presenter_->OnToggleLogAutoPrune();
    } else if (actionId == kActionTogglePauseUnplug) {
        presenter_->OnToggleMusicPauseOnUnplug();
    } else if (actionId == kActionCycleCrossfade) {
        presenter_->OnCycleMusicCrossfade();
    } else if (actionId == kActionResetSettings) {
        confirmFactoryReset_ = false;
        presenter_->OnResetSettings();
    } else if (actionId == kActionFactoryReset) {
        if (!confirmFactoryReset_) {
            confirmFactoryReset_ = true;
            settings_.saveToast = "Press again to confirm factory reset";
        } else {
            confirmFactoryReset_ = false;
            presenter_->OnFactoryReset();
        }
    } else if (actionId == kActionDisplayPower) {
        presenter_->OnToggleDisplayPower();
        lastAppDisplayOn_ = settings_.displayOn;
    } else if (actionId == kActionCycleAccent) {
        presenter_->OnCycleAccent();
    } else if (actionId == kActionToggleGif) {
        presenter_->OnToggleAnimatedArtwork();
    } else if (actionId == kActionToggleUiStyle) {
        presenter_->OnToggleUiStyle();
    } else if (actionId == kActionToggleExpListThumbs) {
        presenter_->OnToggleExperimentalListThumbnails();
    } else if (actionId == kActionRebuildCache && callbacks_.onRebuildCache) {
        callbacks_.onRebuildCache();
    } else if (actionId == kActionClearCache && callbacks_.onClearCache) {
        callbacks_.onClearCache();
    } else if (actionId == kActionCycleLogLevel) {
        presenter_->OnCycleLogCaptureLevel();
    } else if (actionId == kActionExportLogs && callbacks_.onExportLogs) {
        callbacks_.onExportLogs();
    } else if (actionId == kActionClearLogs && callbacks_.onClearLogs) {
        callbacks_.onClearLogs();
    } else if (actionId == kActionMusicSeekStep) {
        presenter_->OnCycleMusicSeekStep();
    } else if (actionId == kActionMusicAutoPlay) {
        presenter_->OnToggleMusicAutoPlayHeadphones();
    } else if (actionId == kActionWorkoutRest) {
        presenter_->OnCycleWorkoutRestSeconds();
    } else if (actionId == kActionWorkoutUnit) {
        presenter_->OnToggleWorkoutUnit();
    } else if (actionId == kActionWorkoutExportFmt) {
        presenter_->OnToggleWorkoutExportFormat();
    }
}

void SettingsScreen::HandleDetailAction(int actionId) {
    if (presenter_ != nullptr) {
        DispatchPresenterAction(actionId);
        UpdateCategoryHighlights();
        RebuildDetailPane(/*keepDetailFocus=*/true);
        return;
    }

    if (actionId == kActionSleepTimeout) {
        settings_.CycleSleepTimeout();
    } else if (actionId == kActionToggleClock24h) {
        settings_.ToggleClock24h();
    } else if (actionId == kActionCycleTimezone) {
        settings_.CycleClockTimezone();
    } else if (actionId == kActionDisplayPower) {
        app_.HandleInput(platform::InputEvent::PowerShort);
        settings_.displayOn = app_.State().displayOn;
        lastAppDisplayOn_ = settings_.displayOn;
    } else if (actionId == kActionCycleAccent) {
        settings_.CycleAccent();
        theme_.SetAccent(settings_.accent);
        if (callbacks_.onAccentChanged) {
            callbacks_.onAccentChanged(settings_.accent);
        }
    } else if (actionId == kActionToggleGif) {
        settings_.ToggleAnimatedArtwork();
        musicState_.animatedArtworkEnabled = settings_.animatedArtworkEnabled;
        if (callbacks_.onGifToggleChanged) {
            callbacks_.onGifToggleChanged(settings_.animatedArtworkEnabled);
        }
    }
    UpdateCategoryHighlights();
    RebuildDetailPane(/*keepDetailFocus=*/true);
}

void SettingsScreen::HandleSliderChanged(int sliderId, int32_t value) {
    const uint8_t pct = static_cast<uint8_t>(std::clamp<int32_t>(value, 0, 100));
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(pct));

    if (sliderId == kSliderBrightness) {
        settings_.brightnessPercent = std::max<uint8_t>(10, pct);
        if (brightnessLabel_ != nullptr) {
            lv_label_set_text(brightnessLabel_, buf);
        }
        if (presenter_ != nullptr) {
            presenter_->OnBrightnessChanged(settings_.brightnessPercent);
        } else if (callbacks_.onBrightnessChanged) {
            callbacks_.onBrightnessChanged(settings_.brightnessPercent);
        }
        return;
    }

    if (sliderId == kSliderVolume) {
        if (presenter_ != nullptr) {
            presenter_->OnVolumeChanged(pct);
        } else {
            AdjustAppVolumeTo(app_, pct);
        }
        lastAppVolume_ = app_.State().volumePercent;
        settings_.volumePercent = lastAppVolume_;
        if (volumeSlider_ != nullptr) {
            lv_slider_set_value(volumeSlider_, lastAppVolume_, LV_ANIM_OFF);
        }
        if (volumeLabel_ != nullptr) {
            char clampedBuf[16]{};
            std::snprintf(clampedBuf, sizeof(clampedBuf), "%u%%",
                          static_cast<unsigned>(lastAppVolume_));
            lv_label_set_text(volumeLabel_, clampedBuf);
        }
    }
}

}  // namespace player::presentation
