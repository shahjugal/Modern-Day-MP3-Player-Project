#include "settings/SettingsScreenInternal.hpp"

namespace player::presentation {
using namespace settings_ui;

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
