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
    if (live_.sdTitle != nullptr && settings_.usingLiveStorage && !musicState_.sdAvailable) {
        lv_label_set_text(live_.sdTitle, "microSD Card");
    } else if (live_.sdTitle != nullptr && settings_.usingLiveStorage) {
        char capBuf[32]{};
        if (settings_.sdTotalKb >= 1024U * 1024U) {
            std::snprintf(capBuf, sizeof(capBuf), "microSD (%.0f GB)",
                          static_cast<double>(settings_.sdTotalKb) / (1024.0 * 1024.0));
        } else {
            std::snprintf(capBuf, sizeof(capBuf), "microSD (%.0f MB)",
                          std::max(1.0, static_cast<double>(settings_.sdTotalKb) / 1024.0));
        }
        lv_label_set_text(live_.sdTitle, capBuf);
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
    switch (actionId) {
        case kActBrightStep: {
            const int next =
                std::clamp(static_cast<int>(settings_.brightnessPercent) + value, 10, 100);
            presenter_.OnBrightnessChanged(static_cast<uint8_t>(next));
            if (brightnessLbl_ != nullptr) {
                lv_label_set_text(brightnessLbl_,
                                  MakePercentText(settings_.brightnessPercent).c_str());
            }
            if (brightnessBar_ != nullptr) {
                motion::AnimateBarValue(brightnessBar_, settings_.brightnessPercent,
                                        motion::kBarSmoothMs);
            }
            return;
        }
        case kActVolStep: {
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
        case kActSleepTimeout:
            presenter_.OnSleepTimeoutCycled();
            break;
        case kActSleepNow:
            presenter_.OnToggleDisplayPower();
            return;
        case kActSetAccent: {
            const auto accent = static_cast<AccentColor>(value);
            presenter_.OnSetAccent(accent);
            theme_.SetAccent(accent);
            UpdateCategoryStyles();
            break;
        }
        case kActToggleGif:
            presenter_.OnToggleAnimatedArtwork();
            break;
        case kActRebuildCache:
            if (onRebuildCache_) {
                onRebuildCache_();
                return;
            }
            if (musicPresenter_ != nullptr && toast_ != nullptr) {
                const auto st = musicPresenter_->RescanLibrary();
                toast_->Show(
                    st == core::LibraryStatus::Ok ? "Music metadata cache rebuilt!"
                                                  : "Cache rebuild failed",
                    st == core::LibraryStatus::Ok ? ToastKind::Success : ToastKind::Error);
            } else if (musicPresenter_ != nullptr) {
                (void)musicPresenter_->RescanLibrary();
            }
            return;
        case kActExportLogs:
            if (onExportLogs_) onExportLogs_();
            return;
        case kActClearCache:
            if (onClearCache_) onClearCache_();
            return;
        case kActClearLogs:
            if (onClearLogs_) onClearLogs_();
            return;
        case kActCycleLogLevel:
            presenter_.OnCycleLogCaptureLevel();
            break;
        case kActCycleWallpaper:
            presenter_.OnCycleHomeWallpaper();
            break;
        case kActCyclePlayerLayout:
            presenter_.OnCycleNowPlayingLayout();
            break;
        case kActToggleExpGaussian:
            presenter_.OnToggleExperimentalGaussianBlur();
            theme_.SetSurfaceStyle(settings_.surfaceStyle);
            break;
        case kActToggleExpListThumbs:
            presenter_.OnToggleExperimentalListThumbnails();
            break;
        case kActToggleClock24h:
            presenter_.OnToggleClock24h();
            break;
        case kActCycleTimezone:
            presenter_.OnCycleClockTimezone();
            break;
        case kActStepClockOffset:
            presenter_.OnStepClockManualOffset();
            break;
        case kActToggleLargeText:
            presenter_.OnToggleLargeText();
            theme_.SetLargeText(settings_.largeText);
            if (catHost_ != nullptr) {
                lv_obj_clean(catHost_);
                catBtns_.clear();
                BuildCategories();
                UpdateCategoryStyles();
            }
            break;
        case kActToggleReduceMotion:
            presenter_.OnToggleReduceMotion();
            break;
        case kActToggleRotation:
            presenter_.OnToggleScreenRotated();
            break;
        case kActToggleStatusBatPct:
            presenter_.OnToggleShowStatusBatteryPct();
            break;
        case kActToggleStatusSd:
            presenter_.OnToggleShowStatusSd();
            break;
        case kActToggleStatusVol:
            presenter_.OnToggleShowStatusVolume();
            break;
        case kActCycleVolCap:
            presenter_.OnCycleMaxVolumeCap();
            break;
        case kActCycleVolStep:
            presenter_.OnCycleVolumeStep();
            break;
        case kActCycleEq:
            presenter_.OnCycleEqPreset();
            break;
        case kActStepBalance:
            presenter_.OnStepAudioBalance();
            break;
        case kActToggleMono:
            presenter_.OnToggleMonoAudio();
            break;
        case kActCycleKeyClick:
            presenter_.OnCycleKeyClickSound();
            break;
        case kActToggleBatSaver:
            presenter_.OnToggleBatterySaver();
            break;
        case kActToggleKeepAwakeChg:
            presenter_.OnToggleKeepAwakeCharging();
            break;
        case kActCycleSleepTimer:
            presenter_.OnCycleMusicSleepTimer();
            break;
        case kActCycleAutoPowerOff:
            presenter_.OnCycleAutoPowerOff();
            break;
        case kActCycleLongPress:
            presenter_.OnCycleLongPressMs();
            break;
        case kActTogglePocketLock:
            presenter_.OnTogglePocketKeyLock();
            break;
        case kActCycleStartup:
            presenter_.OnCycleStartupScreen();
            break;
        case kActToggleLogAutoPrune:
            presenter_.OnToggleLogAutoPrune();
            break;
        case kActTogglePauseUnplug:
            presenter_.OnToggleMusicPauseOnUnplug();
            break;
        case kActCycleCrossfade:
            presenter_.OnCycleMusicCrossfade();
            break;
        case kActResetSettings:
            confirmFactoryReset_ = false;
            presenter_.OnResetSettings();
            theme_.SetAccent(settings_.accent);
            theme_.SetSurfaceStyle(settings_.surfaceStyle);
            theme_.SetColorMode(settings_.colorMode);
            theme_.SetLargeText(settings_.largeText);
            UpdateCategoryStyles();
            break;
        case kActFactoryReset:
            if (!confirmFactoryReset_) {
                confirmFactoryReset_ = true;
                toast_ != nullptr
                    ? toast_->Show("Tap again to confirm factory reset", ToastKind::Error)
                    : void();
                break;
            }
            confirmFactoryReset_ = false;
            presenter_.OnFactoryReset();
            theme_.SetAccent(settings_.accent);
            theme_.SetSurfaceStyle(settings_.surfaceStyle);
            theme_.SetColorMode(settings_.colorMode);
            theme_.SetLargeText(settings_.largeText);
            UpdateCategoryStyles();
            break;
        case kActToggleSurface:
            presenter_.OnToggleSurfaceStyle();
            theme_.SetSurfaceStyle(settings_.surfaceStyle);
            break;
        case kActToggleColorMode:
            presenter_.OnToggleColorMode();
            theme_.SetColorMode(settings_.colorMode);
            UpdateCategoryStyles();
            break;
        case kActCycleStatusBarStyle:
            presenter_.OnCycleStatusBarStyle();
            break;
        case kActCycleStatusBarTint:
            presenter_.OnCycleStatusBarTint();
            break;
        case kActMusicSeekStep:
            presenter_.OnCycleMusicSeekStep();
            break;
        case kActMusicAutoPlay:
            presenter_.OnToggleMusicAutoPlayHeadphones();
            break;
        case kActWorkoutRest:
            presenter_.OnCycleWorkoutRestSeconds();
            break;
        case kActWorkoutRestAdjustStep:
            presenter_.OnCycleWorkoutRestAdjustStep();
            break;
        case kActWorkoutUnit:
            presenter_.OnToggleWorkoutUnit();
            break;
        case kActWorkoutExportFmt:
            presenter_.OnToggleWorkoutExportFormat();
            break;
        case kActWorkoutAutoRest:
            presenter_.OnToggleWorkoutAutoStartRest();
            break;
        case kActWorkoutRestCues:
            presenter_.OnToggleWorkoutRestCues();
            break;
        case kActWorkoutStepKg:
            presenter_.OnCycleWorkoutWeightStepKg();
            break;
        case kActWorkoutStepLb:
            presenter_.OnCycleWorkoutWeightStepLb();
            break;
        case kActWorkoutExportJson:
            if (onExportWorkoutJson_) onExportWorkoutJson_();
            return;
        case kActWorkoutExportCsv:
            if (onExportWorkoutCsv_) onExportWorkoutCsv_();
            return;
        case kActWorkoutOpenImport:
            if (onOpenWorkoutImport_) onOpenWorkoutImport_();
            return;
        case kActToggleUiStyle:
            presenter_.OnToggleUiStyle();
            return;
        default:
            break;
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
