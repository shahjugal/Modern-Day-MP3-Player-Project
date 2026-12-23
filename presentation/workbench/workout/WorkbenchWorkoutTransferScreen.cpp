#include "workbench/workout/WorkbenchWorkoutScreens.hpp"

#include <algorithm>
#include <ctime>
#include <string>
#include <vector>

#include "workbench/WorkbenchLoadingOverlay.hpp"
#include "workbench/workout/WorkbenchWorkoutUiHelpers.hpp"

namespace player::presentation {
namespace {

using namespace wb_workout;

class WorkbenchWorkoutTransferScreen final : public IScreen {
public:
    WorkbenchWorkoutTransferScreen(UiFactoryContext& uiCtx, core::WorkoutService& service,
                                   core::WorkoutTransferService& transfer,
                                   WorkoutScreenCallbacks callbacks)
        : theme_(uiCtx.wbTheme),
          loading_(uiCtx.loadingOverlay),
          service_(service),
          transfer_(transfer),
          callbacks_(std::move(callbacks)) {}

    ~WorkbenchWorkoutTransferScreen() override { DestroyView(); }

    std::string Title() const override { return "Import / Export"; }

    void BuildView(lv_obj_t* root, const core::DisplayProfile& profile) override {
        root_ = root;
        profile_ = profile;
        pendingRebuild_ = false;
        group_ = lv_group_create();
        lv_group_set_wrap(group_, true);
        RefreshImports();
        Populate();
    }

    // Note 3: Always abort any active streaming export & hide loading overlay on destroy.
    void DestroyView() override {
        if (transfer_.IsExportActive()) {
            transfer_.AbortExport();
            if (loading_ != nullptr) {
                loading_->Hide();
            }
        }
        focusables_.clear();
        root_ = nullptr;
        if (group_ != nullptr && lv_is_initialized()) {
            lv_group_delete(group_);
        }
        group_ = nullptr;
    }

    lv_group_t* Group() const override { return group_; }

    std::size_t FocusIndex() const override {
        if (group_ == nullptr) {
            return savedFocus_;
        }
        lv_obj_t* cur = lv_group_get_focused(group_);
        for (std::size_t i = 0; i < focusables_.size(); ++i) {
            if (focusables_[i] == cur) {
                return i;
            }
        }
        return savedFocus_;
    }

    void SetFocusIndex(std::size_t index) override {
        if (focusables_.empty()) {
            savedFocus_ = 0U;
            return;
        }
        savedFocus_ = std::min(index, focusables_.size() - 1U);
        if (group_ != nullptr) {
            lv_group_focus_obj(focusables_[savedFocus_]);
        }
    }

    // Note 3: Abort active export cleanly before leaving screen.
    bool HandleBack() override {
        if (transfer_.IsExportActive()) {
            transfer_.AbortExport();
            if (loading_ != nullptr) {
                loading_->Hide();
            }
            statusMsg_ = "Export cancelled.";
            statusHex_ = theme_.WarningTextHex();
            pendingRebuild_ = true;
            return true;
        }
        return false;
    }

    void OnResize(const core::DisplayProfile& profile) override { profile_ = profile; }

    void SyncFromState() override {
        if (root_ == nullptr) {
            return;
        }
        // Drive chunked streaming export one session/chunk per tick.
        if (transfer_.IsExportActive()) {
            const core::ExportStepResult res = transfer_.StepExport();
            if (loading_ != nullptr) {
                loading_->UpdateProgress(res.percent, "Writing to microSD...");
            }
            if (res.done) {
                if (loading_ != nullptr) {
                    loading_->Hide();
                }
                if (res.ok) {
                    statusMsg_ = "Exported: " + res.outputPath;
                    statusHex_ = theme_.SuccessTextHex();
                } else {
                    statusMsg_ = res.errorMessage.empty()
                                     ? core::WorkoutTransferService::FormatStorageFault(res.error)
                                     : res.errorMessage;
                    statusHex_ = theme_.DangerTextHex();
                }
                pendingRebuild_ = true;
            }
            return;
        }
        if (pendingRebuild_) {
            pendingRebuild_ = false;
            const std::size_t f = FocusIndex();
            Populate();
            SetFocusIndex(f);
        }
    }

private:
    void RefreshImports() {
        importFiles_.clear();
        const auto err = transfer_.ListImportFiles(importFiles_);
        if (err != platform::StorageError::Ok && err != platform::StorageError::NotFound) {
            statusMsg_ = core::WorkoutTransferService::FormatStorageFault(err);
            statusHex_ = theme_.DangerTextHex();
        }
    }

    void StartExport(bool csv) {
        const uint64_t nowUtc = static_cast<uint64_t>(std::time(nullptr));
        const core::ExportStepResult begin =
            csv ? transfer_.BeginExportCsv(nowUtc, service_.Prefs().useMetricUnits,
                                           service_.History())
                : transfer_.BeginExportJson(nowUtc, service_.Exercises(), service_.Routines(),
                                            service_.History());
        if (!begin.ok) {
            statusMsg_ = begin.errorMessage.empty()
                             ? core::WorkoutTransferService::FormatStorageFault(begin.error)
                             : begin.errorMessage;
            statusHex_ = theme_.DangerTextHex();
            pendingRebuild_ = true;
            return;
        }
        if (begin.done) {
            statusMsg_ = "Exported: " + begin.outputPath;
            statusHex_ = theme_.SuccessTextHex();
            pendingRebuild_ = true;
            return;
        }
        if (loading_ != nullptr) {
            loading_->ShowProgress(csv ? "Exporting CSV" : "Exporting Backup",
                                   "Preparing microSD file...", begin.percent, profile_);
        }
    }

    void Populate() {
        focusables_.clear();
        lv_obj_clean(root_);
        const bool isQvga = (profile_.layoutClass == core::LayoutClass::Qvga);
        const bool isWide = (profile_.layoutClass == core::LayoutClass::Wide);

        lv_obj_t* exportHost = root_;
        lv_obj_t* importHost = root_;
        if (isWide) {
            lv_obj_add_style(root_, theme_.ScreenRoot(), LV_PART_MAIN);
            lv_obj_set_style_pad_all(root_, 16, LV_PART_MAIN);
            lv_obj_set_style_pad_row(root_, 10, LV_PART_MAIN);
            lv_obj_set_style_pad_column(root_, 0, LV_PART_MAIN);
            lv_obj_set_flex_flow(root_, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(root_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_START);
            lv_obj_set_scrollable(root_, false);
            if (!statusMsg_.empty()) {
                MakeBannerCard(root_, theme_, statusMsg_.c_str(), statusHex_);
            }
            lv_obj_t* cols = MakeRow(root_, 16, LV_FLEX_ALIGN_START);
            lv_obj_set_flex_grow(cols, 1);
            lv_obj_set_height(cols, 0);
            lv_obj_set_flex_align(cols, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_START);
            exportHost = MakeCol(cols, 8);
            lv_obj_set_size(exportHost, 0, LV_PCT(100));
            lv_obj_set_flex_grow(exportHost, 1);
            importHost = MakeCol(cols, 8);
            lv_obj_set_size(importHost, 0, LV_PCT(100));
            lv_obj_set_flex_grow(importHost, 1);
            lv_obj_set_scroll_dir(importHost, LV_DIR_VER);
            EnableAutoFadeScrollbar(importHost, theme_.IsLightMode());
        } else {
            MakeScrollBody(root_, theme_, isQvga ? 8 : 12, isQvga ? 6 : 8);
            if (!statusMsg_.empty()) {
                MakeBannerCard(root_, theme_, statusMsg_.c_str(), statusHex_);
            }
        }

        MakeLabel(exportHost, "EXPORT TO SD (Workouts/Exports)", theme_.LabelMuted(),
                  theme_.ScaleFont(&lv_font_montserrat_10));
        MakeActionRow(exportHost, theme_, "Export JSON Backup", "Hevy bundle",
                      theme_.AccentTextHex(), [this]() { StartExport(false); }, focusables_,
                      isQvga);
        MakeActionRow(exportHost, theme_, "Export CSV Log",
                      service_.Prefs().useMetricUnits ? "kg (14-col)" : "lb (14-col)",
                      theme_.AccentTextHex(), [this]() { StartExport(true); }, focusables_,
                      isQvga);

        MakeLabel(importHost, "IMPORT FROM SD (Workouts/Imports)", theme_.LabelMuted(),
                  theme_.ScaleFont(&lv_font_montserrat_10));
        MakePillBtn(importHost, theme_, "Refresh List", false, false, [this]() {
            RefreshImports();
            pendingRebuild_ = true;
        }, focusables_, isQvga);

        if (importFiles_.empty()) {
            MakeBannerCard(importHost, theme_, "Drop .json files into sdcard/Workouts/Imports/",
                           theme_.MutedHex());
        } else {
            for (const std::string& rel : importFiles_) {
                const auto slash = rel.find_last_of('/');
                const std::string name = (slash == std::string::npos) ? rel : rel.substr(slash + 1);
                const std::string relCopy = rel;
                MakeActionRow(importHost, theme_, name.c_str(), "Import",
                              theme_.SuccessTextHex(),
                              [this, relCopy]() {
                                  const auto rep = service_.ImportBackup(transfer_, relCopy);
                                  if (!rep.ok) {
                                      statusMsg_ = rep.errorMessage;
                                      statusHex_ = theme_.DangerTextHex();
                                  } else {
                                      statusMsg_ =
                                          "Imported: " + std::to_string(rep.workoutsImported) +
                                          " workouts (" + std::to_string(rep.workoutsSkippedDup) +
                                          " dup), " + std::to_string(rep.routinesImported) +
                                          " new / " + std::to_string(rep.routinesUpdated) +
                                          " upd / " + std::to_string(rep.routinesSkippedOlder) +
                                          " old routines, +" +
                                          std::to_string(rep.exercisesAdded) + " ex, " +
                                          std::to_string(rep.rejectedRows) + " rej";
                                      statusHex_ = theme_.SuccessTextHex();
                                  }
                                  pendingRebuild_ = true;
                              },
                              focusables_, isQvga);
            }
        }

        ReplaceGroup(group_, focusables_);
        SetFocusIndex(savedFocus_);
    }

    WorkbenchTheme& theme_;
    WorkbenchLoadingOverlay* loading_ = nullptr;
    core::WorkoutService& service_;
    core::WorkoutTransferService& transfer_;
    WorkoutScreenCallbacks callbacks_;
    core::DisplayProfile profile_ = core::DisplayProfile::FromDimensions(480, 320);
    lv_obj_t* root_ = nullptr;
    lv_group_t* group_ = nullptr;
    std::vector<lv_obj_t*> focusables_;
    std::size_t savedFocus_ = 0U;
    std::vector<std::string> importFiles_;
    std::string statusMsg_;
    uint32_t statusHex_ = AppBadgeColors::kWorkout;
    bool pendingRebuild_ = false;
};

}  // namespace

std::unique_ptr<IScreen> MakeWorkbenchWorkoutTransferScreen(
    UiFactoryContext& uiCtx, core::WorkoutService& service,
    core::WorkoutTransferService& transfer, WorkoutScreenCallbacks callbacks) {
    return std::make_unique<WorkbenchWorkoutTransferScreen>(
        uiCtx, service, transfer, std::move(callbacks));
}

}  // namespace player::presentation
