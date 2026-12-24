#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include "common/components/SentinelRing.hpp"
#include "domain/workout/WorkoutUnits.hpp"
#include "workbench/WorkbenchMediaIcons.hpp"
#include "workbench/WorkbenchMotion.hpp"
#include "workbench/workout/WorkbenchWorkoutUiHelpers.hpp"

namespace player::presentation {
namespace {

using namespace wb_workout;

class WorkbenchWorkoutHistoryScreen final : public IScreen {
public:
    WorkbenchWorkoutHistoryScreen(UiFactoryContext& uiCtx, core::WorkoutService& service,
                                  WorkoutScreenCallbacks callbacks)
        : theme_(uiCtx.wbTheme), service_(service), callbacks_(std::move(callbacks)) {}

    ~WorkbenchWorkoutHistoryScreen() override { DestroyView(); }

    std::string Title() const override {
        return showingDetail_ ? "Session Detail" : "History";
    }

    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override {
        root_ = root;
        profile_ = profile;
        showingDetail_ = false;
        pendingRebuild_ = false;
        group_ = lv_group_create();
        lv_group_set_wrap(group_, false);
        Populate();
    }

    void DestroyView() override {
        ring_.Detach(/*deleteWidgets=*/false);
        rows_.clear();
        detailFocusables_.clear();
        scrollTrack_ = nullptr;
        scrollThumb_ = nullptr;
        root_ = nullptr;
        if (group_ != nullptr && lv_is_initialized()) {
            lv_group_delete(group_);
        }
        group_ = nullptr;
    }

    lv_group_t* Group() const override { return group_; }

    std::size_t FocusIndex() const override {
        return showingDetail_ ? 0U : selectedRow_;
    }

    void SetFocusIndex(std::size_t index) override {
        if (showingDetail_) {
            if (!detailFocusables_.empty() && group_ != nullptr) {
                lv_group_focus_obj(detailFocusables_.front());
            }
            return;
        }
        const std::size_t count = service_.History().size();
        if (count == 0U) {
            return;
        }
        selectedRow_ = std::min(index, count - 1U);
        if (ring_.IsAttached()) {
            ring_.FocusRow(selectedRow_);
        }
    }

    bool HandleBack() override {
        if (showingDetail_) {
            showingDetail_ = false;
            confirmDelete_ = false;
            detailBanner_.clear();
            slideDir_ = -1;
            pendingRebuild_ = true;
            return true;
        }
        return false;
    }

    void OnResize(const core::DisplayProfile& profile) override { profile_ = profile; }

    void SyncFromState() override {
        if (root_ == nullptr || !pendingRebuild_) {
            return;
        }
        pendingRebuild_ = false;
        Populate();
        if (showingDetail_ && detailRestoreFocus_ > 0U && !detailFocusables_.empty() &&
            group_ != nullptr) {
            lv_group_focus_obj(
                detailFocusables_[std::min(detailRestoreFocus_, detailFocusables_.size() - 1U)]);
        }
        detailRestoreFocus_ = 0U;
    }

private:
    struct RowSlot {
        lv_obj_t* card = nullptr;
        lv_obj_t* titleLbl = nullptr;
        lv_obj_t* metaLbl = nullptr;
    };

    void UpdateWindow() {
        const auto& hist = service_.History();
        const std::size_t total = hist.size();
        const std::size_t pool = rows_.size();
        if (pool == 0U || total == 0U) {
            return;
        }
        selectedRow_ = std::min(selectedRow_, total - 1U);
        if (selectedRow_ < topRow_) {
            topRow_ = selectedRow_;
        } else if (selectedRow_ >= topRow_ + pool) {
            topRow_ = selectedRow_ - pool + 1U;
        }
        const std::size_t maxTop = (total > pool) ? (total - pool) : 0U;
        topRow_ = std::min(topRow_, maxTop);
        const bool metric = service_.Prefs().useMetricUnits;

        for (std::size_t i = 0; i < pool; ++i) {
            const std::size_t idx = topRow_ + i;
            if (idx >= total) {
                lv_obj_set_hidden(rows_[i].card, true);
                continue;
            }
            const auto& e = hist[idx];
            lv_obj_set_hidden(rows_[i].card, false);
            lv_label_set_text(rows_[i].titleLbl, e.title);
            const std::string meta =
                core::WorkoutService::FormatClockMmSs(e.durationSec) + "  |  " +
                std::to_string(e.workingSets) + (e.workingSets == 1U ? " set  |  " : " sets  |  ") +
                core::FormatWeight(
                    static_cast<int32_t>(std::min<uint64_t>(e.workingVolumeG, 2000000000ULL)),
                    metric, core::ExerciseType::WeightReps) +
                (e.prCount > 0U ? ("  *" + std::to_string(e.prCount) + "PR") : "");
            lv_label_set_text(rows_[i].metaLbl, meta.c_str());

            const bool sel = (idx == selectedRow_);
            lv_obj_set_style_border_color(
                rows_[i].card,
                lv_color_hex(sel ? (theme_.IsLightMode() ? theme_.AccentTextHex()
                                                         : theme_.AccentHex())
                                 : theme_.BorderHex()),
                LV_PART_MAIN);
            lv_obj_set_style_border_width(rows_[i].card, sel ? 2 : 1, LV_PART_MAIN);
            lv_obj_set_style_border_opa(rows_[i].card, sel ? LV_OPA_COVER : theme_.BorderOpa(),
                                        LV_PART_MAIN);
            lv_obj_set_style_bg_color(
                rows_[i].card,
                lv_color_hex(sel ? theme_.AccentSoftHex() : theme_.ContentCardHex()),
                LV_PART_MAIN);
        }
        SentinelRing::UpdateScrollbarThumb(scrollTrack_, scrollThumb_,
                                           static_cast<uint32_t>(total),
                                           static_cast<uint32_t>(pool),
                                           static_cast<uint32_t>(topRow_));
    }

    void Populate() {
        motion::CancelTranslate(root_);
        ring_.Detach(/*deleteWidgets=*/false);
        rows_.clear();
        detailFocusables_.clear();
        scrollTrack_ = nullptr;
        scrollThumb_ = nullptr;
        lv_obj_clean(root_);

        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);
        if (showingDetail_) {
            MakeScrollBody(root_, theme_, isQvga ? 8 : (isWide ? 14 : 12), isQvga ? 6 : 8);
            const bool metric = service_.Prefs().useMetricUnits;
            MakeLabel(root_, detail_.title.c_str(), theme_.LabelPrimary(),
                      theme_.ScaleFont(&lv_font_montserrat_16), true);
            const std::string sub =
                detail_.startTimeIso.substr(0, std::min<std::size_t>(10, detail_.startTimeIso.size())) +
                "  |  " + core::WorkoutService::FormatClockMmSs(detail_.durationSec);
            MakeLabel(root_, sub.c_str(), theme_.LabelMuted(),
                      theme_.ScaleFont(&lv_font_montserrat_10));
            if (!detailBanner_.empty()) {
                MakeBannerCard(root_, theme_, detailBanner_.c_str(), detailBannerHex_);
            }

            const std::size_t step = isWide ? 2U : 1U;
            for (std::size_t i = 0; i < detail_.exercises.size(); i += step) {
                lv_obj_t* host = isWide ? MakeRow(root_, 10, LV_FLEX_ALIGN_START) : root_;
                if (isWide) {
                    lv_obj_set_flex_align(host, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                                          LV_FLEX_ALIGN_START);
                }
                for (std::size_t j = i; j < std::min(i + step, detail_.exercises.size()); ++j) {
                    const auto& ex = detail_.exercises[j];
                    lv_obj_t* card = lv_obj_create(host);
                    lv_obj_add_style(card, theme_.ContentCard(), LV_PART_MAIN);
                    theme_.ApplyFocusable(card);
                    lv_obj_set_click_focusable(card, true);
                    lv_obj_set_scroll_on_focus(card, true);
                    if (isWide) {
                        lv_obj_set_size(card, 0, LV_SIZE_CONTENT);
                        lv_obj_set_flex_grow(card, 1);
                    } else {
                        lv_obj_set_size(card, LV_PCT(100), LV_SIZE_CONTENT);
                    }
                    lv_obj_set_style_pad_all(card, isQvga ? 7 : 9, LV_PART_MAIN);
                    lv_obj_set_style_pad_row(card, 2, LV_PART_MAIN);
                    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
                    lv_obj_set_scrollable(card, false);
                    MakeLabel(card, ex.titleSnapshot.c_str(), theme_.LabelPrimary(),
                              theme_.ScaleFont(&lv_font_montserrat_12));
                    for (std::size_t si = 0; si < ex.sets.size(); ++si) {
                        const auto& s = ex.sets[si];
                        const bool hasPr =
                            s.isPrWeight || s.isPr1Rm || s.isPrVolume || s.isPrReps;
                        std::string line = std::to_string(si + 1U) + ". " +
                                           core::FormatWeight(s.weightG, metric, ex.type) + " x " +
                                           std::to_string(s.reps);
                        if (s.type == core::SetType::Warmup) {
                            line += " (W)";
                        } else if (s.type == core::SetType::Dropset) {
                            line += " (D)";
                        } else if (s.type == core::SetType::Failure) {
                            line += " (F)";
                        }
                        if (s.completed) {
                            line += " " LV_SYMBOL_OK;
                        }
                        if (hasPr) {
                            line += " *PR";
                        }
                        // Completed sets stand out in Primary/Accent; unlogged sets stay Muted.
                        const lv_style_t* st = s.completed
                                                   ? (hasPr ? theme_.LabelAccent()
                                                            : theme_.LabelPrimary())
                                                   : theme_.LabelMuted();
                        MakeLabel(card, line.c_str(), st,
                                  theme_.ScaleFont(&lv_font_montserrat_10));
                    }
                    detailFocusables_.push_back(card);
                }
            }
            lv_obj_t* actionRow = MakeRow(root_, 6, LV_FLEX_ALIGN_START);
            lv_obj_set_flex_flow(actionRow, LV_FLEX_FLOW_ROW_WRAP);
            lv_obj_set_style_pad_row(actionRow, 6, LV_PART_MAIN);
            MakePillBtn(actionRow, theme_, "Save as Routine", true, false, [this]() {
                const std::string rid = service_.SaveSessionAsRoutine(detail_);
                if (!rid.empty()) {
                    const auto* saved = service_.FindRoutineById(rid);
                    detailBanner_ = "Saved routine: " + (saved ? saved->title : "Routine");
                    detailBannerHex_ = theme_.SuccessTextHex();
                } else {
                    detailBanner_ = "Cannot save empty session (or routine limit reached).";
                    detailBannerHex_ = theme_.DangerTextHex();
                }
                detailRestoreFocus_ = 0U;
                pendingRebuild_ = true;
            }, detailFocusables_, isQvga);
            MakePillBtn(actionRow, theme_, confirmDelete_ ? "Confirm Delete?" : "Delete Workout",
                        false, true, [this]() {
                            if (!confirmDelete_) {
                                confirmDelete_ = true;
                                detailRestoreFocus_ = detailFocusables_.empty()
                                                          ? 0U
                                                          : detailFocusables_.size() - 1U;
                                pendingRebuild_ = true;
                                return;
                            }
                            confirmDelete_ = false;
                            if (service_.DeleteSession(detail_.id)) {
                                showingDetail_ = false;
                                detailBanner_.clear();
                                if (selectedRow_ >= service_.History().size() && selectedRow_ > 0U) {
                                    selectedRow_ = service_.History().size() - 1U;
                                }
                            } else {
                                detailBanner_ = "Delete failed (storage error).";
                                detailBannerHex_ = theme_.DangerTextHex();
                            }
                            detailRestoreFocus_ = 0U;
                            pendingRebuild_ = true;
                        }, detailFocusables_, isQvga);
            ReplaceGroup(group_, detailFocusables_);
            if (slideDir_ != 0) {
                motion::SlideInX(
                    root_, slideDir_ * std::max<int32_t>(48, static_cast<int32_t>(profile_.width) / 2),
                    motion::kPageSlideMs);
                slideDir_ = 0;
            }
            return;
        }

        // Windowed History list (dynamically sized to measured root height so rows never clip).
        lv_obj_add_style(root_, theme_.ScreenRoot(), LV_PART_MAIN);
        const int32_t listPad = isQvga ? 6 : 10;
        const int32_t listGap = isQvga ? 4 : 6;
        const int32_t rowH = isQvga ? 44 : 46;
        lv_obj_set_style_pad_all(root_, listPad, LV_PART_MAIN);
        lv_obj_set_style_pad_column(root_, 4, LV_PART_MAIN);
        lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_ROW);
        lv_obj_set_scrollable(root_, false);
        lv_obj_update_layout(root_);

        lv_obj_t* col = MakeCol(root_, listGap);
        lv_obj_set_height(col, LV_PCT(100));
        lv_obj_set_flex_grow(col, 1);

        if (service_.History().empty()) {
            MakeBannerCard(col, theme_, "No completed workouts yet.", theme_.MutedHex());
            lv_group_remove_all_objs(group_);
            return;
        }

        int32_t availH = lv_obj_get_height(root_) - listPad * 2;
        if (availH <= 0) {
            availH = static_cast<int32_t>(profile_.height) - 36 - listPad * 2;
        }
        const int32_t fitRows = (availH + listGap) / (rowH + listGap);
        const std::size_t poolSize = static_cast<std::size_t>(std::clamp<int32_t>(fitRows, 3, 9));
        rows_.reserve(poolSize);
        for (std::size_t i = 0; i < poolSize; ++i) {
            RowSlot slot{};
            slot.card = lv_obj_create(col);
            lv_obj_add_style(slot.card, theme_.ContentCard(), LV_PART_MAIN);
            lv_obj_set_size(slot.card, LV_PCT(100), rowH);
            lv_obj_set_style_pad_hor(slot.card, 10, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(slot.card, 4, LV_PART_MAIN);
            lv_obj_set_style_pad_column(slot.card, 6, LV_PART_MAIN);
            lv_obj_set_flex_flow(slot.card, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(slot.card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                                  LV_FLEX_ALIGN_CENTER);
            lv_obj_set_scrollable(slot.card, false);
            lv_obj_set_clickable(slot.card, false);
            lv_obj_t* textCol = MakeCol(slot.card, 1, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
            lv_obj_set_size(textCol, 0, LV_SIZE_CONTENT);
            lv_obj_set_flex_grow(textCol, 1);
            slot.titleLbl = MakeLabel(textCol, "", theme_.LabelPrimary(),
                                      theme_.ScaleFont(&lv_font_montserrat_12));
            slot.metaLbl = MakeLabel(textCol, "", theme_.LabelMuted(),
                                     theme_.ScaleFont(&lv_font_montserrat_10));
            CreateMediaIcon(slot.card, MediaIcon::ChevronRight, theme_.MutedHex(),
                            isQvga ? 10 : 12);
            rows_.push_back(slot);
        }

        scrollTrack_ = lv_obj_create(root_);
        lv_obj_set_size(scrollTrack_, 4, LV_PCT(100));
        lv_obj_set_style_bg_color(scrollTrack_, lv_color_hex(theme_.TrackHex()), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(scrollTrack_, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(scrollTrack_, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(scrollTrack_, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(scrollTrack_, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        scrollThumb_ = lv_obj_create(scrollTrack_);
        lv_obj_set_style_bg_color(
            scrollThumb_,
            lv_color_hex(theme_.IsLightMode() ? theme_.AccentTextHex() : theme_.AccentHex()),
            LV_PART_MAIN);
        lv_obj_set_style_bg_opa(scrollThumb_, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(scrollThumb_, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(scrollThumb_, LV_RADIUS_CIRCLE, LV_PART_MAIN);

        lv_group_remove_all_objs(group_);
        SentinelRing::Callbacks cbs{};
        cbs.itemCount = [this]() { return service_.History().size(); };
        cbs.onSelect = [this](std::size_t idx) {
            selectedRow_ = idx;
            UpdateWindow();
        };
        cbs.onActivate = [this](std::size_t idx) {
            const auto& hist = service_.History();
            if (idx < hist.size() && service_.LoadSessionDetail(hist[idx], detail_)) {
                showingDetail_ = true;
                slideDir_ = 1;
                pendingRebuild_ = true;
            }
        };
        ring_.Attach(root_, group_, SentinelBoundaryMode::Clamp, std::move(cbs));
        ring_.FocusRow(std::min(selectedRow_, service_.History().size() - 1U));
        UpdateWindow();
        if (slideDir_ != 0) {
            motion::SlideInX(
                root_, slideDir_ * std::max<int32_t>(48, static_cast<int32_t>(profile_.width) / 2),
                motion::kPageSlideMs);
            slideDir_ = 0;
        }
    }

    WorkbenchTheme& theme_;
    core::WorkoutService& service_;
    WorkoutScreenCallbacks callbacks_;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    SentinelRing ring_;
    std::vector<RowSlot> rows_;
    std::vector<lv_obj_t*> detailFocusables_;
    lv_obj_t* scrollTrack_ = nullptr;
    lv_obj_t* scrollThumb_ = nullptr;
    std::size_t selectedRow_ = 0U;
    std::size_t topRow_ = 0U;
    std::size_t detailRestoreFocus_ = 0U;
    bool showingDetail_ = false;
    bool confirmDelete_ = false;
    bool pendingRebuild_ = false;
    int8_t slideDir_ = 0;
    std::string detailBanner_;
    uint32_t detailBannerHex_ = 0x22C55EU;
    core::WorkoutSession detail_{};
};

}  // namespace

std::unique_ptr<IScreen> MakeWorkbenchWorkoutHistoryScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    WorkoutScreenCallbacks callbacks) {
    return std::make_unique<WorkbenchWorkoutHistoryScreen>(uiCtx, service, std::move(callbacks));
}

}  // namespace player::presentation
