#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "common/navigation/IScreen.hpp"
#include "common/navigation/Navigator.hpp"
#include "core/App.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"
#include "settings/SettingsViewState.hpp"
#include "shell/AppRegistry.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workout/WorkoutViewState.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

class WorkbenchSlotPickerOverlay;

struct WorkbenchHomeCallbacks {
    std::function<void(core::ShellEntry)> onSelectEntry;
    std::function<void()> onOpenNowPlaying;
    std::function<void()> onShuffleSongs;
    std::function<bool(std::vector<uint8_t>&)> onLoadCustomWallpaper;
    // Registry-mode extensions appended with defaults so legacy aggregate initializers compile.
    std::function<void(const char* appId)> onSelectApp{};
    std::function<std::string(HomeSlotKey)> onGetSlotProviderId{};
    std::function<void(HomeSlotKey, const std::string&)> onSaveSlotProviderId{};
    std::function<HomeTelemetrySnapshot()> onReadTelemetry{};
    std::function<void(const LaunchRect&)> onCaptureLaunchOrigin{};
};

// Modern Workbench UI Home screen across all 4 presets (QVGA, Compact, Standard, Wide).
class WorkbenchHomeScreen final : public IScreen {
public:
    enum class FocusMode : uint8_t {
        HomeTop,
        SlotControls,
        SlotPicker,
    };

    WorkbenchHomeScreen(const core::App& app, WorkbenchTheme& theme,
                        const MusicViewState& musicState, const WorkoutViewState& workoutState,
                        const SettingsViewState& settingsState, MusicPresenter* musicPresenter,
                        WorkbenchHomeCallbacks callbacks = {},
                        const AppRegistry* registry = nullptr);
    ~WorkbenchHomeScreen() override;

    WorkbenchHomeScreen(const WorkbenchHomeScreen&) = delete;
    WorkbenchHomeScreen& operator=(const WorkbenchHomeScreen&) = delete;

    std::string Title() const override { return "Home"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;
    bool HandleBack() override;
    bool HandleSelectLong() override;

    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

    void TriggerAction(int actionId);
    void TriggerSlotOuterClick(std::size_t slotIndex);
    void TriggerAppTile(std::size_t moduleIndex);

    // Lightweight read-only inspection hooks for integration tests.
    FocusMode ActiveFocusMode() const { return focusMode_; }
    std::size_t MountedSlotCount() const { return mountedSlots_.size(); }
    std::size_t AppTileCount() const { return tileRefs_.size(); }
    bool IsSlotPickerOpen() const { return slotPicker_ != nullptr; }
    const WorkbenchSlotPickerOverlay* SlotPicker() const { return slotPicker_.get(); }
    WorkbenchSlotPickerOverlay* SlotPicker() { return slotPicker_.get(); }
    std::size_t GaussianTargetCount() const { return gaussianTargets_.size(); }

private:
    struct CoverStorage;
    struct TileRef {
        const IAppModule* module = nullptr;
        lv_obj_t* subLabel = nullptr;
    };
    struct SlotEntry {
        HomeSlotKey key = HomeSlotKey::PillWide0;
        HomeSlotSize size = HomeSlotSize::PillWide;
        std::string providerId;
        bool sdBlocked = false;
        bool isEmpty = false;
        bool isInteractive = false;
        lv_obj_t* outerBtn = nullptr;
        std::unique_ptr<IHomeSlotInstance> instance;
    };

    void BuildQvgaLayout(lv_obj_t* root);
    void BuildCompactLayout(lv_obj_t* root);
    void BuildStandardLayout(lv_obj_t* root);
    void BuildWideLayout(lv_obj_t* root);
    void BuildDynamicAppTiles(lv_obj_t* parent, bool rowCards, bool compact);
    lv_obj_t* MountDynamicSlot(lv_obj_t* parent, const HomeSlotDef& def, int32_t heightPx,
                               int32_t widthPx, bool flexGrow, bool pillRadius);
    void SetSlotControlsClickable(SlotEntry& entry, bool clickable);
    void EnterSlotControls(std::size_t slotIndex);
    void ExitSlotControls();
    void OpenSlotPicker(std::size_t slotIndex);
    void CloseSlotPicker();
    void RebuildWholeView();
    void RestoreTopGroupFocus(std::size_t focusIdx);
    std::string QuerySlotProviderId(HomeSlotKey key) const;
    std::string ComputeSlotsSignature() const;
    HomeTelemetrySnapshot ReadTelemetry() const;
    bool ProcessPendingTransitions();

    lv_obj_t* AddGlassAppTile(lv_obj_t* parent, const char* symbol, uint32_t badgeHex,
                              const char* title, const std::string& sub, int actionId,
                              lv_obj_t*& outSubLabel, bool compact, int vectorIcon = -1);
    lv_obj_t* AddGlassMenuRow(lv_obj_t* parent, const char* symbol, uint32_t badgeHex,
                              const char* title, const std::string& sub, int actionId,
                              lv_obj_t*& outSubLabel, int vectorIcon = -1);
    lv_obj_t* BuildGlassMiniDock(lv_obj_t* parent, uint16_t artSize, bool compact);
    lv_obj_t* BuildWideNowPlayingHero(lv_obj_t* parent);
    lv_obj_t* BuildArtTile(lv_obj_t* parent, uint16_t sizePx, bool showBadge);
    void BuildOfflineCard(lv_obj_t* parent, bool wideStyle, bool compactFont);

    std::string MusicSubtitle() const;
    std::string WorkoutSubtitle() const;
    std::string SettingsSubtitle() const;
    std::string PlayingTimeText() const;
    std::string WideWorkoutCardText() const;
    std::string WideStorageCardText() const;

    void UpdateCoverArtwork();
    void ClearCoverArtwork();
    void UpdateWallpaper();
    void ClearWallpaper();
    void ApplyGaussianBlurPatches();
    void ClearGaussianBlurPatches();
    void ApplyTextUpdates();
    void RegisterFocusable(lv_obj_t* obj, int actionId);

    const core::App& app_;
    WorkbenchTheme& theme_;
    const MusicViewState& musicState_;
    const WorkoutViewState& workoutState_;
    const SettingsViewState& settingsState_;
    MusicPresenter* musicPresenter_ = nullptr;
    WorkbenchHomeCallbacks callbacks_;
    const AppRegistry* registry_ = nullptr;

    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    std::vector<lv_obj_t*> focusables_;
    std::vector<lv_obj_t*> gaussianTargets_;
    std::vector<lv_obj_t*> blurImgs_;
    std::vector<std::unique_ptr<CoverStorage>> blurPatches_;
    std::vector<TileRef> tileRefs_;
    std::vector<SlotEntry> mountedSlots_;
    std::unique_ptr<WorkbenchSlotPickerOverlay> slotPicker_;

    FocusMode focusMode_ = FocusMode::HomeTop;
    std::size_t activeControlSlot_ = 0U;
    uint32_t activeControlsVersion_ = 0U;
    std::size_t pickerSlotIndex_ = 0U;
    int32_t pendingDrillInSlot_ = -1;
    int32_t pendingOpenPickerSlot_ = -1;
    bool pendingExitControls_ = false;
    bool pendingPickerClose_ = false;
    bool hasPendingPickerApply_ = false;
    HomeSlotKey pendingApplyKey_ = HomeSlotKey::PillWide0;
    std::string pendingApplyProviderId_;
    std::string builtSlotsSignature_;

    lv_obj_t* headerTitleLabel_ = nullptr;
    lv_obj_t* headerSubLabel_ = nullptr;
    lv_obj_t* musicSubLabel_ = nullptr;
    lv_obj_t* workoutSubLabel_ = nullptr;
    lv_obj_t* settingsSubLabel_ = nullptr;
    lv_obj_t* npStatusLabel_ = nullptr;
    lv_obj_t* npTitleLabel_ = nullptr;
    lv_obj_t* npArtistLabel_ = nullptr;
    lv_obj_t* npTimeLabel_ = nullptr;
    lv_obj_t* npBar_ = nullptr;
    lv_obj_t* npPlayIcon_ = nullptr;
    lv_obj_t* wideWorkoutLabel_ = nullptr;
    lv_obj_t* wideStorageLabel_ = nullptr;

    lv_obj_t* artBox_ = nullptr;
    lv_obj_t* artImg_ = nullptr;
    lv_obj_t* artPlaceholder_ = nullptr;
    lv_obj_t* artBadge_ = nullptr;
    lv_obj_t* artBadgeLabel_ = nullptr;
    uint16_t artSizePx_ = 0;
    std::unique_ptr<CoverStorage> cover_;

    lv_obj_t* wallpaperImg_ = nullptr;
    lv_obj_t* wallpaperScrim_ = nullptr;
    std::unique_ptr<CoverStorage> wallpaper_;
    core::HomeWallpaper lastWallpaper_ = core::HomeWallpaper::None;
    core::SurfaceStyle lastSurfaceStyle_ = core::SurfaceStyle::Solid;
    bool lastLightMode_ = false;
    bool wallpaperLoaded_ = false;
    uint16_t lastWallpaperW_ = 0;
    uint16_t lastWallpaperH_ = 0;
    bool wallpaperAttempted_ = false;

    std::size_t savedFocusIndex_ = 0;
    bool builtSdAvailable_ = true;
    core::StatusBarStyle builtStatusBarStyle_ = core::StatusBarStyle::Solid;
    uint32_t lastTrackId_ = 0;
    bool artAttempted_ = false;
    std::string lastTextKey_;
};

}  // namespace player::presentation