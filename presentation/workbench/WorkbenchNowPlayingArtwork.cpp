#include "workbench/WorkbenchNowPlayingInternal.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "music/CoverArtDecoder.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMiniEq.hpp"
#include "workbench/WorkbenchMotion.hpp"

namespace player::presentation {
using namespace wb_np;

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
        UpdateProgressVisuals(hasTracks, tr, elapsed, dur);
    }
    UpdateTransportAndRatingIcons(playChanged, shuffleChanged, repeatChanged, ratingChanged,
                                  tr.rating);
}

void WorkbenchNowPlayingScreen::UpdateProgressVisuals(bool hasTracks, const TrackInfo& track,
                                                      uint32_t elapsed, uint32_t dur) {
    const int32_t permille = hasTracks ? static_cast<int32_t>((elapsed * 1000ULL) / dur) : 0;
    if (progressBar_ != nullptr && seekBarAnim_) {
        motion::AnimateBarValue(progressBar_, permille, motion::kBarSmoothMs);
    } else if (progressBar_ != nullptr) {
        lv_bar_set_value(progressBar_, permille, LV_ANIM_OFF);
    }
    const std::size_t litBars = (static_cast<std::size_t>(permille) * kWaveBarCount) / 1000U;
    for (std::size_t barIdx = 0; barIdx < kWaveBarCount; ++barIdx) {
        if (waveBars_[barIdx] == nullptr) {
            continue;
        }
        const bool lit = barIdx < litBars;
        lv_obj_set_style_bg_color(waveBars_[barIdx],
                                  lv_color_hex(lit ? theme_.AccentHex() : 0xFFFFFFU), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(
            waveBars_[barIdx],
            lit ? static_cast<lv_opa_t>(LV_OPA_COVER) : static_cast<lv_opa_t>(62U), LV_PART_MAIN);
    }
    if (elapsedLbl_ != nullptr) {
        lv_label_set_text(elapsedLbl_, MusicViewState::FormatDuration(elapsed).c_str());
    }
    if (remainLbl_ != nullptr) {
        const uint32_t rem = track.durationSec > elapsed ? (track.durationSec - elapsed) : 0U;
        const std::string remainText = showRemainingTime_
                                           ? ("-" + MusicViewState::FormatDuration(rem))
                                           : MusicViewState::FormatDuration(track.durationSec);
        lv_label_set_text(remainLbl_, remainText.c_str());
    }
}

void WorkbenchNowPlayingScreen::UpdateTransportAndRatingIcons(bool playChanged, bool shuffleChanged,
                                                              bool repeatChanged,
                                                              bool ratingChanged, uint8_t rating) {
    if (playChanged && playIcon_ != nullptr) {
        SetMediaIcon(playIcon_, state_.isPlaying ? MediaIcon::Pause : MediaIcon::Play,
                     useDarkPlayGlyph_ ? kNpDarkGlyph : 0xFFFFFFU);
    }
    if (playChanged && flipped_ && queueEqBars_[0] != nullptr) {
        state_.isPlaying ? StartQueueEqTimer() : StopQueueEqTimer();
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
    if (!ratingChanged) {
        return;
    }
    for (std::size_t starIdx = 0; starIdx < starBtns_.size(); ++starIdx) {
        lv_obj_t* icon = starIcons_[starIdx];
        if (icon == nullptr) {
            continue;
        }
        const bool lit = (starIdx + 1U) <= rating;
        SetMediaIcon(icon, lit ? MediaIcon::StarFilled : MediaIcon::StarOutline,
                     lit ? kNpGold : kNpStarOff);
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
    lv_gif_set_src(bgGif_, lvglPath.c_str());
    lv_gif_set_auto_pause_invisible(bgGif_, true);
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
        UpdatePlaybackPausing();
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
