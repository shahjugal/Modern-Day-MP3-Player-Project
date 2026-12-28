#include "settings/SettingsScreenInternal.hpp"

namespace player::presentation {
using namespace settings_ui;

SettingsScreen::SettingsScreen(core::App& app, Theme& theme, SettingsViewState& settings,
                               MusicViewState& musicState, SettingsCallbacks callbacks,
                               SettingsPresenter* presenter)
    : app_(app),
      theme_(theme),
      settings_(settings),
      musicState_(musicState),
      callbacks_(std::move(callbacks)),
      presenter_(presenter) {}

SettingsScreen::~SettingsScreen() {
    DestroyView();
}

void SettingsScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    profile_ = profile;
    settings_.displayOn = app_.State().displayOn;
    settings_.volumePercent = app_.State().volumePercent;
    settings_.animatedArtworkEnabled = musicState_.animatedArtworkEnabled;
    lastAppVolume_ = app_.State().volumePercent;
    lastAppDisplayOn_ = app_.State().displayOn;
    confirmFactoryReset_ = false;
    lastTelemetryKey_.clear();
    lastSaveToast_ = settings_.saveToast;
    live_ = LiveLabels{};

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    layout_ = CreateSettingsLayout(profile.layoutClass);
    layout_->Build(root, theme_, hosts_);

    BuildCategorySidebar();
    RebuildDetailPane();
    UpdateCategoryHighlights();
    SetFocusIndex(savedFocusIndex_);
}

void SettingsScreen::DestroyView() {
    savedFocusIndex_ = FocusIndex();
    layout_.reset();
    hosts_ = SettingsPaneHosts{};
    categoryBtns_.fill(nullptr);
    brightnessLabel_ = nullptr;
    volumeLabel_ = nullptr;
    volumeSlider_ = nullptr;
    live_ = LiveLabels{};
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t SettingsScreen::FocusIndex() const {
    if (group_ == nullptr) {
        return savedFocusIndex_;
    }
    lv_obj_t* focused = lv_group_get_focused(group_);
    for (std::size_t i = 0; i < categoryBtns_.size(); ++i) {
        if (categoryBtns_[i] == focused) {
            return i;
        }
    }
    return selectedCategory_;
}

void SettingsScreen::SetFocusIndex(std::size_t index) {
    savedFocusIndex_ = std::min<std::size_t>(index, categoryBtns_.size() - 1);
    if (group_ != nullptr && categoryBtns_[savedFocusIndex_] != nullptr) {
        lv_group_focus_obj(categoryBtns_[savedFocusIndex_]);
    }
}

void SettingsScreen::OnResize(const core::DisplayProfile& profile) {
    (void)profile;
}

void SettingsScreen::SyncFromState() {
    const core::AppState& appState = app_.State();
    if (appState.volumePercent != lastAppVolume_) {
        lastAppVolume_ = appState.volumePercent;
        settings_.volumePercent = lastAppVolume_;
        if (volumeSlider_ != nullptr) {
            lv_slider_set_value(volumeSlider_, lastAppVolume_, LV_ANIM_OFF);
        }
        if (volumeLabel_ != nullptr) {
            char buf[24]{};
            std::snprintf(buf, sizeof(buf), "%u%%", static_cast<unsigned>(lastAppVolume_));
            lv_label_set_text(volumeLabel_, buf);
        }
    }
    if (appState.displayOn != lastAppDisplayOn_) {
        lastAppDisplayOn_ = appState.displayOn;
        settings_.displayOn = lastAppDisplayOn_;
        if (selectedCategory_ == static_cast<std::size_t>(SettingsCategory::Display)) {
            RebuildDetailPane();
        }
    }
    if (presenter_ != nullptr) {
        presenter_->RefreshLiveTelemetry();
        if (settings_.saveToast != lastSaveToast_) {
            lastSaveToast_ = settings_.saveToast;
            RebuildDetailPane();
            return;
        }
        const std::string key = settings_.internalUsageText + "|" + settings_.sdUsageText + "|" +
                                settings_.sdStatusText + "|" + settings_.settingsLoadStatus + "|" +
                                settings_.processRamText + "|" + settings_.hostRamText + "|" +
                                settings_.processCpuText + "|" + settings_.cpuRenderText + "|" +
                                settings_.gpuUsageText;
        if (key != lastTelemetryKey_) {
            lastTelemetryKey_ = key;
            RefreshLiveLabelsInPlace();
        }
    }
}

void SettingsScreen::BuildCategorySidebar() {
    const auto& cats = SettingsViewState::AllCategories();
    const std::size_t deviceCount = cats.size();
    const bool showApps = (presenter_ != nullptr);
    const bool showDev = (presenter_ != nullptr && settings_.showDeveloperCategory);
    const std::size_t totalCount = deviceCount + (showApps ? 2U : 0U) + (showDev ? 1U : 0U);
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);
    const int16_t rowH = isQvga ? (showDev ? 26 : 34)
                                : (isWide ? (showDev ? 44 : 48) : (showDev ? 28 : 34));
    const lv_font_t* font = isQvga ? &lv_font_montserrat_12 : theme_.FontFor(FontRole::Meta);
    lv_obj_set_scroll_dir(hosts_.categoriesHost, LV_DIR_VER);
    if (presenter_ != nullptr) {
        if (profile_.layoutClass == core::LayoutClass::Compact) {
            lv_obj_set_height(hosts_.categoriesHost, 164);
        }
        lv_obj_set_scrollable(hosts_.categoriesHost, true);
        lv_obj_set_scrollable(hosts_.detailHost, true);
        EnableAutoFadeScrollbar(hosts_.categoriesHost);
        EnableAutoFadeScrollbar(hosts_.detailHost);
    } else {
        lv_obj_set_scrollbar_mode(hosts_.categoriesHost, LV_SCROLLBAR_MODE_AUTO);
    }

    for (std::size_t i = 0; i < totalCount; ++i) {
        lv_obj_t* btn = lv_button_create(hosts_.categoriesHost);
        theme_.ApplyFocusableCard(btn);
        lv_obj_set_scroll_on_focus(btn, true);
        lv_obj_set_size(btn, LV_PCT(100), rowH);
        lv_obj_set_style_pad_hor(btn, isQvga ? 8 : 12, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(btn, 0, LV_PART_MAIN);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        lv_obj_t* lbl = lv_label_create(btn);
        const char* title = "Display";
        if (i < deviceCount) {
            title = hosts_.useShortLabels ? SettingsViewState::ShortCategoryTitle(cats[i])
                                          : SettingsViewState::CategoryTitle(cats[i]);
        } else if (showApps && i == deviceCount) {
            title = "Music";
        } else if (showApps && i == deviceCount + 1U) {
            title = "Workout";
        } else {
            title = hosts_.useShortLabels ? "Dev" : "Developer";
        }
        lv_label_set_text(lbl, title);
        lv_obj_add_style(lbl, theme_.LabelPrimary(), LV_PART_MAIN);
        lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);

        auto* binding = new ScreenIntBinding{this, static_cast<int>(i)};
        lv_obj_add_event_cb(btn, &CategoryClickCb, LV_EVENT_CLICKED, binding);
        lv_obj_add_event_cb(btn, &BindingDeleteCb, LV_EVENT_DELETE, binding);

        lv_group_add_obj(group_, btn);
        categoryBtns_[i] = btn;
    }
}

void SettingsScreen::SelectCategory(std::size_t categoryIndex) {
    const std::size_t maxCats =
        SettingsViewState::AllCategories().size() + ((presenter_ != nullptr) ? 2U : 0U) +
        ((presenter_ != nullptr && settings_.showDeveloperCategory) ? 1U : 0U);
    if (categoryIndex >= maxCats) {
        return;
    }
    selectedCategory_ = categoryIndex;
    savedFocusIndex_ = categoryIndex;
    confirmFactoryReset_ = false;
    UpdateCategoryHighlights();
    RebuildDetailPane();
}

void SettingsScreen::UpdateCategoryHighlights() {
    const uint32_t accent = theme_.Tokens().colors.accent.primary;
    const uint32_t primary = theme_.Tokens().colors.textPrimary;
    for (std::size_t i = 0; i < categoryBtns_.size(); ++i) {
        if (categoryBtns_[i] == nullptr) {
            continue;
        }
        lv_obj_t* lbl = lv_obj_get_child(categoryBtns_[i], 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(i == selectedCategory_ ? accent : primary),
                                    LV_PART_MAIN);
    }
}

void SettingsScreen::RebuildDetailPane(bool keepDetailFocus) {
    int32_t savedDetailGroupIdx = -1;
    if (keepDetailFocus && group_ != nullptr) {
        lv_obj_t* cur = lv_group_get_focused(group_);
        for (uint32_t i = 0; i < lv_obj_get_child_count(hosts_.detailHost); ++i) {
            if (lv_obj_get_child(hosts_.detailHost, static_cast<int32_t>(i)) == cur) {
                savedDetailGroupIdx = static_cast<int32_t>(i);
                break;
            }
        }
    }
    brightnessLabel_ = nullptr;
    volumeLabel_ = nullptr;
    volumeSlider_ = nullptr;
    live_ = LiveLabels{};
    lv_obj_clean(hosts_.detailHost);

    // Ensure group only holds sidebar + current detail controls.
    lv_group_remove_all_objs(group_);
    for (lv_obj_t* btn : categoryBtns_) {
        if (btn != nullptr) {
            lv_group_add_obj(group_, btn);
        }
    }

    auto restoreFocus = [this, savedDetailGroupIdx]() {
        if (savedDetailGroupIdx >= 0 &&
            savedDetailGroupIdx < static_cast<int32_t>(lv_obj_get_child_count(hosts_.detailHost))) {
            lv_obj_t* target = lv_obj_get_child(hosts_.detailHost, savedDetailGroupIdx);
            if (target != nullptr && lv_obj_get_group(target) == group_) {
                lv_group_focus_obj(target);
                return;
            }
        }
        SetFocusIndex(selectedCategory_);
    };

    const std::size_t deviceCount = SettingsViewState::AllCategories().size();
    const bool showApps = (presenter_ != nullptr);
    if (showApps && selectedCategory_ == deviceCount) {
        BuildMusicDetail();
        AddSaveToastIfPresent();
        restoreFocus();
        return;
    }
    if (showApps && selectedCategory_ == deviceCount + 1U) {
        BuildWorkoutDetail();
        AddSaveToastIfPresent();
        restoreFocus();
        return;
    }
    if (selectedCategory_ >= deviceCount) {
        BuildDeveloperDetail();
        AddSaveToastIfPresent();
        restoreFocus();
        return;
    }

    const SettingsCategory cat = SettingsViewState::AllCategories()[selectedCategory_];
    switch (cat) {
        case SettingsCategory::Display:
            BuildDisplayDetail();
            break;
        case SettingsCategory::Power:
            BuildPowerDetail();
            break;
        case SettingsCategory::Audio:
            BuildAudioDetail();
            break;
        case SettingsCategory::Appearance:
            BuildAppearanceDetail();
            break;
        case SettingsCategory::Storage:
            BuildStorageDetail();
            break;
        case SettingsCategory::DeviceInfo:
            BuildDeviceInfoDetail();
            break;
    }

    AddSaveToastIfPresent();
    restoreFocus();
}

}  // namespace player::presentation
