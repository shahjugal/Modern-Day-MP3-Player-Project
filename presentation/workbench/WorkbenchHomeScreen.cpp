#include "workbench/WorkbenchHomeInternal.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

#include "workbench/WorkbenchGaussianBlur.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchScrollHelper.hpp"
#include "workbench/WorkbenchSlotPickerOverlay.hpp"

namespace player::presentation {
using namespace wb_home;
namespace {

struct HomeClickBinding {
    WorkbenchHomeScreen* screen = nullptr;
    int actionId = 0;
};

void HomeClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<HomeClickBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->screen != nullptr) {
        b->screen->TriggerAction(b->actionId);
    }
}

void HomeDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<HomeClickBinding*>(lv_event_get_user_data(e));
}

}  // namespace

WorkbenchHomeScreen::WorkbenchHomeScreen(const core::App& app, WorkbenchTheme& theme,
                                         const MusicViewState& musicState,
                                         const WorkoutViewState& workoutState,
                                         const SettingsViewState& settingsState,
                                         MusicPresenter* musicPresenter,
                                         WorkbenchHomeCallbacks callbacks,
                                         const AppRegistry* registry)
    : app_(app),
      theme_(theme),
      musicState_(musicState),
      workoutState_(workoutState),
      settingsState_(settingsState),
      musicPresenter_(musicPresenter),
      callbacks_(std::move(callbacks)),
      registry_(registry),
      cover_(std::make_unique<CoverStorage>()),
      wallpaper_(std::make_unique<CoverStorage>()) {}

WorkbenchHomeScreen::~WorkbenchHomeScreen() {
    DestroyView();
}

void WorkbenchHomeScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    root_ = root;
    profile_ = profile;
    builtSdAvailable_ = musicState_.sdAvailable;
    builtStatusBarStyle_ = theme_.GetStatusBarStyle();
    builtSlotsSignature_ = ComputeSlotsSignature();
    focusMode_ = FocusMode::HomeTop;
    activeControlSlot_ = 0U;
    pickerSlotIndex_ = 0U;
    pendingDrillInSlot_ = -1;
    pendingOpenPickerSlot_ = -1;
    pendingExitControls_ = false;
    pendingPickerClose_ = false;
    hasPendingPickerApply_ = false;
    lastTrackId_ = 0;
    artAttempted_ = false;
    wallpaperAttempted_ = false;
    wallpaperLoaded_ = false;
    lastTextKey_.clear();
    focusables_.clear();
    gaussianTargets_.clear();
    tileRefs_.clear();
    mountedSlots_.clear();
    slotPicker_.reset();
    headerTitleLabel_ = nullptr;
    headerSubLabel_ = nullptr;

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    lv_obj_add_style(root, theme_.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    switch (profile.layoutClass) {
        case core::LayoutClass::Qvga:
            BuildQvgaLayout(root);
            break;
        case core::LayoutClass::Compact:
            BuildCompactLayout(root);
            break;
        case core::LayoutClass::Standard:
            BuildStandardLayout(root);
            break;
        case core::LayoutClass::Wide:
            BuildWideLayout(root);
            break;
    }

    UpdateWallpaper();
    UpdateCoverArtwork();
    ApplyTextUpdates();
    SetFocusIndex(savedFocusIndex_);
}

void WorkbenchHomeScreen::DestroyView() {
    if (focusMode_ == FocusMode::HomeTop) {
        savedFocusIndex_ = FocusIndex();
    }
    focusMode_ = FocusMode::HomeTop;
    activeControlSlot_ = 0U;
    pickerSlotIndex_ = 0U;
    pendingDrillInSlot_ = -1;
    pendingOpenPickerSlot_ = -1;
    pendingExitControls_ = false;
    pendingPickerClose_ = false;
    hasPendingPickerApply_ = false;
    pendingApplyProviderId_.clear();
    // Strict teardown order: picker -> mounted slots -> Gaussian blur -> wallpaper -> group.
    slotPicker_.reset();
    mountedSlots_.clear();
    tileRefs_.clear();
    ClearGaussianBlurPatches();
    ClearWallpaper();
    ClearCoverArtwork();
    focusables_.clear();
    gaussianTargets_.clear();
    headerTitleLabel_ = nullptr;
    headerSubLabel_ = nullptr;
    musicSubLabel_ = nullptr;
    workoutSubLabel_ = nullptr;
    settingsSubLabel_ = nullptr;
    npStatusLabel_ = nullptr;
    npTitleLabel_ = nullptr;
    npArtistLabel_ = nullptr;
    npTimeLabel_ = nullptr;
    npBar_ = nullptr;
    npPlayIcon_ = nullptr;
    wideWorkoutLabel_ = nullptr;
    wideStorageLabel_ = nullptr;
    artBox_ = nullptr;
    artImg_ = nullptr;
    artPlaceholder_ = nullptr;
    artBadge_ = nullptr;
    artBadgeLabel_ = nullptr;
    artSizePx_ = 0;
    root_ = nullptr;
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t WorkbenchHomeScreen::FocusIndex() const {
    if (focusMode_ != FocusMode::HomeTop || group_ == nullptr) {
        return savedFocusIndex_;
    }
    lv_obj_t* focused = lv_group_get_focused(group_);
    for (std::size_t i = 0; i < focusables_.size(); ++i) {
        if (focusables_[i] == focused) {
            return i;
        }
    }
    return savedFocusIndex_;
}

void WorkbenchHomeScreen::SetFocusIndex(std::size_t index) {
    if (focusables_.empty()) {
        savedFocusIndex_ = 0;
        return;
    }
    savedFocusIndex_ = std::min(index, focusables_.size() - 1);
    if (focusMode_ == FocusMode::HomeTop && group_ != nullptr &&
        focusables_[savedFocusIndex_] != nullptr) {
        lv_group_focus_obj(focusables_[savedFocusIndex_]);
    }
}

bool WorkbenchHomeScreen::HandleBack() {
    if (focusMode_ == FocusMode::SlotPicker) {
        pendingPickerClose_ = true;
        return true;
    }
    if (focusMode_ == FocusMode::SlotControls) {
        pendingExitControls_ = true;
        return true;
    }
    return false;
}

bool WorkbenchHomeScreen::HandleSelectLong() {
    if (registry_ == nullptr || focusMode_ != FocusMode::HomeTop || group_ == nullptr) {
        return false;
    }
    lv_obj_t* focused = lv_group_get_focused(group_);
    for (std::size_t i = 0; i < mountedSlots_.size(); ++i) {
        if (mountedSlots_[i].outerBtn == focused) {
            savedFocusIndex_ = FocusIndex();
            pendingOpenPickerSlot_ = static_cast<int32_t>(i);
            return true;
        }
    }
    return false;
}

void WorkbenchHomeScreen::OnResize(const core::DisplayProfile& profile) {
    profile_ = profile;
}

std::string WorkbenchHomeScreen::QuerySlotProviderId(HomeSlotKey key) const {
    if (callbacks_.onGetSlotProviderId) {
        return callbacks_.onGetSlotProviderId(key);
    }
    switch (key) {
        case HomeSlotKey::PillWide0:
        case HomeSlotKey::WidgetLarge0:
            return "music.now_playing";
        case HomeSlotKey::WidgetMedium0:
            return "workout.summary";
        case HomeSlotKey::PillSmall0:
            return "workout.status";
        case HomeSlotKey::PillSmall1:
            return "system.storage";
    }
    return core::UserSettings::kEmptyHomeSlotId;
}

std::string WorkbenchHomeScreen::ComputeSlotsSignature() const {
    if (registry_ == nullptr) {
        return {};
    }
    const HomeSlotPlan plan = HomeSlotPlan::ForLayout(profile_.layoutClass);
    std::string sig;
    for (uint8_t i = 0; i < plan.count; ++i) {
        sig += std::to_string(static_cast<unsigned>(plan.slots[i].key));
        sig += '=';
        sig += QuerySlotProviderId(plan.slots[i].key);
        sig += ';';
    }
    return sig;
}

HomeTelemetrySnapshot WorkbenchHomeScreen::ReadTelemetry() const {
    if (callbacks_.onReadTelemetry) {
        return callbacks_.onReadTelemetry();
    }
    HomeTelemetrySnapshot snap{};
    snap.sdAvailable = musicState_.sdAvailable;
    return snap;
}

void WorkbenchHomeScreen::SetSlotControlsClickable(SlotEntry& entry, bool clickable) {
    if (!entry.instance) {
        return;
    }
    entry.instance->SetAllControlsClickable(clickable);
    for (lv_obj_t* ctrl : entry.instance->Controls()) {
        if (ctrl != nullptr) {
            lv_obj_set_clickable(ctrl, clickable);
        }
    }
}

void WorkbenchHomeScreen::RestoreTopGroupFocus(std::size_t focusIdx) {
    if (group_ == nullptr) {
        return;
    }
    lv_group_remove_all_objs(group_);
    for (lv_obj_t* obj : focusables_) {
        if (obj != nullptr) {
            lv_group_add_obj(group_, obj);
        }
    }
    focusMode_ = FocusMode::HomeTop;
    SetFocusIndex(focusIdx);
}

void WorkbenchHomeScreen::EnterSlotControls(std::size_t slotIndex) {
    if (slotIndex >= mountedSlots_.size() || group_ == nullptr) {
        return;
    }
    SlotEntry& entry = mountedSlots_[slotIndex];
    if (!entry.isInteractive || entry.sdBlocked || !entry.instance ||
        entry.instance->Controls().empty()) {
        return;
    }
    savedFocusIndex_ = FocusIndex();
    activeControlSlot_ = slotIndex;
    activeControlsVersion_ = entry.instance->ControlsVersion();
    focusMode_ = FocusMode::SlotControls;
    SetSlotControlsClickable(entry, true);
    lv_group_remove_all_objs(group_);
    const auto& ctrls = entry.instance->Controls();
    for (lv_obj_t* c : ctrls) {
        lv_group_add_obj(group_, c);
    }
    const std::size_t defIdx = std::min(entry.instance->DefaultControlIndex(), ctrls.size() - 1U);
    lv_group_focus_obj(ctrls[defIdx]);
}

void WorkbenchHomeScreen::ExitSlotControls() {
    if (activeControlSlot_ < mountedSlots_.size()) {
        SetSlotControlsClickable(mountedSlots_[activeControlSlot_], false);
    }
    RestoreTopGroupFocus(savedFocusIndex_);
}

void WorkbenchHomeScreen::OpenSlotPicker(std::size_t slotIndex) {
    if (registry_ == nullptr || root_ == nullptr || slotIndex >= mountedSlots_.size()) {
        return;
    }
    slotPicker_.reset();
    pickerSlotIndex_ = slotIndex;
    focusMode_ = FocusMode::SlotPicker;

    const SlotEntry& entry = mountedSlots_[slotIndex];
    const HomeTelemetrySnapshot snap = ReadTelemetry();
    SlotPickerOptions opts{};
    opts.slotKey = entry.key;
    opts.slotSize = entry.size;
    opts.currentProviderId = entry.providerId;
    opts.sdAvailable = musicState_.sdAvailable;
    opts.telemetry = &snap;
    if (wallpaper_ && wallpaper_->valid && !wallpaper_->decoded.rgb565_pixels.empty()) {
        opts.wallpaperPixels = wallpaper_->decoded.rgb565_pixels.data();
        opts.wallpaperW = wallpaper_->decoded.width;
        opts.wallpaperH = wallpaper_->decoded.height;
    }
    opts.rootPadLeft = lv_obj_get_style_pad_left(root_, LV_PART_MAIN);
    opts.rootPadTop = lv_obj_get_style_pad_top(root_, LV_PART_MAIN);
    opts.onConfirm = [this](HomeSlotKey key, const std::string& providerId) {
        hasPendingPickerApply_ = true;
        pendingApplyKey_ = key;
        pendingApplyProviderId_ = providerId;
    };
    opts.onCancel = [this]() { pendingPickerClose_ = true; };

    slotPicker_ = std::make_unique<WorkbenchSlotPickerOverlay>(
        root_, group_, theme_, *registry_, profile_, std::move(opts));
}

void WorkbenchHomeScreen::CloseSlotPicker() {
    // Always detach/destroy SentinelRing inside slotPicker_ BEFORE repopulating group_.
    slotPicker_.reset();
    RestoreTopGroupFocus(savedFocusIndex_);
}

void WorkbenchHomeScreen::RebuildWholeView() {
    if (root_ == nullptr) {
        return;
    }
    const std::size_t focus = savedFocusIndex_;
    lv_obj_t* host = root_;
    DestroyView();
    lv_obj_clean(host);
    BuildView(host, profile_);
    SetFocusIndex(focus);
}

bool WorkbenchHomeScreen::ProcessPendingTransitions() {
    if (pendingExitControls_) {
        pendingExitControls_ = false;
        ExitSlotControls();
        return true;
    }
    if (pendingPickerClose_) {
        pendingPickerClose_ = false;
        CloseSlotPicker();
        return true;
    }
    if (hasPendingPickerApply_) {
        hasPendingPickerApply_ = false;
        const HomeSlotKey key = pendingApplyKey_;
        const std::string chosen = std::move(pendingApplyProviderId_);
        pendingApplyProviderId_.clear();
        slotPicker_.reset();
        if (callbacks_.onSaveSlotProviderId) {
            callbacks_.onSaveSlotProviderId(key, chosen);
        }
        RebuildWholeView();
        return true;
    }
    if (pendingOpenPickerSlot_ >= 0) {
        const std::size_t idx = static_cast<std::size_t>(pendingOpenPickerSlot_);
        pendingOpenPickerSlot_ = -1;
        OpenSlotPicker(idx);
        return true;
    }
    if (pendingDrillInSlot_ >= 0) {
        const std::size_t idx = static_cast<std::size_t>(pendingDrillInSlot_);
        pendingDrillInSlot_ = -1;
        EnterSlotControls(idx);
        return true;
    }
    return false;
}

void WorkbenchHomeScreen::SyncFromState() {
    if (root_ == nullptr) {
        return;
    }
    const std::string sigNow = ComputeSlotsSignature();
    if (musicState_.sdAvailable != builtSdAvailable_ ||
        theme_.GetStatusBarStyle() != builtStatusBarStyle_ ||
        (registry_ != nullptr && sigNow != builtSlotsSignature_)) {
        if (focusMode_ == FocusMode::HomeTop) {
            savedFocusIndex_ = FocusIndex();
        }
        RebuildWholeView();
        return;
    }
    if (ProcessPendingTransitions()) {
        return;
    }
    UpdateWallpaper();
    UpdateCoverArtwork();
    ApplyTextUpdates();
    if (registry_ != nullptr) {
        const HomeTelemetrySnapshot snap = ReadTelemetry();
        for (SlotEntry& s : mountedSlots_) {
            if (s.instance) {
                s.instance->Sync(&snap);
            }
        }
        if (focusMode_ == FocusMode::SlotControls && activeControlSlot_ < mountedSlots_.size() &&
            mountedSlots_[activeControlSlot_].instance &&
            mountedSlots_[activeControlSlot_].instance->ControlsVersion() !=
                activeControlsVersion_) {
            ExitSlotControls();
        }
        if (slotPicker_ != nullptr) {
            slotPicker_->Sync(&snap);
        }
    }
}

void WorkbenchHomeScreen::TriggerAppTile(std::size_t moduleIndex) {
    if (registry_ == nullptr || moduleIndex >= registry_->Modules().size()) {
        return;
    }
    const IAppModule* mod = registry_->Modules()[moduleIndex];
    if (mod == nullptr) {
        return;
    }
    if (callbacks_.onCaptureLaunchOrigin && group_ != nullptr && root_ != nullptr) {
        lv_obj_t* focused = lv_group_get_focused(group_);
        if (focused != nullptr) {
            lv_area_t rootA{};
            lv_area_t tileA{};
            lv_obj_get_coords(root_, &rootA);
            lv_obj_get_coords(focused, &tileA);
            LaunchRect r{};
            r.x = tileA.x1 - rootA.x1;
            r.y = tileA.y1 - rootA.y1;
            r.w = std::max<int32_t>(16, lv_area_get_width(&tileA));
            r.h = std::max<int32_t>(16, lv_area_get_height(&tileA));
            r.tintHex = theme_.SurfaceHex();
            r.valid = true;
            callbacks_.onCaptureLaunchOrigin(r);
        }
    }
    if (callbacks_.onSelectApp) {
        callbacks_.onSelectApp(mod->Describe().id.c_str());
    }
}

void WorkbenchHomeScreen::TriggerSlotOuterClick(std::size_t slotIndex) {
    if (focusMode_ != FocusMode::HomeTop || slotIndex >= mountedSlots_.size()) {
        return;
    }
    const SlotEntry& entry = mountedSlots_[slotIndex];
    if (!entry.isInteractive || entry.sdBlocked || !entry.instance ||
        entry.instance->Controls().empty()) {
        return;
    }
    pendingDrillInSlot_ = static_cast<int32_t>(slotIndex);
}

void WorkbenchHomeScreen::TriggerAction(int actionId) {
    if (actionId >= kActionSlotOuterBase) {
        TriggerSlotOuterClick(static_cast<std::size_t>(actionId - kActionSlotOuterBase));
        return;
    }
    if (actionId >= kActionAppTileBase) {
        TriggerAppTile(static_cast<std::size_t>(actionId - kActionAppTileBase));
        return;
    }
    if (callbacks_.onCaptureLaunchOrigin && group_ != nullptr && root_ != nullptr) {
        lv_obj_t* focused = lv_group_get_focused(group_);
        if (focused != nullptr) {
            lv_area_t rootA{};
            lv_area_t tileA{};
            lv_obj_get_coords(root_, &rootA);
            lv_obj_get_coords(focused, &tileA);
            LaunchRect r{};
            r.x = tileA.x1 - rootA.x1;
            r.y = tileA.y1 - rootA.y1;
            r.w = std::max<int32_t>(16, lv_area_get_width(&tileA));
            r.h = std::max<int32_t>(16, lv_area_get_height(&tileA));
            r.tintHex = theme_.SurfaceHex();
            r.valid = true;
            callbacks_.onCaptureLaunchOrigin(r);
        }
    }
    if (actionId == kActionMusic && callbacks_.onSelectEntry) {
        callbacks_.onSelectEntry(core::ShellEntry::Music);
    } else if (actionId == kActionWorkout && callbacks_.onSelectEntry) {
        callbacks_.onSelectEntry(core::ShellEntry::Workout);
    } else if (actionId == kActionSettings && callbacks_.onSelectEntry) {
        callbacks_.onSelectEntry(core::ShellEntry::Settings);
    } else if (actionId == kActionNowPlaying && callbacks_.onOpenNowPlaying) {
        callbacks_.onOpenNowPlaying();
    } else if (actionId == kActionShuffleSongs && callbacks_.onShuffleSongs) {
        callbacks_.onShuffleSongs();
    }
}

void WorkbenchHomeScreen::RegisterFocusable(lv_obj_t* obj, int actionId) {
    auto* binding = new HomeClickBinding{this, actionId};
    lv_obj_add_event_cb(obj, &HomeClickCb, LV_EVENT_CLICKED, binding);
    lv_obj_add_event_cb(obj, &HomeDeleteCb, LV_EVENT_DELETE, binding);
    lv_group_add_obj(group_, obj);
    focusables_.push_back(obj);
}

}  // namespace player::presentation
