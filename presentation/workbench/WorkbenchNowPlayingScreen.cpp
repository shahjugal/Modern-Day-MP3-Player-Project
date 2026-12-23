#include "workbench/WorkbenchNowPlayingScreen.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "music/CoverArtDecoder.hpp"
#include "workbench/WorkbenchImageBuffer.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchScrollHelper.hpp"

namespace player::presentation {

struct WorkbenchNowPlayingScreen::CoverStorage : WorkbenchImageBuffer {};

namespace {

enum NpActionId {
    kActFlip = 1,
    kActShuffle = 2,
    kActPrev = 3,
    kActPlayPause = 4,
    kActNext = 5,
    kActRepeat = 6,
    kActAddPlaylist = 7,
    kActBack = 8,
    kActCancelPick = 9,
};

struct NpBinding {
    WorkbenchNowPlayingScreen* screen = nullptr;
    int value = 0;
    int kind = 0;  // 0=action, 1=rate, 2=queueJump, 3=pickPlaylist
};

void NpClickCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<NpBinding*>(lv_event_get_user_data(e));
    if (b == nullptr || b->screen == nullptr) {
        return;
    }
    if (b->kind == 1) {
        b->screen->HandleRate(static_cast<uint8_t>(b->value));
    } else if (b->kind == 2) {
        b->screen->HandleQueueJump(static_cast<std::size_t>(b->value));
    } else if (b->kind == 3) {
        b->screen->HandlePickPlaylist(static_cast<uint32_t>(b->value));
    } else {
        b->screen->HandleAction(b->value);
    }
}

void NpDeleteCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<NpBinding*>(lv_event_get_user_data(e));
}

void AttachNpClick(lv_obj_t* obj, WorkbenchNowPlayingScreen* screen, int value, int kind = 0) {
    auto* b = new NpBinding{screen, value, kind};
    lv_obj_add_event_cb(obj, &NpClickCb, LV_EVENT_CLICKED, b);
    lv_obj_add_event_cb(obj, &NpDeleteCb, LV_EVENT_DELETE, b);
}

void BarSeekCb(lv_event_t* e) {
    const lv_event_code_t code = lv_event_get_code(e);
    if (code != LV_EVENT_CLICKED && code != LV_EVENT_PRESSING) {
        return;
    }
    auto* screen = static_cast<WorkbenchNowPlayingScreen*>(lv_event_get_user_data(e));
    lv_obj_t* bar = static_cast<lv_obj_t*>(lv_event_get_target(e));
    lv_indev_t* indev = lv_indev_active();
    if (screen == nullptr || bar == nullptr || indev == nullptr) {
        return;
    }
    lv_point_t pt{};
    lv_indev_get_point(indev, &pt);
    lv_area_t coords{};
    lv_obj_get_coords(bar, &coords);
    const int32_t w = std::max<int32_t>(1, coords.x2 - coords.x1);
    const float ratio = std::clamp(static_cast<float>(pt.x - coords.x1) / static_cast<float>(w),
                                   0.0f, 1.0f);
    screen->HandleSeekRatio(ratio);
}

constexpr uint32_t kNpText = 0xF8FAFCU;
constexpr uint32_t kNpSub = 0xCBD5E1U;
constexpr uint32_t kNpMuted = 0x94A3B8U;
constexpr uint32_t kNpGold = 0xFBBF24U;
constexpr uint32_t kNpStarOff = 0x64748BU;
constexpr uint32_t kNpDarkGlyph = 0x0B0D14U;

void SetSingleLine(lv_obj_t* lbl, const lv_font_t* font) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font) + 4);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
}

uint32_t DarkAccentTintHex(uint32_t accentHex) {
    const uint32_t r = ((accentHex >> 16U) & 0xFFU) / 5U + 10U;
    const uint32_t g = ((accentHex >> 8U) & 0xFFU) / 5U + 14U;
    const uint32_t b = (accentHex & 0xFFU) / 5U + 22U;
    return (r << 16U) | (g << 8U) | b;
}

void ApplyDarkStageFocusable(lv_obj_t* obj, uint32_t accentHex, int32_t borderW = 0) {
    lv_obj_set_style_border_width(obj, borderW, LV_PART_MAIN);
    lv_obj_set_style_outline_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_outline_color(obj, lv_color_hex(accentHex), LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_opa(obj, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(obj, 2, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_pad(obj, 1, LV_PART_MAIN | LV_STATE_FOCUSED);
    lv_obj_set_style_outline_color(obj, lv_color_hex(accentHex),
                                   LV_PART_MAIN | LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_opa(obj, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_width(obj, 2, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_pad(obj, 1, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
}

void StyleGlassPill(lv_obj_t* obj, uint8_t bgOpa = 128U, uint8_t borderOpa = 44U,
                    uint32_t bgHex = 0x0C101AU) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(bgHex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, static_cast<lv_opa_t>(bgOpa), LV_PART_MAIN);
    lv_obj_set_style_border_color(obj, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_border_opa(obj, static_cast<lv_opa_t>(borderOpa), LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 1, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN);
}

lv_obj_t* MakeTransparentBox(lv_obj_t* parent, lv_flex_flow_t flow, int32_t gap = 0) {
    lv_obj_t* box = lv_obj_create(parent);
    lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(box, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(box, 0, LV_PART_MAIN);
    if (flow == LV_FLEX_FLOW_COLUMN) {
        lv_obj_set_style_pad_row(box, gap, LV_PART_MAIN);
    } else {
        lv_obj_set_style_pad_column(box, gap, LV_PART_MAIN);
    }
    lv_obj_set_flex_flow(box, flow);
    lv_obj_set_scrollable(box, false);
    return box;
}

uint32_t ScaleHex(uint32_t hex, uint32_t pct) {
    const uint32_t r = std::min<uint32_t>(255U, (((hex >> 16U) & 0xFFU) * pct) / 100U);
    const uint32_t g = std::min<uint32_t>(255U, (((hex >> 8U) & 0xFFU) * pct) / 100U);
    const uint32_t b = std::min<uint32_t>(255U, ((hex & 0xFFU) * pct) / 100U);
    return (r << 16U) | (g << 8U) | b;
}

void ScrimPairFor(core::NowPlayingLayout layout, uint8_t& outTop, uint8_t& outBot) {
    switch (layout) {
        case core::NowPlayingLayout::FloatingCapsule:
            outTop = 185U;
            outBot = 170U;
            return;
        case core::NowPlayingLayout::BottomDock:
            outTop = 165U;
            outBot = 232U;
            return;
        case core::NowPlayingLayout::Waveform:
            outTop = 190U;
            outBot = 185U;
            return;
        case core::NowPlayingLayout::VinylSplit:
            outTop = 200U;
            outBot = 200U;
            return;
    }
    outTop = 175U;
    outBot = 210U;
}

}  // namespace

WorkbenchNowPlayingScreen::WorkbenchNowPlayingScreen(WorkbenchTheme& theme, MusicViewState& state,
                                                     MusicPresenter* presenter,
                                                     WorkbenchToast* toast,
                                                     std::function<void()> onBack,
                                                     const SettingsViewState* settingsState)
    : theme_(theme),
      state_(state),
      presenter_(presenter),
      toast_(toast),
      onBack_(std::move(onBack)),
      settingsState_(settingsState),
      cover_(std::make_unique<CoverStorage>()) {}

WorkbenchNowPlayingScreen::~WorkbenchNowPlayingScreen() {
    DestroyView();
}

core::NowPlayingLayout WorkbenchNowPlayingScreen::ActiveLayout() const {
    return (settingsState_ != nullptr) ? settingsState_->nowPlayingLayout
                                       : core::NowPlayingLayout::BottomDock;
}

uint64_t WorkbenchNowPlayingScreen::ComputeQueueSignature() const {
    uint64_t h = 1469598103934665603ULL;
    for (std::size_t idx : state_.queue) {
        h ^= static_cast<uint64_t>(idx + 1U);
        h *= 1099511628211ULL;
    }
    return h;
}

void WorkbenchNowPlayingScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    root_ = root;
    profile_ = profile;
    builtLayout_ = ActiveLayout();
    builtSurfaceStyle_ = theme_.GetSurfaceStyle();
    builtLightMode_ = theme_.IsLightMode();
    builtLargeText_ = theme_.IsLargeText();
    builtSdAvailable_ = state_.sdAvailable;
    builtQueueSig_ = ComputeQueueSignature();
    builtQueueCursor_ = state_.queueCursor;
    lastTrackId_ = 0U;
    artAttempted_ = false;
    lastAnimEnabled_ = state_.animatedArtworkEnabled;
    lastDisplayAwake_ = state_.displayAwake;
    lastGifLoaded_ = false;
    lastDynamic_ = DynamicCache{};
    useDarkPlayGlyph_ = false;
    showRemainingTime_ = (builtLayout_ != core::NowPlayingLayout::Waveform);
    focusables_.clear();

    lv_obj_add_style(root, theme_.ScreenRoot(), LV_PART_MAIN);
    lv_obj_set_scrollable(root, false);

    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);

    if (!state_.sdAvailable) {
        BuildSdRemovedCard(root);
        SetFocusIndex(0);
        return;
    }

    const bool isQvga = (profile.layoutClass == core::LayoutClass::Qvga);
    const bool isWide = (profile.layoutClass == core::LayoutClass::Wide);
    const int32_t bgW = profile.width;
    const int32_t bgH =
        std::max<int32_t>(1, static_cast<int32_t>(profile.height) - (isQvga ? 20 : 26));
    bgHeightPx_ = bgH;

    bgHost_ = lv_obj_create(root);
    lv_obj_set_size(bgHost_, bgW, bgH);
    lv_obj_set_pos(bgHost_, 0, 0);
    lv_obj_set_style_border_width(bgHost_, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(bgHost_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(bgHost_, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bgHost_, lv_color_hex(WorkbenchColors::kBg), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bgHost_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_scrollable(bgHost_, false);
    lv_obj_set_clickable(bgHost_, false);

    // Full-width seamless vertical gradient scrim (zero visible box edges behind title text).
    scrim_ = lv_obj_create(root);
    lv_obj_set_size(scrim_, bgW, bgH);
    lv_obj_set_pos(scrim_, 0, 0);
    lv_obj_set_style_border_width(scrim_, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(scrim_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scrim_, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(scrim_, lv_color_hex(0x07090EU), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(scrim_, lv_color_hex(0x05060AU), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(scrim_, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scrim_, LV_OPA_COVER, LV_PART_MAIN);
    uint8_t topOpa = 175U;
    uint8_t botOpa = 210U;
    ScrimPairFor(builtLayout_, topOpa, botOpa);
    ApplySeamlessScrim(topOpa, botOpa);
    lv_obj_set_scrollable(scrim_, false);
    lv_obj_set_clickable(scrim_, false);

    const int32_t pad = isQvga ? 8 : (isWide ? 18 : 14);
    lv_obj_t* fg = MakeTransparentBox(root, LV_FLEX_FLOW_COLUMN, isQvga ? 6 : (isWide ? 10 : 8));
    lv_obj_set_size(fg, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_pad_all(fg, pad, LV_PART_MAIN);

    // Option 5 (Vinyl Split) hides duplicate top-right Queue; Playlist Picker has its own Cancel.
    const bool showTopQueue =
        !pickingPlaylist_ && (flipped_ || builtLayout_ != core::NowPlayingLayout::VinylSplit);
    BuildTopBar(fg, showTopQueue);

    if (pickingPlaylist_) {
        BuildPlaylistPickerOverlay(fg);
    } else if (flipped_) {
        BuildFlipOverlay(fg);
    } else {
        switch (builtLayout_) {
            case core::NowPlayingLayout::FloatingCapsule:
                BuildFloatingCapsuleBody(fg);
                break;
            case core::NowPlayingLayout::BottomDock:
                BuildBottomDockBody(fg);
                break;
            case core::NowPlayingLayout::Waveform:
                BuildWaveformBody(fg);
                break;
            case core::NowPlayingLayout::VinylSplit:
                BuildVinylSplitBody(fg);
                break;
        }
    }

    ApplyArtworkAndBackdrop();
    UpdateDynamicTextAndStates();
    if (playBtn_ != nullptr && !flipped_ && !pickingPlaylist_) {
        for (std::size_t i = 0; i < focusables_.size(); ++i) {
            if (focusables_[i] == playBtn_) {
                savedFocusIndex_ = i;
                break;
            }
        }
    }
    SetFocusIndex(savedFocusIndex_);
}

void WorkbenchNowPlayingScreen::DestroyView() {
    savedFocusIndex_ = FocusIndex();
    StopAmbientTimer();
    StopQueueEqTimer();
    ClearArtwork();
    focusables_.clear();
    queueEqBars_.fill(nullptr);
    bgHost_ = nullptr;
    bgGif_ = nullptr;
    scrim_ = nullptr;
    artBox_ = nullptr;
    artImg_ = nullptr;
    artPlaceholder_ = nullptr;
    artBadge_ = nullptr;
    artBadgeLbl_ = nullptr;
    artSizePx_ = 0U;
    queueCountLbl_ = nullptr;
    progressBar_ = nullptr;
    elapsedLbl_ = nullptr;
    remainLbl_ = nullptr;
    titleLbl_ = nullptr;
    artistLbl_ = nullptr;
    albumLbl_ = nullptr;
    genreLbl_ = nullptr;
    shuffleBtn_ = nullptr;
    shuffleIcon_ = nullptr;
    shuffleDot_ = nullptr;
    shuffleTextLbl_ = nullptr;
    playBtn_ = nullptr;
    playIcon_ = nullptr;
    repeatBtn_ = nullptr;
    repeatIcon_ = nullptr;
    repeatTextLbl_ = nullptr;
    starBtns_.fill(nullptr);
    starIcons_.fill(nullptr);
    waveBars_.fill(nullptr);
    ambientBars_.fill(nullptr);
    hasDecodedCover_ = false;
    root_ = nullptr;
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t WorkbenchNowPlayingScreen::FocusIndex() const {
    if (group_ == nullptr) {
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

void WorkbenchNowPlayingScreen::SetFocusIndex(std::size_t index) {
    if (focusables_.empty()) {
        savedFocusIndex_ = 0;
        return;
    }
    savedFocusIndex_ = std::min(index, focusables_.size() - 1);
    if (group_ != nullptr) {
        lv_group_focus_obj(focusables_[savedFocusIndex_]);
    }
}

void WorkbenchNowPlayingScreen::OnResize(const core::DisplayProfile& profile) {
    profile_ = profile;
}

bool WorkbenchNowPlayingScreen::HandleBack() {
    if (pickingPlaylist_) {
        pickingPlaylist_ = false;
        pendingRebuild_ = true;
        pendingResetFocus_ = true;
        return true;
    }
    if (flipped_) {
        flipped_ = false;
        pendingRebuild_ = true;
        pendingResetFocus_ = true;
        return true;
    }
    return false;
}

void WorkbenchNowPlayingScreen::RebuildWholeViewPreservingFocus(bool resetFocus) {
    if (root_ == nullptr) {
        return;
    }
    const std::size_t focus = resetFocus ? 0U : FocusIndex();
    lv_obj_t* host = root_;
    DestroyView();
    lv_obj_clean(host);
    BuildView(host, profile_);
    if (!resetFocus) {
        SetFocusIndex(focus);
        return;
    }
    if (flipped_ || pickingPlaylist_) {
        SetFocusIndex(0U);
        return;
    }
    for (std::size_t i = 0; i < focusables_.size(); ++i) {
        if (focusables_[i] == playBtn_) {
            SetFocusIndex(i);
            return;
        }
    }
    SetFocusIndex(0U);
}

void WorkbenchNowPlayingScreen::SyncFromState() {
    if (root_ == nullptr) {
        return;
    }
    const bool styleChanged = (theme_.GetSurfaceStyle() != builtSurfaceStyle_) ||
                              (theme_.IsLightMode() != builtLightMode_) ||
                              (theme_.IsLargeText() != builtLargeText_);
    const bool queueChangedExt =
        (flipped_ || profile_.layoutClass == core::LayoutClass::Wide) &&
        (state_.queueCursor != builtQueueCursor_ || ComputeQueueSignature() != builtQueueSig_);
    if (pendingRebuild_ || ActiveLayout() != builtLayout_ || styleChanged || queueChangedExt) {
        const bool reset = pendingResetFocus_ || (ActiveLayout() != builtLayout_);
        pendingRebuild_ = false;
        pendingResetFocus_ = false;
        RebuildWholeViewPreservingFocus(reset);
        return;
    }
    if (state_.sdAvailable != builtSdAvailable_) {
        RebuildWholeViewPreservingFocus(true);
        return;
    }
    if (!state_.sdAvailable) {
        return;
    }
    if (state_.displayAwake != lastDisplayAwake_) {
        lastDisplayAwake_ = state_.displayAwake;
        UpdatePlaybackPausing();
    }
    const uint32_t curId = state_.tracks.empty() ? 0U : state_.CurrentTrack().id;
    const bool needArtRefresh = (curId != lastTrackId_) || !artAttempted_ ||
                                (state_.animatedArtworkEnabled != lastAnimEnabled_);
    if (needArtRefresh) {
        lastAnimEnabled_ = state_.animatedArtworkEnabled;
        ApplyArtworkAndBackdrop();
    }
    UpdateDynamicTextAndStates();
}

void WorkbenchNowPlayingScreen::HandleAction(int actionId) {
    if (actionId == kActBack) {
        if (onBack_) {
            onBack_();
        }
        return;
    }
    if (actionId == kActFlip) {
        if (pickingPlaylist_) {
            pickingPlaylist_ = false;
        } else {
            flipped_ = !flipped_;
        }
        pendingRebuild_ = true;
        pendingResetFocus_ = true;
        return;
    }
    if (actionId == kActCancelPick) {
        pickingPlaylist_ = false;
        pendingRebuild_ = true;
        pendingResetFocus_ = true;
        return;
    }
    if (actionId == kActAddPlaylist) {
        pickingPlaylist_ = true;
        pendingRebuild_ = true;
        pendingResetFocus_ = true;
        return;
    }
    if (actionId == kActShuffle) {
        presenter_ != nullptr ? presenter_->ToggleShuffle() : state_.ToggleShuffle();
    } else if (actionId == kActPrev) {
        presenter_ != nullptr ? presenter_->Previous() : state_.PrevTrack();
    } else if (actionId == kActPlayPause) {
        presenter_ != nullptr ? presenter_->TogglePlayPause() : state_.TogglePlayPause();
    } else if (actionId == kActNext) {
        presenter_ != nullptr ? presenter_->Next() : state_.NextTrack();
    } else if (actionId == kActRepeat) {
        presenter_ != nullptr ? presenter_->CycleRepeatMode() : state_.CycleRepeat();
    }
    SyncFromState();
}

void WorkbenchNowPlayingScreen::HandleRate(uint8_t stars) {
    if (presenter_ != nullptr) {
        presenter_->SetCurrentRating(stars);
    } else {
        state_.SetCurrentRating(stars);
    }
    UpdateDynamicTextAndStates();
}

void WorkbenchNowPlayingScreen::HandleQueueJump(std::size_t queuePos) {
    if (presenter_ != nullptr) {
        presenter_->JumpToQueuePosition(queuePos);
    } else {
        state_.JumpToQueuePosition(queuePos);
    }
    flipped_ = false;
    pickingPlaylist_ = false;
    pendingRebuild_ = true;
    pendingResetFocus_ = true;
}

void WorkbenchNowPlayingScreen::HandlePickPlaylist(uint32_t playlistId) {
    if (presenter_ != nullptr) {
        const std::string msg = presenter_->AddCurrentTrackToPlaylistById(playlistId);
        if (toast_ != nullptr) {
            toast_->Show(msg, msg.rfind("Added:", 0) == 0 ? ToastKind::Success : ToastKind::Error);
        }
    }
    pickingPlaylist_ = false;
    pendingRebuild_ = true;
    pendingResetFocus_ = true;
}

void WorkbenchNowPlayingScreen::HandleSeekRatio(float ratio) {
    if (state_.tracks.empty()) {
        return;
    }
    const int64_t targetMs =
        static_cast<int64_t>(ratio * state_.CurrentTrack().durationSec * 1000.0f);
    const int64_t currentMs = static_cast<int64_t>(state_.elapsedSec) * 1000;
    if (presenter_ != nullptr) {
        presenter_->SeekRelativeMs(targetMs - currentMs);
    } else {
        state_.elapsedSec = static_cast<uint32_t>(std::max<int64_t>(0, targetMs / 1000));
    }
    UpdateDynamicTextAndStates();
}

void WorkbenchNowPlayingScreen::BuildSdRemovedCard(lv_obj_t* root) {
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(root, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, 8, LV_PART_MAIN);

    lv_obj_t* title = lv_label_create(root);
    lv_label_set_text(title, "microSD Card Not Inserted");
    lv_obj_set_style_text_color(title, lv_color_hex(WorkbenchColors::kDanger), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_14, LV_PART_MAIN);

    lv_obj_t* body = lv_label_create(root);
    lv_label_set_text(body, "Insert a microSD card to play music.");
    lv_obj_add_style(body, theme_.LabelMuted(), LV_PART_MAIN);
    lv_obj_set_style_text_font(body, &lv_font_montserrat_12, LV_PART_MAIN);

    if (!onBack_) {
        return;
    }
    lv_obj_t* btn = lv_button_create(root);
    lv_obj_add_style(btn, theme_.CardSm(), LV_PART_MAIN);
    theme_.ApplyFocusable(btn);
    lv_obj_set_style_pad_hor(btn, 14, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(btn, 7, LV_PART_MAIN);
    lv_obj_t* lbl = lv_label_create(btn);
    lv_label_set_text(lbl, "Back");
    lv_obj_add_style(lbl, theme_.LabelPrimary(), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, LV_PART_MAIN);
    AttachNpClick(btn, this, kActBack);
    lv_group_add_obj(group_, btn);
    focusables_.push_back(btn);
}

void WorkbenchNowPlayingScreen::BuildTopBar(lv_obj_t* parent, bool showQueueButton) {
    lv_obj_t* bar = MakeTransparentBox(parent, LV_FLEX_FLOW_ROW, 6);
    lv_obj_set_size(bar, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t* countPill = lv_obj_create(bar);
    lv_obj_set_size(countPill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    StyleGlassPill(countPill, 130U, 42U);
    lv_obj_set_style_radius(countPill, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(countPill, 9, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(countPill, 2, LV_PART_MAIN);
    lv_obj_set_scrollable(countPill, false);
    queueCountLbl_ = lv_label_create(countPill);
    lv_obj_set_style_text_color(queueCountLbl_, lv_color_hex(kNpText), LV_PART_MAIN);
    lv_obj_set_style_text_font(queueCountLbl_, &lv_font_montserrat_10, LV_PART_MAIN);

    if (!showQueueButton) {
        return;
    }
    lv_obj_t* flipBtn = lv_button_create(bar);
    StyleGlassPill(flipBtn, 128U, 48U);
    ApplyDarkStageFocusable(flipBtn, theme_.AccentHex(), 1);
    lv_obj_set_style_radius(flipBtn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(flipBtn, 9, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(flipBtn, 3, LV_PART_MAIN);
    lv_obj_set_style_pad_column(flipBtn, 5, LV_PART_MAIN);
    lv_obj_set_flex_flow(flipBtn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(flipBtn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    CreateMediaIcon(flipBtn, flipped_ ? MediaIcon::ChevronLeft : MediaIcon::QueueList, kNpText, 12);
    lv_obj_t* flipLbl = lv_label_create(flipBtn);
    lv_label_set_text(flipLbl, flipped_ ? "Cover" : "Queue");
    lv_obj_set_style_text_color(flipLbl, lv_color_hex(kNpText), LV_PART_MAIN);
    lv_obj_set_style_text_font(flipLbl, &lv_font_montserrat_10, LV_PART_MAIN);
    AttachNpClick(flipBtn, this, kActFlip);
    lv_group_add_obj(group_, flipBtn);
    focusables_.push_back(flipBtn);
}

void WorkbenchNowPlayingScreen::BuildInlineStars(lv_obj_t* parent, bool compact) {
    lv_obj_t* wrap = MakeTransparentBox(parent, LV_FLEX_FLOW_ROW, compact ? 3 : 5);
    lv_obj_set_size(wrap, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(wrap, 2, LV_PART_MAIN);
    for (uint8_t n = 1; n <= 5; ++n) {
        lv_obj_t* sb = lv_button_create(wrap);
        const int32_t sz = compact ? 20 : 24;
        lv_obj_set_size(sb, sz, sz);
        lv_obj_set_style_radius(sb, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_pad_all(sb, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(sb, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(sb, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(sb, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(sb, theme_.AccentHex(), 0);
        lv_obj_set_style_outline_pad(sb, 0, LV_PART_MAIN | LV_STATE_FOCUSED);
        lv_obj_set_style_outline_pad(sb, 0, LV_PART_MAIN | LV_STATE_FOCUS_KEY);
        lv_obj_t* icon = CreateMediaIcon(sb, MediaIcon::StarOutline, kNpStarOff, compact ? 13 : 15);
        lv_obj_center(icon);
        AttachNpClick(sb, this, static_cast<int>(n), /*kind=*/1);
        lv_group_add_obj(group_, sb);
        focusables_.push_back(sb);
        starBtns_[n - 1] = sb;
        starIcons_[n - 1] = icon;
    }
}

void WorkbenchNowPlayingScreen::BuildFlipOverlay(lv_obj_t* parent) {
    lv_obj_t* rateRow = lv_obj_create(parent);
    lv_obj_set_size(rateRow, LV_PCT(100), LV_SIZE_CONTENT);
    StyleGlassPill(rateRow, 145U, 42U);
    lv_obj_set_style_radius(rateRow, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(rateRow, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(rateRow, 5, LV_PART_MAIN);
    lv_obj_set_flex_flow(rateRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(rateRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(rateRow, false);

    BuildInlineStars(rateRow, /*compact=*/false);

    lv_obj_t* addBtn = lv_button_create(rateRow);
    StyleGlassPill(addBtn, 120U, 48U);
    ApplyDarkStageFocusable(addBtn, theme_.AccentHex(), 1);
    lv_obj_set_style_radius(addBtn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(addBtn, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(addBtn, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_column(addBtn, 5, LV_PART_MAIN);
    lv_obj_set_flex_flow(addBtn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(addBtn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    CreateMediaIcon(addBtn, MediaIcon::Plus, kNpText, 12);
    lv_obj_t* addLbl = lv_label_create(addBtn);
    lv_label_set_text(addLbl, "Playlist");
    lv_obj_set_style_text_color(addLbl, lv_color_hex(kNpText), LV_PART_MAIN);
    lv_obj_set_style_text_font(addLbl, &lv_font_montserrat_12, LV_PART_MAIN);
    AttachNpClick(addBtn, this, kActAddPlaylist);
    lv_group_add_obj(group_, addBtn);
    focusables_.push_back(addBtn);

    lv_obj_t* scroll = lv_obj_create(parent);
    lv_obj_set_width(scroll, LV_PCT(100));
    lv_obj_set_flex_grow(scroll, 1);
    lv_obj_set_height(scroll, 0);
    lv_obj_set_style_bg_opa(scroll, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(scroll, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scroll, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_right(scroll, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_row(scroll, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
    EnableAutoFadeScrollbar(scroll, false);

    if (state_.queue.empty()) {
        lv_obj_t* empty = lv_label_create(scroll);
        lv_label_set_text(empty, "Queue is empty");
        lv_obj_set_style_text_color(empty, lv_color_hex(kNpMuted), LV_PART_MAIN);
        lv_obj_set_style_text_font(empty, &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_set_style_pad_all(empty, 12, LV_PART_MAIN);
        return;
    }

    lv_obj_t* currentRow = nullptr;
    for (std::size_t q = 0; q < state_.queue.size(); ++q) {
        const std::size_t tIdx = state_.queue[q];
        if (tIdx >= state_.tracks.size()) {
            continue;
        }
        const TrackInfo& qt = state_.tracks[tIdx];
        const bool isCur = (q == state_.queueCursor);

        lv_obj_t* row = lv_button_create(scroll);
        lv_obj_set_style_radius(row, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(row, 10, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(row, 6, LV_PART_MAIN);
        lv_obj_set_style_pad_column(row, 6, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(row, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_color(
            row, lv_color_hex(isCur ? DarkAccentTintHex(theme_.AccentHex()) : 0x0F121AU),
            LV_PART_MAIN);
        lv_obj_set_style_bg_opa(row, isCur ? LV_OPA_COVER : 175U, LV_PART_MAIN);
        lv_obj_set_style_border_color(row, lv_color_hex(isCur ? theme_.AccentHex() : 0xFFFFFFU),
                                      LV_PART_MAIN);
        lv_obj_set_style_border_opa(row, isCur ? LV_OPA_COVER : 28U, LV_PART_MAIN);
        ApplyDarkStageFocusable(row, theme_.AccentHex(), 1);
        lv_obj_set_scroll_on_focus(row, true);
        lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        lv_obj_t* title = lv_label_create(row);
        lv_label_set_text(title, (std::to_string(q + 1) + ". " + qt.title).c_str());
        lv_obj_set_style_text_color(title, lv_color_hex(isCur ? theme_.AccentHex() : kNpText),
                                    LV_PART_MAIN);
        lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(title, 1);
        lv_obj_set_height(title, lv_font_get_line_height(&lv_font_montserrat_12) + 2);
        lv_obj_set_style_text_font(title, &lv_font_montserrat_12, LV_PART_MAIN);

        if (isCur) {
            lv_obj_t* eqWrap = MakeTransparentBox(row, LV_FLEX_FLOW_ROW, 1);
            lv_obj_set_size(eqWrap, 10, 10);
            lv_obj_set_flex_align(eqWrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END,
                                  LV_FLEX_ALIGN_END);
            for (int b = 0; b < 3; ++b) {
                queueEqBars_[b] = lv_obj_create(eqWrap);
                lv_obj_set_size(queueEqBars_[b], 2, 3 + b * 3);
                lv_obj_set_style_border_width(queueEqBars_[b], 0, LV_PART_MAIN);
                lv_obj_set_style_radius(queueEqBars_[b], 1, LV_PART_MAIN);
                lv_obj_set_style_bg_color(queueEqBars_[b], lv_color_hex(theme_.AccentHex()),
                                          LV_PART_MAIN);
                lv_obj_set_style_bg_opa(queueEqBars_[b], LV_OPA_COVER, LV_PART_MAIN);
                lv_obj_set_scrollable(queueEqBars_[b], false);
            }
            currentRow = row;
        }

        lv_obj_t* dur = lv_label_create(row);
        lv_label_set_text(dur, MusicViewState::FormatDuration(qt.durationSec).c_str());
        lv_obj_set_style_text_color(dur, lv_color_hex(kNpMuted), LV_PART_MAIN);
        lv_obj_set_style_text_font(dur, &lv_font_montserrat_12, LV_PART_MAIN);

        AttachNpClick(row, this, static_cast<int>(q), /*kind=*/2);
        lv_group_add_obj(group_, row);
        focusables_.push_back(row);
    }
    if (currentRow != nullptr) {
        lv_obj_update_layout(scroll);
        lv_obj_scroll_to_view(currentRow, LV_ANIM_OFF);
        if (state_.isPlaying) {
            StartQueueEqTimer();
        }
    }
}

void WorkbenchNowPlayingScreen::BuildPlaylistPickerOverlay(lv_obj_t* parent) {
    lv_obj_t* hdrRow = lv_obj_create(parent);
    lv_obj_set_size(hdrRow, LV_PCT(100), LV_SIZE_CONTENT);
    StyleGlassPill(hdrRow, 145U, 42U);
    lv_obj_set_style_radius(hdrRow, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(hdrRow, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(hdrRow, 6, LV_PART_MAIN);
    lv_obj_set_flex_flow(hdrRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdrRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(hdrRow, false);

    lv_obj_t* hdrLbl = lv_label_create(hdrRow);
    lv_label_set_text(hdrLbl, "Add to Playlist");
    lv_obj_set_style_text_color(hdrLbl, lv_color_hex(kNpText), LV_PART_MAIN);
    lv_obj_set_style_text_font(hdrLbl, &lv_font_montserrat_12, LV_PART_MAIN);

    lv_obj_t* cancelBtn = lv_button_create(hdrRow);
    StyleGlassPill(cancelBtn, 110U, 42U);
    ApplyDarkStageFocusable(cancelBtn, theme_.AccentHex(), 1);
    lv_obj_set_style_radius(cancelBtn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(cancelBtn, 9, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(cancelBtn, 3, LV_PART_MAIN);
    lv_obj_t* cancelLbl = lv_label_create(cancelBtn);
    lv_label_set_text(cancelLbl, "Cancel");
    lv_obj_set_style_text_color(cancelLbl, lv_color_hex(kNpSub), LV_PART_MAIN);
    lv_obj_set_style_text_font(cancelLbl, &lv_font_montserrat_12, LV_PART_MAIN);
    AttachNpClick(cancelBtn, this, kActCancelPick);
    lv_group_add_obj(group_, cancelBtn);
    focusables_.push_back(cancelBtn);

    lv_obj_t* scroll = lv_obj_create(parent);
    lv_obj_set_width(scroll, LV_PCT(100));
    lv_obj_set_flex_grow(scroll, 1);
    lv_obj_set_height(scroll, 0);
    lv_obj_set_style_bg_opa(scroll, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(scroll, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scroll, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(scroll, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
    EnableAutoFadeScrollbar(scroll);

    auto addRow = [this, scroll](const std::string& label, const std::string& right,
                                 uint32_t playlistId, bool accent) {
        lv_obj_t* row = lv_button_create(scroll);
        lv_obj_set_style_radius(row, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(row, 10, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(row, 7, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(row, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_color(
            row, lv_color_hex(accent ? DarkAccentTintHex(theme_.AccentHex()) : 0x0F121AU),
            LV_PART_MAIN);
        lv_obj_set_style_bg_opa(row, accent ? LV_OPA_COVER : 175U, LV_PART_MAIN);
        lv_obj_set_style_border_color(row, lv_color_hex(accent ? theme_.AccentHex() : 0xFFFFFFU),
                                      LV_PART_MAIN);
        lv_obj_set_style_border_opa(row, accent ? LV_OPA_COVER : 28U, LV_PART_MAIN);
        ApplyDarkStageFocusable(row, theme_.AccentHex(), 1);
        lv_obj_set_scroll_on_focus(row, true);
        lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        lv_obj_t* t = lv_label_create(row);
        lv_label_set_text(t, label.c_str());
        lv_obj_set_style_text_color(t, lv_color_hex(accent ? theme_.AccentHex() : kNpText),
                                    LV_PART_MAIN);
        lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(t, 1);
        lv_obj_set_height(t, lv_font_get_line_height(&lv_font_montserrat_12) + 2);
        lv_obj_set_style_text_font(t, &lv_font_montserrat_12, LV_PART_MAIN);

        if (!right.empty()) {
            lv_obj_t* r = lv_label_create(row);
            lv_label_set_text(r, right.c_str());
            lv_obj_set_style_text_color(r, lv_color_hex(kNpMuted), LV_PART_MAIN);
            lv_obj_set_style_text_font(r, &lv_font_montserrat_12, LV_PART_MAIN);
        }
        AttachNpClick(row, this, static_cast<int>(playlistId), /*kind=*/3);
        lv_group_add_obj(group_, row);
        focusables_.push_back(row);
    };

    for (const PlaylistInfo& pl : state_.playlists) {
        addRow(pl.name, std::to_string(pl.trackIndices.size()) + " tracks", pl.id, false);
    }
    addRow("+ New Playlist", "", 0U, true);
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildArtBox(lv_obj_t* parent, uint16_t sizePx,
                                                 int32_t radius) {
    artSizePx_ = sizePx;
    artBox_ = lv_obj_create(parent);
    lv_obj_set_size(artBox_, sizePx, sizePx);
    lv_obj_set_style_radius(artBox_, radius, LV_PART_MAIN);
    lv_obj_set_style_bg_color(artBox_, lv_color_hex(WorkbenchColors::kSurfaceAlt), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(artBox_, lv_color_hex(WorkbenchColors::kBg), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(artBox_, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(artBox_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(artBox_, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_border_opa(artBox_, 44U, LV_PART_MAIN);
    lv_obj_set_style_border_width(artBox_, 1, LV_PART_MAIN);
    lv_obj_set_style_pad_all(artBox_, 0, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(artBox_, true, LV_PART_MAIN);
    lv_obj_set_scrollable(artBox_, false);
    lv_obj_set_clickable(artBox_, false);

    artPlaceholder_ = theme_.CreateVinylPlaceholder(artBox_, sizePx);
    theme_.CreateCoverCornerBadge(artBox_, artBadge_, artBadgeLbl_);
    return artBox_;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildVinylArtGroup(lv_obj_t* parent, uint16_t artSizePx) {
    const int32_t peek = std::max<int32_t>(26, artSizePx / 3);
    lv_obj_t* holder = lv_obj_create(parent);
    lv_obj_set_size(holder, artSizePx + peek, artSizePx);
    lv_obj_set_style_bg_opa(holder, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(holder, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(holder, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(holder, false);
    lv_obj_set_clickable(holder, false);

    const int32_t discSz = artSizePx - 4;
    lv_obj_t* disc = lv_obj_create(holder);
    lv_obj_set_size(disc, discSz, discSz);
    lv_obj_set_pos(disc, peek, 2);
    lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(disc, lv_color_hex(0x0E1015U), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(disc, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(disc, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_border_opa(disc, 42U, LV_PART_MAIN);
    lv_obj_set_style_pad_all(disc, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(disc, false);
    lv_obj_set_clickable(disc, false);
    for (int32_t step = 18; step < discSz - 28; step += 16) {
        lv_obj_t* ring = lv_obj_create(disc);
        lv_obj_set_size(ring, discSz - step, discSz - step);
        lv_obj_center(ring);
        lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(ring, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(ring, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
        lv_obj_set_style_border_opa(ring, 20U, LV_PART_MAIN);
        lv_obj_set_scrollable(ring, false);
        lv_obj_set_clickable(ring, false);
    }

    lv_obj_t* cov = BuildArtBox(holder, artSizePx, 10);
    lv_obj_set_pos(cov, 0, 0);
    return holder;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildSlimScrubber(lv_obj_t* parent, uint32_t fillHex,
                                                     bool showRemaining) {
    showRemainingTime_ = showRemaining;
    lv_obj_t* wrap = MakeTransparentBox(parent, LV_FLEX_FLOW_COLUMN, 4);
    lv_obj_set_size(wrap, LV_PCT(100), LV_SIZE_CONTENT);

    progressBar_ = lv_bar_create(wrap);
    lv_obj_set_size(progressBar_, LV_PCT(100), 4);
    lv_obj_set_style_bg_color(progressBar_, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(progressBar_, 64U, LV_PART_MAIN);
    lv_obj_set_style_radius(progressBar_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(progressBar_, lv_color_hex(fillHex), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(progressBar_, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(progressBar_, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_bar_set_range(progressBar_, 0, 1000);
    lv_obj_set_clickable(progressBar_, true);
    lv_obj_add_event_cb(progressBar_, &BarSeekCb, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(progressBar_, &BarSeekCb, LV_EVENT_PRESSING, this);

    lv_obj_t* times = MakeTransparentBox(wrap, LV_FLEX_FLOW_ROW, 4);
    lv_obj_set_size(times, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(times, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    elapsedLbl_ = lv_label_create(times);
    lv_obj_set_style_text_color(elapsedLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    lv_obj_set_style_text_font(elapsedLbl_, &lv_font_montserrat_10, LV_PART_MAIN);
    remainLbl_ = lv_label_create(times);
    lv_obj_set_style_text_color(remainLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    lv_obj_set_style_text_font(remainLbl_, &lv_font_montserrat_10, LV_PART_MAIN);
    return wrap;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildWaveformScrubber(lv_obj_t* parent, bool compact) {
    showRemainingTime_ = false;
    lv_obj_t* wrap = MakeTransparentBox(parent, LV_FLEX_FLOW_COLUMN, 4);
    lv_obj_set_size(wrap, LV_PCT(100), LV_SIZE_CONTENT);

    lv_obj_t* bars = MakeTransparentBox(wrap, LV_FLEX_FLOW_ROW, 2);
    lv_obj_set_size(bars, LV_PCT(100), compact ? 28 : 40);
    lv_obj_set_flex_align(bars, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_clickable(bars, true);
    lv_obj_add_event_cb(bars, &BarSeekCb, LV_EVENT_CLICKED, this);
    lv_obj_add_event_cb(bars, &BarSeekCb, LV_EVENT_PRESSING, this);

    static constexpr uint8_t kWaveShape[kWaveBarCount] = {
        30, 48, 72, 42, 92, 56, 36, 78, 96, 62, 86, 100, 52, 74,
        44, 84, 68, 38, 58, 92, 46, 72, 98, 60, 86, 52,  36, 64,
    };
    const int32_t maxH = compact ? 26 : 38;
    for (std::size_t i = 0; i < kWaveBarCount; ++i) {
        lv_obj_t* b = lv_obj_create(bars);
        lv_obj_set_size(b, compact ? 3 : 4, std::max<int32_t>(5, (maxH * kWaveShape[i]) / 100));
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_border_width(b, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_color(b, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(b, 64U, LV_PART_MAIN);
        lv_obj_set_scrollable(b, false);
        lv_obj_set_clickable(b, false);
        waveBars_[i] = b;
    }

    lv_obj_t* times = MakeTransparentBox(wrap, LV_FLEX_FLOW_ROW, 4);
    lv_obj_set_size(times, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(times, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    elapsedLbl_ = lv_label_create(times);
    lv_obj_set_style_text_color(elapsedLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    lv_obj_set_style_text_font(elapsedLbl_, &lv_font_montserrat_10, LV_PART_MAIN);
    remainLbl_ = lv_label_create(times);
    lv_obj_set_style_text_color(remainLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    lv_obj_set_style_text_font(remainLbl_, &lv_font_montserrat_10, LV_PART_MAIN);
    return wrap;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildShuffleToggle(lv_obj_t* parent, int32_t iconPx) {
    lv_obj_t* b = lv_button_create(parent);
    lv_obj_set_size(b, 28, 28);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(b, 2, LV_PART_MAIN);
    ApplyDarkStageFocusable(b, theme_.AccentHex(), 0);
    shuffleIcon_ = CreateMediaIcon(b, MediaIcon::Shuffle, kNpSub, iconPx);
    shuffleDot_ = lv_obj_create(b);
    lv_obj_set_size(shuffleDot_, 4, 4);
    lv_obj_set_style_radius(shuffleDot_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(shuffleDot_, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(shuffleDot_, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(shuffleDot_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_scrollable(shuffleDot_, false);
    lv_obj_set_clickable(shuffleDot_, false);
    lv_obj_set_hidden(shuffleDot_, true);
    AttachNpClick(b, this, kActShuffle);
    lv_group_add_obj(group_, b);
    focusables_.push_back(b);
    shuffleBtn_ = b;
    return b;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildRepeatToggle(lv_obj_t* parent, int32_t iconPx) {
    lv_obj_t* b = lv_button_create(parent);
    lv_obj_set_size(b, 28, 28);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
    ApplyDarkStageFocusable(b, theme_.AccentHex(), 0);
    repeatIcon_ = CreateMediaIcon(b, MediaIcon::Repeat, kNpSub, iconPx);
    lv_obj_center(repeatIcon_);
    AttachNpClick(b, this, kActRepeat);
    lv_group_add_obj(group_, b);
    focusables_.push_back(b);
    repeatBtn_ = b;
    return b;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildCapsuleTransport(lv_obj_t* parent, bool compact) {
    useDarkPlayGlyph_ = true;
    lv_obj_t* wrap = MakeTransparentBox(parent, LV_FLEX_FLOW_COLUMN, compact ? 4 : 6);
    lv_obj_set_size(wrap, LV_PCT(100), LV_SIZE_CONTENT);

    lv_obj_t* cap = lv_obj_create(wrap);
    lv_obj_set_size(cap, LV_PCT(100), compact ? 46 : 56);
    const bool isGlassCap = (theme_.GetSurfaceStyle() != core::SurfaceStyle::Solid);
    StyleGlassPill(cap, isGlassCap ? 46U : 170U, isGlassCap ? 105U : 56U,
                   isGlassCap ? 0xFFFFFFU : 0x161B2AU);
    lv_obj_set_style_radius(cap, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_flex_flow(cap, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(cap, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(cap, false);

    auto makePlain = [this, cap, compact](MediaIcon ico, int action) {
        lv_obj_t* b = lv_button_create(cap);
        lv_obj_set_size(b, compact ? 30 : 34, compact ? 30 : 34);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(b, theme_.AccentHex(), 0);
        lv_obj_center(CreateMediaIcon(b, ico, kNpText, compact ? 16 : 19));
        AttachNpClick(b, this, action);
        lv_group_add_obj(group_, b);
        focusables_.push_back(b);
    };

    makePlain(MediaIcon::Prev, kActPrev);
    playBtn_ = lv_button_create(cap);
    const int32_t ps = compact ? 36 : 44;
    lv_obj_set_size(playBtn_, ps, ps);
    lv_obj_set_style_radius(playBtn_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(playBtn_, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(playBtn_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(playBtn_, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(playBtn_, 0, LV_PART_MAIN);
    ApplyDarkStageFocusable(playBtn_, theme_.AccentHex(), 0);
    playIcon_ = CreateMediaIcon(playBtn_, MediaIcon::Play, kNpDarkGlyph, compact ? 17 : 20);
    lv_obj_center(playIcon_);
    AttachNpClick(playBtn_, this, kActPlayPause);
    lv_group_add_obj(group_, playBtn_);
    focusables_.push_back(playBtn_);
    makePlain(MediaIcon::Next, kActNext);

    lv_obj_t* tg = MakeTransparentBox(wrap, LV_FLEX_FLOW_ROW, 8);
    lv_obj_set_size(tg, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(tg, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    BuildShuffleToggle(tg, compact ? 13 : 15);
    BuildRepeatToggle(tg, compact ? 13 : 15);
    return wrap;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildDockTransport(lv_obj_t* parent, bool compact) {
    useDarkPlayGlyph_ = true;
    lv_obj_t* row = MakeTransparentBox(parent, LV_FLEX_FLOW_ROW, 6);
    lv_obj_set_size(row, LV_PCT(100), compact ? 46 : 56);
    const bool isGlassDock = (theme_.GetSurfaceStyle() != core::SurfaceStyle::Solid);
    StyleGlassPill(row, isGlassDock ? 36U : 140U, isGlassDock ? 96U : 44U,
                   isGlassDock ? 0xFFFFFFU : 0x121622U);
    lv_obj_set_style_radius(row, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(row, compact ? 10 : 14, LV_PART_MAIN);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    BuildShuffleToggle(row, compact ? 14 : 16);

    lv_obj_t* mid = MakeTransparentBox(row, LV_FLEX_FLOW_ROW, compact ? 16 : 26);
    lv_obj_set_size(mid, LV_SIZE_CONTENT, LV_PCT(100));
    lv_obj_set_flex_align(mid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    auto makePlain = [this, mid, compact](MediaIcon ico, int action) {
        lv_obj_t* b = lv_button_create(mid);
        lv_obj_set_size(b, compact ? 30 : 36, compact ? 30 : 36);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(b, theme_.AccentHex(), 0);
        lv_obj_center(CreateMediaIcon(b, ico, kNpText, compact ? 18 : 22));
        AttachNpClick(b, this, action);
        lv_group_add_obj(group_, b);
        focusables_.push_back(b);
    };

    makePlain(MediaIcon::Prev, kActPrev);
    playBtn_ = lv_button_create(mid);
    const int32_t ps = compact ? 34 : 42;
    lv_obj_set_size(playBtn_, ps, ps);
    lv_obj_set_style_radius(playBtn_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(playBtn_, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(playBtn_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(playBtn_, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(playBtn_, 0, LV_PART_MAIN);
    ApplyDarkStageFocusable(playBtn_, theme_.AccentHex(), 0);
    playIcon_ = CreateMediaIcon(playBtn_, MediaIcon::Play, kNpDarkGlyph, compact ? 18 : 21);
    lv_obj_center(playIcon_);
    AttachNpClick(playBtn_, this, kActPlayPause);
    lv_group_add_obj(group_, playBtn_);
    focusables_.push_back(playBtn_);
    makePlain(MediaIcon::Next, kActNext);

    BuildRepeatToggle(row, compact ? 14 : 16);
    return row;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildWaveformTransport(lv_obj_t* parent, bool compact) {
    useDarkPlayGlyph_ = false;
    lv_obj_t* row = MakeTransparentBox(parent, LV_FLEX_FLOW_ROW, 4);
    lv_obj_set_size(row, LV_PCT(100), compact ? 48 : 56);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    BuildShuffleToggle(row, compact ? 13 : 15);
    const bool isGlassWave = (theme_.GetSurfaceStyle() != core::SurfaceStyle::Solid);
    auto makeRing = [this, row, compact, isGlassWave](MediaIcon ico, int action) {
        lv_obj_t* c = lv_button_create(row);
        const int32_t sz = compact ? 30 : 38;
        lv_obj_set_size(c, sz, sz);
        StyleGlassPill(c, isGlassWave ? 42U : 155U, isGlassWave ? 92U : 52U,
                       isGlassWave ? 0xFFFFFFU : 0x05070CU);
        lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_pad_all(c, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(c, theme_.AccentHex(), 1);
        lv_obj_center(CreateMediaIcon(c, ico, kNpText, compact ? 14 : 16));
        AttachNpClick(c, this, action);
        lv_group_add_obj(group_, c);
        focusables_.push_back(c);
    };

    makeRing(MediaIcon::Prev, kActPrev);
    playBtn_ = lv_button_create(row);
    const int32_t ps = compact ? 36 : 44;
    lv_obj_set_size(playBtn_, ps, ps);
    lv_obj_set_style_radius(playBtn_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(playBtn_, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(playBtn_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(playBtn_, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(playBtn_, 0, LV_PART_MAIN);
    ApplyDarkStageFocusable(playBtn_, 0xFFFFFFU, 0);
    playIcon_ = CreateMediaIcon(playBtn_, MediaIcon::Play, 0xFFFFFFU, compact ? 17 : 20);
    lv_obj_center(playIcon_);
    AttachNpClick(playBtn_, this, kActPlayPause);
    lv_group_add_obj(group_, playBtn_);
    focusables_.push_back(playBtn_);
    makeRing(MediaIcon::Next, kActNext);

    BuildRepeatToggle(row, compact ? 13 : 15);
    return row;
}

lv_obj_t* WorkbenchNowPlayingScreen::BuildVinylTransport(lv_obj_t* parent, bool compact) {
    useDarkPlayGlyph_ = false;
    lv_obj_t* trans = MakeTransparentBox(parent, LV_FLEX_FLOW_ROW, compact ? 14 : 20);
    lv_obj_set_size(trans, LV_PCT(100), compact ? 46 : 54);
    lv_obj_set_flex_align(trans, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    auto makePlain = [this, trans, compact](MediaIcon ico, int action) {
        lv_obj_t* b = lv_button_create(trans);
        lv_obj_set_size(b, compact ? 28 : 34, compact ? 28 : 34);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_pad_all(b, 0, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(b, theme_.AccentHex(), 0);
        lv_obj_center(CreateMediaIcon(b, ico, kNpText, compact ? 16 : 20));
        AttachNpClick(b, this, action);
        lv_group_add_obj(group_, b);
        focusables_.push_back(b);
    };

    makePlain(MediaIcon::Prev, kActPrev);
    playBtn_ = lv_button_create(trans);
    const int32_t ps = compact ? 34 : 42;
    lv_obj_set_size(playBtn_, ps, ps);
    lv_obj_set_style_radius(playBtn_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    const bool isGlassVinyl = (theme_.GetSurfaceStyle() != core::SurfaceStyle::Solid);
    lv_obj_set_style_bg_color(playBtn_, lv_color_hex(isGlassVinyl ? 0xFFFFFFU : 0x0B0E14U),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_opa(playBtn_, isGlassVinyl ? 46U : 170U, LV_PART_MAIN);
    lv_obj_set_style_border_width(playBtn_, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(playBtn_, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
    lv_obj_set_style_border_opa(playBtn_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(playBtn_, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(playBtn_, 0, LV_PART_MAIN);
    ApplyDarkStageFocusable(playBtn_, 0xFFFFFFU, 2);
    playIcon_ = CreateMediaIcon(playBtn_, MediaIcon::Play, 0xFFFFFFU, compact ? 16 : 19);
    lv_obj_center(playIcon_);
    AttachNpClick(playBtn_, this, kActPlayPause);
    lv_group_add_obj(group_, playBtn_);
    focusables_.push_back(playBtn_);
    makePlain(MediaIcon::Next, kActNext);
    return trans;
}

void WorkbenchNowPlayingScreen::BuildMicroActionRow(lv_obj_t* parent) {
    lv_obj_t* micro = MakeTransparentBox(parent, LV_FLEX_FLOW_ROW, 6);
    lv_obj_set_size(micro, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(micro, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    auto makeMicro = [this, micro](MediaIcon ico, const char* txt, int action,
                                   lv_obj_t*& outBtn, lv_obj_t*& outIcon, lv_obj_t*& outLbl) {
        lv_obj_t* b = lv_button_create(micro);
        lv_obj_set_size(b, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(b, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(b, 5, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(b, 2, LV_PART_MAIN);
        lv_obj_set_style_pad_column(b, 4, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(b, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        ApplyDarkStageFocusable(b, theme_.AccentHex(), 0);
        outIcon = CreateMediaIcon(b, ico, kNpMuted, 12);
        outLbl = lv_label_create(b);
        lv_label_set_text(outLbl, txt);
        lv_obj_set_style_text_color(outLbl, lv_color_hex(kNpMuted), LV_PART_MAIN);
        lv_obj_set_style_text_font(outLbl, &lv_font_montserrat_10, LV_PART_MAIN);
        AttachNpClick(b, this, action);
        lv_group_add_obj(group_, b);
        focusables_.push_back(b);
        outBtn = b;
    };

    lv_obj_t* qBtn = nullptr;
    lv_obj_t* qIcon = nullptr;
    lv_obj_t* qLbl = nullptr;
    makeMicro(MediaIcon::Shuffle, "Shuffle", kActShuffle, shuffleBtn_, shuffleIcon_,
              shuffleTextLbl_);
    makeMicro(MediaIcon::Repeat, "Repeat", kActRepeat, repeatBtn_, repeatIcon_, repeatTextLbl_);
    makeMicro(MediaIcon::QueueList, "Queue", kActFlip, qBtn, qIcon, qLbl);
}

void WorkbenchNowPlayingScreen::BuildFloatingCapsuleBody(lv_obj_t* parent) {
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const bool isCompact = (profile_.layoutClass == core::LayoutClass::Compact);
    const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

    lv_obj_t* body = MakeTransparentBox(parent,
                                        isCompact ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW,
                                        isQvga ? 10 : (isWide ? 18 : 16));
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_height(body, 0);
    lv_obj_set_flex_align(body, isCompact ? LV_FLEX_ALIGN_SPACE_BETWEEN : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    const uint16_t artSz = isQvga ? 88 : (isCompact ? 174 : (isWide ? 204 : 176));
    BuildArtBox(body, artSz, 14);

    lv_obj_t* right = MakeTransparentBox(body, LV_FLEX_FLOW_COLUMN, isQvga ? 4 : 10);
    lv_obj_set_size(right, isCompact ? LV_PCT(100) : 0, LV_SIZE_CONTENT);
    if (!isCompact) {
        lv_obj_set_flex_grow(right, 1);
    }
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t* meta = MakeTransparentBox(right, LV_FLEX_FLOW_COLUMN, isQvga ? 1 : 2);
    lv_obj_set_size(meta, LV_PCT(100), LV_SIZE_CONTENT);
    titleLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(titleLbl_, lv_color_hex(kNpText), LV_PART_MAIN);
    if (isCompact) {
        lv_obj_set_style_text_align(titleLbl_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }
    SetSingleLine(titleLbl_, theme_.ScaleFont(isQvga ? &lv_font_montserrat_12
                                                     : (isWide ? &lv_font_montserrat_22
                                                               : &lv_font_montserrat_18)));
    artistLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(artistLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    if (isCompact) {
        lv_obj_set_style_text_align(artistLbl_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }
    SetSingleLine(artistLbl_, theme_.ScaleFont(isQvga ? &lv_font_montserrat_10
                                                      : &lv_font_montserrat_12));

    BuildSlimScrubber(right, theme_.AccentHex(), /*showRemaining=*/true);
    BuildCapsuleTransport(right, isQvga);

    if (isWide) {
        BuildUpNextCard(body);
    }
}

void WorkbenchNowPlayingScreen::BuildBottomDockBody(lv_obj_t* parent) {
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const bool isCompact = (profile_.layoutClass == core::LayoutClass::Compact);
    const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

    lv_obj_t* wrap = MakeTransparentBox(parent, LV_FLEX_FLOW_COLUMN, isQvga ? 8 : 12);
    lv_obj_set_width(wrap, LV_PCT(100));
    lv_obj_set_flex_grow(wrap, 1);
    lv_obj_set_height(wrap, 0);
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);

    lv_obj_t* top = MakeTransparentBox(wrap, isCompact ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW,
                                       isQvga ? 10 : (isWide ? 18 : 16));
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_flex_grow(top, 1);
    lv_obj_set_height(top, 0);
    lv_obj_set_flex_align(top, isCompact ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    const uint16_t artSz = isQvga ? 86 : (isCompact ? 176 : (isWide ? 184 : 138));
    BuildArtBox(top, artSz, 14);

    lv_obj_t* meta = MakeTransparentBox(top, LV_FLEX_FLOW_COLUMN, isQvga ? 2 : 4);
    lv_obj_set_size(meta, isCompact ? LV_PCT(100) : 0, LV_SIZE_CONTENT);
    if (isCompact) {
        lv_obj_set_flex_align(meta, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
    } else {
        lv_obj_set_flex_grow(meta, 1);
    }
    if (!isQvga) {
        lv_obj_t* genrePill = lv_obj_create(meta);
        lv_obj_set_size(genrePill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_color(genrePill, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(genrePill, 72U, LV_PART_MAIN);
        lv_obj_set_style_border_width(genrePill, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(genrePill, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
        lv_obj_set_style_border_opa(genrePill, 165U, LV_PART_MAIN);
        lv_obj_set_style_radius(genrePill, 4, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(genrePill, 6, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(genrePill, 2, LV_PART_MAIN);
        lv_obj_set_scrollable(genrePill, false);
        genreLbl_ = lv_label_create(genrePill);
        lv_obj_set_style_text_color(genreLbl_, lv_color_hex(kNpText), LV_PART_MAIN);
        lv_obj_set_style_text_font(genreLbl_, &lv_font_montserrat_10, LV_PART_MAIN);
    }
    titleLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(titleLbl_, lv_color_hex(kNpText), LV_PART_MAIN);
    if (isCompact) {
        lv_obj_set_style_text_align(titleLbl_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }
    SetSingleLine(titleLbl_, isQvga ? &lv_font_montserrat_14
                                    : (isWide ? &lv_font_montserrat_24 : &lv_font_montserrat_20));
    artistLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(artistLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    if (isCompact) {
        lv_obj_set_style_text_align(artistLbl_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }
    SetSingleLine(artistLbl_, isQvga ? &lv_font_montserrat_12 : &lv_font_montserrat_14);
    albumLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(albumLbl_, lv_color_hex(kNpMuted), LV_PART_MAIN);
    if (isCompact) {
        lv_obj_set_style_text_align(albumLbl_, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }
    SetSingleLine(albumLbl_, &lv_font_montserrat_12);

    if (isWide) {
        BuildUpNextCard(top);
    }

    lv_obj_t* dock = MakeTransparentBox(wrap, LV_FLEX_FLOW_COLUMN, isQvga ? 4 : 8);
    lv_obj_set_size(dock, LV_PCT(100), LV_SIZE_CONTENT);
    BuildSlimScrubber(dock, theme_.AccentHex(), /*showRemaining=*/true);
    BuildDockTransport(dock, isQvga);
}

void WorkbenchNowPlayingScreen::BuildWaveformBody(lv_obj_t* parent) {
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const bool isCompact = (profile_.layoutClass == core::LayoutClass::Compact);
    const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

    lv_obj_t* body = MakeTransparentBox(parent,
                                        isCompact ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW,
                                        isQvga ? 10 : (isWide ? 18 : 16));
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_height(body, 0);
    lv_obj_set_flex_align(body, isCompact ? LV_FLEX_ALIGN_SPACE_BETWEEN : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    const uint16_t artSz = isQvga ? 88 : (isCompact ? 166 : (isWide ? 196 : 158));
    BuildArtBox(body, artSz, 10);

    lv_obj_t* right = MakeTransparentBox(body, LV_FLEX_FLOW_COLUMN, isQvga ? 4 : 12);
    lv_obj_set_size(right, isCompact ? LV_PCT(100) : 0, LV_SIZE_CONTENT);
    if (!isCompact) {
        lv_obj_set_flex_grow(right, 1);
    }
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t* meta = MakeTransparentBox(right, LV_FLEX_FLOW_COLUMN, isQvga ? 1 : 2);
    lv_obj_set_size(meta, LV_PCT(100), LV_SIZE_CONTENT);
    titleLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(titleLbl_, lv_color_hex(kNpText), LV_PART_MAIN);
    SetSingleLine(titleLbl_, theme_.ScaleFont(isQvga ? &lv_font_montserrat_12
                                                     : (isWide ? &lv_font_montserrat_22
                                                               : &lv_font_montserrat_18)));
    artistLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(artistLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    SetSingleLine(artistLbl_, &lv_font_montserrat_10);

    BuildWaveformScrubber(right, isQvga);
    BuildWaveformTransport(right, isQvga);

    if (isWide) {
        BuildUpNextCard(body);
    }
}

void WorkbenchNowPlayingScreen::BuildVinylSplitBody(lv_obj_t* parent) {
    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const bool isCompact = (profile_.layoutClass == core::LayoutClass::Compact);
    const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

    lv_obj_t* body = MakeTransparentBox(parent,
                                        isCompact ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW,
                                        isQvga ? 8 : (isWide ? 18 : 14));
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_height(body, 0);
    lv_obj_set_flex_align(body, isCompact ? LV_FLEX_ALIGN_SPACE_BETWEEN : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    const uint16_t artSz = isQvga ? 76 : (isCompact ? 152 : (isWide ? 184 : 150));
    BuildVinylArtGroup(body, artSz);

    lv_obj_t* right = MakeTransparentBox(body, LV_FLEX_FLOW_COLUMN, isQvga ? 3 : 8);
    lv_obj_set_size(right, isCompact ? LV_PCT(100) : 0, LV_SIZE_CONTENT);
    if (!isCompact) {
        lv_obj_set_flex_grow(right, 1);
    }
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t* meta = MakeTransparentBox(right, LV_FLEX_FLOW_COLUMN, isQvga ? 1 : 2);
    lv_obj_set_size(meta, LV_PCT(100), LV_SIZE_CONTENT);
    titleLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(titleLbl_, lv_color_hex(kNpText), LV_PART_MAIN);
    SetSingleLine(titleLbl_, theme_.ScaleFont(isQvga ? &lv_font_montserrat_12
                                                     : (isWide ? &lv_font_montserrat_22
                                                               : &lv_font_montserrat_18)));
    artistLbl_ = lv_label_create(meta);
    lv_obj_set_style_text_color(artistLbl_, lv_color_hex(kNpSub), LV_PART_MAIN);
    SetSingleLine(artistLbl_, theme_.ScaleFont(isQvga ? &lv_font_montserrat_10
                                                      : &lv_font_montserrat_12));
    if (!isQvga) {
        albumLbl_ = lv_label_create(meta);
        lv_obj_set_style_text_color(albumLbl_, lv_color_hex(kNpMuted), LV_PART_MAIN);
        SetSingleLine(albumLbl_, theme_.ScaleFont(&lv_font_montserrat_10));
    }

    lv_obj_t* starRow = MakeTransparentBox(meta, LV_FLEX_FLOW_ROW, 4);
    lv_obj_set_size(starRow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(starRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    BuildInlineStars(starRow, isQvga);
    lv_obj_t* codec = lv_label_create(starRow);
    lv_label_set_text(codec, "MP3");
    lv_obj_set_style_text_color(codec, lv_color_hex(kNpMuted), LV_PART_MAIN);
    lv_obj_set_style_text_font(codec, &lv_font_montserrat_10, LV_PART_MAIN);

    BuildSlimScrubber(right, theme_.AccentHex(), /*showRemaining=*/true);
    BuildVinylTransport(right, isQvga);
    BuildMicroActionRow(right);

    if (isWide) {
        BuildUpNextCard(body);
    }
}

void WorkbenchNowPlayingScreen::BuildUpNextCard(lv_obj_t* parent) {
    lv_obj_t* card = lv_obj_create(parent);
    StyleGlassPill(card, 130U, 42U);
    lv_obj_set_style_radius(card, 14, LV_PART_MAIN);
    lv_obj_set_size(card, 196, LV_PCT(100));
    lv_obj_set_style_pad_all(card, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_row(card, 5, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(card, LV_DIR_VER);
    EnableAutoFadeScrollbar(card);

    lv_obj_t* hdr = lv_label_create(card);
    lv_label_set_text(hdr, "UP NEXT");
    lv_obj_set_style_text_color(hdr, lv_color_hex(kNpMuted), LV_PART_MAIN);
    lv_obj_set_style_text_font(hdr, &lv_font_montserrat_10, LV_PART_MAIN);

    int added = 0;
    for (std::size_t q = state_.queueCursor + 1; q < state_.queue.size() && added < 8; ++q) {
        const std::size_t idx = state_.queue[q];
        if (idx >= state_.tracks.size()) {
            continue;
        }
        const TrackInfo& nt = state_.tracks[idx];
        lv_obj_t* item = lv_button_create(card);
        lv_obj_set_size(item, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_radius(item, 8, LV_PART_MAIN);
        lv_obj_set_style_bg_color(item, lv_color_hex(0x000000U), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(item, 56U, LV_PART_MAIN);
        lv_obj_set_style_border_color(item, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
        lv_obj_set_style_border_opa(item, 22U, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(item, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(item, 5, LV_PART_MAIN);
        lv_obj_set_style_pad_row(item, 1, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(item, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(item, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(item, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        ApplyDarkStageFocusable(item, theme_.AccentHex(), 1);
        lv_obj_set_scroll_on_focus(item, true);

        lv_obj_t* t = lv_label_create(item);
        lv_label_set_text(t, nt.title.c_str());
        lv_obj_set_style_text_color(t, lv_color_hex(kNpText), LV_PART_MAIN);
        SetSingleLine(t, &lv_font_montserrat_12);

        lv_obj_t* a = lv_label_create(item);
        lv_label_set_text(a, nt.artist.c_str());
        lv_obj_set_style_text_color(a, lv_color_hex(kNpMuted), LV_PART_MAIN);
        SetSingleLine(a, &lv_font_montserrat_10);

        AttachNpClick(item, this, static_cast<int>(q), /*kind=*/2);
        lv_group_add_obj(group_, item);
        focusables_.push_back(item);
        ++added;
    }
    if (added == 0) {
        lv_obj_t* end = lv_label_create(card);
        lv_label_set_text(end, "End of queue");
        lv_obj_set_style_text_color(end, lv_color_hex(kNpMuted), LV_PART_MAIN);
        lv_obj_set_style_text_font(end, &lv_font_montserrat_12, LV_PART_MAIN);
    }
}

void WorkbenchNowPlayingScreen::RefreshArtBadge(const TrackInfo& track) {
    if (lastGifLoaded_ && state_.animatedArtworkEnabled) {
        theme_.UpdateCoverCornerBadge(artBadge_, artBadgeLbl_, "GIF");
        return;
    }
    if (hasDecodedCover_ || track.hasEmbeddedArt || !track.coverPath.empty()) {
        theme_.UpdateCoverCornerBadge(artBadge_, artBadgeLbl_, "ART");
        return;
    }
    theme_.UpdateCoverCornerBadge(artBadge_, artBadgeLbl_, "");
}

void WorkbenchNowPlayingScreen::UpdateDynamicTextAndStates() {
    const bool hasTracks = !state_.tracks.empty();
    const TrackInfo empty{};
    const TrackInfo& tr = hasTracks ? state_.CurrentTrack() : empty;
    const uint32_t dur = std::max<uint32_t>(1U, tr.durationSec);
    const uint32_t elapsed = std::min(state_.elapsedSec, tr.durationSec);
    const uint32_t rem = tr.durationSec > elapsed ? (tr.durationSec - elapsed) : 0U;

    const bool first = !lastDynamic_.valid;
    const bool queueChanged = first || lastDynamic_.queueCursor != state_.queueCursor ||
                              lastDynamic_.queueSize != state_.queue.size();
    const bool metaChanged =
        first || lastDynamic_.hasTracks != hasTracks || lastDynamic_.trackId != tr.id;
    const bool progressChanged = metaChanged || lastDynamic_.elapsedSec != elapsed ||
                                 lastDynamic_.durationSec != tr.durationSec;
    const bool playChanged = first || lastDynamic_.isPlaying != state_.isPlaying;
    const bool shuffleChanged = first || lastDynamic_.shuffleEnabled != state_.shuffleEnabled;
    const bool repeatChanged = first || lastDynamic_.repeatMode != state_.repeatMode;
    const bool ratingChanged = metaChanged || lastDynamic_.rating != tr.rating;
    const bool badgeChanged = metaChanged || lastDynamic_.gifLoaded != lastGifLoaded_ ||
                              lastDynamic_.animEnabled != state_.animatedArtworkEnabled;

    if (!queueChanged && !metaChanged && !progressChanged && !playChanged && !shuffleChanged &&
        !repeatChanged && !ratingChanged && !badgeChanged) {
        return;
    }

    lastDynamic_ = DynamicCache{true,
                                hasTracks,
                                tr.id,
                                elapsed,
                                tr.durationSec,
                                state_.queueCursor,
                                state_.queue.size(),
                                state_.isPlaying,
                                state_.shuffleEnabled,
                                state_.repeatMode,
                                tr.rating,
                                lastGifLoaded_,
                                state_.animatedArtworkEnabled};

    if (queueChanged && queueCountLbl_ != nullptr) {
        const std::size_t total = state_.queue.size();
        const std::size_t pos = total == 0 ? 0 : (state_.queueCursor + 1);
        lv_label_set_text(queueCountLbl_,
                          (std::to_string(pos) + " / " + std::to_string(total)).c_str());
    }
    if (metaChanged) {
        if (titleLbl_ != nullptr) {
            lv_label_set_text(titleLbl_, hasTracks ? tr.title.c_str() : "No Track Loaded");
        }
        if (artistLbl_ != nullptr) {
            const bool isWave = (builtLayout_ == core::NowPlayingLayout::Waveform);
            const std::string aText =
                (isWave && !tr.album.empty()) ? (tr.artist + "  \xE2\x80\xA2  " + tr.album)
                                              : tr.artist;
            lv_label_set_text(artistLbl_, hasTracks ? aText.c_str() : "");
        }
        if (albumLbl_ != nullptr) {
            lv_label_set_text(albumLbl_, tr.album.c_str());
        }
    }
    if (metaChanged || badgeChanged) {
        if (badgeChanged) {
            RefreshArtBadge(tr);
        }
        if (genreLbl_ != nullptr) {
            const std::string prefix = (lastGifLoaded_ && state_.animatedArtworkEnabled)
                                           ? "GIF  \xE2\x80\xA2  "
                                           : (hasDecodedCover_ ? "ART  \xE2\x80\xA2  " : "");
            const std::string gText =
                !hasTracks ? "MP3"
                           : (prefix + (tr.genre.empty() ? std::string("Music") : tr.genre));
            lv_label_set_text(genreLbl_, gText.c_str());
        }
    }
    if (progressChanged) {
        const int32_t permille = hasTracks ? static_cast<int32_t>((elapsed * 1000ULL) / dur) : 0;
        if (progressBar_ != nullptr) {
            lv_bar_set_value(progressBar_, permille, LV_ANIM_OFF);
        }
        const std::size_t litBars = (static_cast<std::size_t>(permille) * kWaveBarCount) / 1000U;
        for (std::size_t i = 0; i < kWaveBarCount; ++i) {
            if (waveBars_[i] == nullptr) {
                continue;
            }
            const bool lit = i < litBars;
            lv_obj_set_style_bg_color(waveBars_[i],
                                      lv_color_hex(lit ? theme_.AccentHex() : 0xFFFFFFU),
                                      LV_PART_MAIN);
            lv_obj_set_style_bg_opa(waveBars_[i], lit ? LV_OPA_COVER : 62U, LV_PART_MAIN);
        }
        if (elapsedLbl_ != nullptr) {
            lv_label_set_text(elapsedLbl_, MusicViewState::FormatDuration(elapsed).c_str());
        }
        if (remainLbl_ != nullptr) {
            const std::string rText =
                showRemainingTime_ ? ("-" + MusicViewState::FormatDuration(rem))
                                   : MusicViewState::FormatDuration(tr.durationSec);
            lv_label_set_text(remainLbl_, rText.c_str());
        }
    }
    if (playChanged) {
        if (playIcon_ != nullptr) {
            SetMediaIcon(playIcon_, state_.isPlaying ? MediaIcon::Pause : MediaIcon::Play,
                         useDarkPlayGlyph_ ? kNpDarkGlyph : 0xFFFFFFU);
        }
        if (flipped_ && queueEqBars_[0] != nullptr) {
            state_.isPlaying ? StartQueueEqTimer() : StopQueueEqTimer();
        }
    }
    if (shuffleChanged && shuffleIcon_ != nullptr) {
        const bool on = state_.shuffleEnabled;
        SetMediaIcon(shuffleIcon_, MediaIcon::Shuffle, on ? theme_.AccentHex() : kNpMuted);
        if (shuffleDot_ != nullptr) {
            lv_obj_set_style_bg_color(shuffleDot_, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
            lv_obj_set_hidden(shuffleDot_, !on);
        }
        if (shuffleTextLbl_ != nullptr) {
            lv_obj_set_style_text_color(shuffleTextLbl_,
                                        lv_color_hex(on ? theme_.AccentHex() : kNpMuted),
                                        LV_PART_MAIN);
        }
    }
    if (repeatChanged && repeatIcon_ != nullptr) {
        const bool on = (state_.repeatMode != RepeatMode::Off);
        SetMediaIcon(repeatIcon_,
                     state_.repeatMode == RepeatMode::One ? MediaIcon::RepeatOne
                                                          : MediaIcon::Repeat,
                     on ? theme_.AccentHex() : kNpMuted);
        if (repeatTextLbl_ != nullptr) {
            lv_obj_set_style_text_color(repeatTextLbl_,
                                        lv_color_hex(on ? theme_.AccentHex() : kNpMuted),
                                        LV_PART_MAIN);
        }
    }
    if (ratingChanged) {
        for (std::size_t i = 0; i < starBtns_.size(); ++i) {
            lv_obj_t* icon = starIcons_[i];
            if (icon == nullptr) {
                continue;
            }
            const bool lit = (i + 1U) <= tr.rating;
            SetMediaIcon(icon, lit ? MediaIcon::StarFilled : MediaIcon::StarOutline,
                         lit ? kNpGold : kNpStarOff);
        }
    }
}

void WorkbenchNowPlayingScreen::ApplySeamlessScrim(uint8_t topOpa, uint8_t botOpa) {
    if (scrim_ == nullptr) {
        return;
    }
    lv_obj_set_style_bg_main_opa(scrim_, static_cast<lv_opa_t>(topOpa), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_opa(scrim_, static_cast<lv_opa_t>(botOpa), LV_PART_MAIN);
}

void WorkbenchNowPlayingScreen::StopAmbientTimer() {
    if (ambientTimer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(ambientTimer_);
    }
    ambientTimer_ = nullptr;
    ClearAmbientBars();
}

void WorkbenchNowPlayingScreen::StartQueueEqTimer() {
    if (queueEqTimer_ == nullptr && queueEqBars_[0] != nullptr) {
        queueEqTimer_ = lv_timer_create(&WorkbenchNowPlayingScreen::QueueEqTimerCb, 160U, this);
    }
}

void WorkbenchNowPlayingScreen::StopQueueEqTimer() {
    if (queueEqTimer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(queueEqTimer_);
    }
    queueEqTimer_ = nullptr;
}

void WorkbenchNowPlayingScreen::QueueEqTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchNowPlayingScreen*>(lv_timer_get_user_data(timer));
    if (self == nullptr || !self->state_.isPlaying || !self->state_.displayAwake) {
        return;
    }
    static constexpr int32_t kH[4][3] = {{3, 9, 5}, {9, 4, 8}, {5, 10, 3}, {8, 3, 9}};
    self->queueEqPhase_ = static_cast<uint8_t>((self->queueEqPhase_ + 1U) % 4U);
    for (int i = 0; i < 3; ++i) {
        if (self->queueEqBars_[i] != nullptr) {
            lv_obj_set_height(self->queueEqBars_[i], kH[self->queueEqPhase_][i]);
        }
    }
}

void WorkbenchNowPlayingScreen::ClearAmbientBars() {
    for (lv_obj_t*& b : ambientBars_) {
        if (b != nullptr && lv_is_initialized()) {
            lv_obj_delete(b);
        }
        b = nullptr;
    }
}

void WorkbenchNowPlayingScreen::ClearArtwork() {
    if (bgGif_ != nullptr && lv_is_initialized()) {
        lv_obj_delete(bgGif_);
    }
    bgGif_ = nullptr;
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
    lastGifLoaded_ = false;
}

void WorkbenchNowPlayingScreen::ApplyGradient(uint32_t primaryHex, uint32_t secondaryHex,
                                              uint8_t topOpa, uint8_t botOpa) {
    if (bgHost_ != nullptr) {
        lv_obj_set_style_bg_color(bgHost_, lv_color_hex(primaryHex), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_color(bgHost_, lv_color_hex(secondaryHex), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_dir(bgHost_, LV_GRAD_DIR_VER, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(bgHost_, LV_OPA_COVER, LV_PART_MAIN);
    }
    ApplySeamlessScrim(topOpa, botOpa);
}

void WorkbenchNowPlayingScreen::AmbientTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchNowPlayingScreen*>(lv_timer_get_user_data(timer));
    if (self == nullptr || !self->state_.displayAwake) {
        return;
    }
    self->ambientPhase_ = (self->ambientPhase_ + 1U) % 48U;
    const int32_t maxH = std::max<int32_t>(24, (self->bgHeightPx_ * 34) / 100);
    const float t = static_cast<float>(self->ambientPhase_) * 0.28f;
    for (std::size_t i = 0; i < kAmbientBarCount; ++i) {
        if (self->ambientBars_[i] == nullptr) {
            continue;
        }
        const float s = std::sin(t + static_cast<float>(i) * 0.55f) * 0.5f + 0.5f;
        const int32_t bh = 10 + static_cast<int32_t>(s * static_cast<float>(maxH));
        lv_obj_set_height(self->ambientBars_[i], bh);
    }
}

void WorkbenchNowPlayingScreen::StartAmbientTimer(uint32_t primaryHex, uint32_t secondaryHex) {
    StopAmbientTimer();
    ambientPrimaryHex_ = primaryHex;
    ambientSecondaryHex_ = secondaryHex;
    ambientPhase_ = 0U;
    ApplyGradient(primaryHex, secondaryHex, 155U, 195U);
    if (bgHost_ != nullptr) {
        const int32_t bw =
            std::max<int32_t>(2, (profile_.width / static_cast<int32_t>(kAmbientBarCount)) - 6);
        for (std::size_t i = 0; i < kAmbientBarCount; ++i) {
            lv_obj_t* bar = lv_obj_create(bgHost_);
            lv_obj_set_size(bar, bw, 20 + static_cast<int32_t>((i * 17U) % 52U));
            lv_obj_set_style_bg_color(bar, lv_color_hex(theme_.AccentHex()), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(bar, 72U, LV_PART_MAIN);
            lv_obj_set_style_border_width(bar, 0, LV_PART_MAIN);
            lv_obj_set_style_radius(bar, 2, LV_PART_MAIN);
            lv_obj_set_scrollable(bar, false);
            lv_obj_set_clickable(bar, false);
            lv_obj_align(bar, LV_ALIGN_BOTTOM_LEFT,
                         static_cast<int32_t>((static_cast<int32_t>(i) * profile_.width) /
                                                  static_cast<int32_t>(kAmbientBarCount) +
                                              3),
                         0);
            ambientBars_[i] = bar;
        }
    }
    ambientTimer_ = lv_timer_create(&WorkbenchNowPlayingScreen::AmbientTimerCb, 80U, this);
}

void WorkbenchNowPlayingScreen::UpdatePlaybackPausing() {
    if (bgGif_ != nullptr) {
        const bool run = state_.displayAwake && state_.animatedArtworkEnabled && state_.sdAvailable;
        run ? lv_gif_resume(bgGif_) : lv_gif_pause(bgGif_);
    }
    if (ambientTimer_ != nullptr) {
        (state_.displayAwake && state_.animatedArtworkEnabled) ? lv_timer_resume(ambientTimer_)
                                                               : lv_timer_pause(ambientTimer_);
    }
}

void WorkbenchNowPlayingScreen::CreateGifBackdrop(const std::string& lvglPath) {
    if (bgHost_ == nullptr) {
        return;
    }
    bgGif_ = lv_gif_create(bgHost_);
    lv_gif_set_color_format(bgGif_, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_size(bgGif_, profile_.width, bgHeightPx_);
    lv_image_set_inner_align(bgGif_, LV_IMAGE_ALIGN_COVER);
    lv_gif_set_auto_pause_invisible(bgGif_, true);
    lv_gif_set_src(bgGif_, lvglPath.c_str());
    lv_obj_center(bgGif_);
    lastGifLoaded_ = lv_gif_is_loaded(bgGif_);
    if (!lastGifLoaded_) {
        lv_obj_delete(bgGif_);
        bgGif_ = nullptr;
        return;
    }
    uint8_t topOpa = 175U;
    uint8_t botOpa = 210U;
    ScrimPairFor(builtLayout_, topOpa, botOpa);
    ApplySeamlessScrim(topOpa, botOpa);
    UpdatePlaybackPausing();
}

bool WorkbenchNowPlayingScreen::LoadCoverIntoArtBox(const TrackInfo& tr,
                                                    core::DominantPalette& outPalette) {
    if (presenter_ == nullptr) {
        return false;
    }
    std::vector<uint8_t> raw;
    std::string sidecarPath;
    if (!presenter_->LoadTrackCover(tr, raw, sidecarPath) || raw.empty()) {
        return false;
    }
    const uint16_t tw = artSizePx_ > 0U ? artSizePx_ : 120U;
    DecodedCover decoded;
    if (!DecodeCoverAspectFillRgb565(raw.data(), raw.size(), tw, tw, decoded)) {
        return false;
    }
    outPalette = decoded.palette;
    if (artBox_ == nullptr) {
        return true;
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
    return true;
}

void WorkbenchNowPlayingScreen::ApplyArtworkAndBackdrop() {
    StopAmbientTimer();
    ClearArtwork();
    artAttempted_ = true;
    if (state_.tracks.empty() || !state_.sdAvailable) {
        lastTrackId_ = 0U;
        ApplyGradient(WorkbenchColors::kBg, WorkbenchColors::kBg, 168U, 195U);
        return;
    }
    const TrackInfo& tr = state_.CurrentTrack();
    lastTrackId_ = tr.id;

    core::DominantPalette palette{0x1A2233U, 0x0B0E14U};
    const bool decodedOk = LoadCoverIntoArtBox(tr, palette);
    hasDecodedCover_ = decodedOk;

    const bool hasValidGif =
        presenter_ != nullptr && !tr.gifPath.empty() && presenter_->ValidateSidecarGif(tr.gifPath);
    const core::BackgroundTier tier = core::ArtworkPolicy::SelectBackgroundTier(
        state_.animatedArtworkEnabled, hasValidGif, decodedOk || tr.hasCoverColor);

    if (tier == core::BackgroundTier::SongGif) {
        CreateGifBackdrop("S:/" + tr.gifPath);
        if (lastGifLoaded_) {
            return;
        }
    }
    if (decodedOk) {
        ApplyGradient(palette.primary_hex, palette.secondary_hex, 140U, 185U);
        return;
    }
    if (tier == core::BackgroundTier::AmbientFallback) {
        StartAmbientTimer(ScaleHex(theme_.AccentHex(), 32U), WorkbenchColors::kBg);
        return;
    }
    ApplyGradient(WorkbenchColors::kBg, WorkbenchColors::kBg, 168U, 195U);
}

}  // namespace player::presentation
