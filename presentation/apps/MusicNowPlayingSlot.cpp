#include "apps/MusicNowPlayingSlot.hpp"
#include "apps/MusicSlotUiHelpers.hpp"

#include <lvgl.h>

#include <algorithm>
#include <string>

#include "music/CoverArtDecoder.hpp"
#include "workbench/WorkbenchImageBuffer.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"

namespace player::presentation::music_slot {
namespace {

class MusicNowPlayingInstance final : public IHomeSlotInstance {
public:
    MusicNowPlayingInstance(lv_obj_t* parent, WorkbenchTheme& theme,
                            const MusicViewState& musicState, MusicPresenter& presenter,
                            MusicModuleCallbacks& cbs, HomeSlotSize size,
                            const HomeSlotRenderContext& ctx)
        : theme_(theme),
          musicState_(musicState),
          presenter_(presenter),
          size_(size),
          previewMode_(ctx.previewMode),
          cover_(std::make_unique<WorkbenchImageBuffer>()) {
        prevFn_ = [this]() { presenter_.Previous(); };
        playPauseFn_ = [this]() { presenter_.TogglePlayPause(); };
        nextFn_ = [this]() { presenter_.Next(); };
        openFn_ = [&cbs]() {
            if (cbs.onOpenNowPlaying) {
                cbs.onOpenNowPlaying();
            }
        };

        root_ = lv_obj_create(parent);
        lv_obj_set_size(root_, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_opa(root_, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(root_, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(root_, 0, LV_PART_MAIN);
        lv_obj_set_scrollable(root_, false);
        lv_obj_set_clickable(root_, false);

        if (size == HomeSlotSize::WidgetLarge) {
            BuildHeroLayout(ctx.profile);
        } else {
            BuildPillWideLayout(ctx.profile);
        }
        if (!ctx.deferArtwork) {
            LoadArtworkIfNeeded();
        } else {
            artworkDeferred_ = true;
        }
        Sync(ctx.telemetry);
    }

    ~MusicNowPlayingInstance() override {
        ClearArtwork();
    }

    void Sync(const HomeTelemetrySnapshot*) override {
        if (root_ == nullptr) {
            return;
        }
        if (!artworkDeferred_) {
            LoadArtworkIfNeeded();
        }
        const bool hasTracks = musicState_.HasAnyTracks();
        const TrackInfo empty{};
        const TrackInfo& tr = hasTracks ? musicState_.CurrentTrack() : empty;
        const std::string title = hasTracks ? tr.title : "No Music Found";
        const std::string artist = hasTracks ? tr.artist : "Add music to sdcard/Music";
        const uint32_t dur = std::max<uint32_t>(1U, tr.durationSec);
        const int32_t permille =
            hasTracks ? static_cast<int32_t>(
                            (std::min(musicState_.elapsedSec, tr.durationSec) * 1000ULL) / dur)
                      : 0;
        const std::string key = std::to_string(tr.id) + "|" +
                                std::to_string(musicState_.TotalTrackCount()) + "|" +
                                std::to_string(permille) + "|" +
                                (musicState_.isPlaying ? "1" : "0") + "|" +
                                (musicState_.animatedArtworkEnabled ? "G" : "S") + "|" +
                                (theme_.IsLightMode() ? "L" : "D") + "|" +
                                std::to_string(theme_.AccentHex()) + "|" + title + "|" + artist;
        if (key == lastSyncKey_) {
            return;
        }
        lastSyncKey_ = key;

        if (statusLbl_ != nullptr) {
            lv_label_set_text(
                statusLbl_, hasTracks ? (musicState_.isPlaying ? "NOW PLAYING" : "PAUSED") : "IDLE");
        }
        if (titleLbl_ != nullptr) {
            lv_label_set_text(titleLbl_, title.c_str());
        }
        if (artistLbl_ != nullptr) {
            lv_label_set_text(artistLbl_, artist.c_str());
        }
        if (timeLbl_ != nullptr) {
            lv_label_set_text(
                timeLbl_,
                hasTracks ? MusicViewState::FormatDuration(musicState_.elapsedSec).c_str() : "0:00");
        }
        if (bar_ != nullptr) {
            lv_bar_set_value(bar_, permille, LV_ANIM_OFF);
        }
        if (artBox_ != nullptr) {
            lv_obj_set_style_bg_color(
                artBox_,
                lv_color_hex(theme_.IsLightMode() ? 0xE2E8F0U : WorkbenchColors::kSurfaceAlt),
                LV_PART_MAIN);
            lv_obj_set_style_border_color(artBox_, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
            lv_obj_set_style_border_opa(artBox_, theme_.IsLightMode() ? 42U : 48U, LV_PART_MAIN);
        }
        if (playBtn_ != nullptr) {
            theme_.ApplyInsetFocusRing(playBtn_, theme_.IsLightMode() ? 0x0F172AU : 0xFFFFFFU);
        }
        if (playIcon_ != nullptr) {
            SetMediaIcon(playIcon_, musicState_.isPlaying ? MediaIcon::Pause : MediaIcon::Play,
                         theme_.OnAccentTextHex());
        }
        const uint32_t secHex = theme_.TextHex();
        if (prevIcon_ != nullptr) {
            SetMediaIcon(prevIcon_, MediaIcon::Prev, secHex);
        }
        if (nextIcon_ != nullptr) {
            SetMediaIcon(nextIcon_, MediaIcon::Next, secHex);
        }
        if (openIcon_ != nullptr) {
            SetMediaIcon(openIcon_, MediaIcon::QueueList, secHex);
        }
        for (lv_obj_t* btn : secondaryBtns_) {
            lv_obj_set_style_bg_color(
                btn, lv_color_hex(theme_.IsLightMode() ? 0xE2E8F0U : 0xFFFFFFU), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(btn, theme_.IsLightMode() ? 190U : 26U, LV_PART_MAIN);
            lv_obj_set_style_border_color(btn, lv_color_hex(theme_.BorderHex()), LV_PART_MAIN);
        }
        if (hasTracks && artBadge_ != nullptr) {
            if (tr.hasGif && musicState_.animatedArtworkEnabled) {
                theme_.UpdateCoverCornerBadge(artBadge_, artBadgeLbl_, "GIF");
            } else if (tr.hasCoverColor || tr.hasEmbeddedArt || !tr.coverPath.empty()) {
                theme_.UpdateCoverCornerBadge(artBadge_, artBadgeLbl_, "ART");
            } else {
                theme_.UpdateCoverCornerBadge(artBadge_, artBadgeLbl_, "");
            }
        }
    }

    void LoadDeferredArtwork() override {
        if (!artworkDeferred_) {
            return;
        }
        artworkDeferred_ = false;
        LoadArtworkIfNeeded();
    }

    lv_obj_t* RootObject() const override { return root_; }
    const std::vector<lv_obj_t*>& Controls() const override { return controls_; }
    // Default drill-in focus lands on Play/Pause (index 1 in [Prev, Play/Pause, Next, Open]).
    std::size_t DefaultControlIndex() const override { return controls_.size() > 1U ? 1U : 0U; }

private:
    static void ArtImgDeleteCb(lv_event_t* e) {
        if (lv_event_get_code(e) != LV_EVENT_DELETE) {
            return;
        }
        auto* self = static_cast<MusicNowPlayingInstance*>(lv_event_get_user_data(e));
        if (self != nullptr) {
            self->artImg_ = nullptr;
        }
    }

    void ClearArtwork() {
        if (artImg_ != nullptr && lv_is_initialized()) {
            lv_image_set_src(artImg_, nullptr);
            lv_obj_delete(artImg_);
            artImg_ = nullptr;
        }
        if (artPlaceholder_ != nullptr && lv_is_initialized()) {
            lv_obj_set_hidden(artPlaceholder_, false);
        }
        if (cover_) {
            cover_->Clear();
        }
    }

    void LoadArtworkIfNeeded() {
        if (artBox_ == nullptr || artSizePx_ == 0U) {
            return;
        }
        if (!musicState_.HasAnyTracks() || !musicState_.sdAvailable) {
            if (artAttempted_ || lastTrackId_ != 0U) {
                lastTrackId_ = 0U;
                artAttempted_ = false;
                ClearArtwork();
            }
            return;
        }
        const TrackInfo& tr = musicState_.CurrentTrack();
        if (tr.id == lastTrackId_ && artAttempted_) {
            return;
        }
        ClearArtwork();
        lastTrackId_ = tr.id;
        artAttempted_ = true;

        std::vector<uint8_t> rawBytes;
        std::string sidecarPath;
        if (!presenter_.LoadTrackCover(tr, rawBytes, sidecarPath) || rawBytes.empty()) {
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
        lv_obj_add_event_cb(artImg_, &ArtImgDeleteCb, LV_EVENT_DELETE, this);
        if (artBadge_ != nullptr) {
            lv_obj_move_foreground(artBadge_);
        }
        if (artPlaceholder_ != nullptr) {
            lv_obj_set_hidden(artPlaceholder_, true);
        }
    }

    void BuildArtBox(lv_obj_t* parent, uint16_t sizePx, bool showBadge) {
        artSizePx_ = sizePx;
        artBox_ = lv_obj_create(parent);
        lv_obj_set_size(artBox_, sizePx, sizePx);
        lv_obj_set_style_radius(artBox_, sizePx <= 38U ? LV_RADIUS_CIRCLE : 12, LV_PART_MAIN);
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
        if (showBadge) {
            theme_.CreateCoverCornerBadge(artBox_, artBadge_, artBadgeLbl_);
        }
    }

    void BuildControlsRow(lv_obj_t* parent, int32_t btnSize, int32_t playSize, int32_t iconPx,
                          int32_t gap) {
        lv_obj_t* row = lv_obj_create(parent);
        lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_column(row, gap, LV_PART_MAIN);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(row, false);
        lv_obj_set_clickable(row, false);

        secondaryBtns_.clear();
        secondaryBtns_.push_back(MakeSlotIconBtn(row, theme_, MediaIcon::Prev, btnSize, iconPx,
                                                 false, previewMode_, controls_, prevIcon_,
                                                 &prevFn_));
        playBtn_ = MakeSlotIconBtn(row, theme_, MediaIcon::Play, playSize, iconPx + 1, true,
                                   previewMode_, controls_, playIcon_, &playPauseFn_);
        secondaryBtns_.push_back(MakeSlotIconBtn(row, theme_, MediaIcon::Next, btnSize, iconPx,
                                                 false, previewMode_, controls_, nextIcon_,
                                                 &nextFn_));
        secondaryBtns_.push_back(MakeSlotIconBtn(row, theme_, MediaIcon::QueueList, btnSize, iconPx,
                                                 false, previewMode_, controls_, openIcon_,
                                                 &openFn_));
    }

    void BuildPillWideLayout(const core::DisplayProfile& profile) {
        // Pixel-fit: drop inline progress bar & timestamp so title/artist stays readable on
        // QVGA (278px inner) and Compact (266px inner). Progress rides along the bottom edge.
        const bool tight = (profile.layoutClass == core::LayoutClass::Qvga ||
                            profile.layoutClass == core::LayoutClass::Compact);
        lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(root_, tight ? 5 : 8, LV_PART_MAIN);

        BuildArtBox(root_, tight ? 32U : 38U, /*showBadge=*/false);

        lv_obj_t* info = MakeCol(root_, 1, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
        lv_obj_set_height(info, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(info, 1);

        titleLbl_ = lv_label_create(info);
        lv_obj_add_style(titleLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
        SetTruncatedText(titleLbl_, theme_.ScaleFont(&lv_font_montserrat_12));

        artistLbl_ = lv_label_create(info);
        lv_obj_add_style(artistLbl_, theme_.LabelMuted(), LV_PART_MAIN);
        SetTruncatedText(artistLbl_, theme_.ScaleFont(&lv_font_montserrat_10));

        BuildControlsRow(root_, tight ? 24 : 28, tight ? 28 : 32, tight ? 11 : 13, tight ? 3 : 5);

        bar_ = lv_bar_create(root_);
        lv_obj_set_ignore_layout(bar_, true);
        lv_obj_set_size(bar_, LV_PCT(70), 3);
        lv_obj_align(bar_, LV_ALIGN_BOTTOM_MID, 0, 1);
        lv_obj_add_style(bar_, theme_.ProgressTrack(), LV_PART_MAIN);
        lv_obj_add_style(bar_, theme_.ProgressFill(), LV_PART_INDICATOR);
        lv_bar_set_range(bar_, 0, 1000);
    }

    void BuildHeroLayout(const core::DisplayProfile&) {
        lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(root_, 10, LV_PART_MAIN);

        statusLbl_ = lv_label_create(root_);
        lv_obj_add_style(statusLbl_, theme_.LabelAccent(), LV_PART_MAIN);
        SetTruncatedText(statusLbl_, theme_.ScaleFont(&lv_font_montserrat_10),
                         LV_TEXT_ALIGN_CENTER);

        BuildArtBox(root_, 148U, /*showBadge=*/true);

        lv_obj_t* meta = MakeCol(root_, 2, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_size(meta, LV_PCT(100), LV_SIZE_CONTENT);

        titleLbl_ = lv_label_create(meta);
        lv_obj_add_style(titleLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
        SetTruncatedText(titleLbl_, theme_.ScaleFont(&lv_font_montserrat_16), LV_TEXT_ALIGN_CENTER);

        artistLbl_ = lv_label_create(meta);
        lv_obj_add_style(artistLbl_, theme_.LabelMuted(), LV_PART_MAIN);
        SetTruncatedText(artistLbl_, theme_.ScaleFont(&lv_font_montserrat_12),
                         LV_TEXT_ALIGN_CENTER);

        lv_obj_t* progRow = lv_obj_create(root_);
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

        bar_ = lv_bar_create(progRow);
        lv_obj_set_height(bar_, 5);
        lv_obj_set_flex_grow(bar_, 1);
        lv_obj_add_style(bar_, theme_.ProgressTrack(), LV_PART_MAIN);
        lv_obj_add_style(bar_, theme_.ProgressFill(), LV_PART_INDICATOR);
        lv_bar_set_range(bar_, 0, 1000);

        timeLbl_ = lv_label_create(progRow);
        lv_obj_add_style(timeLbl_, theme_.LabelMuted(), LV_PART_MAIN);
        lv_obj_set_style_text_font(timeLbl_, theme_.ScaleFont(&lv_font_montserrat_10),
                                   LV_PART_MAIN);

        BuildControlsRow(root_, 34, 40, 15, 10);
    }

    WorkbenchTheme& theme_;
    const MusicViewState& musicState_;
    MusicPresenter& presenter_;
    HomeSlotSize size_;
    bool previewMode_ = false;
    bool artworkDeferred_ = false;
    bool artAttempted_ = false;
    uint32_t lastTrackId_ = 0U;
    std::string lastSyncKey_;

    std::function<void()> prevFn_;
    std::function<void()> playPauseFn_;
    std::function<void()> nextFn_;
    std::function<void()> openFn_;

    lv_obj_t* root_ = nullptr;
    lv_obj_t* artBox_ = nullptr;
    lv_obj_t* artImg_ = nullptr;
    lv_obj_t* artPlaceholder_ = nullptr;
    lv_obj_t* artBadge_ = nullptr;
    lv_obj_t* artBadgeLbl_ = nullptr;
    uint16_t artSizePx_ = 0U;
    lv_obj_t* statusLbl_ = nullptr;
    lv_obj_t* titleLbl_ = nullptr;
    lv_obj_t* artistLbl_ = nullptr;
    lv_obj_t* timeLbl_ = nullptr;
    lv_obj_t* bar_ = nullptr;
    lv_obj_t* playBtn_ = nullptr;
    lv_obj_t* prevIcon_ = nullptr;
    lv_obj_t* playIcon_ = nullptr;
    lv_obj_t* nextIcon_ = nullptr;
    lv_obj_t* openIcon_ = nullptr;
    std::vector<lv_obj_t*> secondaryBtns_;
    std::vector<lv_obj_t*> controls_;
    std::unique_ptr<WorkbenchImageBuffer> cover_;
};


}  // namespace

std::unique_ptr<IHomeSlotInstance> CreateMusicNowPlayingSlot(
    lv_obj_t* parent, WorkbenchTheme& theme, const MusicViewState& musicState,
    MusicPresenter& presenter, MusicModuleCallbacks& cbs, HomeSlotSize size,
    const HomeSlotRenderContext& ctx) {
    return std::make_unique<MusicNowPlayingInstance>(parent, theme, musicState, presenter, cbs,
                                                     size, ctx);
}

}  // namespace player::presentation::music_slot
