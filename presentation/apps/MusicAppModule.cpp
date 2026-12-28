#include "apps/MusicAppModule.hpp"
#include "apps/MusicNowPlayingSlot.hpp"
#include "apps/MusicSlotUiHelpers.hpp"

#include <lvgl.h>

#include <algorithm>
#include <string>

#include "workbench/WorkbenchMediaIcons.hpp"

namespace player::presentation {
using namespace music_slot;
namespace {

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
        return CreateMusicNowPlayingSlot(parent, uiCtx_.wbTheme, uiCtx_.musicState,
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
