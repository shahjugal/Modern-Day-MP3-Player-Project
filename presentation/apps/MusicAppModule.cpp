#include "apps/MusicAppModule.hpp"

#include <lvgl.h>

#include <algorithm>
#include <string>

#include "music/CoverArtDecoder.hpp"
#include "workbench/WorkbenchImageBuffer.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"

namespace player::presentation {
namespace {

struct ActionBinding {
    std::function<void()>* fn = nullptr;
};

void InvokeActionCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    auto* b = static_cast<ActionBinding*>(lv_event_get_user_data(e));
    if (b != nullptr && b->fn != nullptr && *b->fn) {
        (*b->fn)();
    }
}

void DeleteActionCb(lv_event_t* e) {
    if (lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    delete static_cast<ActionBinding*>(lv_event_get_user_data(e));
}

void SetTruncatedText(lv_obj_t* lbl, const lv_font_t* font,
                      lv_text_align_t align = LV_TEXT_ALIGN_LEFT) {
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_size(lbl, LV_PCT(100), lv_font_get_line_height(font) + 2);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    lv_obj_set_style_text_align(lbl, align, LV_PART_MAIN);
}

lv_obj_t* MakeCol(lv_obj_t* parent, int32_t gap, lv_flex_align_t mainAlign,
                  lv_flex_align_t crossAlign) {
    lv_obj_t* col = lv_obj_create(parent);
    lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(col, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(col, gap, LV_PART_MAIN);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, mainAlign, crossAlign, crossAlign);
    lv_obj_set_scrollable(col, false);
    lv_obj_set_clickable(col, false);
    return col;
}

lv_obj_t* MakeSlotIconBtn(lv_obj_t* parent, const WorkbenchTheme& theme, MediaIcon icon,
                          int32_t btnSize, int32_t iconPx, bool primary, bool previewMode,
                          std::vector<lv_obj_t*>& outControls, lv_obj_t*& outIcon,
                          std::function<void()>* actionFn) {
    lv_obj_t* btn = lv_button_create(parent);
    lv_obj_set_size(btn, btnSize, btnSize);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
    if (primary) {
        // Shared PrimaryBtn style keeps fill + contrast live on SetAccent() and kills LVGL's
        // default blue #2196F3 LV_STATE_FOCUS_KEY outline + delayed transition.
        theme.ApplyPrimaryFocusable(btn);
    } else {
        lv_obj_set_style_bg_color(
            btn, lv_color_hex(theme.IsLightMode() ? 0xE2E8F0U : 0xFFFFFFU), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(btn, theme.IsLightMode() ? 190U : 26U, LV_PART_MAIN);
        lv_obj_set_style_border_width(btn, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(btn, lv_color_hex(theme.BorderHex()), LV_PART_MAIN);
        lv_obj_set_style_border_opa(btn, 40U, LV_PART_MAIN);
        theme.ApplyFocusable(btn);
    }
    // Re-apply circle radius after shared style attachment (PrimaryBtn defaults to radius 8).
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);

    const uint32_t glyphHex = primary ? theme.OnAccentTextHex() : theme.TextHex();
    outIcon = CreateMediaIcon(btn, icon, glyphHex, iconPx);
    lv_obj_center(outIcon);

    if (previewMode) {
        lv_obj_set_clickable(btn, false);
        return btn;
    }
    auto* b = new ActionBinding{actionFn};
    lv_obj_add_event_cb(btn, &InvokeActionCb, LV_EVENT_CLICKED, b);
    lv_obj_add_event_cb(btn, &DeleteActionCb, LV_EVENT_DELETE, b);
    outControls.push_back(btn);
    return btn;
}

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

class MusicShuffleInstance final : public IHomeSlotInstance {
public:
    MusicShuffleInstance(lv_obj_t* parent, WorkbenchTheme& theme,
                         const MusicViewState& musicState, MusicModuleCallbacks& cbs,
                         HomeSlotSize size, const HomeSlotRenderContext& ctx)
        : theme_(theme), musicState_(musicState) {
        shuffleFn_ = [&cbs]() {
            if (cbs.onShuffleSongs) {
                cbs.onShuffleSongs();
            }
        };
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
            lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_row(root_, 12, LV_PART_MAIN);
            CreateMediaIcon(root_, MediaIcon::Shuffle, AppBadgeColors::kMusic, 38);
            titleLbl_ = lv_label_create(root_);
            lv_label_set_text(titleLbl_, "Shuffle All");
            lv_obj_add_style(titleLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetTruncatedText(titleLbl_, theme_.ScaleFont(&lv_font_montserrat_16),
                             LV_TEXT_ALIGN_CENTER);
            subLbl_ = lv_label_create(root_);
            lv_obj_add_style(subLbl_, theme_.LabelMuted(), LV_PART_MAIN);
            SetTruncatedText(subLbl_, theme_.ScaleFont(&lv_font_montserrat_12),
                             LV_TEXT_ALIGN_CENTER);
            lv_obj_t* dummy = nullptr;
            MakeSlotIconBtn(root_, theme_, MediaIcon::Shuffle, 42, 18, true, ctx.previewMode,
                            controls_, dummy, &shuffleFn_);
        } else {
            lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(root_, 6, LV_PART_MAIN);
            lv_obj_t* col = MakeCol(root_, 1, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
            lv_obj_set_height(col, LV_SIZE_CONTENT);
            lv_obj_set_flex_grow(col, 1);
            titleLbl_ = lv_label_create(col);
            lv_label_set_text(titleLbl_, "Shuffle All");
            lv_obj_add_style(titleLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetTruncatedText(titleLbl_, theme_.ScaleFont(&lv_font_montserrat_12));
            subLbl_ = lv_label_create(col);
            lv_obj_add_style(subLbl_, theme_.LabelMuted(), LV_PART_MAIN);
            SetTruncatedText(subLbl_, theme_.ScaleFont(&lv_font_montserrat_10));
            lv_obj_t* dummy = nullptr;
            MakeSlotIconBtn(root_, theme_, MediaIcon::Shuffle, 28, 12, true, ctx.previewMode,
                            controls_, dummy, &shuffleFn_);
            if (size != HomeSlotSize::PillSmall) {
                MakeSlotIconBtn(root_, theme_, MediaIcon::QueueList, 26, 12, false, ctx.previewMode,
                                controls_, dummy, &openFn_);
            }
        }
        Sync(ctx.telemetry);
    }

    void Sync(const HomeTelemetrySnapshot*) override {
        if (subLbl_ == nullptr) {
            return;
        }
        const std::string text = std::to_string(musicState_.TotalTrackCount()) + " songs";
        const char* cur = lv_label_get_text(subLbl_);
        if (cur == nullptr || text != cur) {
            lv_label_set_text(subLbl_, text.c_str());
        }
    }

    lv_obj_t* RootObject() const override { return root_; }
    const std::vector<lv_obj_t*>& Controls() const override { return controls_; }

private:
    WorkbenchTheme& theme_;
    const MusicViewState& musicState_;
    std::function<void()> shuffleFn_;
    std::function<void()> openFn_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* titleLbl_ = nullptr;
    lv_obj_t* subLbl_ = nullptr;
    std::vector<lv_obj_t*> controls_;
};

class MusicLibraryInfoInstance final : public IHomeSlotInstance {
public:
    MusicLibraryInfoInstance(lv_obj_t* parent, WorkbenchTheme& theme,
                             const MusicViewState& musicState, HomeSlotSize size,
                             const HomeSlotRenderContext& ctx)
        : theme_(theme), musicState_(musicState), size_(size) {
        root_ = lv_obj_create(parent);
        lv_obj_set_size(root_, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_opa(root_, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(root_, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(root_, 0, LV_PART_MAIN);
        lv_obj_set_scrollable(root_, false);
        lv_obj_set_clickable(root_, false);

        if (size == HomeSlotSize::PillSmall) {
            lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_START);
            lv_obj_set_style_pad_row(root_, 1, LV_PART_MAIN);
            lv_obj_t* h = lv_label_create(root_);
            lv_label_set_text(h, "LIBRARY");
            lv_obj_add_style(h, theme_.LabelMuted(), LV_PART_MAIN);
            SetTruncatedText(h, theme_.ScaleFont(&lv_font_montserrat_10));
            valueLbl_ = lv_label_create(root_);
            lv_obj_add_style(valueLbl_, theme_.LabelPrimary(), LV_PART_MAIN);
            SetTruncatedText(valueLbl_, theme_.ScaleFont(&lv_font_montserrat_12));
        } else {
            lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_column(root_, 8, LV_PART_MAIN);
            CreateMediaIcon(root_, MediaIcon::MusicNote, AppBadgeColors::kMusic, 18);
            lv_obj_t* col = MakeCol(root_, 1, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
            lv_obj_set_height(col, LV_SIZE_CONTENT);
            lv_obj_set_flex_grow(col, 1);
            lv_obj_t* h = lv_label_create(col);
            lv_label_set_text(h, "Music Library");
            lv_obj_add_style(h, theme_.LabelPrimary(), LV_PART_MAIN);
            SetTruncatedText(h, theme_.ScaleFont(&lv_font_montserrat_12));
            valueLbl_ = lv_label_create(col);
            lv_obj_add_style(valueLbl_, theme_.LabelMuted(), LV_PART_MAIN);
            SetTruncatedText(valueLbl_, theme_.ScaleFont(&lv_font_montserrat_10));
        }
        Sync(ctx.telemetry);
    }

    void Sync(const HomeTelemetrySnapshot*) override {
        if (valueLbl_ == nullptr) {
            return;
        }
        const std::string text =
            (size_ == HomeSlotSize::PillSmall)
                ? (std::to_string(musicState_.TotalTrackCount()) + " Tracks")
                : (std::to_string(musicState_.TotalTrackCount()) + " tracks  \xE2\x80\xA2  " +
                   std::to_string(musicState_.playlists.size()) + " playlists");
        const char* cur = lv_label_get_text(valueLbl_);
        if (cur == nullptr || text != cur) {
            lv_label_set_text(valueLbl_, text.c_str());
        }
    }

    lv_obj_t* RootObject() const override { return root_; }
    const std::vector<lv_obj_t*>& Controls() const override { return emptyControls_; }

private:
    WorkbenchTheme& theme_;
    const MusicViewState& musicState_;
    HomeSlotSize size_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* valueLbl_ = nullptr;
    std::vector<lv_obj_t*> emptyControls_;
};

class NowPlayingProvider final : public IHomeSlotProvider {
public:
    NowPlayingProvider(UiFactoryContext& uiCtx, MusicModuleCallbacks& cbs)
        : uiCtx_(uiCtx),
          cbs_(cbs),
          desc_{"music.now_playing",
                "Now Playing",
                "Music",
                AppBadgeColors::kMusic,
                static_cast<uint8_t>(SlotSizeBit(HomeSlotSize::PillWide) |
                                     SlotSizeBit(HomeSlotSize::WidgetMedium) |
                                     SlotSizeBit(HomeSlotSize::WidgetLarge)),
                /*isInteractive=*/true,
                /*requiresRemovableStorage=*/true,
                SlotWireframeKind::MediaControls} {}

    const HomeSlotDescriptor& Describe() const override { return desc_; }

    std::unique_ptr<IHomeSlotInstance> Build(lv_obj_t* parent, HomeSlotSize size,
                                             HomeSlotRenderContext& ctx) override {
        return std::make_unique<MusicNowPlayingInstance>(parent, uiCtx_.wbTheme, uiCtx_.musicState,
                                                         uiCtx_.musicPresenter, cbs_, size, ctx);
    }

private:
    UiFactoryContext& uiCtx_;
    MusicModuleCallbacks& cbs_;
    HomeSlotDescriptor desc_;
};

class ShuffleProvider final : public IHomeSlotProvider {
public:
    ShuffleProvider(UiFactoryContext& uiCtx, MusicModuleCallbacks& cbs)
        : uiCtx_(uiCtx),
          cbs_(cbs),
          desc_{"music.shuffle_all",
                "Shuffle All",
                "Music",
                AppBadgeColors::kMusic,
                static_cast<uint8_t>(SlotSizeBit(HomeSlotSize::PillSmall) |
                                     SlotSizeBit(HomeSlotSize::PillWide) |
                                     SlotSizeBit(HomeSlotSize::WidgetMedium) |
                                     SlotSizeBit(HomeSlotSize::WidgetLarge)),
                /*isInteractive=*/true,
                /*requiresRemovableStorage=*/true,
                SlotWireframeKind::ActionPill} {}

    const HomeSlotDescriptor& Describe() const override { return desc_; }

    std::unique_ptr<IHomeSlotInstance> Build(lv_obj_t* parent, HomeSlotSize size,
                                             HomeSlotRenderContext& ctx) override {
        return std::make_unique<MusicShuffleInstance>(parent, uiCtx_.wbTheme, uiCtx_.musicState,
                                                      cbs_, size, ctx);
    }

private:
    UiFactoryContext& uiCtx_;
    MusicModuleCallbacks& cbs_;
    HomeSlotDescriptor desc_;
};

class LibraryProvider final : public IHomeSlotProvider {
public:
    explicit LibraryProvider(UiFactoryContext& uiCtx)
        : uiCtx_(uiCtx),
          desc_{"music.library",
                "Library",
                "Music",
                AppBadgeColors::kMusic,
                static_cast<uint8_t>(SlotSizeBit(HomeSlotSize::PillSmall) |
                                     SlotSizeBit(HomeSlotSize::PillWide)),
                /*isInteractive=*/false,
                /*requiresRemovableStorage=*/true,
                SlotWireframeKind::ListLines} {}

    const HomeSlotDescriptor& Describe() const override { return desc_; }

    std::unique_ptr<IHomeSlotInstance> Build(lv_obj_t* parent, HomeSlotSize size,
                                             HomeSlotRenderContext& ctx) override {
        return std::make_unique<MusicLibraryInfoInstance>(parent, uiCtx_.wbTheme, uiCtx_.musicState,
                                                          size, ctx);
    }

private:
    UiFactoryContext& uiCtx_;
    HomeSlotDescriptor desc_;
};

}  // namespace

struct MusicAppModule::Impl {
    NowPlayingProvider nowPlaying;
    ShuffleProvider shuffle;
    LibraryProvider library;

    Impl(UiFactoryContext& uiCtx, MusicModuleCallbacks& cbs)
        : nowPlaying(uiCtx, cbs), shuffle(uiCtx, cbs), library(uiCtx) {}
};

MusicAppModule::MusicAppModule(UiFactoryContext& uiCtx, MusicModuleCallbacks callbacks)
    : uiCtx_(uiCtx),
      callbacks_(std::move(callbacks)),
      desc_{"music", "Music", LV_SYMBOL_AUDIO, AppBadgeColors::kMusic},
      impl_(std::make_unique<Impl>(uiCtx_, callbacks_)) {}

MusicAppModule::~MusicAppModule() = default;

std::string MusicAppModule::SubtitleForLayout(core::LayoutClass) const {
    if (!uiCtx_.musicState.sdAvailable) {
        return "No SD";
    }
    return std::to_string(uiCtx_.musicState.TotalTrackCount()) + " tracks";
}

std::unique_ptr<IScreen> MusicAppModule::MakeRootScreen(core::UiStyle style,
                                                        std::function<void()> onBack) {
    uiCtx_.style = style;
    return UiScreenFactory::MakeMusicMenu(uiCtx_, callbacks_.onMenuAction, std::move(onBack));
}

std::vector<IHomeSlotProvider*> MusicAppModule::SlotProviders() {
    return {&impl_->nowPlaying, &impl_->shuffle, &impl_->library};
}

bool MusicAppModule::IsPlaying() const {
    return uiCtx_.musicState.isPlaying;
}

void MusicAppModule::HandlePlayPause() {
    uiCtx_.musicPresenter.TogglePlayPause();
}

void MusicAppModule::HandleNext() {
    uiCtx_.musicPresenter.Next();
}

void MusicAppModule::HandlePrev() {
    uiCtx_.musicPresenter.Previous();
}

void MusicAppModule::HandleSeekRelativeMs(int64_t deltaMs) {
    uiCtx_.musicPresenter.SeekRelativeMs(deltaMs);
}

}  // namespace player::presentation
