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

lv_obj_t* WorkbenchHomeScreen::AddGlassAppTile(lv_obj_t* parent, const char* symbol,
                                               uint32_t badgeHex, const char* title,
                                               const std::string& sub, int actionId,
                                               lv_obj_t*& outSubLabel, bool compact,
                                               int vectorIcon) {
    lv_obj_t* card = lv_button_create(parent);
    lv_obj_add_style(card, theme_.Card(), LV_PART_MAIN);
    theme_.ApplyFocusable(card);
    lv_obj_set_height(card, LV_PCT(100));
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_style_radius(card, compact ? 14 : 18, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, compact ? 9 : 14, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, compact ? 4 : 6, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(card, true, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);

    MakeIconBadge(card, symbol, badgeHex, compact ? 28 : 42, compact ? 8 : 12, vectorIcon);

    lv_obj_t* textCol = MakeFlexColumn(card, 1, LV_FLEX_ALIGN_END);
    lv_obj_set_size(textCol, LV_PCT(100), LV_SIZE_CONTENT);

    lv_obj_t* titleLbl = lv_label_create(textCol);
    lv_label_set_text(titleLbl, title);
    lv_obj_add_style(titleLbl, theme_.LabelPrimary(), LV_PART_MAIN);
    SetSingleLineTruncated(titleLbl, compact ? &lv_font_montserrat_12 : &lv_font_montserrat_16);

    outSubLabel = lv_label_create(textCol);
    lv_label_set_text(outSubLabel, sub.c_str());
    lv_obj_add_style(outSubLabel, theme_.LabelMuted(), LV_PART_MAIN);
    SetSingleLineTruncated(outSubLabel, compact ? &lv_font_montserrat_10 : &lv_font_montserrat_12);

    RegisterFocusable(card, actionId);
    gaussianTargets_.push_back(card);
    return card;
}

lv_obj_t* WorkbenchHomeScreen::AddGlassMenuRow(lv_obj_t* parent, const char* symbol,
                                               uint32_t badgeHex, const char* title,
                                               const std::string& sub, int actionId,
                                               lv_obj_t*& outSubLabel, int vectorIcon) {
    lv_obj_t* btn = lv_button_create(parent);
    lv_obj_add_style(btn, theme_.Card(), LV_PART_MAIN);
    theme_.ApplyFocusable(btn);
    lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_radius(btn, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(btn, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(btn, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_column(btn, 12, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(btn, true, LV_PART_MAIN);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    MakeIconBadge(btn, symbol, badgeHex, 36, 10, vectorIcon);

    lv_obj_t* textCol = MakeFlexColumn(btn, 2, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(textCol, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(textCol, 1);

    lv_obj_t* titleLbl = lv_label_create(textCol);
    lv_label_set_text(titleLbl, title);
    lv_obj_add_style(titleLbl, theme_.LabelPrimary(), LV_PART_MAIN);
    SetSingleLineTruncated(titleLbl, &lv_font_montserrat_16);

    outSubLabel = lv_label_create(textCol);
    lv_label_set_text(outSubLabel, sub.c_str());
    lv_obj_add_style(outSubLabel, theme_.LabelMuted(), LV_PART_MAIN);
    SetSingleLineTruncated(outSubLabel, &lv_font_montserrat_12);

    lv_obj_t* chev = lv_label_create(btn);
    lv_label_set_text(chev, LV_SYMBOL_RIGHT);
    lv_obj_add_style(chev, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(chev, &lv_font_montserrat_12, LV_PART_MAIN);

    RegisterFocusable(btn, actionId);
    gaussianTargets_.push_back(btn);
    return btn;
}

lv_obj_t* WorkbenchHomeScreen::BuildArtTile(lv_obj_t* parent, uint16_t sizePx, bool showBadge) {
    artSizePx_ = sizePx;
    artBox_ = lv_obj_create(parent);
    lv_obj_set_size(artBox_, sizePx, sizePx);
    lv_obj_set_style_radius(artBox_, sizePx <= 40 ? LV_RADIUS_CIRCLE : 12, LV_PART_MAIN);
    lv_obj_set_style_bg_color(
        artBox_, lv_color_hex(theme_.IsLightMode() ? 0xE2E8F0U : WorkbenchColors::kSurfaceAlt),
        LV_PART_MAIN);
    lv_obj_set_style_bg_opa(artBox_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(artBox_, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
    lv_obj_set_style_border_opa(artBox_, theme_.IsLightMode() ? 42U : 48U, LV_PART_MAIN);
    lv_obj_set_style_border_width(artBox_, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_all(artBox_, 0, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(artBox_, true, LV_PART_MAIN);
    lv_obj_set_scrollable(artBox_, false);
    lv_obj_set_clickable(artBox_, false);

    artPlaceholder_ = theme_.CreateVinylPlaceholder(artBox_, sizePx);
    artImg_ = nullptr;
    if (showBadge) {
        theme_.CreateCoverCornerBadge(artBox_, artBadge_, artBadgeLabel_);
    }
    return artBox_;
}

lv_obj_t* WorkbenchHomeScreen::BuildWideNowPlayingHero(lv_obj_t* parent) {
    lv_obj_t* hero = lv_button_create(parent);
    lv_obj_add_style(hero, theme_.Card(), LV_PART_MAIN);
    theme_.ApplyFocusable(hero);
    lv_obj_set_size(hero, 300, LV_PCT(100));
    lv_obj_set_style_radius(hero, 20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(hero, 18, LV_PART_MAIN);
    lv_obj_set_style_pad_row(hero, 12, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(hero, true, LV_PART_MAIN);
    lv_obj_set_flex_flow(hero, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(hero, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t* topRow = lv_obj_create(hero);
    lv_obj_set_size(topRow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(topRow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(topRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(topRow, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(topRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(topRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(topRow, false);
    lv_obj_set_clickable(topRow, false);

    npStatusLabel_ = lv_label_create(topRow);
    lv_obj_add_style(npStatusLabel_, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_set_style_text_font(npStatusLabel_, theme_.ScaleFont(&lv_font_montserrat_10),
                               LV_PART_MAIN);

    npPlayIcon_ = CreateMediaIcon(topRow, MediaIcon::Play, theme_.TextHex(), 16);

    BuildArtTile(hero, 168, /*showBadge=*/true);

    lv_obj_t* meta = MakeFlexColumn(hero, 2, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(meta, LV_PCT(100), LV_SIZE_CONTENT);
    npTitleLabel_ = lv_label_create(meta);
    lv_obj_add_style(npTitleLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_align(npTitleLabel_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    SetSingleLineTruncated(npTitleLabel_, theme_.ScaleFont(&lv_font_montserrat_16));
    npArtistLabel_ = lv_label_create(meta);
    lv_obj_add_style(npArtistLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_align(npArtistLabel_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    SetSingleLineTruncated(npArtistLabel_, theme_.ScaleFont(&lv_font_montserrat_12));

    lv_obj_t* progRow = lv_obj_create(hero);
    lv_obj_set_size(progRow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(progRow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(progRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(progRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(progRow, 8, LV_PART_MAIN);
    lv_obj_set_flex_flow(progRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(progRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(progRow, false);
    lv_obj_set_clickable(progRow, false);

    npBar_ = lv_bar_create(progRow);
    lv_obj_set_height(npBar_, 5);
    lv_obj_set_flex_grow(npBar_, 1);
    lv_obj_add_style(npBar_, theme_.ProgressTrack(), LV_PART_MAIN);
    lv_obj_add_style(npBar_, theme_.ProgressFill(), LV_PART_INDICATOR);
    lv_bar_set_range(npBar_, 0, 1000);

    npTimeLabel_ = lv_label_create(progRow);
    lv_obj_add_style(npTimeLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(npTimeLabel_, theme_.ScaleFont(&lv_font_montserrat_10),
                               LV_PART_MAIN);

    RegisterFocusable(hero, kActionNowPlaying);
    gaussianTargets_.push_back(hero);
    return hero;
}

lv_obj_t* WorkbenchHomeScreen::BuildGlassMiniDock(lv_obj_t* parent, uint16_t artSize,
                                                  bool compact) {
    lv_obj_t* dock = lv_button_create(parent);
    lv_obj_add_style(dock, theme_.Card(), LV_PART_MAIN);
    theme_.ApplyFocusable(dock);
    lv_obj_set_size(dock, LV_PCT(100), compact ? 48 : 56);
    lv_obj_set_style_radius(dock, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(dock, compact ? 8 : 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(dock, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_column(dock, compact ? 8 : 10, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(dock, true, LV_PART_MAIN);
    lv_obj_set_flex_flow(dock, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(dock, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    BuildArtTile(dock, artSize, /*showBadge=*/false);

    lv_obj_t* info = MakeFlexColumn(dock, 1, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(info, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(info, 1);

    npTitleLabel_ = lv_label_create(info);
    lv_obj_add_style(npTitleLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
    SetSingleLineTruncated(npTitleLabel_, &lv_font_montserrat_12);

    npArtistLabel_ = lv_label_create(info);
    lv_obj_add_style(npArtistLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    SetSingleLineTruncated(npArtistLabel_, &lv_font_montserrat_10);

    if (!compact) {
        npBar_ = lv_bar_create(dock);
        lv_obj_set_size(npBar_, profile_.layoutClass == core::LayoutClass::Wide ? 180 : 96, 4);
        lv_obj_add_style(npBar_, theme_.ProgressTrack(), LV_PART_MAIN);
        lv_obj_add_style(npBar_, theme_.ProgressFill(), LV_PART_INDICATOR);
        lv_bar_set_range(npBar_, 0, 1000);
    }

    npTimeLabel_ = lv_label_create(dock);
    lv_obj_add_style(npTimeLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(npTimeLabel_, &lv_font_montserrat_10, LV_PART_MAIN);

    npPlayIcon_ = CreateMediaIcon(dock, MediaIcon::Play, theme_.TextHex(), 15);
    lv_obj_set_style_pad_right(dock, 12, LV_PART_MAIN);

    RegisterFocusable(dock, kActionNowPlaying);
    gaussianTargets_.push_back(dock);
    return dock;
}

std::string WorkbenchHomeScreen::MusicSubtitle() const {
    if (!musicState_.sdAvailable) {
        return "No SD";
    }
    return std::to_string(musicState_.TotalTrackCount()) + " tracks";
}

std::string WorkbenchHomeScreen::WorkoutSubtitle() const {
    if (workoutState_.session.active) {
        return WorkoutViewState::FormatClock(workoutState_.session.elapsedSec);
    }
    return workoutState_.history.empty() ? "Ready"
                                         : (std::to_string(workoutState_.history.size()) + " logs");
}

std::string WorkbenchHomeScreen::SettingsSubtitle() const {
    if (profile_.layoutClass == core::LayoutClass::Qvga) {
        return "System";
    }
    return ThemeTokens::ResolveAccent(settingsState_.accent).name;
}

std::string WorkbenchHomeScreen::PlayingTimeText() const {
    return !musicState_.HasAnyTracks() ? "0:00"
                                      : MusicViewState::FormatDuration(musicState_.elapsedSec);
}

std::string WorkbenchHomeScreen::WideWorkoutCardText() const {
    if (workoutState_.session.active) {
        return "Active (" + WorkoutViewState::FormatClock(workoutState_.session.elapsedSec) + ")";
    }
    return std::to_string(workoutState_.history.size()) + " Saved Sessions";
}

std::string WorkbenchHomeScreen::WideStorageCardText() const {
    return musicState_.sdAvailable ? "Internal + microSD" : "Internal Flash Only";
}

void WorkbenchHomeScreen::ApplyTextUpdates() {
    const std::string hdrSub =
        musicState_.sdAvailable
            ? (std::to_string(musicState_.TotalTrackCount()) + " songs ready  \xE2\x80\xA2  Offline")
            : "Offline mode  \xE2\x80\xA2  microSD removed";
    const std::string mSub = MusicSubtitle();
    const std::string wSub = WorkoutSubtitle();
    const std::string sSub = SettingsSubtitle();
    const std::string timeStr = PlayingTimeText();
    const std::string wwText = WideWorkoutCardText();
    const std::string wsText = WideStorageCardText();

    const bool hasTracks = musicState_.HasAnyTracks();
    const TrackInfo empty{};
    const TrackInfo& tr = hasTracks ? musicState_.CurrentTrack() : empty;
    const std::string npTitle = hasTracks ? tr.title : "No Music Found";
    const std::string npArtist = hasTracks ? tr.artist : "Add music to sdcard/Music";
    const uint32_t dur = std::max<uint32_t>(1U, tr.durationSec);
    const int32_t permille =
        hasTracks ? static_cast<int32_t>((std::min(musicState_.elapsedSec, tr.durationSec) * 1000ULL) / dur)
                  : 0;

    const std::string key = hdrSub + "|" + mSub + "|" + wSub + "|" + sSub + "|" + timeStr + "|" +
                            npTitle + "|" + npArtist + "|" + wwText + "|" + wsText + "|" +
                            (musicState_.isPlaying ? "1" : "0") + "|" + std::to_string(permille) +
                            "|" + std::to_string(theme_.AccentHex()) + "|" +
                            (theme_.IsLightMode() ? "L" : "D") + "|" +
                            (wallpaperLoaded_ ? "W" : "N");
    if (key == lastTextKey_) {
        return;
    }
    lastTextKey_ = key;

    // Built-in wallpapers are dark OLED imagery; keep header ink crisp white over loaded art
    // and fall back cleanly to theme colors when no wallpaper loaded (e.g. missing CustomSd).
    if (headerTitleLabel_ != nullptr) {
        lv_obj_set_style_text_color(
            headerTitleLabel_, lv_color_hex(wallpaperLoaded_ ? 0xF8FAFCU : theme_.TextHex()),
            LV_PART_MAIN);
    }
    if (headerSubLabel_ != nullptr) {
        lv_label_set_text(headerSubLabel_, hdrSub.c_str());
        lv_obj_set_style_text_color(
            headerSubLabel_, lv_color_hex(wallpaperLoaded_ ? 0xE2E8F0U : theme_.MutedHex()),
            LV_PART_MAIN);
    }
    if (npStatusLabel_ != nullptr) {
        lv_label_set_text(npStatusLabel_,
                          hasTracks ? (musicState_.isPlaying ? "NOW PLAYING" : "PAUSED") : "IDLE");
    }
    if (musicSubLabel_ != nullptr) {
        lv_label_set_text(musicSubLabel_, mSub.c_str());
    }
    if (workoutSubLabel_ != nullptr) {
        lv_label_set_text(workoutSubLabel_, wSub.c_str());
    }
    if (settingsSubLabel_ != nullptr) {
        lv_label_set_text(settingsSubLabel_, sSub.c_str());
    }
    if (npTitleLabel_ != nullptr) {
        lv_label_set_text(npTitleLabel_, npTitle.c_str());
    }
    if (npArtistLabel_ != nullptr) {
        lv_label_set_text(npArtistLabel_, npArtist.c_str());
    }
    if (npTimeLabel_ != nullptr) {
        lv_label_set_text(npTimeLabel_, timeStr.c_str());
    }
    if (npBar_ != nullptr) {
        lv_bar_set_value(npBar_, permille, LV_ANIM_OFF);
    }
    if (npPlayIcon_ != nullptr) {
        SetMediaIcon(npPlayIcon_, musicState_.isPlaying ? MediaIcon::Pause : MediaIcon::Play,
                     theme_.TextHex());
    }
    if (wideWorkoutLabel_ != nullptr) {
        lv_label_set_text(wideWorkoutLabel_, wwText.c_str());
    }
    if (wideStorageLabel_ != nullptr) {
        lv_label_set_text(wideStorageLabel_, wsText.c_str());
    }
    for (const TileRef& t : tileRefs_) {
        if (t.module != nullptr && t.subLabel != nullptr) {
            const std::string next = t.module->SubtitleForLayout(profile_.layoutClass);
            const char* cur = lv_label_get_text(t.subLabel);
            if (cur == nullptr || next != cur) {
                lv_label_set_text(t.subLabel, next.c_str());
            }
        }
    }
    if (hasTracks && artBadge_ != nullptr) {
        UpdateArtBadgeWidget(artBadge_, artBadgeLabel_, theme_, tr,
                             musicState_.animatedArtworkEnabled);
    }
}

}  // namespace player::presentation
