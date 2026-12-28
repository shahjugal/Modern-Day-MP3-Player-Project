#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "common/navigation/IScreen.hpp"
#include "core/App.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"
#include "settings/SettingsPresenter.hpp"
#include "settings/SettingsViewState.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workbench/WorkbenchToast.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

// Modern Workbench Settings screen matching modern_ipod_player_ui_mockup_workbench.html
// across all 4 presets (QVGA 88px, Compact top pills, Standard 132px, Wide 190px).
class WorkbenchSettingsScreen final : public IScreen {
public:
    WorkbenchSettingsScreen(const core::App& app, WorkbenchTheme& theme,
                            SettingsViewState& settings, MusicViewState& musicState,
                            SettingsPresenter& presenter, MusicPresenter* musicPresenter,
                            WorkbenchToast* toast,
                            std::function<void()> onRebuildCache = {},
                            std::function<void()> onExportLogs = {},
                            std::function<void()> onClearCache = {},
                            std::function<void()> onClearLogs = {},
                            std::function<void()> onExportWorkoutJson = {},
                            std::function<void()> onExportWorkoutCsv = {},
                            std::function<void()> onOpenWorkoutImport = {});
    ~WorkbenchSettingsScreen() override;

    std::string Title() const override { return "Settings"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;
    bool HandleBack() override;
    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

    void SelectCategory(std::size_t index);
    void PreviewCategory(std::size_t index);
    void HandleAction(int actionId, int value);

private:
    void BuildCategories();
    void RebuildDetailPane(bool refreshGroup = true, bool preserveScroll = false);
    void BuildDisplayPane();
    void BuildPowerPane();
    void BuildAudioPane();
    void BuildAppearancePane();
    void BuildStoragePane();
    void BuildDeviceInfoPane();
    void BuildMusicSettingsPane();
    void BuildWorkoutSettingsPane();
    void BuildDeveloperPane();

    void AddStepperCard(const char* label, uint8_t value, int minusAction, int plusAction,
                        lv_obj_t*& outValLbl, lv_obj_t*& outBar);
    void AddSimpleButton(const char* label, int actionId);
    lv_obj_t* AddInfoLine(lv_obj_t* parent, const char* key, const std::string& value);
    lv_obj_t* AddFocusableInfoCard(const char* sectionTitle);
    void AddKvActionRow(const char* key, const std::string& value, int actionId);
    void AddSectionHeader(const char* label);
    void AddUsageCard(const char* title, const std::string& rightText, uint32_t used,
                      uint32_t total, uint32_t fillHex, uint32_t rightHex, const char* footer,
                      lv_obj_t** outRight = nullptr, lv_obj_t** outBar = nullptr,
                      lv_obj_t** outFooter = nullptr, lv_obj_t** outTitle = nullptr);
    void AddSaveErrorIfPresent();
    void UpdateCategoryStyles();
    void CaptureDetailFocusIndex();
    void RefreshLiveLabelsInPlace();
    std::size_t ActiveCategoryCount() const;
    void SyncGroupObjects();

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
        lv_obj_t* devAudioHealth = nullptr;
        lv_obj_t* devTaskStacks = nullptr;
        lv_obj_t* devResetReason = nullptr;
        lv_obj_t* internalUsage = nullptr;
        lv_obj_t* internalBar = nullptr;
        lv_obj_t* sdTitle = nullptr;
        lv_obj_t* sdUsage = nullptr;
        lv_obj_t* sdBar = nullptr;
        lv_obj_t* sdStatus = nullptr;
    };

    const core::App& app_;
    WorkbenchTheme& theme_;
    SettingsViewState& settings_;
    MusicViewState& musicState_;
    SettingsPresenter& presenter_;
    MusicPresenter* musicPresenter_ = nullptr;
    WorkbenchToast* toast_ = nullptr;
    std::function<void()> onRebuildCache_;
    std::function<void()> onExportLogs_;
    std::function<void()> onClearCache_;
    std::function<void()> onClearLogs_;
    std::function<void()> onExportWorkoutJson_;
    std::function<void()> onExportWorkoutCsv_;
    std::function<void()> onOpenWorkoutImport_;

    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_group_t* group_ = nullptr;
    lv_obj_t* catHost_ = nullptr;
    lv_obj_t* detailHost_ = nullptr;
    std::vector<lv_obj_t*> catBtns_;
    std::vector<lv_obj_t*> detailFocusables_;

    lv_obj_t* brightnessLbl_ = nullptr;
    lv_obj_t* brightnessBar_ = nullptr;
    lv_obj_t* volumeLbl_ = nullptr;
    lv_obj_t* volumeBar_ = nullptr;
    LiveLabels live_{};

    std::size_t selectedCat_ = 0;
    std::size_t savedFocusIndex_ = 0;
    std::size_t savedDetailFocusIndex_ = 0;
    bool inDetailFocus_ = false;
    bool isBuilt_ = false;
    bool suppressPreview_ = false;
    bool pendingModeSwitch_ = false;
    bool pendingPreview_ = false;
    std::size_t pendingPreviewIndex_ = 0;
    uint8_t lastVolume_ = 255;
    bool pendingDetailRebuild_ = false;
    bool confirmFactoryReset_ = false;
    int flashFocusRow_ = -1;
    std::string lastTelemetryKey_;
    std::string lastSaveToast_;
};

}  // namespace player::presentation