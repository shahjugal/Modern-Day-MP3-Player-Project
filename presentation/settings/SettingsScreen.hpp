#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>

#include "common/navigation/IScreen.hpp"
#include "common/theme/Theme.hpp"
#include "core/App.hpp"
#include "music/MusicViewState.hpp"
#include "settings/SettingsPresenter.hpp"
#include "settings/SettingsViewState.hpp"
#include "settings/layouts/ISettingsLayout.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

struct SettingsCallbacks {
    std::function<void(uint8_t)> onBrightnessChanged;
    std::function<void(AccentColor)> onAccentChanged;
    std::function<void(bool)> onGifToggleChanged;
    std::function<void()> onRebuildCache;
    std::function<void()> onClearCache;
    std::function<void()> onExportLogs;
    std::function<void()> onClearLogs;
};

class SettingsScreen final : public IScreen {
public:
    SettingsScreen(core::App& app, Theme& theme, SettingsViewState& settings,
                   MusicViewState& musicState, SettingsCallbacks callbacks = {},
                   SettingsPresenter* presenter = nullptr);
    ~SettingsScreen() override;

    std::string Title() const override { return "Settings"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;

    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

    void SelectCategory(std::size_t categoryIndex);
    void HandleDetailAction(int actionId);
    void HandleSliderChanged(int sliderId, int32_t value);

private:
    void BuildCategorySidebar();
    void RebuildDetailPane(bool keepDetailFocus = false);
    void BuildDisplayDetail();
    void BuildPowerDetail();
    void BuildAudioDetail();
    void BuildAppearanceDetail();
    void BuildStorageDetail();
    void BuildDeviceInfoDetail();
    void BuildMusicDetail();
    void BuildWorkoutDetail();
    void BuildDeveloperDetail();

    lv_obj_t* AddDetailHeader(const char* text);
    lv_obj_t* AddInfoRow(const char* label, const std::string& value);
    lv_obj_t* AddToggleButton(const char* label, const std::string& value, int actionId);
    lv_obj_t* AddSliderControl(const char* label, int32_t min, int32_t max, int32_t value,
                               int sliderId, lv_obj_t*& outValueLabel);
    void AddUsageBar(const char* label, uint32_t used, uint32_t total, const char* unit);
    lv_obj_t* AddUsageBarText(const char* label, uint32_t used, uint32_t total,
                              const std::string& valueText);
    void AddSaveToastIfPresent();
    void RefreshLiveLabelsInPlace();
    void DispatchPresenterAction(int actionId);
    void UpdateCategoryHighlights();

    struct LiveLabels {
        lv_obj_t* infoMem = nullptr;
        lv_obj_t* infoPerf = nullptr;
        lv_obj_t* devSettingsStatus = nullptr;
        lv_obj_t* devInternalRam = nullptr;
        lv_obj_t* devPsram = nullptr;
        lv_obj_t* devProcRam = nullptr;
        lv_obj_t* devHostRam = nullptr;
        lv_obj_t* devLvglHeap = nullptr;
        lv_obj_t* devProcCpu = nullptr;
        lv_obj_t* devUiCpu = nullptr;
        lv_obj_t* devGpu = nullptr;
        lv_obj_t* internalUsage = nullptr;
        lv_obj_t* sdUsage = nullptr;
        lv_obj_t* sdStatus = nullptr;
    };

    core::App& app_;
    Theme& theme_;
    SettingsViewState& settings_;
    MusicViewState& musicState_;
    SettingsCallbacks callbacks_;
    SettingsPresenter* presenter_ = nullptr;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);

    lv_group_t* group_ = nullptr;
    std::unique_ptr<ISettingsLayout> layout_;
    SettingsPaneHosts hosts_{};
    std::array<lv_obj_t*, 9> categoryBtns_{};

    lv_obj_t* brightnessLabel_ = nullptr;
    lv_obj_t* volumeLabel_ = nullptr;
    lv_obj_t* volumeSlider_ = nullptr;
    LiveLabels live_{};

    std::size_t selectedCategory_ = 0;
    std::size_t savedFocusIndex_ = 0;
    uint8_t lastAppVolume_ = 255;
    bool lastAppDisplayOn_ = true;
    std::string lastTelemetryKey_;
    std::string lastSaveToast_;
    bool confirmFactoryReset_ = false;
};

}  // namespace player::presentation
