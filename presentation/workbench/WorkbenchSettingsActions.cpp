#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchSettingsInternal.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

namespace player::presentation {
using namespace wb_settings;

void WorkbenchSettingsScreen::RefreshLiveLabelsInPlace() {
    if (live_.internalUsage != nullptr && settings_.usingLiveStorage) {
        lv_label_set_text(live_.internalUsage, settings_.internalUsageText.c_str());
    }
    if (live_.internalBar != nullptr && settings_.usingLiveStorage) {
        lv_bar_set_range(live_.internalBar, 0,
                         static_cast<int32_t>(std::max<uint32_t>(1, settings_.internalTotalKb)));
        motion::AnimateBarValue(
            live_.internalBar,
            static_cast<int32_t>(std::min(settings_.internalUsedKb, settings_.internalTotalKb)),
            motion::kBarSmoothMs);
    }
    if (live_.sdTitle != nullptr && settings_.usingLiveStorage) {
        if (musicState_.sdAvailable) {
            char capBuf[32]{};
            if (settings_.sdTotalKb >= 1024U * 1024U) {
                std::snprintf(capBuf, sizeof(capBuf), "microSD (%.0f GB)",
                              static_cast<double>(settings_.sdTotalKb) / (1024.0 * 1024.0));
            } else {
                std::snprintf(capBuf, sizeof(capBuf), "microSD (%.0f MB)",
                              std::max(1.0, static_cast<double>(settings_.sdTotalKb) / 1024.0));
            }
            lv_label_set_text(live_.sdTitle, capBuf);
        } else {
            lv_label_set_text(live_.sdTitle, "microSD Card");
        }
    }
    if (live_.sdUsage != nullptr && settings_.usingLiveStorage) {
        lv_label_set_text(live_.sdUsage, settings_.sdUsageText.c_str());
        const bool sdWarn = musicState_.sdAvailable &&
                            (settings_.sdStatusText.find("Read") != std::string::npos ||
                             (settings_.sdTotalKb > 0U &&
                              settings_.sdUsedKb * 10U >= settings_.sdTotalKb * 9U));
        lv_obj_set_style_text_color(
            live_.sdUsage,
            lv_color_hex(!musicState_.sdAvailable ? theme_.DangerTextHex()
                                                  : (sdWarn ? theme_.WarningTextHex()
                                                            : theme_.SuccessTextHex())),
            LV_PART_MAIN);
    }
    if (live_.sdBar != nullptr && settings_.usingLiveStorage) {
        const uint32_t used = musicState_.sdAvailable ? settings_.sdUsedKb : 0U;
        lv_bar_set_range(live_.sdBar, 0,
                         static_cast<int32_t>(std::max<uint32_t>(1, settings_.sdTotalKb)));
        motion::AnimateBarValue(live_.sdBar,
                                static_cast<int32_t>(std::min(used, settings_.sdTotalKb)),
                                motion::kBarSmoothMs);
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
    if (live_.devAudioHealth != nullptr) {
        lv_label_set_text(live_.devAudioHealth, settings_.audioHealthText.c_str());
    }
    if (live_.devTaskStacks != nullptr) {
        lv_label_set_text(live_.devTaskStacks, settings_.taskStacksText.c_str());
    }
    if (live_.devResetReason != nullptr) {
        lv_label_set_text(live_.devResetReason, settings_.resetReasonText.c_str());
    }
    if (live_.infoPerf != nullptr) {
        lv_label_set_text(live_.infoPerf, settings_.cpuRenderText.c_str());
    }
    if (live_.infoMem != nullptr || live_.devLvglHeap != nullptr) {
        lv_mem_monitor_t mon{};
        lv_mem_monitor(&mon);
        const uint32_t usedKb = static_cast<uint32_t>((mon.total_size - mon.free_size) / 1024U);
        const uint32_t totalKb = static_cast<uint32_t>(mon.total_size / 1024U);
        if (live_.infoMem != nullptr) {
            char memBuf[48]{};
            std::snprintf(memBuf, sizeof(memBuf), "%u / %u KB (UI)",
                          static_cast<unsigned>(usedKb), static_cast<unsigned>(totalKb));
            lv_label_set_text(live_.infoMem, memBuf);
        }
        if (live_.devLvglHeap != nullptr) {
            char heapBuf[64]{};
            std::snprintf(heapBuf, sizeof(heapBuf), "%u / %u KB (%u%% frag)",
                          static_cast<unsigned>(usedKb), static_cast<unsigned>(totalKb),
                          static_cast<unsigned>(mon.frag_pct));
            lv_label_set_text(live_.devLvglHeap, heapBuf);
        }
    }
}

void WorkbenchSettingsScreen::AddSaveErrorIfPresent() {
    if (settings_.saveToast.empty()) {
        return;
    }
    lv_obj_t* card = lv_obj_create(detailHost_);
    lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_style_border_color(card, lv_color_hex(theme_.DangerTextHex()), LV_PART_MAIN);
    lv_obj_set_style_border_opa(card, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(card, 7, LV_PART_MAIN);
    lv_obj_t* l = lv_label_create(card);
    lv_label_set_text(l, settings_.saveToast.c_str());
    lv_obj_set_style_text_color(l, lv_color_hex(theme_.DangerTextHex()), LV_PART_MAIN);
    lv_obj_set_style_text_font(l, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);
    lv_obj_set_width(l, LV_PCT(100));
}

void WorkbenchSettingsScreen::HandleAction(int actionId, int value) {
    if (actionId == kActBrightStep) {
        const int next = std::clamp(static_cast<int>(settings_.brightnessPercent) + value, 10, 100);
        presenter_.OnBrightnessChanged(static_cast<uint8_t>(next));
        if (brightnessLbl_ != nullptr) {
            lv_label_set_text(brightnessLbl_, MakePercentText(settings_.brightnessPercent).c_str());
        }
        if (brightnessBar_ != nullptr) {
            motion::AnimateBarValue(brightnessBar_, settings_.brightnessPercent,
                                    motion::kBarSmoothMs);
        }
        return;
    }
    if (actionId == kActVolStep) {
        const int step = (value < 0) ? -static_cast<int>(settings_.volumeStep)
                                     : static_cast<int>(settings_.volumeStep);
        const int next = std::clamp(static_cast<int>(settings_.volumePercent) + step, 0,
                                    static_cast<int>(settings_.maxVolumeCap));
        presenter_.OnVolumeChanged(static_cast<uint8_t>(next));
        lastVolume_ = settings_.volumePercent;
        if (volumeLbl_ != nullptr) {
            lv_label_set_text(volumeLbl_, MakePercentText(lastVolume_).c_str());
        }
        if (volumeBar_ != nullptr) {
            motion::AnimateBarValue(volumeBar_, lastVolume_, motion::kBarSmoothMs);
        }
        return;
    }
    if (actionId == kActSleepTimeout) {
        presenter_.OnSleepTimeoutCycled();
    } else if (actionId == kActSleepNow) {
        presenter_.OnToggleDisplayPower();
        return;
    } else if (actionId == kActSetAccent) {
        const auto acc = static_cast<AccentColor>(value);
        presenter_.OnSetAccent(acc);
        theme_.SetAccent(acc);
        UpdateCategoryStyles();
    } else if (actionId == kActToggleGif) {
        presenter_.OnToggleAnimatedArtwork();
    } else if (actionId == kActRebuildCache) {
        if (onRebuildCache_) {
            onRebuildCache_();
            return;
        }
        if (musicPresenter_ != nullptr) {
            const auto st = musicPresenter_->RescanLibrary();
            if (toast_ != nullptr) {
                toast_->Show(
                    st == core::LibraryStatus::Ok ? "Music metadata cache rebuilt!"
                                                  : "Cache rebuild failed",
                    st == core::LibraryStatus::Ok ? ToastKind::Success : ToastKind::Error);
            }
        }
        return;
    } else if (actionId == kActExportLogs) {
        if (onExportLogs_) {
            onExportLogs_();
        }
        return;
    } else if (actionId == kActClearCache) {
        if (onClearCache_) {
            onClearCache_();
        }
        return;
    } else if (actionId == kActClearLogs) {
        if (onClearLogs_) {
            onClearLogs_();
        }
        return;
    } else if (actionId == kActCycleLogLevel) {
        presenter_.OnCycleLogCaptureLevel();
    } else if (actionId == kActCycleWallpaper) {
        presenter_.OnCycleHomeWallpaper();
    } else if (actionId == kActCyclePlayerLayout) {
        presenter_.OnCycleNowPlayingLayout();
    } else if (actionId == kActToggleExpGaussian) {
        presenter_.OnToggleExperimentalGaussianBlur();
        theme_.SetSurfaceStyle(settings_.surfaceStyle);
    } else if (actionId == kActToggleExpListThumbs) {
        presenter_.OnToggleExperimentalListThumbnails();
    } else if (actionId == kActToggleClock24h) {
        presenter_.OnToggleClock24h();
    } else if (actionId == kActCycleTimezone) {
        presenter_.OnCycleClockTimezone();
    } else if (actionId == kActStepClockOffset) {
        presenter_.OnStepClockManualOffset();
    } else if (actionId == kActToggleLargeText) {
        presenter_.OnToggleLargeText();
        theme_.SetLargeText(settings_.largeText);
        if (catHost_ != nullptr) {
            lv_obj_clean(catHost_);
            catBtns_.clear();
            BuildCategories();
            UpdateCategoryStyles();
        }
    } else if (actionId == kActToggleReduceMotion) {
        presenter_.OnToggleReduceMotion();
    } else if (actionId == kActToggleRotation) {
        presenter_.OnToggleScreenRotated();
    } else if (actionId == kActToggleStatusBatPct) {
        presenter_.OnToggleShowStatusBatteryPct();
    } else if (actionId == kActToggleStatusSd) {
        presenter_.OnToggleShowStatusSd();
    } else if (actionId == kActToggleStatusVol) {
        presenter_.OnToggleShowStatusVolume();
    } else if (actionId == kActCycleVolCap) {
        presenter_.OnCycleMaxVolumeCap();
    } else if (actionId == kActCycleVolStep) {
        presenter_.OnCycleVolumeStep();
    } else if (actionId == kActCycleEq) {
        presenter_.OnCycleEqPreset();
    } else if (actionId == kActStepBalance) {
        presenter_.OnStepAudioBalance();
    } else if (actionId == kActToggleMono) {
        presenter_.OnToggleMonoAudio();
    } else if (actionId == kActCycleKeyClick) {
        presenter_.OnCycleKeyClickSound();
    } else if (actionId == kActToggleBatSaver) {
        presenter_.OnToggleBatterySaver();
    } else if (actionId == kActToggleKeepAwakeChg) {
        presenter_.OnToggleKeepAwakeCharging();
    } else if (actionId == kActCycleSleepTimer) {
        presenter_.OnCycleMusicSleepTimer();
    } else if (actionId == kActCycleAutoPowerOff) {
        presenter_.OnCycleAutoPowerOff();
    } else if (actionId == kActCycleLongPress) {
        presenter_.OnCycleLongPressMs();
    } else if (actionId == kActTogglePocketLock) {
        presenter_.OnTogglePocketKeyLock();
    } else if (actionId == kActCycleStartup) {
        presenter_.OnCycleStartupScreen();
    } else if (actionId == kActToggleLogAutoPrune) {
        presenter_.OnToggleLogAutoPrune();
    } else if (actionId == kActTogglePauseUnplug) {
        presenter_.OnToggleMusicPauseOnUnplug();
    } else if (actionId == kActCycleCrossfade) {
        presenter_.OnCycleMusicCrossfade();
    } else if (actionId == kActResetSettings) {
        confirmFactoryReset_ = false;
        presenter_.OnResetSettings();
        theme_.SetAccent(settings_.accent);
        theme_.SetSurfaceStyle(settings_.surfaceStyle);
        theme_.SetColorMode(settings_.colorMode);
        theme_.SetLargeText(settings_.largeText);
        UpdateCategoryStyles();
    } else if (actionId == kActFactoryReset) {
        if (!confirmFactoryReset_) {
            confirmFactoryReset_ = true;
            if (toast_ != nullptr) {
                toast_->Show("Tap again to confirm factory reset", ToastKind::Error);
            }
        } else {
            confirmFactoryReset_ = false;
            presenter_.OnFactoryReset();
            theme_.SetAccent(settings_.accent);
            theme_.SetSurfaceStyle(settings_.surfaceStyle);
            theme_.SetColorMode(settings_.colorMode);
            theme_.SetLargeText(settings_.largeText);
            UpdateCategoryStyles();
        }
    } else if (actionId == kActToggleSurface) {
        presenter_.OnToggleSurfaceStyle();
        theme_.SetSurfaceStyle(settings_.surfaceStyle);
    } else if (actionId == kActToggleColorMode) {
        presenter_.OnToggleColorMode();
        theme_.SetColorMode(settings_.colorMode);
        UpdateCategoryStyles();
    } else if (actionId == kActCycleStatusBarStyle) {
        presenter_.OnCycleStatusBarStyle();
    } else if (actionId == kActCycleStatusBarTint) {
        presenter_.OnCycleStatusBarTint();
    } else if (actionId == kActMusicSeekStep) {
        presenter_.OnCycleMusicSeekStep();
    } else if (actionId == kActMusicAutoPlay) {
        presenter_.OnToggleMusicAutoPlayHeadphones();
    } else if (actionId == kActWorkoutRest) {
        presenter_.OnCycleWorkoutRestSeconds();
    } else if (actionId == kActWorkoutRestAdjustStep) {
        presenter_.OnCycleWorkoutRestAdjustStep();
    } else if (actionId == kActWorkoutUnit) {
        presenter_.OnToggleWorkoutUnit();
    } else if (actionId == kActWorkoutExportFmt) {
        presenter_.OnToggleWorkoutExportFormat();
    } else if (actionId == kActWorkoutAutoRest) {
        presenter_.OnToggleWorkoutAutoStartRest();
    } else if (actionId == kActWorkoutRestCues) {
        presenter_.OnToggleWorkoutRestCues();
    } else if (actionId == kActWorkoutStepKg) {
        presenter_.OnCycleWorkoutWeightStepKg();
    } else if (actionId == kActWorkoutStepLb) {
        presenter_.OnCycleWorkoutWeightStepLb();
    } else if (actionId == kActWorkoutExportJson) {
        if (onExportWorkoutJson_) {
            onExportWorkoutJson_();
        }
        return;
    } else if (actionId == kActWorkoutExportCsv) {
        if (onExportWorkoutCsv_) {
            onExportWorkoutCsv_();
        }
        return;
    } else if (actionId == kActWorkoutOpenImport) {
        if (onOpenWorkoutImport_) {
            onOpenWorkoutImport_();
        }
        return;
    } else if (actionId == kActToggleUiStyle) {
        presenter_.OnToggleUiStyle();
        return;
    }
    // Save current focused detail control index before rebuilding so focus stays put.
    CaptureDetailFocusIndex();
    if (actionId != kActResetSettings && actionId != kActFactoryReset) {
        flashFocusRow_ = static_cast<int>(savedDetailFocusIndex_);
    }
    // Defer detail pane rebuild so LVGL never destroys the clicked control mid-event.
    pendingDetailRebuild_ = true;
}

}  // namespace player::presentation
