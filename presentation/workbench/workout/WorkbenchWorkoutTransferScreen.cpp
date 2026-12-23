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
            statusHex_ = WorkbenchColors::kWarning;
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
                    statusHex_ = AppBadgeColors::kWorkout;
                } else {
                    statusMsg_ = res.errorMessage.empty()
                                     ? core::WorkoutTransferService::FormatStorageFault(res.error)
                                     : res.errorMessage;
                    statusHex_ = WorkbenchColors::kDanger;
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
            statusHex_ = WorkbenchColors::kDanger;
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
            statusHex_ = WorkbenchColors::kDanger;
            pendingRebuild_ = true;
            return;
        }
        if (begin.done) {
            statusMsg_ = "Exported: " + begin.outputPath;
            statusHex_ = AppBadgeColors::kWorkout;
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
        MakeScrollBody(root_, theme_, isQvga ? 8 : 12, isQvga ? 6 : 8);

        if (!statusMsg_.empty()) {
            MakeBannerCard(root_, theme_, statusMsg_.c_str(), statusHex_);
        }
        MakeLabel(root_, "EXPORT TO SD (Workouts/Exports)", theme_.LabelMuted(),
                  theme_.ScaleFont(&lv_font_montserrat_10));
        MakeActionRow(root_, theme_, "Export JSON Backup", "Hevy bundle",
                      theme_.AccentTextHex(), [this]() { StartExport(false); }, focusables_,
                      isQvga);
        MakeActionRow(root_, theme_, "Export CSV Log",
                      service_.Prefs().useMetricUnits ? "kg (14-col)" : "lb (14-col)",
                      theme_.AccentTextHex(), [this]() { StartExport(true); }, focusables_,
                      isQvga);

        MakeLabel(root_, "IMPORT FROM SD (Workouts/Imports)", theme_.LabelMuted(),
                  theme_.ScaleFont(&lv_font_montserrat_10));
        MakePillBtn(root_, theme_, "Refresh List", false, false, [this]() {
            RefreshImports();
            pendingRebuild_ = true;
        }, focusables_, isQvga);

        if (importFiles_.empty()) {
            MakeBannerCard(root_, theme_, "Drop .json files into sdcard/Workouts/Imports/",
                           theme_.MutedHex());
        } else {
            for (const std::string& rel : importFiles_) {
                const auto slash = rel.find_last_of('/');
                const std::string name = (slash == std::string::npos) ? rel : rel.substr(slash + 1);
                const std::string relCopy = rel;
                MakeActionRow(root_, theme_, name.c_str(), "Import", AppBadgeColors::kWorkout,
                              [this, relCopy]() {
                                  const auto rep = service_.ImportBackup(transfer_, relCopy);
                                  if (!rep.ok) {
                                      statusMsg_ = rep.errorMessage;
                                      statusHex_ = WorkbenchColors::kDanger;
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
                                      statusHex_ = AppBadgeColors::kWorkout;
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
