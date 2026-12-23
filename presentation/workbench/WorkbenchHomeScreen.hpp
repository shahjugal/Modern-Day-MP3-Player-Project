#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "common/navigation/IScreen.hpp"
#include "core/App.hpp"
#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"
#include "settings/SettingsViewState.hpp"
#include "workbench/WorkbenchTheme.hpp"
#include "workout/WorkoutViewState.hpp"

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_group_t lv_group_t;

namespace player::presentation {

struct WorkbenchHomeCallbacks {
    std::function<void(core::ShellEntry)> onSelectEntry;
    std::function<void()> onOpenNowPlaying;
    std::function<void()> onShuffleSongs;
    std::function<bool(std::vector<uint8_t>&)> onLoadCustomWallpaper;
};

// Modern Workbench UI Home screen matching modern_ipod_player_ui_mockup_workbench.html
// across all 4 presets (QVGA 320x240, Compact 320x480, Standard 480x320, Wide 800x480).
class WorkbenchHomeScreen final : public IScreen {
public:
    WorkbenchHomeScreen(const core::App& app, WorkbenchTheme& theme,
                        const MusicViewState& musicState, const WorkoutViewState& workoutState,
                        const SettingsViewState& settingsState, MusicPresenter* musicPresenter,
                        WorkbenchHomeCallbacks callbacks = {});
    ~WorkbenchHomeScreen() override;

    WorkbenchHomeScreen(const WorkbenchHomeScreen&) = delete;
    WorkbenchHomeScreen& operator=(const WorkbenchHomeScreen&) = delete;

    std::string Title() const override { return "Home"; }
    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override;
    void DestroyView() override;

    lv_group_t* Group() const override { return group_; }
    std::size_t FocusIndex() const override;
    void SetFocusIndex(std::size_t index) override;

    void OnResize(const core::DisplayProfile& profile) override;
    void SyncFromState() override;

    void TriggerAction(int actionId);

private:
    struct CoverStorage;

    void BuildQvgaLayout(lv_obj_t* root);
    void BuildCompactLayout(lv_obj_t* root);
    void BuildStandardLayout(lv_obj_t* root);
    void BuildWideLayout(lv_obj_t* root);

    lv_obj_t* AddGlassAppTile(lv_obj_t* parent, const char* symbol, uint32_t badgeHex,
                              const char* title, const std::string& sub, int actionId,
                              lv_obj_t*& outSubLabel, bool compact);
    lv_obj_t* AddGlassMenuRow(lv_obj_t* parent, const char* symbol, uint32_t badgeHex,
                              const char* title, const std::string& sub, int actionId,
                              lv_obj_t*& outSubLabel);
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

    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    std::vector<lv_obj_t*> focusables_;
    std::vector<lv_obj_t*> gaussianTargets_;
    std::vector<lv_obj_t*> blurImgs_;
    std::vector<std::unique_ptr<CoverStorage>> blurPatches_;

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
    uint32_t lastTrackId_ = 0;
    bool artAttempted_ = false;
    std::string lastTextKey_;
};

}  // namespace player::presentation