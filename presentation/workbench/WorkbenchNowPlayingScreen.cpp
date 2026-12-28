#include "music/ListWindowMetrics.hpp"
#include "workbench/WorkbenchNowPlayingInternal.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMiniEq.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/WorkbenchScrollHelper.hpp"

namespace player::presentation {
using namespace wb_np;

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
            if (trackSwapTimer_ != nullptr) {
                lv_timer_set_repeat_count(trackSwapTimer_, 1);
            }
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

}  // namespace player::presentation
