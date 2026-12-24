#include "workbench/WorkbenchHomeScreen.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

#include "music/CoverArtDecoder.hpp"
#include "workbench/WorkbenchGaussianBlur.hpp"
#include "workbench/WorkbenchImageBuffer.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchScrollHelper.hpp"
#include "workbench/WorkbenchSlotPickerOverlay.hpp"
#include "workbench/WorkbenchWallpapers.hpp"

namespace player::presentation {

struct WorkbenchHomeScreen::CoverStorage : WorkbenchImageBuffer {};

namespace {

enum HomeActionId {
    kActionMusic = 1,
    kActionWorkout = 2,
    kActionSettings = 3,
    kActionNowPlaying = 4,
    kActionShuffleSongs = 5,
    kActionAppTileBase = 100,
    kActionSlotOuterBase = 200,
};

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

lv_obj_t* MakeFlexColumn(lv_obj_t* parent, int32_t gap, lv_flex_align_t mainAlign) {
    lv_obj_t* col = lv_obj_create(parent);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(col, gap, LV_PART_MAIN);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, mainAlign, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scrollable(col, false);
    return col;
}

lv_obj_t* MakeIconBadge(lv_obj_t* parent, const char* symbol, uint32_t bgHex, int32_t sizePx,
                        int32_t radius, int vectorIcon = -1) {
    lv_obj_t* badge = lv_obj_create(parent);
    lv_obj_set_size(badge, sizePx, sizePx);
    lv_obj_set_style_radius(badge, radius, LV_PART_MAIN);
    lv_obj_set_style_bg_color(badge, lv_color_hex(bgHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(badge, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(badge, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(badge, false);
    lv_obj_set_clickable(badge, false);
    const uint32_t iconFg = WorkbenchTheme::HighContrastOnColor(bgHex);
    if (vectorIcon >= 0 && vectorIcon < static_cast<int>(MediaIcon::Count)) {
        lv_obj_t* ic = CreateMediaIcon(badge, static_cast<MediaIcon>(vectorIcon), iconFg,
                                       sizePx >= 36 ? 22 : 16);
        lv_obj_center(ic);
    } else {
        lv_obj_t* ic = lv_label_create(badge);
        lv_label_set_text(ic, symbol != nullptr ? symbol : "");
        lv_obj_set_style_text_color(ic, lv_color_hex(iconFg), LV_PART_MAIN);
        lv_obj_set_style_text_font(
            ic, sizePx >= 36 ? &lv_font_montserrat_16 : &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_center(ic);
    }
    return badge;
}

void SetSingleLineTruncated(lv_obj_t* lbl, const lv_font_t* font) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font) + 2);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
}

void UpdateArtBadgeWidget(lv_obj_t* badge, lv_obj_t* badgeLbl, const WorkbenchTheme& theme,
                          const TrackInfo& track, bool animEnabled) {
    if (track.hasGif && animEnabled) {
        theme.UpdateCoverCornerBadge(badge, badgeLbl, "GIF");
        return;
    }
    if (track.hasCoverColor || track.hasEmbeddedArt || !track.coverPath.empty()) {
        theme.UpdateCoverCornerBadge(badge, badgeLbl, "ART");
        return;
    }
    theme.UpdateCoverCornerBadge(badge, badgeLbl, "");
}

constexpr uint32_t kMusicBadgeHex = AppBadgeColors::kMusic;
constexpr uint32_t kWorkoutBadgeHex = AppBadgeColors::kWorkout;
constexpr uint32_t kSettingsBadgeHex = AppBadgeColors::kSettings;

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

void WorkbenchHomeScreen::BuildOfflineCard(lv_obj_t* parent, bool wideStyle, bool compactFont) {
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_add_style(card, theme_.Card(), LV_PART_MAIN);
    lv_obj_set_style_radius(card, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(card, wideStyle ? 18 : 14, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, compactFont ? 8 : 11, LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_clip_corner(card, true, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(card, false);

    lv_obj_t* msg = lv_label_create(card);
    lv_label_set_text(msg, compactFont ? "No microSD  •  Offline ready"
                                       : "microSD Removed  •  Workout & Settings ready offline");
    lv_obj_set_style_text_color(msg, lv_color_hex(theme_.DangerTextHex()), LV_PART_MAIN);
    lv_obj_set_style_text_font(msg, theme_.ScaleFont(compactFont ? &lv_font_montserrat_10
                                                                 : &lv_font_montserrat_12),
                               LV_PART_MAIN);
    gaussianTargets_.push_back(card);
}

void WorkbenchHomeScreen::BuildDynamicAppTiles(lv_obj_t* parent, bool rowCards, bool compact) {
    const auto& modules = registry_->Modules();
    const bool overflow = (modules.size() > 3U);
    if (overflow) {
        lv_obj_set_scroll_dir(parent, rowCards ? LV_DIR_VER : LV_DIR_HOR);
        EnableAutoFadeScrollbar(parent, theme_.IsLightMode());
    }
    for (std::size_t i = 0; i < modules.size(); ++i) {
        const IAppModule* mod = modules[i];
        if (mod == nullptr) {
            continue;
        }
        const AppTileDescriptor& d = mod->Describe();
        lv_obj_t* subLbl = nullptr;
        const int actionId = kActionAppTileBase + static_cast<int>(i);
        lv_obj_t* card =
            rowCards ? AddGlassMenuRow(parent, d.symbol.c_str(), d.badgeColorHex, d.title.c_str(),
                                       mod->SubtitleForLayout(profile_.layoutClass), actionId, subLbl,
                                       d.vectorIcon)
                     : AddGlassAppTile(parent, d.symbol.c_str(), d.badgeColorHex, d.title.c_str(),
                                       mod->SubtitleForLayout(profile_.layoutClass), actionId, subLbl,
                                       compact, d.vectorIcon);
        if (!rowCards && overflow) {
            lv_obj_set_flex_grow(card, 0);
            lv_obj_set_width(card, compact ? 76 : 102);
        }
        if (overflow) {
            lv_obj_set_scroll_on_focus(card, true);
        }
        tileRefs_.push_back(TileRef{mod, subLbl});
    }
}

lv_obj_t* WorkbenchHomeScreen::MountDynamicSlot(lv_obj_t* parent, const HomeSlotDef& def,
                                                int32_t heightPx, int32_t widthPx, bool flexGrow,
                                                bool pillRadius) {
    const std::string providerId = QuerySlotProviderId(def.key);
    IHomeSlotProvider* provider =
        (providerId == core::UserSettings::kEmptyHomeSlotId)
            ? nullptr
            : registry_->FindSlotProviderById(providerId.c_str());

    const bool isEmpty = (provider == nullptr);
    const bool sdBlocked = (!isEmpty && provider->Describe().requiresRemovableStorage &&
                            !musicState_.sdAvailable);
    const bool interactive = (!isEmpty && !sdBlocked && provider->Describe().isInteractive);

    lv_obj_t* outer = lv_button_create(parent);
    lv_obj_add_style(outer, def.size == HomeSlotSize::PillSmall ? theme_.CardSm() : theme_.Card(),
                     LV_PART_MAIN);
    theme_.ApplyFocusable(outer);
    if (widthPx > 0) {
        lv_obj_set_size(outer, widthPx, heightPx);
    } else {
        lv_obj_set_size(outer, flexGrow ? 0 : LV_PCT(100), heightPx);
        if (flexGrow) {
            lv_obj_set_flex_grow(outer, 1);
        }
    }
    const int32_t radius =
        pillRadius ? LV_RADIUS_CIRCLE : (def.size == HomeSlotSize::WidgetLarge ? 20 : 12);
    lv_obj_set_style_radius(outer, radius, LV_PART_MAIN);
    if (def.size == HomeSlotSize::PillSmall) {
        lv_obj_set_style_pad_hor(outer, 11, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(outer, 6, LV_PART_MAIN);
    } else if (def.size == HomeSlotSize::WidgetLarge) {
        lv_obj_set_style_pad_all(outer, 16, LV_PART_MAIN);
    } else {
        lv_obj_set_style_pad_hor(outer, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(outer, 5, LV_PART_MAIN);
    }
    lv_obj_set_style_clip_corner(outer, true, LV_PART_MAIN);
    lv_obj_set_scrollable(outer, false);

    SlotEntry entry{};
    entry.key = def.key;
    entry.size = def.size;
    entry.providerId = isEmpty ? core::UserSettings::kEmptyHomeSlotId : providerId;
    entry.sdBlocked = sdBlocked;
    entry.isEmpty = isEmpty;
    entry.isInteractive = interactive;
    entry.outerBtn = outer;

    if (isEmpty) {
        // LVGL v9.6.1 has no rounded dashed borders: render faint solid-bordered glass slot.
        lv_obj_set_style_bg_opa(outer, theme_.IsLightMode() ? 205U : 65U, LV_PART_MAIN);
        lv_obj_set_style_border_width(outer, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(outer, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
        lv_obj_set_style_border_opa(outer, theme_.IsLightMode() ? 105U : 64U, LV_PART_MAIN);
        lv_obj_t* lbl = lv_label_create(outer);
        lv_label_set_text(lbl, def.size == HomeSlotSize::PillSmall ? "Empty"
                                                                   : "Empty  \xE2\x80\xA2  Hold Enter");
        lv_obj_add_style(lbl, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(lbl, theme_.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);
        lv_obj_center(lbl);
    } else if (sdBlocked) {
        lv_obj_t* msg = lv_label_create(outer);
        lv_label_set_text(msg, def.size == HomeSlotSize::PillSmall
                                   ? "No SD"
                                   : (def.size == HomeSlotSize::WidgetLarge
                                          ? "microSD Removed\nHold Enter to swap"
                                          : "microSD Removed  \xE2\x80\xA2  Hold Enter"));
        lv_obj_set_style_text_color(msg, lv_color_hex(theme_.DangerTextHex()), LV_PART_MAIN);
        lv_obj_set_style_text_font(msg, theme_.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);
        lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_center(msg);
    } else {
        const HomeTelemetrySnapshot snap = ReadTelemetry();
        HomeSlotRenderContext ctx{};
        ctx.profile = profile_;
        ctx.sdAvailable = musicState_.sdAvailable;
        ctx.previewMode = false;
        ctx.deferArtwork = false;
        ctx.telemetry = &snap;
        // outerBtn is already registered in gaussianTargets_ — never register a duplicate patch.
        ctx.gaussianTargets = nullptr;
        entry.instance = provider->Build(outer, def.size, ctx);
        SetSlotControlsClickable(entry, false);
    }

    const int actionId = kActionSlotOuterBase + static_cast<int>(mountedSlots_.size());
    RegisterFocusable(outer, actionId);
    gaussianTargets_.push_back(outer);
    mountedSlots_.push_back(std::move(entry));
    return outer;
}

// 320x240 QVGA: Compact Liquid Glass tiles + bottom PillWide slot
void WorkbenchHomeScreen::BuildQvgaLayout(lv_obj_t* root) {
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(root, 10, LV_PART_MAIN);
    if (theme_.GetStatusBarStyle() == core::StatusBarStyle::Transparent ||
        theme_.GetStatusBarStyle() == core::StatusBarStyle::Glass) {
        lv_obj_set_style_pad_top(root, 26, LV_PART_MAIN);
    }
    lv_obj_set_style_pad_row(root, 10, LV_PART_MAIN);

    headerTitleLabel_ = lv_label_create(root);
    lv_label_set_text(headerTitleLabel_, "Modern Player");
    lv_obj_add_style(headerTitleLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(headerTitleLabel_, theme_.ScaleFont(&lv_font_montserrat_16),
                               LV_PART_MAIN);

    lv_obj_t* row = lv_obj_create(root);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_grow(row, 1);
    lv_obj_set_height(row, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_column(row, 8, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_scrollable(row, false);

    if (registry_ != nullptr) {
        BuildDynamicAppTiles(row, /*rowCards=*/false, /*compact=*/true);
        const HomeSlotPlan plan = HomeSlotPlan::ForLayout(core::LayoutClass::Qvga);
        MountDynamicSlot(root, plan.slots[0], 48, 0, false, /*pillRadius=*/true);
        return;
    }

    AddGlassAppTile(row, LV_SYMBOL_AUDIO, kMusicBadgeHex, "Music", MusicSubtitle(), kActionMusic,
                    musicSubLabel_, /*compact=*/true);
    AddGlassAppTile(row, "", kWorkoutBadgeHex, "Workout", WorkoutSubtitle(),
                    kActionWorkout, workoutSubLabel_, /*compact=*/true,
                    static_cast<int>(MediaIcon::Dumbbell));
    AddGlassAppTile(row, LV_SYMBOL_SETTINGS, kSettingsBadgeHex, "Settings", SettingsSubtitle(),
                    kActionSettings, settingsSubLabel_, /*compact=*/true);

    if (musicState_.sdAvailable) {
        BuildGlassMiniDock(root, 32, /*compact=*/true);
    } else {
        BuildOfflineCard(root, /*wideStyle=*/false, /*compactFont=*/true);
    }
}

// 320x480 Compact Portrait: Liquid Glass header + stacked icon cards + bottom PillWide slot
void WorkbenchHomeScreen::BuildCompactLayout(lv_obj_t* root) {
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(root, 16, LV_PART_MAIN);
    if (theme_.GetStatusBarStyle() == core::StatusBarStyle::Transparent ||
        theme_.GetStatusBarStyle() == core::StatusBarStyle::Glass) {
        lv_obj_set_style_pad_top(root, 38, LV_PART_MAIN);
    }
    lv_obj_set_style_pad_row(root, 12, LV_PART_MAIN);

    lv_obj_t* hdr = MakeFlexColumn(root, 2, LV_FLEX_ALIGN_START);
    lv_obj_set_size(hdr, LV_PCT(100), LV_SIZE_CONTENT);
    headerTitleLabel_ = lv_label_create(hdr);
    lv_label_set_text(headerTitleLabel_, "Modern Player");
    lv_obj_add_style(headerTitleLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(headerTitleLabel_, theme_.ScaleFont(&lv_font_montserrat_20),
                               LV_PART_MAIN);
    headerSubLabel_ = lv_label_create(hdr);
    lv_obj_add_style(headerSubLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(headerSubLabel_, theme_.ScaleFont(&lv_font_montserrat_12),
                               LV_PART_MAIN);

    lv_obj_t* menuCol = MakeFlexColumn(root, 10, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_width(menuCol, LV_PCT(100));
    lv_obj_set_flex_grow(menuCol, 1);

    if (registry_ != nullptr) {
        BuildDynamicAppTiles(menuCol, /*rowCards=*/true, /*compact=*/false);
        const HomeSlotPlan plan = HomeSlotPlan::ForLayout(core::LayoutClass::Compact);
        MountDynamicSlot(root, plan.slots[0], 56, 0, false, /*pillRadius=*/true);
        return;
    }

    AddGlassMenuRow(menuCol, LV_SYMBOL_AUDIO, kMusicBadgeHex, "Music", MusicSubtitle(),
                    kActionMusic, musicSubLabel_);
    AddGlassMenuRow(menuCol, "", kWorkoutBadgeHex, "Workout", WorkoutSubtitle(),
                    kActionWorkout, workoutSubLabel_, static_cast<int>(MediaIcon::Dumbbell));
    AddGlassMenuRow(menuCol, LV_SYMBOL_SETTINGS, kSettingsBadgeHex, "Settings", SettingsSubtitle(),
                    kActionSettings, settingsSubLabel_);

    if (musicState_.sdAvailable) {
        BuildGlassMiniDock(root, 34, /*compact=*/true);
    } else {
        BuildOfflineCard(root, /*wideStyle=*/false, /*compactFont=*/true);
    }
}

// 480x320 Standard Landscape: Direction B Liquid Glass Media + bottom PillWide slot
void WorkbenchHomeScreen::BuildStandardLayout(lv_obj_t* root) {
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(root, 18, LV_PART_MAIN);
    if (theme_.GetStatusBarStyle() == core::StatusBarStyle::Transparent ||
        theme_.GetStatusBarStyle() == core::StatusBarStyle::Glass) {
        lv_obj_set_style_pad_top(root, 40, LV_PART_MAIN);
    }
    lv_obj_set_style_pad_row(root, 14, LV_PART_MAIN);

    lv_obj_t* hdr = MakeFlexColumn(root, 2, LV_FLEX_ALIGN_START);
    lv_obj_set_size(hdr, LV_PCT(100), LV_SIZE_CONTENT);
    headerTitleLabel_ = lv_label_create(hdr);
    lv_label_set_text(headerTitleLabel_, "Modern Player");
    lv_obj_add_style(headerTitleLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(headerTitleLabel_, theme_.ScaleFont(&lv_font_montserrat_20),
                               LV_PART_MAIN);
    headerSubLabel_ = lv_label_create(hdr);
    lv_obj_add_style(headerSubLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(headerSubLabel_, theme_.ScaleFont(&lv_font_montserrat_12),
                               LV_PART_MAIN);

    lv_obj_t* tiles = lv_obj_create(root);
    lv_obj_set_width(tiles, LV_PCT(100));
    lv_obj_set_flex_grow(tiles, 1);
    lv_obj_set_height(tiles, 0);
    lv_obj_set_style_bg_opa(tiles, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(tiles, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(tiles, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_column(tiles, 12, LV_PART_MAIN);
    lv_obj_set_flex_flow(tiles, LV_FLEX_FLOW_ROW);
    lv_obj_set_scrollable(tiles, false);

    if (registry_ != nullptr) {
        BuildDynamicAppTiles(tiles, /*rowCards=*/false, /*compact=*/false);
        const HomeSlotPlan plan = HomeSlotPlan::ForLayout(core::LayoutClass::Standard);
        MountDynamicSlot(root, plan.slots[0], 56, 0, false, /*pillRadius=*/true);
        return;
    }

    AddGlassAppTile(tiles, LV_SYMBOL_AUDIO, kMusicBadgeHex, "Music", MusicSubtitle(), kActionMusic,
                    musicSubLabel_, /*compact=*/false);
    AddGlassAppTile(tiles, "", kWorkoutBadgeHex, "Workout", WorkoutSubtitle(),
                    kActionWorkout, workoutSubLabel_, /*compact=*/false,
                    static_cast<int>(MediaIcon::Dumbbell));
    AddGlassAppTile(tiles, LV_SYMBOL_SETTINGS, kSettingsBadgeHex, "Settings", SettingsSubtitle(),
                    kActionSettings, settingsSubLabel_, /*compact=*/false);

    if (musicState_.sdAvailable) {
        BuildGlassMiniDock(root, 38, /*compact=*/false);
    } else {
        BuildOfflineCard(root, /*wideStyle=*/false, /*compactFont=*/false);
    }
}

// 800x480 Wide Dashboard: Left stacked nav + 2 PillSmall slots, Right WidgetLarge Hero slot
void WorkbenchHomeScreen::BuildWideLayout(lv_obj_t* root) {
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(root, 24, LV_PART_MAIN);
    if (theme_.GetStatusBarStyle() == core::StatusBarStyle::Transparent ||
        theme_.GetStatusBarStyle() == core::StatusBarStyle::Glass) {
        lv_obj_set_style_pad_top(root, 46, LV_PART_MAIN);
    }
    lv_obj_set_style_pad_column(root, 22, LV_PART_MAIN);

    lv_obj_t* leftCol = MakeFlexColumn(root, 14, LV_FLEX_ALIGN_SPACE_BETWEEN);
    lv_obj_set_size(leftCol, 0, LV_PCT(100));
    lv_obj_set_flex_grow(leftCol, 1);

    lv_obj_t* hdr = MakeFlexColumn(leftCol, 3, LV_FLEX_ALIGN_START);
    lv_obj_set_size(hdr, LV_PCT(100), LV_SIZE_CONTENT);
    headerTitleLabel_ = lv_label_create(hdr);
    lv_label_set_text(headerTitleLabel_, "Modern Player");
    lv_obj_add_style(headerTitleLabel_, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(headerTitleLabel_, theme_.ScaleFont(&lv_font_montserrat_24),
                               LV_PART_MAIN);
    headerSubLabel_ = lv_label_create(hdr);
    lv_obj_add_style(headerSubLabel_, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(headerSubLabel_, theme_.ScaleFont(&lv_font_montserrat_12),
                               LV_PART_MAIN);

    lv_obj_t* menuCol = MakeFlexColumn(leftCol, 10, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_width(menuCol, LV_PCT(100));
    lv_obj_set_flex_grow(menuCol, 1);
    lv_obj_set_style_pad_all(menuCol, 1, LV_PART_MAIN);

    if (registry_ != nullptr) {
        BuildDynamicAppTiles(menuCol, /*rowCards=*/true, /*compact=*/false);
        lv_obj_t* infoRow = lv_obj_create(leftCol);
        lv_obj_set_size(infoRow, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(infoRow, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(infoRow, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(infoRow, 1, LV_PART_MAIN);
        lv_obj_set_style_pad_column(infoRow, 12, LV_PART_MAIN);
        lv_obj_set_flex_flow(infoRow, LV_FLEX_FLOW_ROW);
        lv_obj_set_scrollable(infoRow, false);

        const HomeSlotPlan plan = HomeSlotPlan::ForLayout(core::LayoutClass::Wide);
        MountDynamicSlot(infoRow, plan.slots[0], 46, 0, true, /*pillRadius=*/false);
        MountDynamicSlot(infoRow, plan.slots[1], 46, 0, true, /*pillRadius=*/false);
        MountDynamicSlot(root, plan.slots[2], LV_PCT(100), 300, false, /*pillRadius=*/false);
        return;
    }

    AddGlassMenuRow(menuCol, LV_SYMBOL_AUDIO, kMusicBadgeHex, "Music", MusicSubtitle(),
                    kActionMusic, musicSubLabel_);
    AddGlassMenuRow(menuCol, "", kWorkoutBadgeHex, "Workout", WorkoutSubtitle(),
                    kActionWorkout, workoutSubLabel_, static_cast<int>(MediaIcon::Dumbbell));
    AddGlassMenuRow(menuCol, LV_SYMBOL_SETTINGS, kSettingsBadgeHex, "Settings", SettingsSubtitle(),
                    kActionSettings, settingsSubLabel_);

    lv_obj_t* infoRow = lv_obj_create(leftCol);
    lv_obj_set_size(infoRow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(infoRow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(infoRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(infoRow, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_column(infoRow, 12, LV_PART_MAIN);
    lv_obj_set_flex_flow(infoRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_scrollable(infoRow, false);

    auto makePill = [this, infoRow](const char* heading, lv_obj_t*& outValue) {
        lv_obj_t* card = lv_obj_create(infoRow);
        lv_obj_add_style(card, theme_.CardSm(), LV_PART_MAIN);
        lv_obj_set_height(card, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(card, 1);
        lv_obj_set_style_radius(card, 12, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(card, 12, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(card, 8, LV_PART_MAIN);
        lv_obj_set_style_clip_corner(card, true, LV_PART_MAIN);
        lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(card, false);

        lv_obj_t* h = lv_label_create(card);
        lv_label_set_text(h, heading);
        lv_obj_add_style(h, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(h, theme_.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);

        outValue = lv_label_create(card);
        lv_obj_add_style(outValue, theme_.LabelPrimary(), LV_PART_MAIN);
        lv_obj_set_style_text_font(outValue, theme_.ScaleFont(&lv_font_montserrat_12),
                                   LV_PART_MAIN);
        gaussianTargets_.push_back(card);
    };
    makePill("WORKOUT", wideWorkoutLabel_);
    makePill("STORAGE", wideStorageLabel_);

    if (musicState_.sdAvailable) {
        BuildWideNowPlayingHero(root);
    } else {
        lv_obj_t* offCol = MakeFlexColumn(root, 0, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(offCol, 300, LV_PCT(100));
        BuildOfflineCard(offCol, /*wideStyle=*/true, /*compactFont=*/false);
    }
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

void WorkbenchHomeScreen::ClearGaussianBlurPatches() {
    for (lv_obj_t* img : blurImgs_) {
        if (img != nullptr && lv_is_initialized()) {
            lv_obj_delete(img);
        }
    }
    blurImgs_.clear();
    blurPatches_.clear();
}

void WorkbenchHomeScreen::ApplyGaussianBlurPatches() {
    ClearGaussianBlurPatches();
    if (!wallpaper_ || !wallpaper_->valid || wallpaperImg_ == nullptr || root_ == nullptr) {
        return;
    }
    lv_obj_update_layout(root_);
    lv_area_t wpArea{};
    lv_obj_get_coords(wallpaperImg_, &wpArea);
    lv_area_t rootArea{};
    lv_obj_get_coords(root_, &rootArea);
    const int32_t rootPadL = lv_obj_get_style_pad_left(root_, LV_PART_MAIN);
    const int32_t rootPadT = lv_obj_get_style_pad_top(root_, LV_PART_MAIN);

    const uint32_t tintHex = theme_.IsLightMode() ? 0xFFFFFFU : 0x0E1422U;
    const uint8_t tintOpa = theme_.IsLightMode() ? 120U : 48U;

    for (lv_obj_t* target : gaussianTargets_) {
        if (target == nullptr) {
            continue;
        }
        lv_area_t ta{};
        lv_obj_get_coords(target, &ta);
        const int32_t rw = ta.x2 - ta.x1 + 1;
        const int32_t rh = ta.y2 - ta.y1 + 1;
        if (rw <= 2 || rh <= 2) {
            continue;
        }
        DecodedCover patch;
        if (!BlurRgb565RegionGaussian(wallpaper_->decoded.rgb565_pixels.data(),
                                      wallpaper_->decoded.width, wallpaper_->decoded.height,
                                      ta.x1 - wpArea.x1, ta.y1 - wpArea.y1,
                                      static_cast<uint16_t>(rw), static_cast<uint16_t>(rh),
                                      /*radius=*/9, tintHex, tintOpa, patch)) {
            continue;
        }
        auto storage = std::make_unique<CoverStorage>();
        storage->Assign(std::move(patch));

        // Mount each Gaussian blur patch as a sibling layer directly beneath the card (above
        // wallpaperImg_ at Z=0) so LVGL never clips or obscures the card's border/focus ring!
        lv_obj_t* img = lv_image_create(root_);
        lv_obj_set_ignore_layout(img, true);
        lv_obj_set_pos(img, (ta.x1 - rootArea.x1) - rootPadL, (ta.y1 - rootArea.y1) - rootPadT);
        lv_obj_set_size(img, storage->decoded.width, storage->decoded.height);
        lv_obj_set_style_radius(img, lv_obj_get_style_radius(target, LV_PART_MAIN), LV_PART_MAIN);
        lv_obj_set_style_clip_corner(img, true, LV_PART_MAIN);
        lv_obj_set_clickable(img, false);
        lv_image_set_src(img, &storage->dsc);
        lv_obj_move_to_index(img, 1);

        blurPatches_.push_back(std::move(storage));
        blurImgs_.push_back(img);
    }
}

void WorkbenchHomeScreen::ClearWallpaper() {
    ClearGaussianBlurPatches();
    if (wallpaperImg_ != nullptr && lv_is_initialized()) {
        lv_obj_delete(wallpaperImg_);
    }
    wallpaperImg_ = nullptr;
    if (wallpaper_) {
        wallpaper_->Clear();
    }
}

void WorkbenchHomeScreen::UpdateWallpaper() {
    if (root_ == nullptr) {
        return;
    }
    const core::HomeWallpaper wp = settingsState_.homeWallpaper;
    const core::SurfaceStyle surf = settingsState_.surfaceStyle;
    const bool light = theme_.IsLightMode();
    const bool floatBar = (theme_.GetStatusBarStyle() == core::StatusBarStyle::Transparent ||
                           theme_.GetStatusBarStyle() == core::StatusBarStyle::Glass);
    const uint16_t barH =
        floatBar ? 0U : ((profile_.layoutClass == core::LayoutClass::Qvga) ? 20U : 26U);
    const uint16_t targetW = profile_.width;
    const uint16_t targetH =
        (profile_.height > barH) ? static_cast<uint16_t>(profile_.height - barH) : profile_.height;
    if (wallpaperAttempted_ && wp == lastWallpaper_ && surf == lastSurfaceStyle_ &&
        light == lastLightMode_ && targetW == lastWallpaperW_ && targetH == lastWallpaperH_) {
        return;
    }
    ClearWallpaper();
    lastWallpaper_ = wp;
    lastSurfaceStyle_ = surf;
    lastLightMode_ = light;
    lastWallpaperW_ = targetW;
    lastWallpaperH_ = targetH;
    wallpaperAttempted_ = true;
    wallpaperLoaded_ = false;

    if (wp == core::HomeWallpaper::None || targetW == 0U || targetH == 0U) {
        return;
    }
    const uint8_t* rawPtr = nullptr;
    std::size_t rawSize = 0U;
    std::vector<uint8_t> customBytes;
    if (wp == core::HomeWallpaper::CustomSd) {
        if (!callbacks_.onLoadCustomWallpaper || !callbacks_.onLoadCustomWallpaper(customBytes) ||
            customBytes.empty()) {
            return;
        }
        rawPtr = customBytes.data();
        rawSize = customBytes.size();
    } else if (!GetBuiltinWallpaperJpeg(wp, rawPtr, rawSize)) {
        return;
    }

    // Standard Glass keeps the one-time pre-blurred SD backdrop; Experimental Gaussian keeps
    // the wallpaper crisp and runs true separable Gaussian blur ONLY behind each glass card!
    const uint8_t blurRadius =
        (wp == core::HomeWallpaper::CustomSd && surf == core::SurfaceStyle::Glass) ? 6U : 0U;
    DecodedCover decoded;
    if (!DecodeCoverAspectFillRgb565(rawPtr, rawSize, targetW, targetH, decoded, blurRadius)) {
        return;
    }
    wallpaper_->Assign(std::move(decoded));
    wallpaperLoaded_ = true;

    const int32_t pad = lv_obj_get_style_pad_left(root_, LV_PART_MAIN);
    const int32_t padTop = lv_obj_get_style_pad_top(root_, LV_PART_MAIN);
    wallpaperImg_ = lv_image_create(root_);
    lv_obj_set_ignore_layout(wallpaperImg_, true);
    lv_obj_set_pos(wallpaperImg_, -pad, -padTop);
    lv_obj_set_size(wallpaperImg_, wallpaper_->decoded.width, wallpaper_->decoded.height);
    lv_obj_set_clickable(wallpaperImg_, false);
    lv_image_set_src(wallpaperImg_, &wallpaper_->dsc);
    lv_obj_move_background(wallpaperImg_);

    // Subtle top gradient scrim guarantees white header readability on bright custom SD photos.
    if (wp == core::HomeWallpaper::CustomSd) {
        lv_obj_t* topScrim = lv_obj_create(root_);
        lv_obj_set_ignore_layout(topScrim, true);
        lv_obj_set_pos(topScrim, -pad, -padTop);
        lv_obj_set_size(topScrim, wallpaper_->decoded.width,
                        std::min<int32_t>(wallpaper_->decoded.height,
                                          profile_.layoutClass == core::LayoutClass::Qvga ? 76 : 112));
        lv_obj_set_style_border_width(topScrim, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(topScrim, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_color(topScrim, lv_color_hex(0x05070EU), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_color(topScrim, lv_color_hex(0x05070EU), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_dir(topScrim, LV_GRAD_DIR_VER, LV_PART_MAIN);
        lv_obj_set_style_bg_main_opa(topScrim, 148U, LV_PART_MAIN);
        lv_obj_set_style_bg_grad_opa(topScrim, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_clickable(topScrim, false);
        lv_obj_set_scrollable(topScrim, false);
        lv_obj_move_to_index(topScrim, 1);
    }

    if (surf == core::SurfaceStyle::Gaussian) {
        ApplyGaussianBlurPatches();
    }
}

void WorkbenchHomeScreen::ClearCoverArtwork() {
    if (artImg_ != nullptr && lv_is_initialized()) {
        lv_obj_delete(artImg_);
    }
    artImg_ = nullptr;
    if (artPlaceholder_ != nullptr && lv_is_initialized()) {
        lv_obj_set_hidden(artPlaceholder_, false);
    }
    if (cover_) {
        cover_->Clear();
    }
}

void WorkbenchHomeScreen::UpdateCoverArtwork() {
    if (artBox_ == nullptr || artSizePx_ == 0U) {
        return;
    }
    if (!musicState_.HasAnyTracks() || !musicState_.sdAvailable) {
        if (artAttempted_ || lastTrackId_ != 0U) {
            lastTrackId_ = 0U;
            artAttempted_ = false;
            ClearCoverArtwork();
        }
        return;
    }
    const TrackInfo& track = musicState_.CurrentTrack();
    if (track.id == lastTrackId_ && artAttempted_) {
        return;
    }
    ClearCoverArtwork();
    lastTrackId_ = track.id;
    artAttempted_ = true;

    if (musicPresenter_ == nullptr) {
        return;
    }
    std::vector<uint8_t> rawBytes;
    std::string sidecarPath;
    if (!musicPresenter_->LoadTrackCover(track, rawBytes, sidecarPath) || rawBytes.empty()) {
        return;
    }
    DecodedCover decoded;
    if (!DecodeCoverAspectFillRgb565(rawBytes.data(), rawBytes.size(), artSizePx_, artSizePx_,
                                     decoded)) {
        return;
    }
    cover_->Assign(std::move(decoded));

    artImg_ = lv_image_create(artBox_);
    lv_obj_set_size(artImg_, cover_->decoded.width, cover_->decoded.height);
    lv_obj_center(artImg_);
    lv_image_set_src(artImg_, &cover_->dsc);
    if (artBadge_ != nullptr) {
        lv_obj_move_foreground(artBadge_);
    }
    if (artPlaceholder_ != nullptr) {
        lv_obj_set_hidden(artPlaceholder_, true);
    }
}

}  // namespace player::presentation
