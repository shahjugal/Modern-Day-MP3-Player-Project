#include "music/ListWindowMetrics.hpp"
#include "workbench/WorkbenchNowPlayingInternal.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "music/CoverArtDecoder.hpp"
#include "workbench/WorkbenchImageBuffer.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchMiniEq.hpp"
#include "workbench/WorkbenchScrollHelper.hpp"

namespace player::presentation {
using namespace wb_np;

struct WorkbenchNowPlayingScreen::CoverStorage : WorkbenchImageBuffer {};

namespace {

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
    if (!state_.queueTrackIds.empty()) {
        for (uint32_t id : state_.queueTrackIds) {
            h ^= static_cast<uint64_t>(id + 1U);
            h *= 1099511628211ULL;
        }
        return h;
    }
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
    builtStatusBarStyle_ = theme_.GetStatusBarStyle();
    builtAccentHex_ = theme_.AccentHex();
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
    const bool floatBar = (builtStatusBarStyle_ == core::StatusBarStyle::Transparent ||
                           builtStatusBarStyle_ == core::StatusBarStyle::Glass);
    const int32_t bgW = profile.width;
    const int32_t bgH =
        floatBar ? static_cast<int32_t>(profile.height)
                 : std::max<int32_t>(1, static_cast<int32_t>(profile.height) - (isQvga ? 20 : 26));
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
    if (floatBar) {
        lv_obj_set_style_pad_top(fg, pad + (isQvga ? 20 : 26), LV_PART_MAIN);
    }

    // Option 5 (Vinyl Split) hides duplicate top-right Queue; Playlist Picker has its own Cancel.
    const bool showTopQueue =
        !pickingPlaylist_ && (flipped_ || builtLayout_ != core::NowPlayingLayout::VinylSplit);
    BuildTopBar(fg, showTopQueue);

    if (pickingPlaylist_) {
        BuildPlaylistPickerOverlay(fg);
        motion::SlideInY(fg, static_cast<int32_t>(profile_.height / 3U), motion::kSheetInMs);
    } else if (flipped_) {
        BuildFlipOverlay(fg);
        motion::SlideInY(fg, 32, motion::kPageSlideMs);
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
    if (bgGif_ != nullptr) {
        if (flipped_ || pickingPlaylist_) {
            lv_gif_pause(bgGif_);
        } else {
            lv_gif_resume(bgGif_);
        }
    }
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
    CancelTrackTransition();
    StopAmbientTimer();
    StopQueueEqTimer();
    ClearArtwork();
    focusables_.clear();
    flipPool_.clear();
    flipRing_.Detach(/*deleteWidgets=*/false);
    pickerPool_.clear();
    pickerRing_.Detach(/*deleteWidgets=*/false);
    pickerScrollTrack_ = nullptr;
    pickerScrollThumb_ = nullptr;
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
    codecLbl_ = nullptr;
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
    if (flipped_ && flipRing_.IsAnchorFocused() && flipRing_.OwnsFocus()) {
        return focusables_.size() + flipRing_.SelectedRow();
    }
    if (pickingPlaylist_ && pickerRing_.IsAnchorFocused() && pickerRing_.OwnsFocus()) {
        return focusables_.size() + pickerRing_.SelectedRow();
    }
    for (std::size_t i = 0; i < focusables_.size(); ++i) {
        if (focusables_[i] == focused) {
            return i;
        }
    }
    return savedFocusIndex_;
}

void WorkbenchNowPlayingScreen::SetFocusIndex(std::size_t index) {
    const std::size_t qSize = MusicViewState::QueueSize(state_);
    if (flipped_ && !flipPool_.empty() && index >= focusables_.size()) {
        const std::size_t rel =
            std::min<std::size_t>(index - focusables_.size(), qSize > 0U ? qSize - 1U : 0U);
        flipSelectedRow_ = static_cast<int32_t>(rel);
        const int32_t poolSz = static_cast<int32_t>(flipPool_.size());
        const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(qSize) - poolSz);
        if (flipSelectedRow_ < flipTopRow_) {
            flipTopRow_ = flipSelectedRow_;
        } else if (flipSelectedRow_ >= flipTopRow_ + poolSz) {
            flipTopRow_ = flipSelectedRow_ - poolSz + 1;
        }
        flipTopRow_ = std::clamp<int32_t>(flipTopRow_, 0, maxTop);
        savedFocusIndex_ = focusables_.size() + rel;
        flipRing_.FocusRow(rel);
        return;
    }
    const std::size_t pickTotal = state_.playlists.size() + 1U;
    if (pickingPlaylist_ && !pickerPool_.empty() && index >= focusables_.size()) {
        const std::size_t rel = std::min<std::size_t>(index - focusables_.size(), pickTotal - 1U);
        pickerSelectedRow_ = static_cast<int32_t>(rel);
        const int32_t poolSz = static_cast<int32_t>(pickerPool_.size());
        const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(pickTotal) - poolSz);
        if (pickerSelectedRow_ < pickerTopRow_) {
            pickerTopRow_ = pickerSelectedRow_;
        } else if (pickerSelectedRow_ >= pickerTopRow_ + poolSz) {
            pickerTopRow_ = pickerSelectedRow_ - poolSz + 1;
        }
        pickerTopRow_ = std::clamp<int32_t>(pickerTopRow_, 0, maxTop);
        savedFocusIndex_ = focusables_.size() + rel;
        pickerRing_.FocusRow(rel);
        return;
    }
    flipRing_.SetFocusedFlag(false);
    pickerRing_.SetFocusedFlag(false);
    if (focusables_.empty()) {
        savedFocusIndex_ = 0;
        return;
    }
    savedFocusIndex_ = std::min(index, focusables_.size() - 1);
    if (group_ != nullptr) {
        lv_group_focus_obj(focusables_[savedFocusIndex_]);
    }
    if (flipped_ && !flipPool_.empty()) {
        BindFlipQueueWindow();
    }
    if (pickingPlaylist_ && !pickerPool_.empty()) {
        BindPlaylistPickerWindow();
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
                              (theme_.GetStatusBarStyle() != builtStatusBarStyle_) ||
                              (theme_.AccentHex() != builtAccentHex_) ||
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
    const uint32_t curId = state_.HasAnyTracks() ? state_.CurrentTrack().id : 0U;
    const uint32_t prevId = lastTrackId_;
    const bool animSettingChanged = (state_.animatedArtworkEnabled != lastAnimEnabled_);
    const bool needArtRefresh = (curId != lastTrackId_) || !artAttempted_ || animSettingChanged;
    if (needArtRefresh) {
        const std::size_t qSize = MusicViewState::QueueSize(state_);
        const bool canAnimate = motion::IsEnabled() && prevId != 0U && curId != 0U &&
                                curId != prevId && !flipped_ && !pickingPlaylist_ &&
                                !animSettingChanged && artAttempted_;
        if (!canAnimate) {
            CancelTrackTransition();
            lastAnimEnabled_ = state_.animatedArtworkEnabled;
            ApplyArtworkAndBackdrop();
        } else if (artTransitioning_) {
            // Rapid Next/Prev while an exit fade is in flight: snap immediately to latest track.
            if (curId != transitionTargetId_) {
                CancelTrackTransition();
                lastAnimEnabled_ = state_.animatedArtworkEnabled;
                ApplyArtworkAndBackdrop();
            }
        } else {
            int8_t dir = pendingSkipDir_;
            pendingSkipDir_ = 0;
            if (dir == 0) {
                if (lastQueueSize_ == qSize && qSize > 1U &&
                    state_.queueCursor != lastQueueCursor_) {
                    const std::size_t fwd = (state_.queueCursor + qSize - lastQueueCursor_) % qSize;
                    const std::size_t back =
                        (lastQueueCursor_ + qSize - state_.queueCursor) % qSize;
                    dir = (fwd <= back) ? 1 : -1;
                } else {
                    dir = 1;
                }
            }
            const TrackInfo& nextTr = state_.CurrentTrack();
            const std::string nextCoverKey = BuildCoverIdentityKey(nextTr);
            // Keep cover art rock-steady when advancing inside the same album with the same art.
            const bool keepArt = !nextTr.album.empty() && nextTr.album == lastAlbum_ &&
                                 nextCoverKey == lastCoverKey_;
            artTransitioning_ = true;
            transitionKeepArt_ = keepArt;
            transitionDir_ = dir;
            transitionTargetId_ = curId;
            if (!keepArt) {
                if (artBox_ != nullptr) {
                    motion::SlideOutX(artBox_, -dir * 12, motion::kTrackExitMs);
                }
                if (artImg_ != nullptr) {
                    motion::FadeImageOpa(artImg_, LV_OPA_COVER, LV_OPA_TRANSP,
                                         motion::kTrackExitMs, true);
                }
            }
            if (titleLbl_ != nullptr) {
                motion::SlideOutX(titleLbl_, -dir * 8, motion::kTrackExitMs);
                motion::FadeTextOpa(titleLbl_, LV_OPA_COVER, LV_OPA_TRANSP, motion::kTrackExitMs,
                                    true);
            }
            if (artistLbl_ != nullptr) {
                motion::SlideOutX(artistLbl_, -dir * 6, motion::kTrackExitMs);
                motion::FadeTextOpa(artistLbl_, LV_OPA_COVER, LV_OPA_TRANSP, motion::kTrackExitMs,
                                    true);
            }
            trackSwapTimer_ =
                lv_timer_create(&WorkbenchNowPlayingScreen::TrackSwapTimerCb, motion::kTrackExitMs,
                                this);
            lv_timer_set_repeat_count(trackSwapTimer_, 1);
        }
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
        if (shuffleIcon_ != nullptr) {
            motion::BounceY(shuffleIcon_, -2, motion::kBounceMs);
        }
    } else if (actionId == kActPrev) {
        pendingSkipDir_ = -1;
        presenter_ != nullptr ? presenter_->Previous() : state_.PrevTrack();
    } else if (actionId == kActPlayPause) {
        presenter_ != nullptr ? presenter_->TogglePlayPause() : state_.TogglePlayPause();
        if (playIcon_ != nullptr) {
            motion::BounceY(playIcon_, -2, motion::kBounceMs);
        }
    } else if (actionId == kActNext) {
        pendingSkipDir_ = 1;
        presenter_ != nullptr ? presenter_->Next() : state_.NextTrack();
    } else if (actionId == kActRepeat) {
        presenter_ != nullptr ? presenter_->CycleRepeatMode() : state_.CycleRepeat();
        if (repeatIcon_ != nullptr) {
            motion::BounceY(repeatIcon_, -2, motion::kBounceMs);
        }
    }
    SyncFromState();
}

void WorkbenchNowPlayingScreen::HandleRate(uint8_t stars) {
    if (presenter_ != nullptr) {
        presenter_->SetCurrentRating(stars);
    } else {
        state_.SetCurrentRating(stars);
    }
    if (stars >= 1U && stars <= starIcons_.size() && starIcons_[stars - 1U] != nullptr) {
        motion::BounceY(starIcons_[stars - 1U], -2, motion::kBounceMs);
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
    if (!state_.HasAnyTracks()) {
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
    seekBarAnim_ = true;
    UpdateDynamicTextAndStates();
    seekBarAnim_ = false;
}

void WorkbenchNowPlayingScreen::BuildSdRemovedCard(lv_obj_t* root) {
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(root, 16, LV_PART_MAIN);
    lv_obj_set_style_pad_row(root, 8, LV_PART_MAIN);

    lv_obj_t* title = lv_label_create(root);
    lv_label_set_text(title, "microSD Card Not Inserted");
    lv_obj_set_style_text_color(title, lv_color_hex(theme_.DangerTextHex()), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, theme_.ScaleFont(&lv_font_montserrat_14), LV_PART_MAIN);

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
    lv_obj_set_style_pad_ver(bar, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(bar, 4, LV_PART_MAIN);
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
    lv_obj_set_style_pad_all(wrap, 3, LV_PART_MAIN);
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
    lv_obj_set_style_pad_left(scroll, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_right(scroll, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(scroll, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_row(scroll, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(scroll, LV_DIR_NONE);

    const std::size_t qSize = MusicViewState::QueueSize(state_);
    if (qSize == 0U) {
        lv_obj_t* empty = lv_label_create(scroll);
        lv_label_set_text(empty, "Queue is empty");
        lv_obj_set_style_text_color(empty, lv_color_hex(kNpMuted), LV_PART_MAIN);
        lv_obj_set_style_text_font(empty, &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_set_style_pad_all(empty, 12, LV_PART_MAIN);
        return;
    }

    SentinelRing::Callbacks fCbs;
    fCbs.itemCount = [this]() { return MusicViewState::QueueSize(state_); };
    fCbs.onSelect = [this](std::size_t idx) {
        const std::size_t totalQ = MusicViewState::QueueSize(state_);
        flipSelectedRow_ = static_cast<int32_t>(idx);
        const int32_t poolSz = static_cast<int32_t>(std::max<std::size_t>(1U, flipPool_.size()));
        const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(totalQ) - poolSz);
        if (flipSelectedRow_ < flipTopRow_) {
            flipTopRow_ = flipSelectedRow_;
        } else if (flipSelectedRow_ >= flipTopRow_ + poolSz) {
            flipTopRow_ = flipSelectedRow_ - poolSz + 1;
        }
        flipTopRow_ = std::clamp<int32_t>(flipTopRow_, 0, maxTop);
        savedFocusIndex_ = focusables_.size() + idx;
        BindFlipQueueWindow();
    };
    fCbs.onActivate = [this](std::size_t idx) { HandleQueueJump(idx); };
    fCbs.onExit = [this](int direction) {
        if (focusables_.empty()) {
            return false;
        }
        const std::size_t target = (direction < 0) ? (focusables_.size() - 1U) : 0U;
        flipRing_.SetFocusedFlag(false);
        SetFocusIndex(target);
        return true;
    };
    flipRing_.Attach(scroll, group_, SentinelBoundaryMode::ExitBothThenClamp, std::move(fCbs));

    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const int32_t rowH = isQvga ? 28 : 32;
    const int32_t rowGap = 4;
    const int32_t barH = isQvga ? 20 : 26;
    const int32_t fgPad = isQvga ? 16 : 28;
    const int32_t availH =
        std::max<int32_t>(rowH, static_cast<int32_t>(profile_.height) - barH - fgPad - 88);
    const std::size_t fitRows =
        std::max<std::size_t>(1U, static_cast<std::size_t>(availH / (rowH + rowGap)));
    const std::size_t cap = std::min<std::size_t>(
        qSize,
        std::min(fitRows, ListWindowMetrics::ForLayout(profile_.layoutClass).maxVisibleRows));
    flipPool_.clear();
    flipPool_.reserve(cap);
    for (std::size_t s = 0; s < cap; ++s) {
        FlipQueueRow r{};
        r.btn = lv_button_create(scroll);
        lv_obj_set_style_radius(r.btn, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(r.btn, 10, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(r.btn, isQvga ? 4 : 6, LV_PART_MAIN);
        lv_obj_set_style_pad_column(r.btn, 6, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(r.btn, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(r.btn, theme_.AccentHex(), 1);
        lv_obj_set_size(r.btn, LV_PCT(100), rowH);
        lv_obj_set_flex_flow(r.btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r.btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        r.titleLbl = lv_label_create(r.btn);
        lv_label_set_long_mode(r.titleLbl, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(r.titleLbl, 1);
        lv_obj_set_height(r.titleLbl, lv_font_get_line_height(&lv_font_montserrat_12) + 2);
        lv_obj_set_style_text_font(r.titleLbl, &lv_font_montserrat_12, LV_PART_MAIN);

        r.eqWrap = CreateMiniEqBars(r.btn, r.eqBars, theme_.AccentHex(), /*wrapHeight=*/10);
        lv_obj_set_hidden(r.eqWrap, true);

        r.durLbl = lv_label_create(r.btn);
        lv_obj_set_style_text_color(r.durLbl, lv_color_hex(kNpMuted), LV_PART_MAIN);
        lv_obj_set_style_text_font(r.durLbl, &lv_font_montserrat_12, LV_PART_MAIN);

        struct SlotBinding {
            WorkbenchNowPlayingScreen* screen;
            std::size_t slot;
        };
        auto* sb = new SlotBinding{this, s};
        lv_obj_add_event_cb(
            r.btn,
            [](lv_event_t* e) {
                if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
                    auto* d = static_cast<SlotBinding*>(lv_event_get_user_data(e));
                    if (d != nullptr && d->screen != nullptr) {
                        d->screen->ClickFlipSlot(d->slot);
                    }
                }
            },
            LV_EVENT_CLICKED, sb);
        lv_obj_add_event_cb(
            r.btn,
            [](lv_event_t* e) {
                if (lv_event_get_code(e) == LV_EVENT_DELETE) {
                    delete static_cast<SlotBinding*>(lv_event_get_user_data(e));
                }
            },
            LV_EVENT_DELETE, sb);

        flipPool_.push_back(r);
    }

    flipSelectedRow_ = static_cast<int32_t>(std::min(state_.queueCursor, qSize - 1U));
    const int32_t poolSz = static_cast<int32_t>(flipPool_.size());
    const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(qSize) - poolSz);
    flipTopRow_ = std::clamp<int32_t>(flipSelectedRow_ - poolSz / 2, 0, maxTop);
    BindFlipQueueWindow();
    if (state_.isPlaying) {
        StartQueueEqTimer();
    }
}

void WorkbenchNowPlayingScreen::BindFlipQueueWindow() {
    queueEqBars_.fill(nullptr);
    const std::size_t qSize = MusicViewState::QueueSize(state_);
    const bool queueHasFocus = flipRing_.OwnsFocus() && flipRing_.IsAnchorFocused();
    for (std::size_t s = 0; s < flipPool_.size(); ++s) {
        FlipQueueRow& r = flipPool_[s];
        const int32_t qPos = flipTopRow_ + static_cast<int32_t>(s);
        if (qPos < 0 || static_cast<std::size_t>(qPos) >= qSize) {
            lv_obj_set_hidden(r.btn, true);
            r.boundQueuePos = -1;
            continue;
        }
        TrackInfo qt{};
        bool ok = false;
        if (presenter_ != nullptr) {
            ok = presenter_->FetchQueueTrackAt(static_cast<std::size_t>(qPos), qt);
        } else if (static_cast<std::size_t>(qPos) < state_.queue.size()) {
            const std::size_t tIdx = state_.queue[static_cast<std::size_t>(qPos)];
            if (tIdx < state_.tracks.size()) {
                qt = state_.tracks[tIdx];
                ok = true;
            }
        }
        if (!ok) {
            lv_obj_set_hidden(r.btn, true);
            continue;
        }
        lv_obj_set_hidden(r.btn, false);
        const bool isCur = (static_cast<std::size_t>(qPos) == state_.queueCursor);
        const bool isFocused = queueHasFocus && (qPos == flipSelectedRow_);

        lv_obj_set_style_bg_color(
            r.btn, lv_color_hex(isCur ? DarkAccentTintHex(theme_.AccentHex()) : 0x0F121AU),
            LV_PART_MAIN);
        lv_obj_set_style_bg_opa(r.btn, isCur ? LV_OPA_COVER : 175U, LV_PART_MAIN);
        lv_obj_set_style_border_color(r.btn, lv_color_hex(isCur ? theme_.AccentHex() : 0xFFFFFFU),
                                      LV_PART_MAIN);
        lv_obj_set_style_border_opa(r.btn, isCur ? LV_OPA_COVER : 28U, LV_PART_MAIN);
        lv_obj_set_style_text_color(r.titleLbl,
                                    lv_color_hex(isCur ? theme_.AccentHex() : kNpText),
                                    LV_PART_MAIN);
        if (r.boundQueuePos != qPos) {
            lv_label_set_text(r.titleLbl, (std::to_string(qPos + 1) + ". " + qt.title).c_str());
            lv_label_set_text(r.durLbl, MusicViewState::FormatDuration(qt.durationSec).c_str());
            r.boundQueuePos = qPos;
        }
        lv_obj_set_hidden(r.eqWrap, !isCur);
        if (isCur) {
            queueEqBars_ = r.eqBars;
        }
        if (isFocused) {
            lv_obj_add_state(r.btn, LV_STATE_FOCUSED);
        } else {
            lv_obj_clear_state(r.btn, LV_STATE_FOCUSED);
        }
    }
}

void WorkbenchNowPlayingScreen::ClickFlipSlot(std::size_t slotIndex) {
    if (slotIndex >= flipPool_.size()) {
        return;
    }
    const std::size_t qSize = MusicViewState::QueueSize(state_);
    const std::size_t qPos = static_cast<std::size_t>(std::max<int32_t>(0, flipTopRow_)) + slotIndex;
    if (qPos < qSize) {
        HandleQueueJump(qPos);
    }
}

void WorkbenchNowPlayingScreen::ClickPickerPoolSlot(std::size_t slotIndex) {
    if (slotIndex >= pickerPool_.size()) {
        return;
    }
    const std::size_t total = state_.playlists.size() + 1U;
    const std::size_t idx =
        static_cast<std::size_t>(std::max<int32_t>(0, pickerTopRow_)) + slotIndex;
    if (idx >= total) {
        return;
    }
    pickerSelectedRow_ = static_cast<int32_t>(idx);
    pickerRing_.SetSelectedRowSilent(idx);
    // Rows 0..N-1 = state_.playlists[i] (pl.id), row N = + New Playlist (0U).
    const uint32_t playlistId =
        (idx < state_.playlists.size()) ? state_.playlists[idx].id : 0U;
    HandlePickPlaylist(playlistId);
}

void WorkbenchNowPlayingScreen::BindPlaylistPickerWindow() {
    const std::size_t total = state_.playlists.size() + 1U;
    SentinelRing::UpdateScrollbarThumb(pickerScrollTrack_, pickerScrollThumb_,
                                       static_cast<uint32_t>(total),
                                       static_cast<uint32_t>(pickerPool_.size()),
                                       static_cast<uint32_t>(std::max<int32_t>(0, pickerTopRow_)));
    const bool listFocused = pickerRing_.OwnsFocus() && pickerRing_.IsAnchorFocused();
    for (std::size_t s = 0; s < pickerPool_.size(); ++s) {
        PickerPoolRow& r = pickerPool_[s];
        const int32_t logical = pickerTopRow_ + static_cast<int32_t>(s);
        if (logical < 0 || static_cast<std::size_t>(logical) >= total) {
            lv_obj_set_hidden(r.btn, true);
            r.boundLogicalRow = -1;
            continue;
        }
        lv_obj_set_hidden(r.btn, false);
        const bool isNewRow = (static_cast<std::size_t>(logical) == state_.playlists.size());
        // Always reset accent styling when recycling rows so "+ New Playlist" tint never leaks.
        lv_obj_set_style_bg_color(
            r.btn, lv_color_hex(isNewRow ? DarkAccentTintHex(theme_.AccentHex()) : 0x0F121AU),
            LV_PART_MAIN);
        lv_obj_set_style_bg_opa(r.btn, isNewRow ? LV_OPA_COVER : 175U, LV_PART_MAIN);
        lv_obj_set_style_border_color(r.btn, lv_color_hex(isNewRow ? theme_.AccentHex() : 0xFFFFFFU),
                                      LV_PART_MAIN);
        lv_obj_set_style_border_opa(r.btn, isNewRow ? LV_OPA_COVER : 28U, LV_PART_MAIN);
        lv_obj_set_style_text_color(r.titleLbl,
                                    lv_color_hex(isNewRow ? theme_.AccentHex() : kNpText),
                                    LV_PART_MAIN);
        if (r.boundLogicalRow != logical || r.boundAccent != isNewRow) {
            if (isNewRow) {
                lv_label_set_text(r.titleLbl, "+ New Playlist");
                lv_obj_set_hidden(r.rightLbl, true);
            } else {
                const PlaylistInfo& pl = state_.playlists[static_cast<std::size_t>(logical)];
                lv_label_set_text(r.titleLbl, pl.name.c_str());
                lv_label_set_text(
                    r.rightLbl,
                    PluralizeCount(MusicViewState::PlaylistTrackCount(pl), "track", "tracks")
                        .c_str());
                lv_obj_set_hidden(r.rightLbl, false);
            }
            r.boundLogicalRow = logical;
            r.boundAccent = isNewRow;
        }
        if (listFocused && logical == pickerSelectedRow_) {
            lv_obj_add_state(r.btn, LV_STATE_FOCUSED);
        } else {
            lv_obj_clear_state(r.btn, LV_STATE_FOCUSED);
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
    lv_obj_set_style_pad_left(scroll, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_right(scroll, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_ver(scroll, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_row(scroll, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(scroll, LV_DIR_NONE);

    const std::size_t total = state_.playlists.size() + 1U;
    SentinelRing::Callbacks pCbs;
    pCbs.itemCount = [this]() { return state_.playlists.size() + 1U; };
    pCbs.onSelect = [this](std::size_t idx) {
        const std::size_t count = state_.playlists.size() + 1U;
        pickerSelectedRow_ = static_cast<int32_t>(idx);
        const int32_t poolSz = static_cast<int32_t>(std::max<std::size_t>(1U, pickerPool_.size()));
        const int32_t maxTop = std::max<int32_t>(0, static_cast<int32_t>(count) - poolSz);
        if (pickerSelectedRow_ < pickerTopRow_) {
            pickerTopRow_ = pickerSelectedRow_;
        } else if (pickerSelectedRow_ >= pickerTopRow_ + poolSz) {
            pickerTopRow_ = pickerSelectedRow_ - poolSz + 1;
        }
        pickerTopRow_ = std::clamp<int32_t>(pickerTopRow_, 0, maxTop);
        savedFocusIndex_ = focusables_.size() + idx;
        BindPlaylistPickerWindow();
    };
    pCbs.onActivate = [this](std::size_t idx) {
        const uint32_t playlistId =
            (idx < state_.playlists.size()) ? state_.playlists[idx].id : 0U;
        HandlePickPlaylist(playlistId);
    };
    pCbs.onExit = [this](int direction) {
        if (direction >= 0 || focusables_.empty()) {
            return false;
        }
        pickerRing_.SetFocusedFlag(false);
        SetFocusIndex(0U);
        return true;
    };
    pickerRing_.Attach(scroll, group_, SentinelBoundaryMode::ExitTopThenClamp, std::move(pCbs));

    const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
    const int32_t rowH = isQvga ? 28 : 32;
    const int32_t rowGap = 4;
    const int32_t barH = isQvga ? 20 : 26;
    const int32_t fgPad = isQvga ? 16 : 28;
    const int32_t availH =
        std::max<int32_t>(rowH, static_cast<int32_t>(profile_.height) - barH - fgPad - 68);
    const std::size_t fitRows =
        std::max<std::size_t>(1U, static_cast<std::size_t>(availH / (rowH + rowGap)));
    const std::size_t cap = std::min<std::size_t>(
        total,
        std::min(fitRows, ListWindowMetrics::ForLayout(profile_.layoutClass).maxVisibleRows));

    pickerPool_.clear();
    pickerPool_.reserve(cap);
    for (std::size_t s = 0; s < cap; ++s) {
        PickerPoolRow r{};
        r.btn = lv_button_create(scroll);
        lv_obj_set_style_radius(r.btn, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(r.btn, 10, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(r.btn, isQvga ? 4 : 6, LV_PART_MAIN);
        lv_obj_set_style_pad_column(r.btn, 6, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(r.btn, 0, LV_PART_MAIN);
        ApplyDarkStageFocusable(r.btn, theme_.AccentHex(), 1);
        lv_obj_set_size(r.btn, LV_PCT(100), rowH);
        lv_obj_set_flex_flow(r.btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(r.btn, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);

        r.titleLbl = lv_label_create(r.btn);
        lv_label_set_long_mode(r.titleLbl, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(r.titleLbl, 1);
        lv_obj_set_height(r.titleLbl, lv_font_get_line_height(&lv_font_montserrat_12) + 2);
        lv_obj_set_style_text_font(r.titleLbl, &lv_font_montserrat_12, LV_PART_MAIN);

        r.rightLbl = lv_label_create(r.btn);
        lv_obj_set_style_text_color(r.rightLbl, lv_color_hex(kNpMuted), LV_PART_MAIN);
        lv_obj_set_style_text_font(r.rightLbl, &lv_font_montserrat_12, LV_PART_MAIN);

        struct PickerSlotBinding {
            WorkbenchNowPlayingScreen* screen;
            std::size_t slot;
        };
        auto* sb = new PickerSlotBinding{this, s};
        lv_obj_add_event_cb(
            r.btn,
            [](lv_event_t* e) {
                if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
                    auto* d = static_cast<PickerSlotBinding*>(lv_event_get_user_data(e));
                    if (d != nullptr && d->screen != nullptr) {
                        d->screen->ClickPickerPoolSlot(d->slot);
                    }
                }
            },
            LV_EVENT_CLICKED, sb);
        lv_obj_add_event_cb(
            r.btn,
            [](lv_event_t* e) {
                if (lv_event_get_code(e) == LV_EVENT_DELETE) {
                    delete static_cast<PickerSlotBinding*>(lv_event_get_user_data(e));
                }
            },
            LV_EVENT_DELETE, sb);
        pickerPool_.push_back(r);
    }

    pickerScrollTrack_ = lv_obj_create(scroll);
    lv_obj_set_ignore_layout(pickerScrollTrack_, true);
    lv_obj_set_size(pickerScrollTrack_, 4, std::max<int32_t>(24, availH));
    lv_obj_align(pickerScrollTrack_, LV_ALIGN_TOP_RIGHT, 8, 0);
    lv_obj_set_style_bg_color(pickerScrollTrack_, lv_color_hex(0xFFFFFFU), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(pickerScrollTrack_, 28U, LV_PART_MAIN);
    lv_obj_set_style_radius(pickerScrollTrack_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(pickerScrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(pickerScrollTrack_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(pickerScrollTrack_, false);
    lv_obj_set_clickable(pickerScrollTrack_, false);

    pickerScrollThumb_ = lv_obj_create(pickerScrollTrack_);
    lv_obj_set_size(pickerScrollThumb_, 4, 20);
    lv_obj_set_style_bg_color(pickerScrollThumb_, lv_color_hex(0xCBD5E1U), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(pickerScrollThumb_, 175U, LV_PART_MAIN);
    lv_obj_set_style_radius(pickerScrollThumb_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(pickerScrollThumb_, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(pickerScrollThumb_, false);
    lv_obj_set_clickable(pickerScrollThumb_, false);

    pickerSelectedRow_ = 0;
    pickerTopRow_ = 0;
    BindPlaylistPickerWindow();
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

    artPlaceholder_ = theme_.CreateVinylPlaceholder(artBox_, sizePx, /*forceDark=*/true);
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
    const bool hasTracks = state_.HasAnyTracks();
    const std::size_t qSize = MusicViewState::QueueSize(state_);
    const TrackInfo empty{};
    const TrackInfo& tr = hasTracks ? state_.CurrentTrack() : empty;
    const uint32_t dur = std::max<uint32_t>(1U, tr.durationSec);
    const uint32_t elapsed = std::min(state_.elapsedSec, tr.durationSec);
    const uint32_t rem = tr.durationSec > elapsed ? (tr.durationSec - elapsed) : 0U;

    const bool first = !lastDynamic_.valid;
    const bool queueChanged = first || lastDynamic_.queueCursor != state_.queueCursor ||
                              lastDynamic_.queueSize != qSize;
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
                                qSize,
                                state_.isPlaying,
                                state_.shuffleEnabled,
                                state_.repeatMode,
                                tr.rating,
                                lastGifLoaded_,
                                state_.animatedArtworkEnabled};

    if (queueChanged && queueCountLbl_ != nullptr) {
        const std::size_t total = qSize;
        const std::size_t pos = total == 0 ? 0 : (state_.queueCursor + 1);
        lv_label_set_text(queueCountLbl_,
                          (std::to_string(pos) + " / " + std::to_string(total)).c_str());
    }
    if (metaChanged && !artTransitioning_) {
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
    if ((metaChanged || badgeChanged) && !artTransitioning_) {
        if (badgeChanged) {
            RefreshArtBadge(tr);
        }
        if (genreLbl_ != nullptr) {
            const std::string prefix = (lastGifLoaded_ && state_.animatedArtworkEnabled)
                                           ? "GIF  \xE2\x80\xA2  "
                                           : (hasDecodedCover_ ? "ART  \xE2\x80\xA2  " : "");
            const std::string gText =
                !hasTracks ? "AUDIO"
                           : (prefix + (tr.genre.empty() ? std::string("Music") : tr.genre));
            lv_label_set_text(genreLbl_, gText.c_str());
        }
        if (codecLbl_ != nullptr) {
            const char* cText = (!hasTracks || tr.codecLabel.empty()) ? "AUDIO"
                                                                      : tr.codecLabel.c_str();
            lv_label_set_text(codecLbl_, cText);
        }
    }
    if (progressChanged) {
        const int32_t permille = hasTracks ? static_cast<int32_t>((elapsed * 1000ULL) / dur) : 0;
        if (progressBar_ != nullptr) {
            if (seekBarAnim_) {
                motion::AnimateBarValue(progressBar_, permille, motion::kBarSmoothMs);
            } else {
                lv_bar_set_value(progressBar_, permille, LV_ANIM_OFF);
            }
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

std::string WorkbenchNowPlayingScreen::BuildCoverIdentityKey(const TrackInfo& tr) {
    return tr.coverPath + "|" + tr.gifPath + "|" + (tr.hasGif ? "G" : "-") + "|" +
           (tr.hasEmbeddedArt ? "E" : "-") + "|" + (tr.hasCoverColor ? "C" : "-") + "|" +
           std::to_string(tr.coverTintHex);
}

void WorkbenchNowPlayingScreen::CancelTrackTransition() {
    if (trackSwapTimer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(trackSwapTimer_);
    }
    trackSwapTimer_ = nullptr;
    artTransitioning_ = false;
    transitionKeepArt_ = false;
    transitionTargetId_ = 0U;
    motion::CancelVisuals(artBox_);
    motion::CancelVisuals(artImg_);
    motion::CancelVisuals(titleLbl_);
    motion::CancelVisuals(artistLbl_);
}

void WorkbenchNowPlayingScreen::CompleteTrackSwap() {
    const int8_t dir = transitionDir_;
    const bool keepArt = transitionKeepArt_;
    artTransitioning_ = false;
    transitionKeepArt_ = false;
    transitionTargetId_ = 0U;
    if (root_ == nullptr || !state_.sdAvailable) {
        return;
    }
    lastAnimEnabled_ = state_.animatedArtworkEnabled;
    if (!keepArt) {
        motion::CancelVisuals(artBox_);
        motion::CancelVisuals(artImg_);
        ApplyArtworkAndBackdrop();
    } else if (state_.HasAnyTracks()) {
        const TrackInfo& tr = state_.CurrentTrack();
        lastTrackId_ = tr.id;
        lastAlbum_ = tr.album;
        lastCoverKey_ = BuildCoverIdentityKey(tr);
        lastQueueCursor_ = state_.queueCursor;
        lastQueueSize_ = MusicViewState::QueueSize(state_);
    }
    lastDynamic_.valid = false;
    UpdateDynamicTextAndStates();
    if (!keepArt) {
        if (artBox_ != nullptr) {
            motion::SlideInX(artBox_, dir * 12, motion::kTrackEnterMs);
        }
        if (artImg_ != nullptr) {
            motion::FadeImageOpa(artImg_, LV_OPA_TRANSP, LV_OPA_COVER, motion::kTrackEnterMs,
                                 false);
        }
    }
    if (titleLbl_ != nullptr) {
        motion::SlideInX(titleLbl_, dir * 10, motion::kTrackEnterMs);
        motion::FadeTextOpa(titleLbl_, LV_OPA_TRANSP, LV_OPA_COVER, motion::kTrackEnterMs, false);
    }
    if (artistLbl_ != nullptr) {
        motion::SlideInX(artistLbl_, dir * 8, motion::kTrackEnterMs);
        motion::FadeTextOpa(artistLbl_, LV_OPA_TRANSP, LV_OPA_COVER, motion::kTrackEnterMs, false);
    }
}

void WorkbenchNowPlayingScreen::TrackSwapTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchNowPlayingScreen*>(lv_timer_get_user_data(timer));
    if (self == nullptr) {
        return;
    }
    self->trackSwapTimer_ = nullptr;
    self->CompleteTrackSwap();
}

void WorkbenchNowPlayingScreen::QueueEqTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<WorkbenchNowPlayingScreen*>(lv_timer_get_user_data(timer));
    if (self == nullptr || !self->state_.isPlaying || !self->state_.displayAwake) {
        return;
    }
    StepMiniEqBars(self->queueEqBars_, self->queueEqPhase_);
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

void WorkbenchNowPlayingScreen::OnHide() {
    if (bgGif_ != nullptr) {
        lv_gif_pause(bgGif_);
    }
}

void WorkbenchNowPlayingScreen::OnShow() {
    if (bgGif_ != nullptr && !flipped_ && !pickingPlaylist_) {
        lv_gif_resume(bgGif_);
    }
}

void WorkbenchNowPlayingScreen::ApplyArtworkAndBackdrop() {
    StopAmbientTimer();
    ClearArtwork();
    artAttempted_ = true;
    if (!state_.HasAnyTracks() || !state_.sdAvailable) {
        lastTrackId_ = 0U;
        lastAlbum_.clear();
        lastCoverKey_.clear();
        lastQueueCursor_ = 0U;
        lastQueueSize_ = 0U;
        ApplyGradient(WorkbenchColors::kBg, WorkbenchColors::kBg, 168U, 195U);
        return;
    }
    const TrackInfo& tr = state_.CurrentTrack();
    lastTrackId_ = tr.id;
    lastAlbum_ = tr.album;
    lastCoverKey_ = BuildCoverIdentityKey(tr);
    lastQueueCursor_ = state_.queueCursor;
    lastQueueSize_ = MusicViewState::QueueSize(state_);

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