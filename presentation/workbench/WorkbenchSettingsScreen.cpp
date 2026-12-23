#include "workbench/WorkbenchSettingsScreen.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchScrollHelper.hpp"

namespace player::presentation {
namespace {

enum SettingsActionId {
    kActBrightStep = 1,
    kActVolStep = 2,
    kActSleepTimeout = 3,
    kActSleepNow = 4,
    kActSetAccent = 5,
    kActToggleGif = 6,
    kActRebuildCache = 7,
    kActToggleUiStyle = 8,
    kActExportLogs = 9,
    kActCycleLogLevel = 10,
    kActClearCache = 11,
    kActClearLogs = 12,
    kActCycleWallpaper = 13,
    kActToggleSurface = 14,
    kActMusicSeekStep = 15,
    kActMusicAutoPlay = 16,
    kActWorkoutRest = 17,
    kActWorkoutUnit = 18,
    kActWorkoutExportFmt = 19,
    kActToggleColorMode = 20,
    kActCyclePlayerLayout = 21,
    kActToggleExpGaussian = 22,
    kActToggleClock24h = 23,
    kActCycleTimezone = 24,
    kActStepClockOffset = 25,
    kActToggleLargeText = 26,
    kActToggleRotation = 27,
    kActToggleStatusBatPct = 28,
    kActToggleStatusSd = 29,
    kActToggleStatusVol = 30,
    kActCycleVolCap = 31,
    kActCycleVolStep = 32,
    kActCycleEq = 33,
    kActStepBalance = 34,
    kActToggleMono = 35,
    kActCycleKeyClick = 36,
    kActToggleBatSaver = 37,
    kActToggleKeepAwakeChg = 38,
    kActCycleSleepTimer = 39,
    kActCycleAutoPowerOff = 40,
    kActCycleLongPress = 41,
    kActTogglePocketLock = 42,
    kActCycleStartup = 43,
    kActToggleLogAutoPrune = 44,
    kActTogglePauseUnplug = 45,
    kActCycleCrossfade = 46,
    kActResetSettings = 47,
    kActFactoryReset = 48,
    kActToggleExpListThumbs = 49,
};

struct CategoryBadgeSpec {
    const char* symbol;   // Used only if useVector == false.
    MediaIcon vectorIcon;
    bool useVector;
    uint32_t bgHex;
};

CategoryBadgeSpec BadgeForCategory(std::size_t index, std::size_t deviceCount) {
    if (index == deviceCount) {
        return {nullptr, MediaIcon::MusicNote, true, 0xFF453AU};  // Music
    }
    if (index == deviceCount + 1U) {
        return {nullptr, MediaIcon::Heartbeat, true, 0x30D158U};  // Workout
    }
    if (index >= deviceCount + 2U) {
        return {nullptr, MediaIcon::Terminal, true, 0xFF9F0AU};  // Developer
    }
    static constexpr CategoryBadgeSpec kDeviceBadges[6] = {
        {nullptr, MediaIcon::Sun, true, 0x0A84FFU},                    // Display
        {LV_SYMBOL_BATTERY_3, MediaIcon::MusicNote, false, 0x32D74BU}, // Power
        {LV_SYMBOL_VOLUME_MAX, MediaIcon::MusicNote, false, 0xFF375FU},// Audio
        {nullptr, MediaIcon::Palette, true, 0xBF5AF2U},                // Appearance
        {LV_SYMBOL_SD_CARD, MediaIcon::MusicNote, false, 0x8E8E93U},   // Storage
        {nullptr, MediaIcon::InfoCircle, true, 0x636366U},             // Device Info
    };
    return kDeviceBadges[index % 6U];
}

struct SettingsBinding {
    WorkbenchSettingsScreen* screen = nullptr;
    int action = 0;
    int value = 0;
    bool isCategory = false;
};

void SettingsClickCb(lv_event_t* e) {
    const lv_event_code_t code = lv_event_get_code(e);
    auto* b = static_cast<SettingsBinding*>(lv_event_get_user_data(e));
    if (b == nullptr || b->screen == nullptr) {
        return;
    }
    if (code == LV_EVENT_FOCUSED && b->isCategory) {
        b->screen->PreviewCategory(static_cast<std::size_t>(b->value));
        return;
    }
    if (code != LV_EVENT_CLICKED) {
        return;
    }
    if (b->isCategory) {
        b->screen->SelectCategory(static_cast<std::size_t>(b->value));
        return;
    }
    b->screen->HandleAction(b->action, b->value);
}

void SettingsDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<SettingsBinding*>(lv_event_get_user_data(e));
}

void AttachClick(lv_obj_t* obj, WorkbenchSettingsScreen* screen, int action, int value,
                 bool isCategory = false) {
    auto* b = new SettingsBinding{screen, action, value, isCategory};
    lv_obj_add_event_cb(obj, &SettingsClickCb, LV_EVENT_CLICKED, b);
    if (isCategory) {
        lv_obj_add_event_cb(obj, &SettingsClickCb, LV_EVENT_FOCUSED, b);
    }
    lv_obj_add_event_cb(obj, &SettingsDeleteCb, LV_EVENT_DELETE, b);
}

lv_obj_t* MakeRow(lv_obj_t* parent, int32_t colGap) {
    lv_obj_t* row = lv_obj_create(parent);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(row, colGap, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(row, false);
    return row;
}

std::string MakePercentText(uint8_t val) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(val));
    return buf;
}

}  // namespace

WorkbenchSettingsScreen::WorkbenchSettingsScreen(
    const core::App& app, WorkbenchTheme& theme, SettingsViewState& settings,
    MusicViewState& musicState, SettingsPresenter& presenter, MusicPresenter* musicPresenter,
    WorkbenchToast* toast, std::function<void()> onRebuildCache,
    std::function<void()> onExportLogs, std::function<void()> onClearCache,
    std::function<void()> onClearLogs)
    : app_(app),
      theme_(theme),
      settings_(settings),
      musicState_(musicState),
      presenter_(presenter),
      musicPresenter_(musicPresenter),
      toast_(toast),
      onRebuildCache_(std::move(onRebuildCache)),
      onExportLogs_(std::move(onExportLogs)),
      onClearCache_(std::move(onClearCache)),
      onClearLogs_(std::move(onClearLogs)) {}

WorkbenchSettingsScreen::~WorkbenchSettingsScreen() {
    DestroyView();
}

std::size_t WorkbenchSettingsScreen::ActiveCategoryCount() const {
    // 6 device categories + Music + Workout + optional Developer category.
    return SettingsViewState::AllCategories().size() + 2U +
           (settings_.showDeveloperCategory ? 1U : 0U);
}

void WorkbenchSettingsScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    profile_ = profile;
    presenter_.RefreshLiveTelemetry();
    settings_.volumePercent = app_.State().volumePercent;
    settings_.displayOn = app_.State().displayOn;
    lastVolume_ = settings_.volumePercent;
    confirmFactoryReset_ = false;
    inDetailFocus_ = false;
    isBuilt_ = false;
    suppressPreview_ = false;
    pendingModeSwitch_ = false;
    pendingPreview_ = false;
    pendingDetailRebuild_ = false;
    lastTelemetryKey_.clear();
    lastSaveToast_ = settings_.saveToast;
    catBtns_.clear();
    detailFocusables_.clear();
    live_ = LiveLabels{};

    if (selectedCat_ >= ActiveCategoryCount()) {
        selectedCat_ = 0;
    }

    lv_obj_add_style(root, theme_.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    const bool isCompact = (profile.layoutClass == core::LayoutClass::Compact);
    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    const bool isWide = (profile.layoutClass == core::LayoutClass::Wide);
    const int32_t pad = isCompact ? 10 : (isQvga ? 6 : 12);

    lv_obj_set_style_pad_all(root, pad, LV_PART_MAIN);
    if (isCompact) {
        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(root, 8, LV_PART_MAIN);

        // Single-row horizontal scrollable pill strip (avoids eating 38% vertical height).
        catHost_ = lv_obj_create(root);
        lv_obj_set_size(catHost_, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(catHost_, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(catHost_, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(catHost_, 1, LV_PART_MAIN);
        lv_obj_set_style_pad_bottom(catHost_, 5, LV_PART_MAIN);
        lv_obj_set_style_pad_column(catHost_, 6, LV_PART_MAIN);
        lv_obj_set_flex_flow(catHost_, LV_FLEX_FLOW_ROW);
        lv_obj_set_scroll_dir(catHost_, LV_DIR_HOR);
        EnableAutoFadeScrollbar(catHost_, theme_.IsLightMode());
    } else {
        lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(root, pad, LV_PART_MAIN);

        const int32_t sideW = isQvga ? 98 : (isWide ? 196 : 146);
        catHost_ = lv_obj_create(root);
        lv_obj_set_size(catHost_, sideW, LV_PCT(100));
        lv_obj_set_style_bg_opa(catHost_, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(catHost_, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(catHost_, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_right(catHost_, 4, LV_PART_MAIN);
        lv_obj_set_style_pad_row(catHost_, 5, LV_PART_MAIN);
        lv_obj_set_flex_flow(catHost_, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scroll_dir(catHost_, LV_DIR_VER);
        EnableAutoFadeScrollbar(catHost_, theme_.IsLightMode());
    }

    detailHost_ = lv_obj_create(root);
    if (isCompact) {
        lv_obj_set_width(detailHost_, LV_PCT(100));
        lv_obj_set_flex_grow(detailHost_, 1);
        lv_obj_set_height(detailHost_, 0);
    } else {
        lv_obj_set_height(detailHost_, LV_PCT(100));
        lv_obj_set_flex_grow(detailHost_, 1);
        lv_obj_set_width(detailHost_, 0);
    }
    lv_obj_set_style_bg_opa(detailHost_, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(detailHost_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(detailHost_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_right(detailHost_, 7, LV_PART_MAIN);
    lv_obj_set_style_pad_row(detailHost_, 8, LV_PART_MAIN);
    lv_obj_set_flex_flow(detailHost_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(detailHost_, LV_DIR_VER);
    EnableAutoFadeScrollbar(detailHost_, theme_.IsLightMode());

    BuildCategories();
    RebuildDetailPane();
    UpdateCategoryStyles();
    SetFocusIndex(savedFocusIndex_);
    isBuilt_ = true;
}

void WorkbenchSettingsScreen::DestroyView() {
    isBuilt_ = false;
    savedFocusIndex_ = FocusIndex();
    catBtns_.clear();
    detailFocusables_.clear();
    catHost_ = nullptr;
    detailHost_ = nullptr;
    brightnessLbl_ = nullptr;
    brightnessBar_ = nullptr;
    volumeLbl_ = nullptr;
    volumeBar_ = nullptr;
    live_ = LiveLabels{};
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t WorkbenchSettingsScreen::FocusIndex() const {
    if (group_ == nullptr) {
        return savedFocusIndex_;
    }
    lv_obj_t* focused = lv_group_get_focused(group_);
    for (std::size_t i = 0; i < catBtns_.size(); ++i) {
        if (catBtns_[i] == focused) {
            return i;
        }
    }
    return selectedCat_;
}

void WorkbenchSettingsScreen::SetFocusIndex(std::size_t index) {
    if (catBtns_.empty()) {
        savedFocusIndex_ = 0;
        return;
    }
    const bool prevSuppress = suppressPreview_;
    suppressPreview_ = true;
    savedFocusIndex_ = std::min(index, catBtns_.size() - 1);
    if (inDetailFocus_) {
        if (!detailFocusables_.empty() && group_ != nullptr) {
            const std::size_t di = std::min(savedDetailFocusIndex_, detailFocusables_.size() - 1);
            lv_group_focus_obj(detailFocusables_[di]);
        }
        suppressPreview_ = prevSuppress;
        return;
    }
    if (group_ != nullptr && catBtns_[savedFocusIndex_] != nullptr) {
        lv_group_focus_obj(catBtns_[savedFocusIndex_]);
    }
    suppressPreview_ = prevSuppress;
}

bool WorkbenchSettingsScreen::HandleBack() {
    if (!inDetailFocus_) {
        return false;
    }
    inDetailFocus_ = false;
    savedDetailFocusIndex_ = 0;
    pendingPreview_ = false;
    pendingModeSwitch_ = true;
    return true;
}

void WorkbenchSettingsScreen::PreviewCategory(std::size_t index) {
    if (!isBuilt_ || inDetailFocus_ || suppressPreview_ || index >= ActiveCategoryCount() ||
        index == selectedCat_) {
        return;
    }
    pendingPreviewIndex_ = index;
    pendingPreview_ = true;
}

void WorkbenchSettingsScreen::OnResize(const core::DisplayProfile& profile) {
    profile_ = profile;
}

void WorkbenchSettingsScreen::SyncFromState() {
    if (detailHost_ == nullptr) {
        return;
    }
    if (pendingPreview_) {
        pendingPreview_ = false;
        if (!inDetailFocus_ && pendingPreviewIndex_ != selectedCat_) {
            selectedCat_ = pendingPreviewIndex_;
            savedFocusIndex_ = selectedCat_;
            UpdateCategoryStyles();
            // Do NOT touch group_ while browsing categories — prevents LVGL from
            // auto-focusing index 0 ("Display") on group rebuild.
            RebuildDetailPane(/*refreshGroup=*/false);
        }
        return;
    }
    if (pendingModeSwitch_) {
        pendingModeSwitch_ = false;
        if (pendingDetailRebuild_) {
            pendingDetailRebuild_ = false;
            RebuildDetailPane(/*refreshGroup=*/false);
        }
        if (inDetailFocus_ && detailFocusables_.empty()) {
            inDetailFocus_ = false;
        }
        SyncGroupObjects();
        UpdateCategoryStyles();
        SetFocusIndex(selectedCat_);
        return;
    }
    if (pendingDetailRebuild_) {
        pendingDetailRebuild_ = false;
        RebuildDetailPane(/*refreshGroup=*/inDetailFocus_);
        UpdateCategoryStyles();
        SetFocusIndex(selectedCat_);
        return;
    }
    const uint8_t curVol = app_.State().volumePercent;
    if (curVol != lastVolume_) {
        lastVolume_ = curVol;
        settings_.volumePercent = curVol;
        if (volumeLbl_ != nullptr) {
            lv_label_set_text(volumeLbl_, MakePercentText(curVol).c_str());
        }
        if (volumeBar_ != nullptr) {
            lv_bar_set_value(volumeBar_, curVol, LV_ANIM_OFF);
        }
    }
    presenter_.RefreshLiveTelemetry();
    const bool toastChanged = (settings_.saveToast != lastSaveToast_);
    if (toastChanged) {
        lastSaveToast_ = settings_.saveToast;
        CaptureDetailFocusIndex();
        RebuildDetailPane(/*refreshGroup=*/inDetailFocus_);
        if (inDetailFocus_) {
            SetFocusIndex(selectedCat_);
        }
        return;
    }
    const std::string key = settings_.internalUsageText + "|" + settings_.sdUsageText + "|" +
                            settings_.sdStatusText + "|" + settings_.settingsLoadStatus + "|" +
                            settings_.cpuRenderText + "|" + settings_.processRamText + "|" +
                            settings_.hostRamText + "|" + settings_.processCpuText + "|" +
                            settings_.gpuUsageText;
    if (key == lastTelemetryKey_) {
        return;
    }
    lastTelemetryKey_ = key;
    // Update telemetry values in-place so live polling never tears down buttons or resets focus.
    RefreshLiveLabelsInPlace();
}

void WorkbenchSettingsScreen::AddSectionHeader(const char* label) {
    if (profile_.layoutClass == core::LayoutClass::Compact) {
        return;
    }
    lv_obj_t* hdr = lv_label_create(catHost_);
    lv_label_set_text(hdr, label);
    lv_obj_add_style(hdr, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(hdr, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_pad_left(hdr, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_top(hdr, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(hdr, 1, LV_PART_MAIN);
}

void WorkbenchSettingsScreen::BuildCategories() {
    const auto& cats = SettingsViewState::AllCategories();
    const std::size_t deviceCount = cats.size();
    const std::size_t total = ActiveCategoryCount();
    const bool isCompact = (profile_.layoutClass == core::LayoutClass::Compact);
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);

    for (std::size_t i = 0; i < total; ++i) {
        if (i == 0U) {
            AddSectionHeader("DEVICE");
        } else if (i == deviceCount) {
            AddSectionHeader("APPS");
        } else if (i == deviceCount + 2U) {
            AddSectionHeader("DEV");
        }

        lv_obj_t* btn = lv_button_create(catHost_);
        lv_obj_add_style(btn, theme_.ContentRow(), LV_PART_MAIN);
        theme_.ApplyFocusable(btn);
        lv_obj_set_size(btn, isCompact ? LV_SIZE_CONTENT : LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_pad_hor(btn, isCompact ? 7 : (isQvga ? 6 : 8), LV_PART_MAIN);
        lv_obj_set_style_pad_ver(btn, isCompact ? 5 : (isQvga ? 5 : 6), LV_PART_MAIN);
        lv_obj_set_style_pad_column(btn, isQvga ? 5 : 7, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
        lv_obj_set_scroll_on_focus(btn, true);
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        const CategoryBadgeSpec badgeSpec = BadgeForCategory(i, deviceCount);
        const int32_t badgeSz = isQvga ? 16 : 19;
        lv_obj_t* badge = lv_obj_create(btn);
        lv_obj_set_size(badge, badgeSz, badgeSz);
        lv_obj_set_style_radius(badge, isQvga ? 4 : 5, LV_PART_MAIN);
        lv_obj_set_style_bg_color(badge, lv_color_hex(badgeSpec.bgHex), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(badge, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(badge, 0, LV_PART_MAIN);
        lv_obj_set_scrollable(badge, false);
        lv_obj_set_clickable(badge, false);
        if (badgeSpec.useVector) {
            lv_obj_t* sym =
                CreateMediaIcon(badge, badgeSpec.vectorIcon, 0xFFFFFFU, isQvga ? 11 : 13);
            lv_obj_center(sym);
        } else {
            lv_obj_t* sym = lv_label_create(badge);
            lv_label_set_text(sym, badgeSpec.symbol);
            lv_obj_set_style_text_color(sym, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
            lv_obj_set_style_text_font(sym, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_center(sym);
        }

        const char* title = "Display";
        if (i < deviceCount) {
            title = isQvga ? SettingsViewState::ShortCategoryTitle(cats[i])
                           : SettingsViewState::CategoryTitle(cats[i]);
        } else if (i == deviceCount) {
            title = "Music";
        } else if (i == deviceCount + 1U) {
            title = "Workout";
        } else {
            title = isQvga ? "Dev" : "Developer";
        }
        lv_obj_t* lbl = lv_label_create(btn);
        lv_label_set_text(lbl, title);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, LV_PART_MAIN);
        if (!isCompact) {
            lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
            lv_obj_set_flex_grow(lbl, 1);
            lv_obj_set_height(lbl, lv_font_get_line_height(&lv_font_montserrat_12));
        }

        AttachClick(btn, this, 0, static_cast<int>(i), /*isCategory=*/true);
        catBtns_.push_back(btn);
    }
}

void WorkbenchSettingsScreen::UpdateCategoryStyles() {
    for (std::size_t i = 0; i < catBtns_.size(); ++i) {
        lv_obj_t* btn = catBtns_[i];
        const bool active = (i == selectedCat_);
        lv_obj_set_style_bg_color(
            btn,
            lv_color_hex(active ? theme_.AccentSoftHex()
                                : (theme_.IsLightMode() ? 0xFFFFFFU : 0x141822U)),
            LV_PART_MAIN);
        lv_obj_set_style_border_color(
            btn, lv_color_hex(active ? theme_.AccentHex() : theme_.BorderHex()),
            LV_PART_MAIN);
        lv_obj_set_style_border_opa(btn, active ? LV_OPA_COVER : theme_.BorderOpa(),
                                    LV_PART_MAIN);
        lv_obj_t* lbl = lv_obj_get_child(btn, 1);
        if (lbl != nullptr) {
            lv_obj_set_style_text_color(
                lbl, lv_color_hex(active ? theme_.AccentTextHex() : theme_.TextHex()),
                LV_PART_MAIN);
        }
    }
}

void WorkbenchSettingsScreen::SyncGroupObjects() {
    const bool prevSuppress = suppressPreview_;
    suppressPreview_ = true;
    lv_group_remove_all_objs(group_);
    if (inDetailFocus_ && !detailFocusables_.empty()) {
        for (lv_obj_t* b : detailFocusables_) {
            lv_group_add_obj(group_, b);
        }
        suppressPreview_ = prevSuppress;
        return;
    }
    inDetailFocus_ = false;
    for (lv_obj_t* b : catBtns_) {
        lv_group_add_obj(group_, b);
    }
    suppressPreview_ = prevSuppress;
}

void WorkbenchSettingsScreen::SelectCategory(std::size_t index) {
    if (index >= ActiveCategoryCount()) {
        return;
    }
    const bool catChanged = (selectedCat_ != index);
    confirmFactoryReset_ = false;
    pendingPreview_ = false;
    selectedCat_ = index;
    savedFocusIndex_ = index;
    if (catChanged) {
        savedDetailFocusIndex_ = 0;
        pendingDetailRebuild_ = true;
    }
    UpdateCategoryStyles();
    // Clicking/pressing Enter on a category locks focus strictly inside that section.
    inDetailFocus_ = !detailFocusables_.empty() || catChanged;
    pendingModeSwitch_ = true;
}

void WorkbenchSettingsScreen::RebuildDetailPane(bool refreshGroup) {
    if (detailHost_ == nullptr) {
        return;
    }
    brightnessLbl_ = nullptr;
    brightnessBar_ = nullptr;
    volumeLbl_ = nullptr;
    volumeBar_ = nullptr;
    live_ = LiveLabels{};
    detailFocusables_.clear();
    lv_obj_clean(detailHost_);

    const auto& cats = SettingsViewState::AllCategories();
    const std::size_t deviceCount = cats.size();
    if (selectedCat_ == deviceCount) {
        BuildMusicSettingsPane();
    } else if (selectedCat_ == deviceCount + 1U) {
        BuildWorkoutSettingsPane();
    } else if (selectedCat_ == deviceCount + 2U) {
        BuildDeveloperPane();
    } else {
        switch (cats[selectedCat_]) {
            case SettingsCategory::Display:
                BuildDisplayPane();
                break;
            case SettingsCategory::Power:
                BuildPowerPane();
                break;
            case SettingsCategory::Audio:
                BuildAudioPane();
                break;
            case SettingsCategory::Appearance:
                BuildAppearancePane();
                break;
            case SettingsCategory::Storage:
                BuildStoragePane();
                break;
            case SettingsCategory::DeviceInfo:
                BuildDeviceInfoPane();
                break;
        }
    }
    AddSaveErrorIfPresent();
    if (refreshGroup) {
        SyncGroupObjects();
    }
}

void WorkbenchSettingsScreen::AddStepperCard(const char* label, uint8_t value, int minusAction,
                                             int plusAction, lv_obj_t*& outValLbl,
                                             lv_obj_t*& outBar) {
    lv_obj_t* card = lv_obj_create(detailHost_);
    lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 9, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(card, false);

    lv_obj_t* top = MakeRow(card, 6);
    lv_obj_t* k = lv_label_create(top);
    lv_label_set_text(k, label);
    lv_obj_add_style(k, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(k, &lv_font_montserrat_12, LV_PART_MAIN);

    outValLbl = lv_label_create(top);
    lv_label_set_text(outValLbl, MakePercentText(value).c_str());
    lv_obj_add_style(outValLbl, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_set_style_text_font(outValLbl, &lv_font_montserrat_12, LV_PART_MAIN);

    lv_obj_t* ctrl = MakeRow(card, 6);
    auto makeStepBtn = [this, ctrl](const char* text, int action, int delta) {
        lv_obj_t* b = lv_button_create(ctrl);
        lv_obj_add_style(b, theme_.ContentRow(), LV_PART_MAIN);
        theme_.ApplyFocusable(b);
        lv_obj_set_style_bg_color(
            b, lv_color_hex(theme_.IsLightMode() ? 0xE8ECF4U : WorkbenchColors::kSurfaceAlt),
            LV_PART_MAIN);
        lv_obj_set_style_pad_hor(b, 9, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(b, 3, LV_PART_MAIN);
        lv_obj_t* l = lv_label_create(b);
        lv_label_set_text(l, text);
        lv_obj_add_style(l, theme_.LabelPrimary(), LV_PART_MAIN);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_12, LV_PART_MAIN);
        AttachClick(b, this, action, delta);
        detailFocusables_.push_back(b);
    };

    makeStepBtn("-", minusAction, minusAction == kActBrightStep ? -10 : -5);

    outBar = lv_bar_create(ctrl);
    lv_obj_set_height(outBar, 6);
    lv_obj_set_flex_grow(outBar, 1);
    lv_obj_add_style(outBar, theme_.ProgressTrack(), LV_PART_MAIN);
    lv_obj_add_style(outBar, theme_.ProgressFill(), LV_PART_INDICATOR);
    lv_bar_set_range(outBar, 0, 100);
    lv_bar_set_value(outBar, value, LV_ANIM_OFF);

    makeStepBtn("+", plusAction, plusAction == kActBrightStep ? 10 : 5);
}

void WorkbenchSettingsScreen::AddSimpleButton(const char* label, int actionId) {
    lv_obj_t* btn = lv_button_create(detailHost_);
    lv_obj_add_style(btn, theme_.ContentRow(), LV_PART_MAIN);
    theme_.ApplyFocusable(btn);
    lv_obj_set_style_bg_color(
        btn, lv_color_hex(theme_.IsLightMode() ? 0xE8ECF4U : WorkbenchColors::kSurfaceAlt),
        LV_PART_MAIN);
    lv_obj_set_size(btn, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(btn, 8, LV_PART_MAIN);
    lv_obj_t* l = lv_label_create(btn);
    lv_label_set_text(l, label);
    lv_obj_add_style(l, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_center(l);
    AttachClick(btn, this, actionId, 0);
    detailFocusables_.push_back(btn);
}

lv_obj_t* WorkbenchSettingsScreen::AddInfoLine(lv_obj_t* parent, const char* key,
                                               const std::string& value) {
    lv_obj_t* row = MakeRow(parent, 6);
    lv_obj_t* k = lv_label_create(row);
    lv_label_set_text(k, key);
    lv_obj_add_style(k, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(k, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);

    lv_obj_t* v = lv_label_create(row);
    lv_label_set_text(v, value.c_str());
    lv_obj_add_style(v, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(v, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);
    lv_label_set_long_mode(v, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(v, 1);
    lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_height(v, lv_font_get_line_height(theme_.ScaleFont(&lv_font_montserrat_12)));
    return v;
}

void WorkbenchSettingsScreen::AddUsageCard(const char* title, const std::string& rightText,
                                           uint32_t used, uint32_t total, uint32_t fillHex,
                                           uint32_t rightHex, const char* footer,
                                           lv_obj_t** outRight, lv_obj_t** outBar,
                                           lv_obj_t** outFooter) {
    lv_obj_t* card = lv_obj_create(detailHost_);
    lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, 5, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(card, false);

    lv_obj_t* top = MakeRow(card, 6);
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    lv_obj_t* k = lv_label_create(top);
    lv_label_set_text(k, title);
    lv_obj_add_style(k, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(k, isQvga ? &lv_font_montserrat_10 : &lv_font_montserrat_12,
                               LV_PART_MAIN);
    lv_obj_set_flex_grow(k, 1);
    lv_label_set_long_mode(k, LV_LABEL_LONG_DOT);
    lv_obj_set_height(k, lv_font_get_line_height(isQvga ? &lv_font_montserrat_10
                                                        : &lv_font_montserrat_12));

    lv_obj_t* r = lv_label_create(top);
    lv_label_set_text(r, rightText.c_str());
    lv_obj_set_style_text_color(r, lv_color_hex(rightHex), LV_PART_MAIN);
    lv_obj_set_style_text_font(r, isQvga ? &lv_font_montserrat_10 : &lv_font_montserrat_12,
                               LV_PART_MAIN);
    if (outRight != nullptr) {
        *outRight = r;
    }

    lv_obj_t* bar = lv_bar_create(card);
    lv_obj_set_size(bar, LV_PCT(100), 6);
    lv_obj_add_style(bar, theme_.ProgressTrack(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(fillHex), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_bar_set_range(bar, 0, static_cast<int32_t>(std::max<uint32_t>(1, total)));
    lv_bar_set_value(bar, static_cast<int32_t>(std::min(used, total)), LV_ANIM_OFF);
    if (outBar != nullptr) {
        *outBar = bar;
    }

    if (footer != nullptr) {
        lv_obj_t* f = lv_label_create(card);
        lv_label_set_text(f, footer);
        lv_obj_add_style(f, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(f, isQvga ? &lv_font_montserrat_10 : &lv_font_montserrat_12,
                                   LV_PART_MAIN);
        lv_label_set_long_mode(f, LV_LABEL_LONG_DOT);
        lv_obj_set_width(f, LV_PCT(100));
        lv_obj_set_height(f, lv_font_get_line_height(isQvga ? &lv_font_montserrat_10
                                                            : &lv_font_montserrat_12));
        if (outFooter != nullptr) {
            *outFooter = f;
        }
    }
}

void WorkbenchSettingsScreen::BuildDisplayPane() {
    AddStepperCard("Brightness", settings_.brightnessPercent, kActBrightStep, kActBrightStep,
                   brightnessLbl_, brightnessBar_);

    lv_obj_t* sleepRow = lv_button_create(detailHost_);
    theme_.ApplyContentRowButton(sleepRow, /*compact=*/true);
    lv_obj_set_size(sleepRow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(sleepRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(sleepRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t* k = lv_label_create(sleepRow);
    lv_label_set_text(k, "Sleep Timeout");
    lv_obj_add_style(k, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(k, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_t* v = lv_label_create(sleepRow);
    lv_label_set_text(v, settings_.SleepTimeoutLabel());
    lv_obj_add_style(v, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_set_style_text_font(v, &lv_font_montserrat_12, LV_PART_MAIN);
    AttachClick(sleepRow, this, kActSleepTimeout, 0);
    detailFocusables_.push_back(sleepRow);

    AddKvActionRow("Time Format", settings_.ClockFormatText(), kActToggleClock24h);
    AddKvActionRow("Timezone", settings_.ClockTimezoneText(), kActCycleTimezone);
    AddKvActionRow("Clock Offset", settings_.ClockManualOffsetText(), kActStepClockOffset);
    AddKvActionRow("Text Size", settings_.largeText ? "Large" : "Normal", kActToggleLargeText);
    AddKvActionRow("Screen Rotation", settings_.screenRotated ? "180\xC2\xB0" : "0\xC2\xB0",
                   kActToggleRotation);
    AddKvActionRow("Status: Battery %", settings_.showStatusBatteryPct ? "ON" : "OFF",
                   kActToggleStatusBatPct);
    AddKvActionRow("Status: SD Icon", settings_.showStatusSd ? "ON" : "OFF", kActToggleStatusSd);
    AddKvActionRow("Status: Volume %", settings_.showStatusVolume ? "ON" : "OFF",
                   kActToggleStatusVol);
    AddSimpleButton("Sleep Display Now", kActSleepNow);
}

void WorkbenchSettingsScreen::BuildPowerPane() {
    AddKvActionRow("Battery Saver (<20%)", settings_.batterySaverEnabled ? "ON" : "OFF",
                   kActToggleBatSaver);
    AddKvActionRow("Keep Awake Charging", settings_.keepAwakeCharging ? "ON" : "OFF",
                   kActToggleKeepAwakeChg);
    AddKvActionRow("Music Sleep Timer", settings_.MusicSleepTimerText(), kActCycleSleepTimer);
    AddKvActionRow("Auto Power-Off", settings_.AutoPowerOffText(), kActCycleAutoPowerOff);
    AddKvActionRow("Long-Press Time", std::to_string(settings_.longPressMs) + " ms",
                   kActCycleLongPress);
    AddKvActionRow("Pocket Key Lock", settings_.pocketKeyLock ? "ON" : "OFF", kActTogglePocketLock);
}

void WorkbenchSettingsScreen::BuildAudioPane() {
    AddStepperCard("Master Volume", settings_.volumePercent, kActVolStep, kActVolStep, volumeLbl_,
                   volumeBar_);
    AddKvActionRow("Max Volume Cap", std::to_string(settings_.maxVolumeCap) + "%", kActCycleVolCap);
    AddKvActionRow("Volume Step", std::to_string(settings_.volumeStep) + "%", kActCycleVolStep);
    AddKvActionRow("EQ Preset", core::ToString(settings_.eqPreset), kActCycleEq);
    AddKvActionRow("L / R Balance", settings_.AudioBalanceText(), kActStepBalance);
    AddKvActionRow("Mono Audio", settings_.monoAudio ? "ON" : "OFF", kActToggleMono);
    AddKvActionRow("Key Click Sound", core::ToString(settings_.keyClickSound), kActCycleKeyClick);

    lv_obj_t* card = lv_obj_create(detailHost_);
    lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 8, LV_PART_MAIN);
    lv_obj_set_scrollable(card, false);
    AddInfoLine(card, "Output Mode", "I2S DAC (Sim PCM)");
}

void WorkbenchSettingsScreen::BuildAppearancePane() {
    AddKvActionRow("Theme", core::ToString(settings_.uiStyle), kActToggleUiStyle);
    AddKvActionRow("Color Mode", settings_.ColorModeText(), kActToggleColorMode);

    lv_obj_t* swatchCard = lv_obj_create(detailHost_);
    lv_obj_add_style(swatchCard, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_size(swatchCard, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(swatchCard, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(swatchCard, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(swatchCard, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(swatchCard, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(swatchCard, false);

    lv_obj_t* title = lv_label_create(swatchCard);
    lv_label_set_text(title, "Theme Accent");
    lv_obj_add_style(title, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_12, LV_PART_MAIN);

    lv_obj_t* wrap = lv_obj_create(swatchCard);
    lv_obj_set_size(wrap, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(wrap, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(wrap, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(wrap, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(wrap, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_column(wrap, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(wrap, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_scrollable(wrap, false);

    for (AccentColor acc : SettingsViewState::AllAccents()) {
        const AccentPalette pal = ThemeTokens::ResolveAccent(acc);
        const bool active = (acc == settings_.accent);
        lv_obj_t* chip = lv_button_create(wrap);
        lv_obj_set_size(chip, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_radius(chip, 6, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(chip, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(chip, 5, LV_PART_MAIN);
        lv_obj_set_style_pad_column(chip, 5, LV_PART_MAIN);
        lv_obj_set_style_border_width(chip, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(
            chip, lv_color_hex(active ? pal.primary : theme_.BorderHex()), LV_PART_MAIN);
        lv_obj_set_style_border_opa(chip, active ? LV_OPA_COVER : theme_.BorderOpa(),
                                    LV_PART_MAIN);
        lv_obj_set_style_bg_color(
            chip,
            lv_color_hex(active ? theme_.AccentSoftHex()
                                : (theme_.IsLightMode() ? 0xE8ECF4U : WorkbenchColors::kSurfaceAlt)),
            LV_PART_MAIN);
        lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(chip, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(chip, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        theme_.ApplyFocusable(chip);

        lv_obj_t* dot = lv_obj_create(chip);
        lv_obj_set_size(dot, 10, 10);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_color(dot, lv_color_hex(pal.primary), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(dot, 0, LV_PART_MAIN);
        lv_obj_set_clickable(dot, false);

        lv_obj_t* lbl = lv_label_create(chip);
        lv_label_set_text(lbl, pal.name);
        lv_obj_add_style(lbl, theme_.LabelPrimary(), LV_PART_MAIN);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, LV_PART_MAIN);

        AttachClick(chip, this, kActSetAccent, static_cast<int>(acc));
        detailFocusables_.push_back(chip);
    }

    lv_obj_t* gifBtn = lv_button_create(detailHost_);
    theme_.ApplyContentRowButton(gifBtn, /*compact=*/true);
    lv_obj_set_size(gifBtn, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(gifBtn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(gifBtn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t* leftCol = lv_obj_create(gifBtn);
    lv_obj_set_size(leftCol, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(leftCol, 1);
    lv_obj_set_style_bg_opa(leftCol, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(leftCol, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(leftCol, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(leftCol, 1, LV_PART_MAIN);
    lv_obj_set_flex_flow(leftCol, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(leftCol, false);
    lv_obj_set_clickable(leftCol, false);

    lv_obj_t* gTitle = lv_label_create(leftCol);
    lv_label_set_text(gTitle, "Animated Artwork (GIF)");
    lv_obj_add_style(gTitle, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(gTitle, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);
    lv_obj_set_width(gTitle, LV_PCT(100));
    lv_label_set_long_mode(gTitle, LV_LABEL_LONG_DOT);
    lv_obj_set_height(gTitle, lv_font_get_line_height(theme_.ScaleFont(&lv_font_montserrat_12)));

    lv_obj_t* gSub = lv_label_create(leftCol);
    lv_label_set_text(gSub, "Turn off to save battery");
    lv_obj_add_style(gSub, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(gSub, theme_.ScaleFont(&lv_font_montserrat_10), LV_PART_MAIN);
    lv_obj_set_width(gSub, LV_PCT(100));
    lv_label_set_long_mode(gSub, LV_LABEL_LONG_DOT);
    lv_obj_set_height(gSub, lv_font_get_line_height(theme_.ScaleFont(&lv_font_montserrat_10)));

    lv_obj_t* gState = lv_label_create(gifBtn);
    const bool on = settings_.animatedArtworkEnabled;
    lv_label_set_text(gState, on ? "ON" : "OFF");
    lv_obj_set_style_text_color(
        gState, lv_color_hex(on ? theme_.SuccessTextHex() : theme_.WarningTextHex()),
        LV_PART_MAIN);
    lv_obj_set_style_text_font(gState, theme_.ScaleFont(&lv_font_montserrat_12), LV_PART_MAIN);

    AttachClick(gifBtn, this, kActToggleGif, 0);
    detailFocusables_.push_back(gifBtn);

    AddKvActionRow("Home Wallpaper", settings_.HomeWallpaperText(), kActCycleWallpaper);
    AddKvActionRow("Player Layout", settings_.NowPlayingLayoutText(), kActCyclePlayerLayout);
    AddKvActionRow(settings_.experimentalGaussianBlur ? "Surface (3-State)" : "Surface Style",
                   settings_.SurfaceStyleText(), kActToggleSurface);
}

void WorkbenchSettingsScreen::BuildStoragePane() {
    auto fmtCap = [](uint32_t kb) -> std::string {
        char b[32]{};
        if (kb >= 1024U * 1024U) {
            std::snprintf(b, sizeof(b), "%.0f GB", static_cast<double>(kb) / (1024.0 * 1024.0));
        } else {
            std::snprintf(b, sizeof(b), "%u MB", std::max<unsigned>(1U, kb / 1024U));
        }
        return b;
    };
    const std::string intTitle = settings_.usingLiveStorage
                                     ? ("Internal Flash (" + fmtCap(settings_.internalTotalKb) + ")")
                                     : "Internal Flash";
    AddUsageCard(intTitle.c_str(),
                 settings_.usingLiveStorage ? settings_.internalUsageText : "4.2 / 16 MB",
                 settings_.usingLiveStorage ? settings_.internalUsedKb : settings_.internalFlashUsedMb,
                 settings_.usingLiveStorage ? settings_.internalTotalKb
                                            : settings_.internalFlashTotalMb,
                 theme_.AccentHex(), theme_.TextHex(),
                 "Workouts \xE2\x80\xA2 Settings \xE2\x80\xA2 Cache",
                 &live_.internalUsage, &live_.internalBar);

    const bool sdOk = musicState_.sdAvailable;
    const bool sdWarn = sdOk && (settings_.sdStatusText.find("Read") != std::string::npos ||
                                 (settings_.sdTotalKb > 0U &&
                                  settings_.sdUsedKb * 10U >= settings_.sdTotalKb * 9U));
    const uint32_t sdTextHex = !sdOk ? WorkbenchColors::kDanger
                                     : (sdWarn ? theme_.WarningTextHex() : theme_.SuccessTextHex());
    const uint32_t sdFillHex = !sdOk ? WorkbenchColors::kDanger
                                     : (sdWarn ? WorkbenchColors::kWarning : WorkbenchColors::kSuccess);
    const std::string sdTitle =
        (settings_.usingLiveStorage && sdOk) ? ("microSD (" + fmtCap(settings_.sdTotalKb) + ")")
                                             : "microSD Card";
    AddUsageCard(sdTitle.c_str(),
                 settings_.usingLiveStorage ? settings_.sdUsageText
                                            : (sdOk ? "18.4 / 64 GB" : "Not Inserted"),
                 sdOk ? (settings_.usingLiveStorage ? settings_.sdUsedKb : settings_.sdUsedGb) : 0U,
                 settings_.usingLiveStorage ? settings_.sdTotalKb : settings_.sdTotalGb,
                 sdFillHex, sdTextHex,
                 settings_.usingLiveStorage ? settings_.sdStatusText.c_str() : nullptr,
                 &live_.sdUsage, &live_.sdBar, &live_.sdStatus);

    AddKvActionRow("Auto-Prune Logs >80%", settings_.logAutoPrune ? "ON" : "OFF",
                   kActToggleLogAutoPrune);
    AddSimpleButton("Rebuild Music Cache", kActRebuildCache);
    if (onClearCache_) {
        AddSimpleButton("Clear Cache", kActClearCache);
    }
}

void WorkbenchSettingsScreen::BuildDeviceInfoPane() {
    lv_obj_t* card = lv_obj_create(detailHost_);
    lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 9, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(card, false);

    AddInfoLine(card, "Hardware", settings_.targetName);

    lv_mem_monitor_t mon{};
    lv_mem_monitor(&mon);
    char memBuf[48]{};
    const uint32_t usedKb = static_cast<uint32_t>((mon.total_size - mon.free_size) / 1024U);
    const uint32_t totalKb = static_cast<uint32_t>(mon.total_size / 1024U);
    std::snprintf(memBuf, sizeof(memBuf), "%u / %u KB (UI)", usedKb, totalKb);
    live_.infoMem = AddInfoLine(card, "Memory", memBuf);
    live_.infoPerf = AddInfoLine(card, "Performance", settings_.cpuRenderText);

    AddInfoLine(card, "UI Engine", "LVGL v9.6.1");
    char disp[48]{};
    std::snprintf(disp, sizeof(disp), "%ux%u (%s)", profile_.width, profile_.height,
                  core::DisplayProfile::LayoutClassName(profile_.layoutClass));
    AddInfoLine(card, "Display", disp);
    AddInfoLine(card, "Firmware", settings_.firmwareVersion);

    AddKvActionRow("Startup Screen", core::StartupScreenLabel(settings_.startupScreen),
                   kActCycleStartup);
    AddSimpleButton("Reset Settings to Defaults", kActResetSettings);
    AddSimpleButton(confirmFactoryReset_ ? "Confirm Factory Reset?" : "Factory Reset",
                    kActFactoryReset);
}

void WorkbenchSettingsScreen::AddKvActionRow(const char* key, const std::string& value,
                                             int actionId) {
    lv_obj_t* row = lv_button_create(detailHost_);
    theme_.ApplyContentRowButton(row, /*compact=*/true);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 6, LV_PART_MAIN);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t* k = lv_label_create(row);
    lv_label_set_text(k, key);
    lv_obj_add_style(k, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(k, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_flex_grow(k, 1);
    lv_label_set_long_mode(k, LV_LABEL_LONG_DOT);
    lv_obj_set_height(k, lv_font_get_line_height(&lv_font_montserrat_12));
    lv_obj_t* v = lv_label_create(row);
    lv_label_set_text(v, value.c_str());
    lv_obj_add_style(v, theme_.LabelAccent(), LV_PART_MAIN);
    lv_obj_set_style_text_font(v, &lv_font_montserrat_12, LV_PART_MAIN);
    AttachClick(row, this, actionId, 0);
    detailFocusables_.push_back(row);
}

void WorkbenchSettingsScreen::BuildMusicSettingsPane() {
    AddKvActionRow("Seek Step (Hold [ / ])",
                   std::to_string(settings_.musicSeekStepSeconds) + "s", kActMusicSeekStep);
    AddKvActionRow("Headphone Auto-Play", settings_.musicAutoPlayHeadphones ? "ON" : "OFF",
                   kActMusicAutoPlay);
    AddKvActionRow("Pause on Unplug", settings_.musicPauseOnUnplug ? "ON" : "OFF",
                   kActTogglePauseUnplug);
    AddKvActionRow("Crossfade", settings_.MusicCrossfadeText(), kActCycleCrossfade);

    lv_obj_t* card = lv_obj_create(detailHost_);
    lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 8, LV_PART_MAIN);
    lv_obj_set_scrollable(card, false);
    lv_obj_t* note = lv_label_create(card);
    lv_label_set_text(note, "Live queue, shuffle, repeat & ratings stay inside Now Playing.");
    lv_obj_add_style(note, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(note, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_width(note, LV_PCT(100));
}

void WorkbenchSettingsScreen::BuildWorkoutSettingsPane() {
    AddKvActionRow("Default Rest Timer",
                   std::to_string(settings_.workoutRestSeconds) + "s", kActWorkoutRest);
    AddKvActionRow("Weight Unit", settings_.workoutUnitMetric ? "kg" : "lbs", kActWorkoutUnit);
    AddKvActionRow("Export Format", core::ToString(settings_.workoutExportFormat),
                   kActWorkoutExportFmt);

    lv_obj_t* card = lv_obj_create(detailHost_);
    lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 8, LV_PART_MAIN);
    lv_obj_set_scrollable(card, false);
    lv_obj_t* note = lv_label_create(card);
    lv_label_set_text(note, "Applied to Workout sessions & SD exports (Phase 5).");
    lv_obj_add_style(note, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(note, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_width(note, LV_PCT(100));
}

void WorkbenchSettingsScreen::BuildDeveloperPane() {
    AddKvActionRow("UI Style", core::ToString(settings_.uiStyle), kActToggleUiStyle);
    AddKvActionRow("Exp. Gaussian Blur", settings_.experimentalGaussianBlur ? "ON" : "OFF",
                   kActToggleExpGaussian);
    AddKvActionRow("Exp. List Thumbnails", settings_.experimentalListThumbnails ? "ON" : "OFF",
                   kActToggleExpListThumbs);
    AddKvActionRow("Log Capture", settings_.LogCaptureLevelText(), kActCycleLogLevel);

    if (onExportLogs_) {
        AddSimpleButton("Export Previous-Hour Logs (SD)", kActExportLogs);
    }
    if (onClearLogs_) {
        AddSimpleButton("Clear Logs", kActClearLogs);
    }

    lv_obj_t* info = lv_obj_create(detailHost_);
    lv_obj_add_style(info, theme_.ContentCard(), LV_PART_MAIN);
    lv_obj_set_size(info, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(info, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(info, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(info, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(info, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(info, false);
    if (settings_.usingLiveStorage) {
        live_.devSettingsStatus = AddInfoLine(info, "Settings", settings_.settingsLoadStatus);
    }
    AddInfoLine(info, "Build Flag", "DEV_SETTINGS=ON");

    lv_obj_t* memCard = AddFocusableInfoCard("MEMORY");
    live_.devInternalRam = AddInfoLine(memCard, "Internal SRAM", settings_.internalRamText);
    live_.devPsram = AddInfoLine(memCard, "PSRAM", settings_.psramText);
    live_.devProcRam = AddInfoLine(memCard, "App RAM (Sim)", settings_.processRamText);
    live_.devHostRam = AddInfoLine(memCard, "Host RAM", settings_.hostRamText);

    lv_mem_monitor_t mon{};
    lv_mem_monitor(&mon);
    char heapBuf[64]{};
    const uint32_t usedKb = static_cast<uint32_t>((mon.total_size - mon.free_size) / 1024U);
    const uint32_t totalKb = static_cast<uint32_t>(mon.total_size / 1024U);
    std::snprintf(heapBuf, sizeof(heapBuf), "%u / %u KB (%u%% frag)", usedKb, totalKb,
                  static_cast<unsigned>(mon.frag_pct));
    live_.devLvglHeap = AddInfoLine(memCard, "LVGL Heap", heapBuf);

    lv_obj_t* computeCard = AddFocusableInfoCard("COMPUTE");
    live_.devProcCpu = AddInfoLine(computeCard, "CPU (Proc)", settings_.processCpuText);
    live_.devUiCpu = AddInfoLine(computeCard, "CPU (UI)", settings_.cpuRenderText);
    live_.devGpu = AddInfoLine(computeCard, "GPU", settings_.gpuUsageText);
}

lv_obj_t* WorkbenchSettingsScreen::AddFocusableInfoCard(const char* sectionTitle) {
    lv_obj_t* card = lv_obj_create(detailHost_);
    lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
    theme_.ApplyFocusable(card);
    lv_obj_set_scroll_on_focus(card, true);
    lv_obj_set_click_focusable(card, true);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(card, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(card, false);

    if (sectionTitle != nullptr && sectionTitle[0] != '\0') {
        lv_obj_t* hdr = lv_label_create(card);
        lv_label_set_text(hdr, sectionTitle);
        lv_obj_add_style(hdr, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(hdr, &lv_font_montserrat_10, LV_PART_MAIN);
    }
    detailFocusables_.push_back(card);
    return card;
}

void WorkbenchSettingsScreen::CaptureDetailFocusIndex() {
    if (!inDetailFocus_ || group_ == nullptr) {
        return;
    }
    lv_obj_t* cur = lv_group_get_focused(group_);
    for (std::size_t i = 0; i < detailFocusables_.size(); ++i) {
        if (detailFocusables_[i] == cur) {
            savedDetailFocusIndex_ = i;
            return;
        }
    }
}

void WorkbenchSettingsScreen::RefreshLiveLabelsInPlace() {
    if (live_.internalUsage != nullptr && settings_.usingLiveStorage) {
        lv_label_set_text(live_.internalUsage, settings_.internalUsageText.c_str());
    }
    if (live_.internalBar != nullptr && settings_.usingLiveStorage) {
        lv_bar_set_range(live_.internalBar, 0,
                         static_cast<int32_t>(std::max<uint32_t>(1, settings_.internalTotalKb)));
        lv_bar_set_value(live_.internalBar,
                         static_cast<int32_t>(std::min(settings_.internalUsedKb,
                                                       settings_.internalTotalKb)),
                         LV_ANIM_OFF);
    }
    if (live_.sdUsage != nullptr && settings_.usingLiveStorage) {
        lv_label_set_text(live_.sdUsage, settings_.sdUsageText.c_str());
        const bool sdWarn = musicState_.sdAvailable &&
                            (settings_.sdStatusText.find("Read") != std::string::npos ||
                             (settings_.sdTotalKb > 0U &&
                              settings_.sdUsedKb * 10U >= settings_.sdTotalKb * 9U));
        lv_obj_set_style_text_color(
            live_.sdUsage,
            lv_color_hex(!musicState_.sdAvailable ? WorkbenchColors::kDanger
                                                  : (sdWarn ? theme_.WarningTextHex()
                                                            : theme_.SuccessTextHex())),
            LV_PART_MAIN);
    }
    if (live_.sdBar != nullptr && settings_.usingLiveStorage) {
        const uint32_t used = musicState_.sdAvailable ? settings_.sdUsedKb : 0U;
        lv_bar_set_range(live_.sdBar, 0,
                         static_cast<int32_t>(std::max<uint32_t>(1, settings_.sdTotalKb)));
        lv_bar_set_value(live_.sdBar,
                         static_cast<int32_t>(std::min(used, settings_.sdTotalKb)), LV_ANIM_OFF);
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
            std::snprintf(memBuf, sizeof(memBuf), "%u / %u KB (UI)", usedKb, totalKb);
            lv_label_set_text(live_.infoMem, memBuf);
        }
        if (live_.devLvglHeap != nullptr) {
            char heapBuf[64]{};
            std::snprintf(heapBuf, sizeof(heapBuf), "%u / %u KB (%u%% frag)", usedKb, totalKb,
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
    lv_obj_set_style_border_color(card, lv_color_hex(WorkbenchColors::kDanger), LV_PART_MAIN);
    lv_obj_set_style_border_opa(card, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(card, 7, LV_PART_MAIN);
    lv_obj_t* l = lv_label_create(card);
    lv_label_set_text(l, settings_.saveToast.c_str());
    lv_obj_set_style_text_color(l, lv_color_hex(WorkbenchColors::kDanger), LV_PART_MAIN);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_12, LV_PART_MAIN);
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
            lv_bar_set_value(brightnessBar_, settings_.brightnessPercent, LV_ANIM_OFF);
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
            lv_bar_set_value(volumeBar_, lastVolume_, LV_ANIM_OFF);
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
    } else if (actionId == kActMusicSeekStep) {
        presenter_.OnCycleMusicSeekStep();
    } else if (actionId == kActMusicAutoPlay) {
        presenter_.OnToggleMusicAutoPlayHeadphones();
    } else if (actionId == kActWorkoutRest) {
        presenter_.OnCycleWorkoutRestSeconds();
    } else if (actionId == kActWorkoutUnit) {
        presenter_.OnToggleWorkoutUnit();
    } else if (actionId == kActWorkoutExportFmt) {
        presenter_.OnToggleWorkoutExportFormat();
    } else if (actionId == kActToggleUiStyle) {
        presenter_.OnToggleUiStyle();
        return;
    }
    // Save current focused detail control index before rebuilding so focus stays put.
    CaptureDetailFocusIndex();
    // Defer detail pane rebuild so LVGL never destroys the clicked control mid-event.
    pendingDetailRebuild_ = true;
}

}  // namespace player::presentation