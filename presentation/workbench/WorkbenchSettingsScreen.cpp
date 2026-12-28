#include "workbench/WorkbenchSettingsInternal.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchScrollHelper.hpp"

namespace player::presentation {
using namespace wb_settings;
namespace {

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
        return {nullptr, MediaIcon::Dumbbell, true, 0x30D158U};  // Workout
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

}  // namespace

WorkbenchSettingsScreen::WorkbenchSettingsScreen(
    const core::App& app, WorkbenchTheme& theme, SettingsViewState& settings,
    MusicViewState& musicState, SettingsPresenter& presenter, MusicPresenter* musicPresenter,
    WorkbenchToast* toast, std::function<void()> onRebuildCache,
    std::function<void()> onExportLogs, std::function<void()> onClearCache,
    std::function<void()> onClearLogs, std::function<void()> onExportWorkoutJson,
    std::function<void()> onExportWorkoutCsv, std::function<void()> onOpenWorkoutImport)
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
      onClearLogs_(std::move(onClearLogs)),
      onExportWorkoutJson_(std::move(onExportWorkoutJson)),
      onExportWorkoutCsv_(std::move(onExportWorkoutCsv)),
      onOpenWorkoutImport_(std::move(onOpenWorkoutImport)) {}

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
            motion::SlideInX(detailHost_, 18, 140U);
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
        RebuildDetailPane(/*refreshGroup=*/inDetailFocus_, /*preserveScroll=*/true);
        UpdateCategoryStyles();
        if (!inDetailFocus_) {
            SetFocusIndex(selectedCat_);
        }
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
            motion::AnimateBarValue(volumeBar_, curVol, motion::kBarSmoothMs);
        }
    }
    presenter_.RefreshLiveTelemetry();
    const bool toastChanged = (settings_.saveToast != lastSaveToast_);
    if (toastChanged) {
        lastSaveToast_ = settings_.saveToast;
        CaptureDetailFocusIndex();
        RebuildDetailPane(/*refreshGroup=*/inDetailFocus_, /*preserveScroll=*/true);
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
        const uint32_t iconFg = WorkbenchTheme::HighContrastOnColor(badgeSpec.bgHex);
        if (badgeSpec.useVector) {
            lv_obj_t* sym =
                CreateMediaIcon(badge, badgeSpec.vectorIcon, iconFg, isQvga ? 11 : 13);
            lv_obj_center(sym);
        } else {
            lv_obj_t* sym = lv_label_create(badge);
            lv_label_set_text(sym, badgeSpec.symbol);
            lv_obj_set_style_text_color(sym, lv_color_hex(iconFg), LV_PART_MAIN);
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
            btn,
            lv_color_hex(active ? (theme_.IsLightMode() ? theme_.AccentTextHex()
                                                        : theme_.AccentHex())
                                : theme_.BorderHex()),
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
    const uint32_t sbHex = theme_.IsLightMode() ? 0x64748BU : 0xFFFFFFU;
    if (catHost_ != nullptr) {
        lv_obj_set_style_bg_color(catHost_, lv_color_hex(sbHex), LV_PART_SCROLLBAR);
    }
    if (detailHost_ != nullptr) {
        lv_obj_set_style_bg_color(detailHost_, lv_color_hex(sbHex), LV_PART_SCROLLBAR);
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

void WorkbenchSettingsScreen::RebuildDetailPane(bool refreshGroup, bool preserveScroll) {
    if (detailHost_ == nullptr) {
        return;
    }
    const int32_t savedScrollY = preserveScroll ? lv_obj_get_scroll_y(detailHost_) : 0;
    brightnessLbl_ = nullptr;
    brightnessBar_ = nullptr;
    volumeLbl_ = nullptr;
    volumeBar_ = nullptr;
    live_ = LiveLabels{};
    detailFocusables_.clear();
    if (!preserveScroll) {
        lv_obj_scroll_to_y(detailHost_, 0, LV_ANIM_OFF);
    }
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
    if (flashFocusRow_ >= 0 && static_cast<std::size_t>(flashFocusRow_) < detailFocusables_.size()) {
        lv_obj_t* btn = detailFocusables_[static_cast<std::size_t>(flashFocusRow_)];
        if (btn != nullptr && lv_obj_get_child_count(btn) == 2U) {
            lv_obj_t* kLbl = lv_obj_get_child(btn, 0);
            lv_obj_t* vLbl = lv_obj_get_child(btn, 1);
            if (lv_obj_check_type(kLbl, &lv_label_class) &&
                lv_obj_check_type(vLbl, &lv_label_class)) {
                // Fade in place so right-aligned values never cross or chip the row border.
                motion::FadeTextOpa(vLbl, LV_OPA_TRANSP, LV_OPA_COVER, 150U, false);
            }
        }
    }
    flashFocusRow_ = -1;
    if (refreshGroup) {
        if (preserveScroll && !detailFocusables_.empty()) {
            // Suppress scroll-on-focus while repopulating the group so LVGL never jumps to y=0
            // and animates back down to the toggled row.
            for (lv_obj_t* b : detailFocusables_) {
                lv_obj_set_scroll_on_focus(b, false);
            }
            SyncGroupObjects();
            const std::size_t di = std::min(savedDetailFocusIndex_, detailFocusables_.size() - 1U);
            if (group_ != nullptr) {
                lv_group_focus_obj(detailFocusables_[di]);
            }
            lv_obj_update_layout(detailHost_);
            lv_obj_scroll_to_y(detailHost_, savedScrollY, LV_ANIM_OFF);
            for (lv_obj_t* b : detailFocusables_) {
                lv_obj_set_scroll_on_focus(b, true);
            }
        } else {
            SyncGroupObjects();
        }
    }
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
        motion::AnimateBarValue(
            live_.internalBar,
            static_cast<int32_t>(std::min(settings_.internalUsedKb, settings_.internalTotalKb)),
            motion::kBarSmoothMs);
    }
    if (live_.sdTitle != nullptr && settings_.usingLiveStorage) {
        if (musicState_.sdAvailable) {
            char capBuf[32]{};
            if (settings_.sdTotalKb >= 1024U * 1024U) {
                std::snprintf(capBuf, sizeof(capBuf), "microSD (%.0f GB)",
                              static_cast<double>(settings_.sdTotalKb) / (1024.0 * 1024.0));
            } else {
                std::snprintf(capBuf, sizeof(capBuf), "microSD (%.0f MB)",
                              std::max(1.0, static_cast<double>(settings_.sdTotalKb) / 1024.0));
            }
            lv_label_set_text(live_.sdTitle, capBuf);
        } else {
            lv_label_set_text(live_.sdTitle, "microSD Card");
        }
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
    if (actionId == kActBrightStep) {
        const int next = std::clamp(static_cast<int>(settings_.brightnessPercent) + value, 10, 100);
        presenter_.OnBrightnessChanged(static_cast<uint8_t>(next));
        if (brightnessLbl_ != nullptr) {
            lv_label_set_text(brightnessLbl_, MakePercentText(settings_.brightnessPercent).c_str());
        }
        if (brightnessBar_ != nullptr) {
            motion::AnimateBarValue(brightnessBar_, settings_.brightnessPercent,
                                    motion::kBarSmoothMs);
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
            motion::AnimateBarValue(volumeBar_, lastVolume_, motion::kBarSmoothMs);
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
        theme_.SetLargeText(settings_.largeText);
        if (catHost_ != nullptr) {
            lv_obj_clean(catHost_);
            catBtns_.clear();
            BuildCategories();
            UpdateCategoryStyles();
        }
    } else if (actionId == kActToggleReduceMotion) {
        presenter_.OnToggleReduceMotion();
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
    } else if (actionId == kActCycleStatusBarStyle) {
        presenter_.OnCycleStatusBarStyle();
    } else if (actionId == kActCycleStatusBarTint) {
        presenter_.OnCycleStatusBarTint();
    } else if (actionId == kActMusicSeekStep) {
        presenter_.OnCycleMusicSeekStep();
    } else if (actionId == kActMusicAutoPlay) {
        presenter_.OnToggleMusicAutoPlayHeadphones();
    } else if (actionId == kActWorkoutRest) {
        presenter_.OnCycleWorkoutRestSeconds();
    } else if (actionId == kActWorkoutRestAdjustStep) {
        presenter_.OnCycleWorkoutRestAdjustStep();
    } else if (actionId == kActWorkoutUnit) {
        presenter_.OnToggleWorkoutUnit();
    } else if (actionId == kActWorkoutExportFmt) {
        presenter_.OnToggleWorkoutExportFormat();
    } else if (actionId == kActWorkoutAutoRest) {
        presenter_.OnToggleWorkoutAutoStartRest();
    } else if (actionId == kActWorkoutRestCues) {
        presenter_.OnToggleWorkoutRestCues();
    } else if (actionId == kActWorkoutStepKg) {
        presenter_.OnCycleWorkoutWeightStepKg();
    } else if (actionId == kActWorkoutStepLb) {
        presenter_.OnCycleWorkoutWeightStepLb();
    } else if (actionId == kActWorkoutExportJson) {
        if (onExportWorkoutJson_) {
            onExportWorkoutJson_();
        }
        return;
    } else if (actionId == kActWorkoutExportCsv) {
        if (onExportWorkoutCsv_) {
            onExportWorkoutCsv_();
        }
        return;
    } else if (actionId == kActWorkoutOpenImport) {
        if (onOpenWorkoutImport_) {
            onOpenWorkoutImport_();
        }
        return;
    } else if (actionId == kActToggleUiStyle) {
        presenter_.OnToggleUiStyle();
        return;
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