#include "music/CoverArtDecoder.hpp"
#include "music/NowPlayingScreen.hpp"

#include <lvgl.h>

#include <algorithm>
#include <cstdio>

namespace player::presentation {

std::unique_ptr<INowPlayingLayout> MakeNowPlayingQvgaLayout();
std::unique_ptr<INowPlayingLayout> MakeNowPlayingCompactLayout();
std::unique_ptr<INowPlayingLayout> MakeNowPlayingStandardLayout();
std::unique_ptr<INowPlayingLayout> MakeNowPlayingWideLayout();

std::unique_ptr<INowPlayingLayout> CreateNowPlayingLayout(core::LayoutClass layout) {
    switch (layout) {
        case core::LayoutClass::Qvga:
            return MakeNowPlayingQvgaLayout();
        case core::LayoutClass::Compact:
            return MakeNowPlayingCompactLayout();
        case core::LayoutClass::Standard:
            return MakeNowPlayingStandardLayout();
        case core::LayoutClass::Wide:
            return MakeNowPlayingWideLayout();
    }
    return MakeNowPlayingStandardLayout();
}

struct NowPlayingScreen::CoverDscStorage {
    lv_image_dsc_t dsc{};
};

namespace {

uint32_t ScaleHexBrightness(uint32_t hex, uint32_t percent) {
    const uint32_t r = (((hex >> 16U) & 0xFFU) * percent) / 100U;
    const uint32_t g = (((hex >> 8U) & 0xFFU) * percent) / 100U;
    const uint32_t b = ((hex & 0xFFU) * percent) / 100U;
    return (std::min<uint32_t>(r, 255U) << 16U) | (std::min<uint32_t>(g, 255U) << 8U) |
           std::min<uint32_t>(b, 255U);
}

}  // namespace

NowPlayingScreen::NowPlayingScreen(Theme& theme, MusicViewState& state,
                                   OpenQueueCallback onOpenQueue, MusicPresenter* presenter)
    : theme_(theme),
      state_(state),
      onOpenQueue_(std::move(onOpenQueue)),
      presenter_(presenter),
      coverDsc_(std::make_unique<CoverDscStorage>()) {}

NowPlayingScreen::~NowPlayingScreen() {
    DestroyView();
}

void NowPlayingScreen::BuildView(lv_obj_t* root, const core::DisplayProfile& profile) {
    profile_ = profile;
    group_ = lv_group_create();
    lv_group_set_wrap(group_, true);
    widgets_ = NowPlayingWidgets{};

    layout_ = CreateNowPlayingLayout(profile.layoutClass);
    layout_->Build(root, group_, theme_, widgets_,
                   [this](NowPlayingAction action) { HandleAction(action); });

    if (presenter_ != nullptr) {
        if (profile.layoutClass == core::LayoutClass::Compact && widgets_.metaLabel != nullptr) {
            lv_obj_set_style_max_height(widgets_.metaLabel, 38, LV_PART_MAIN);
        }
        const int32_t outerPad = lv_obj_get_style_pad_left(root, LV_PART_MAIN);
        const int32_t bgH =
            std::max<int32_t>(1, static_cast<int32_t>(profile.height) -
                                     static_cast<int32_t>(theme_.Tokens().spacing.headerHeight));
        bgHost_ = lv_obj_create(root);
        lv_obj_set_ignore_layout(bgHost_, true);
        lv_obj_set_pos(bgHost_, -outerPad, -outerPad);
        lv_obj_set_size(bgHost_, profile.width, bgH);
        lv_obj_set_style_border_width(bgHost_, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(bgHost_, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(bgHost_, 0, LV_PART_MAIN);
        lv_obj_set_scrollable(bgHost_, false);
        lv_obj_move_to_index(bgHost_, 0);
    }

    hasSynced_ = false;
    lastTrackId_ = 0;
    ApplyTrackAndModeText();
    SetFocusIndex(savedFocusIndex_);
}

void NowPlayingScreen::DestroyView() {
    savedFocusIndex_ = FocusIndex();
    ClearLiveArtwork();
    bgHost_ = nullptr;
    layout_.reset();
    widgets_ = NowPlayingWidgets{};
    if (group_ != nullptr && lv_is_initialized()) {
        lv_group_delete(group_);
    }
    group_ = nullptr;
}

std::size_t NowPlayingScreen::FocusIndex() const {
    if (group_ == nullptr) {
        return savedFocusIndex_;
    }
    lv_obj_t* focused = lv_group_get_focused(group_);
    for (std::size_t i = 0; i < 6; ++i) {
        if (widgets_.controls[i] == focused) {
            return i;
        }
    }
    return savedFocusIndex_;
}

void NowPlayingScreen::SetFocusIndex(std::size_t index) {
    savedFocusIndex_ = std::min<std::size_t>(index, 5);
    if (group_ != nullptr && widgets_.controls[savedFocusIndex_] != nullptr) {
        lv_group_focus_obj(widgets_.controls[savedFocusIndex_]);
    }
}

void NowPlayingScreen::OnResize(const core::DisplayProfile& profile) {
    (void)profile;
}

void NowPlayingScreen::SyncFromState() {
    if (presenter_ != nullptr && state_.displayAwake != lastDisplayAwake_) {
        lastDisplayAwake_ = state_.displayAwake;
        UpdateGifPlaybackState();
    }
    ApplyTrackAndModeText();
}

void NowPlayingScreen::HandleAction(NowPlayingAction action) {
    if (action == NowPlayingAction::QueueAndRate) {
        if (onOpenQueue_) {
            onOpenQueue_();
        }
        return;
    }
    if (presenter_ != nullptr) {
        if (action == NowPlayingAction::Prev) presenter_->Previous();
        if (action == NowPlayingAction::PlayPause) presenter_->TogglePlayPause();
        if (action == NowPlayingAction::Next) presenter_->Next();
        if (action == NowPlayingAction::Shuffle) presenter_->ToggleShuffle();
        if (action == NowPlayingAction::Repeat) presenter_->CycleRepeatMode();
        ApplyTrackAndModeText();
        return;
    }
    if (action == NowPlayingAction::Prev) state_.PrevTrack();
    if (action == NowPlayingAction::PlayPause) state_.TogglePlayPause();
    if (action == NowPlayingAction::Next) state_.NextTrack();
    if (action == NowPlayingAction::Shuffle) state_.ToggleShuffle();
    if (action == NowPlayingAction::Repeat) state_.CycleRepeat();
    ApplyTrackAndModeText();
}

void NowPlayingScreen::ClearLiveArtwork() {
    StopAmbientTimer();
    if (bgGif_ != nullptr && lv_is_initialized()) {
        lv_obj_delete(bgGif_);
    }
    bgGif_ = nullptr;
    if (coverImg_ != nullptr && lv_is_initialized()) {
        lv_obj_delete(coverImg_);
    }
    coverImg_ = nullptr;
    coverBytes_.clear();
    if (coverDsc_) {
        coverDsc_->dsc = lv_image_dsc_t{};
    }
    if (widgets_.artIcon != nullptr && lv_is_initialized()) {
        lv_obj_set_hidden(widgets_.artIcon, false);
    }
    lastLiveGifLoaded_ = false;
}

void NowPlayingScreen::StopAmbientTimer() {
    if (ambientTimer_ != nullptr && lv_is_initialized()) {
        lv_timer_delete(ambientTimer_);
    }
    ambientTimer_ = nullptr;
}

void NowPlayingScreen::ApplyGradientBackdrop(uint32_t primaryHex, uint32_t secondaryHex,
                                             uint8_t overlayOpa) {
    if (bgHost_ != nullptr) {
        lv_obj_set_style_bg_color(bgHost_, lv_color_hex(primaryHex), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_color(bgHost_, lv_color_hex(secondaryHex), LV_PART_MAIN);
        lv_obj_set_style_bg_grad_dir(bgHost_, LV_GRAD_DIR_VER, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(bgHost_, LV_OPA_COVER, LV_PART_MAIN);
    }
    if (widgets_.backdrop != nullptr) {
        lv_obj_set_style_bg_color(widgets_.backdrop, lv_color_hex(0x0B0E14U), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(widgets_.backdrop, static_cast<lv_opa_t>(overlayOpa), LV_PART_MAIN);
    }
}

void NowPlayingScreen::AmbientTimerCb(lv_timer_t* timer) {
    auto* self = static_cast<NowPlayingScreen*>(lv_timer_get_user_data(timer));
    if (self == nullptr || !self->state_.displayAwake) {
        return;
    }
    self->ambientPhase_ = (self->ambientPhase_ + 1U) % 24U;
    const int dist = std::abs(static_cast<int>(self->ambientPhase_) - 12);
    const uint32_t pct = static_cast<uint32_t>(72 + (12 - dist) * 3);
    self->ApplyGradientBackdrop(ScaleHexBrightness(self->ambientPrimaryHex_, pct),
                                ScaleHexBrightness(self->ambientSecondaryHex_, pct), LV_OPA_50);
}

void NowPlayingScreen::StartAmbientTimer(uint32_t basePrimaryHex, uint32_t baseSecondaryHex) {
    StopAmbientTimer();
    ambientPrimaryHex_ = basePrimaryHex;
    ambientSecondaryHex_ = baseSecondaryHex;
    ambientPhase_ = 0U;
    ApplyGradientBackdrop(basePrimaryHex, baseSecondaryHex, LV_OPA_50);
    // ~12.5 FPS gentle ambient breathing when animated artwork is enabled.
    ambientTimer_ = lv_timer_create(&NowPlayingScreen::AmbientTimerCb, 80U, this);
}

void NowPlayingScreen::UpdateGifPlaybackState() {
    if (bgGif_ != nullptr) {
        if (state_.displayAwake && state_.animatedArtworkEnabled && state_.sdAvailable) {
            lv_gif_resume(bgGif_);
        } else {
            lv_gif_pause(bgGif_);
        }
    }
    if (ambientTimer_ != nullptr) {
        if (state_.displayAwake && state_.animatedArtworkEnabled) {
            lv_timer_resume(ambientTimer_);
        } else {
            lv_timer_pause(ambientTimer_);
        }
    }
}

void NowPlayingScreen::CreateLiveCoverImage(const void* src) {
    if (widgets_.artBox == nullptr || src == nullptr) {
        return;
    }
    lv_obj_set_style_pad_all(widgets_.artBox, 0, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(widgets_.artBox, true, LV_PART_MAIN);
    lv_obj_set_scrollable(widgets_.artBox, false);
    if (widgets_.artIcon != nullptr) {
        lv_obj_set_hidden(widgets_.artIcon, true);
    }
    coverImg_ = lv_image_create(widgets_.artBox);
    const int32_t w = lv_obj_get_style_width(widgets_.artBox, LV_PART_MAIN);
    const int32_t h = lv_obj_get_style_height(widgets_.artBox, LV_PART_MAIN);
    lv_obj_set_size(coverImg_, w > 0 ? w : LV_PCT(100), h > 0 ? h : LV_PCT(100));
    lv_image_set_src(coverImg_, src);
    lv_obj_center(coverImg_);
}

void NowPlayingScreen::CreateLiveBgGif(const std::string& lvglPath) {
    if (bgHost_ == nullptr) {
        return;
    }
    bgGif_ = lv_gif_create(bgHost_);
    lv_gif_set_color_format(bgGif_, LV_COLOR_FORMAT_RGB565);
    lv_obj_set_size(bgGif_, lv_obj_get_style_width(bgHost_, LV_PART_MAIN),
                    lv_obj_get_style_height(bgHost_, LV_PART_MAIN));
    lv_image_set_inner_align(bgGif_, LV_IMAGE_ALIGN_COVER);
    lv_gif_set_src(bgGif_, lvglPath.c_str());
    lv_gif_set_auto_pause_invisible(bgGif_, true);
    lv_obj_center(bgGif_);
    lastLiveGifLoaded_ = lv_gif_is_loaded(bgGif_);
    if (!lastLiveGifLoaded_) {
        lv_obj_delete(bgGif_);
        bgGif_ = nullptr;
        return;
    }
    if (widgets_.backdrop != nullptr) {
        lv_obj_set_style_bg_color(widgets_.backdrop, lv_color_hex(0x0B0E14U), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(widgets_.backdrop, LV_OPA_60, LV_PART_MAIN);
    }
    UpdateGifPlaybackState();
}

void NowPlayingScreen::ApplyLiveArtwork(const TrackInfo& track) {
    ClearLiveArtwork();
    const bool sdReady = state_.sdAvailable;

    std::string sidecarCoverPath;
    std::vector<uint8_t> rawCover;
    bool hasCover = false;
    if (sdReady && presenter_ != nullptr) {
        hasCover = presenter_->LoadTrackCover(track, rawCover, sidecarCoverPath);
    }

    DecodedCover decodedCover;
    bool decodedOk = false;
    if (hasCover && !rawCover.empty() && widgets_.artBox != nullptr) {
        const int32_t bw = lv_obj_get_style_width(widgets_.artBox, LV_PART_MAIN);
        const int32_t bh = lv_obj_get_style_height(widgets_.artBox, LV_PART_MAIN);
        const uint16_t tw = static_cast<uint16_t>(bw > 0 ? bw : 142);
        const uint16_t th = static_cast<uint16_t>(bh > 0 ? bh : 142);
        decodedOk =
            DecodeCoverAspectFillRgb565(rawCover.data(), rawCover.size(), tw, th, decodedCover);
    }

    if (decodedOk) {
        coverBytes_ = std::move(decodedCover.rgb565_pixels);
        coverDsc_->dsc = lv_image_dsc_t{};
        coverDsc_->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
        coverDsc_->dsc.header.cf = LV_COLOR_FORMAT_RGB565;
        coverDsc_->dsc.header.w = decodedCover.width;
        coverDsc_->dsc.header.h = decodedCover.height;
        coverDsc_->dsc.header.stride = decodedCover.width * 2U;
        coverDsc_->dsc.data_size = static_cast<uint32_t>(coverBytes_.size());
        coverDsc_->dsc.data = coverBytes_.data();
        CreateLiveCoverImage(&coverDsc_->dsc);
    }

    const bool hasValidGif =
        sdReady && presenter_ != nullptr && presenter_->ValidateSidecarGif(track.gifPath);
    const core::BackgroundTier tier =
        core::ArtworkPolicy::SelectBackgroundTier(state_.animatedArtworkEnabled, hasValidGif,
                                                  decodedOk);

    if (tier == core::BackgroundTier::SongGif) {
        CreateLiveBgGif("S:/" + track.gifPath);
        if (lastLiveGifLoaded_) {
            lv_label_set_text(widgets_.bgBadgeLabel, "BG: Song GIF");
            return;
        }
    }

    if (decodedOk) {
        ApplyGradientBackdrop(decodedCover.palette.primary_hex,
                              decodedCover.palette.secondary_hex, LV_OPA_50);
        lv_label_set_text(widgets_.bgBadgeLabel, "BG: Cover Color");
        return;
    }

    const uint32_t accentDark = ScaleHexBrightness(theme_.Tokens().colors.accent.primary, 28U);
    if (tier == core::BackgroundTier::AmbientFallback) {
        StartAmbientTimer(accentDark, 0x0A0D12U);
        lv_label_set_text(widgets_.bgBadgeLabel, "BG: Ambient");
        return;
    }
    ApplyGradientBackdrop(0x161B26U, 0x0A0D12U, LV_OPA_70);
    lv_label_set_text(widgets_.bgBadgeLabel, "BG: Fallback");
}

void NowPlayingScreen::ApplyTrackAndModeText() {
    if (widgets_.titleLabel == nullptr) {
        return;
    }
    if (!state_.HasAnyTracks()) {
        if (hasSynced_ && lastStatus_ == state_.statusMessage) {
            return;
        }
        hasSynced_ = true;
        lastStatus_ = state_.statusMessage;
        if (presenter_ != nullptr) {
            ClearLiveArtwork();
            ApplyGradientBackdrop(0x161B26U, 0x0A0D12U, LV_OPA_70);
        }
        lv_label_set_text(widgets_.titleLabel, "No Track Loaded");
        lv_label_set_text(widgets_.metaLabel,
                          state_.statusMessage.empty() ? "Add audio files to sdcard/Music/"
                                                       : state_.statusMessage.c_str());
        lv_label_set_text(widgets_.bgBadgeLabel, "BG: Fallback");
        lv_bar_set_range(widgets_.progressBar, 0, 1);
        lv_bar_set_value(widgets_.progressBar, 0, LV_ANIM_OFF);
        lv_label_set_text(widgets_.elapsedLabel, "0:00");
        lv_label_set_text(widgets_.durationLabel, "0:00");
        lv_label_set_text(widgets_.playLabel, LV_SYMBOL_PLAY);
        return;
    }

    const std::size_t trackIdx = state_.CurrentTrackIndex();
    const TrackInfo& track = state_.tracks[trackIdx];
    const ArtworkBgTier tier = state_.ActiveBgTier();
    const bool artworkChanged = !hasSynced_ || lastTrackId_ != track.id ||
                                lastAnimEnabled_ != state_.animatedArtworkEnabled ||
                                lastSdAvailable_ != state_.sdAvailable;
    const bool unchanged = !artworkChanged && lastTrackIdx_ == trackIdx &&
                           lastElapsedSec_ == state_.elapsedSec &&
                           lastPlaying_ == state_.isPlaying &&
                           lastShuffle_ == state_.shuffleEnabled &&
                           lastRepeat_ == state_.repeatMode && lastTier_ == tier &&
                           lastStatus_ == state_.statusMessage;
    if (unchanged) {
        return;
    }
    hasSynced_ = true;
    lastTrackIdx_ = trackIdx;
    lastTrackId_ = track.id;
    lastElapsedSec_ = state_.elapsedSec;
    lastPlaying_ = state_.isPlaying;
    lastShuffle_ = state_.shuffleEnabled;
    lastRepeat_ = state_.repeatMode;
    lastTier_ = tier;
    lastAnimEnabled_ = state_.animatedArtworkEnabled;
    lastSdAvailable_ = state_.sdAvailable;
    lastStatus_ = state_.statusMessage;

    lv_label_set_text(widgets_.titleLabel, track.title.c_str());
    const std::string meta =
        state_.statusMessage.empty() ? (track.artist + " - " + track.album) : state_.statusMessage;
    lv_label_set_text(widgets_.metaLabel, meta.c_str());

    if (presenter_ != nullptr) {
        if (artworkChanged) {
            ApplyLiveArtwork(track);
        }
    } else {
        const std::string badge = std::string("BG: ") + MusicViewState::BgTierName(tier);
        lv_label_set_text(widgets_.bgBadgeLabel, badge.c_str());
        const uint32_t artColor = (tier == ArtworkBgTier::Fallback)
                                      ? theme_.Tokens().colors.cardElevated
                                      : track.coverTintHex;
        lv_obj_set_style_bg_color(widgets_.artBox, lv_color_hex(artColor), LV_PART_MAIN);
        lv_obj_set_style_bg_color(widgets_.backdrop,
                                  lv_color_hex(tier == ArtworkBgTier::Fallback
                                                   ? theme_.Tokens().colors.cardSurface
                                                   : track.coverTintHex),
                                  LV_PART_MAIN);
        lv_obj_set_style_bg_opa(
            widgets_.backdrop,
            static_cast<lv_opa_t>(tier == ArtworkBgTier::Fallback ? LV_OPA_COVER : LV_OPA_30),
            LV_PART_MAIN);
    }

    const uint32_t duration = std::max<uint32_t>(1, track.durationSec);
    lv_bar_set_range(widgets_.progressBar, 0, static_cast<int32_t>(duration));
    lv_bar_set_value(widgets_.progressBar,
                     static_cast<int32_t>(std::min(state_.elapsedSec, duration)), LV_ANIM_OFF);

    lv_label_set_text(widgets_.elapsedLabel,
                      MusicViewState::FormatDuration(state_.elapsedSec).c_str());
    lv_label_set_text(widgets_.durationLabel,
                      MusicViewState::FormatDuration(duration).c_str());

    lv_label_set_text(widgets_.playLabel, state_.isPlaying ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);

    const uint32_t accent = theme_.Tokens().colors.accent.primary;
    const uint32_t primary = theme_.Tokens().colors.textPrimary;
    lv_obj_set_style_text_color(
        widgets_.shuffleLabel, lv_color_hex(state_.shuffleEnabled ? accent : primary), LV_PART_MAIN);

    char rpt[16]{};
    std::snprintf(rpt, sizeof(rpt), "Rpt:%s", MusicViewState::RepeatModeName(state_.repeatMode));
    lv_label_set_text(widgets_.repeatLabel, rpt);
    lv_obj_set_style_text_color(
        widgets_.repeatLabel,
        lv_color_hex(state_.repeatMode == RepeatMode::Off ? primary : accent), LV_PART_MAIN);
}

}  // namespace player::presentation
