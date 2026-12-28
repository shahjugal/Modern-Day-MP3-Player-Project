#pragma once

#include <lvgl.h>

#include "WindowsClock.hpp"
#include "WindowsDisplay.hpp"
#include "WindowsInput.hpp"
#include "WindowsPowerManager.hpp"
#include "WindowsRemovableStorage.hpp"
#include "application/logging/LogCapture.hpp"
#include "application/logging/RotatingFileLogSink.hpp"
#include "application/music/MusicLibraryService.hpp"
#include "application/settings/SettingsManager.hpp"
#include "common/components/BootScreen.hpp"
#include "common/components/IStatusBar.hpp"
#include "common/components/StatusBar.hpp"
#include "common/navigation/Navigator.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "settings/SettingsPresenter.hpp"
#include "workbench/UiScreenFactory.hpp"
#include "workbench/WorkbenchStatusBar.hpp"
#include "workbench/WorkbenchUiFeedback.hpp"

namespace player::desktop {

void ExecuteCacheRebuild(platform::WindowsDisplay& display, core::App& app,
                         presentation::UiFactoryContext& uiCtx,
                         presentation::IUiFeedback& feedback);
void ExecuteLogExport(platform::WindowsDisplay& display, core::App& app,
                      platform::WindowsRemovableStorage& sdStorage, core::LogCapture& logs,
                      core::RotatingFileLogSink& fileSink, presentation::IUiFeedback& feedback);
void ExecuteClearCache(core::MusicLibraryService& musicLibrary, core::LogCapture& logs,
                       presentation::IUiFeedback& feedback);
void ExecuteClearLogs(core::RotatingFileLogSink& fileSink, presentation::IUiFeedback& feedback);
void BuildRootShell(presentation::Theme& theme, lv_obj_t*& outRoot, lv_obj_t*& outContentHost);
presentation::IStatusBar& ActivateUiChrome(core::UiStyle style,
                                           presentation::StatusBar& classicBar,
                                           presentation::WorkbenchStatusBar& wbBar,
                                           presentation::Navigator& navigator);
void AnimateBootStage(presentation::BootScreen* boot, platform::WindowsClock& clock,
                      platform::WindowsDisplay& display, platform::WindowsInput* input,
                      const char* status);
void ExecutePowerOnSequence(platform::WindowsClock& clock, platform::WindowsDisplay& display,
                            platform::WindowsInput& input, platform::WindowsPowerManager& power,
                            core::SettingsManager& settingsManager,
                            presentation::SettingsPresenter& settingsPresenter, core::App& app,
                            presentation::UiFactoryContext& uiCtx, core::LogCapture& logCapture);

}  // namespace player::desktop
