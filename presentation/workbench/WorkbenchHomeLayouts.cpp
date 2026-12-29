#include "workbench/WorkbenchHomeInternal.hpp"

#include <lvgl.h>

#include <algorithm>

#include "workbench/WorkbenchScrollHelper.hpp"

namespace player::presentation {
using namespace wb_home;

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
    } else if (flexGrow && heightPx == 0) {
        // Vertical flex-column slot: grow height while spanning full column width.
        lv_obj_set_size(outer, LV_PCT(100), 0);
        lv_obj_set_flex_grow(outer, 1);
    } else {
        lv_obj_set_size(outer, flexGrow ? 0 : LV_PCT(100), heightPx);
        if (flexGrow) {
            lv_obj_set_flex_grow(outer, 1);
        }
    }
    const int32_t radius =
        pillRadius ? LV_RADIUS_CIRCLE
                   : (def.size == HomeSlotSize::WidgetLarge
                          ? 20
                          : (def.size == HomeSlotSize::WidgetMedium ? 16 : 12));
    lv_obj_set_style_radius(outer, radius, LV_PART_MAIN);
    if (def.size == HomeSlotSize::PillSmall) {
        lv_obj_set_style_pad_hor(outer, 11, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(outer, 6, LV_PART_MAIN);
    } else if (def.size == HomeSlotSize::WidgetLarge) {
        lv_obj_set_style_pad_all(outer, 16, LV_PART_MAIN);
    } else if (def.size == HomeSlotSize::WidgetMedium) {
        lv_obj_set_style_pad_hor(outer, 14, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(outer, 10, LV_PART_MAIN);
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
        lv_obj_t* rightCol = MakeFlexColumn(root, 12, LV_FLEX_ALIGN_SPACE_BETWEEN);
        lv_obj_set_size(rightCol, 300, LV_PCT(100));
        lv_obj_set_style_pad_all(rightCol, 0, LV_PART_MAIN);
        MountDynamicSlot(rightCol, plan.slots[2], 0, 0, true, /*pillRadius=*/false);
        MountDynamicSlot(rightCol, plan.slots[3], 108, 0, false, /*pillRadius=*/false);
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

}  // namespace player::presentation
