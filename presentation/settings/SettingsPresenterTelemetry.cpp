#include "settings/SettingsPresenter.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

#include "application/music/MusicLibraryService.hpp"
#include "application/settings/SettingsManager.hpp"
#include "platform/IInternalStorage.hpp"
#include "platform/IPowerManager.hpp"
#include "platform/IRemovableStorage.hpp"
#include "platform/ISystemStats.hpp"

namespace player::presentation {

void SettingsPresenter::OnCycleMusicSeekStep() {
    viewState_.CycleMusicSeekStep();
    core::UserSettings next = manager_.Get();
    next.music_seek_step_seconds = viewState_.musicSeekStepSeconds;
    manager_.Update(next);
    PersistAndRecordToast();
}

void SettingsPresenter::OnToggleMusicAutoPlayHeadphones() {
    viewState_.ToggleMusicAutoPlayHeadphones();
    core::UserSettings next = manager_.Get();
    next.music_autoplay_on_headphones = viewState_.musicAutoPlayHeadphones;
    manager_.Update(next);
    PersistAndRecordToast();
}

void SettingsPresenter::OnCycleWorkoutRestSeconds() {
    viewState_.CycleWorkoutRestSeconds();
    core::UserSettings next = manager_.Get();
    next.workout_rest_seconds = viewState_.workoutRestSeconds;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnCycleWorkoutRestAdjustStep() {
    viewState_.CycleWorkoutRestAdjustStep();
    core::UserSettings next = manager_.Get();
    next.workout_rest_adjust_step_sec = viewState_.workoutRestAdjustStepSec;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleWorkoutUnit() {
    viewState_.ToggleWorkoutUnit();
    core::UserSettings next = manager_.Get();
    next.workout_unit_metric = viewState_.workoutUnitMetric;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleWorkoutExportFormat() {
    viewState_.ToggleWorkoutExportFormat();
    core::UserSettings next = manager_.Get();
    next.workout_export_format = viewState_.workoutExportFormat;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleWorkoutAutoStartRest() {
    viewState_.ToggleWorkoutAutoStartRest();
    core::UserSettings next = manager_.Get();
    next.workout_auto_start_rest = viewState_.workoutAutoStartRest;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnToggleWorkoutRestCues() {
    viewState_.ToggleWorkoutRestCues();
    core::UserSettings next = manager_.Get();
    next.workout_rest_cues_enabled = viewState_.workoutRestCuesEnabled;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnCycleWorkoutWeightStepKg() {
    viewState_.CycleWorkoutWeightStepKg();
    core::UserSettings next = manager_.Get();
    next.workout_weight_step_kg_x10 = viewState_.workoutWeightStepKgX10;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

void SettingsPresenter::OnCycleWorkoutWeightStepLb() {
    viewState_.CycleWorkoutWeightStepLb();
    core::UserSettings next = manager_.Get();
    next.workout_weight_step_lb_x10 = viewState_.workoutWeightStepLbX10;
    manager_.Update(next);
    PersistAndRecordToast();
    if (observer_ != nullptr) {
        observer_->OnPolicySettingsChanged();
    }
}

bool SettingsPresenter::RefreshLiveTelemetry() {
    const platform::StorageInfo internal = internalStorage_.GetInfo();
    const platform::StorageInfo sd = removableStorage_.GetInfo();

    viewState_.usingLiveStorage = true;
    viewState_.internalUsedKb = static_cast<uint32_t>(internal.used_bytes / 1024ULL);
    viewState_.internalTotalKb = static_cast<uint32_t>(std::max<uint64_t>(1, internal.total_bytes / 1024ULL));
    viewState_.sdUsedKb = static_cast<uint32_t>(sd.used_bytes / 1024ULL);
    viewState_.sdTotalKb = static_cast<uint32_t>(std::max<uint64_t>(1, sd.total_bytes / 1024ULL));
    viewState_.sdStatusText = FormatSdStatus(sd);
    viewState_.internalUsageText = FormatBytesPair(internal.used_bytes, internal.total_bytes);
    viewState_.sdUsageText =
        sd.available ? FormatBytesPair(sd.used_bytes, sd.total_bytes) : "Not inserted";
    viewState_.settingsLoadStatus = core::ToString(manager_.LastLoadStatus());

    if (systemStats_ != nullptr) {
        const platform::SystemStats sys = systemStats_->Sample();
        viewState_.hasLiveHardwareStats = sys.hasLiveHardwareStats;
        if (sys.hasLiveHardwareStats) {
            viewState_.internalRamText =
                FormatBytesPair(sys.internalRamUsedBytes, sys.internalRamTotalBytes);
            viewState_.psramText = FormatBytesPair(sys.psramUsedBytes, sys.psramTotalBytes);
            char audioBuf[64]{};
            std::snprintf(audioBuf, sizeof(audioBuf), "%u underruns | %.1f ms max",
                          static_cast<unsigned>(sys.audioUnderruns),
                          static_cast<double>(sys.audioPumpMaxUs) / 1000.0);
            viewState_.audioHealthText = audioBuf;
            char stackBuf[64]{};
            std::snprintf(stackBuf, sizeof(stackBuf), "UI %uK | Aud %uK | IO %uK",
                          static_cast<unsigned>(sys.uiTaskStackFreeBytes / 1024U),
                          static_cast<unsigned>(sys.audioTaskStackFreeBytes / 1024U),
                          static_cast<unsigned>(sys.ioTaskStackFreeBytes / 1024U));
            viewState_.taskStacksText = stackBuf;
            viewState_.resetReasonText =
                (sys.resetReason != nullptr && sys.resetReason[0] != '\0') ? sys.resetReason
                                                                           : "Unknown";
        } else {
            viewState_.internalRamText = "512 KB (ESP32 target)";
            viewState_.psramText = "8 MB (ESP32 target)";
            viewState_.audioHealthText.clear();
            viewState_.taskStacksText.clear();
            viewState_.resetReasonText.clear();
        }
        if (sys.hasProcessStats) {
            char procBuf[32]{};
            std::snprintf(procBuf, sizeof(procBuf), "%.1f MB",
                          static_cast<double>(sys.processRamUsedBytes) / (1024.0 * 1024.0));
            viewState_.processRamText = procBuf;
            viewState_.hostRamText =
                FormatBytesPair(sys.systemRamUsedBytes, sys.systemRamTotalBytes);
            viewState_.processCpuText = std::to_string(sys.cpuUsagePercent) + "%";
        }
        viewState_.gpuUsageText =
            sys.hasGpu ? (std::to_string(sys.gpuUsagePercent) + "%") : "N/A (No GPU)";
    }

    const std::string key = viewState_.internalUsageText + "|" + viewState_.sdUsageText + "|" +
                            viewState_.sdStatusText + "|" + viewState_.settingsLoadStatus + "|" +
                            viewState_.internalRamText + "|" + viewState_.psramText + "|" +
                            viewState_.processRamText + "|" + viewState_.hostRamText + "|" +
                            viewState_.processCpuText + "|" + viewState_.gpuUsageText + "|" +
                            viewState_.audioHealthText + "|" + viewState_.taskStacksText + "|" +
                            viewState_.resetReasonText + "|" + viewState_.saveToast;
    if (key == lastSnapshotKey_) {
        return false;
    }
    lastSnapshotKey_ = key;
    return true;
}

void SettingsPresenter::PersistAndRecordToast() {
    const platform::StorageError err = manager_.Save();
    if (err == platform::StorageError::Ok) {
        viewState_.saveToast.clear();
        return;
    }
    viewState_.saveToast = std::string("Save failed: ") + platform::ToString(err);
    if (observer_ != nullptr) {
        observer_->OnSaveError(viewState_.saveToast);
    } else {
        std::printf("[Settings] %s\n", viewState_.saveToast.c_str());
        std::fflush(stdout);
    }
}

std::string SettingsPresenter::FormatBytesPair(uint64_t used, uint64_t total) {
    char buf[64]{};
    constexpr uint64_t kMb = 1024ULL * 1024ULL;
    constexpr uint64_t kGb = 1024ULL * 1024ULL * 1024ULL;
    if (total >= kGb) {
        const double usedGb = static_cast<double>(used) / static_cast<double>(kGb);
        const double totalGb = static_cast<double>(total) / static_cast<double>(kGb);
        std::snprintf(buf, sizeof(buf), "%.1f / %.0f GB", usedGb, totalGb);
        return buf;
    }
    const double usedMb = static_cast<double>(used) / static_cast<double>(kMb);
    const double totalMb = static_cast<double>(total) / static_cast<double>(kMb);
    std::snprintf(buf, sizeof(buf), "%.2f / %.0f MB", usedMb, totalMb);
    return buf;
}

const char* SettingsPresenter::FormatSdStatus(const platform::StorageInfo& info) {
    if (!info.available) {
        return "Removed";
    }
    if (info.read_only && info.simulated_full) {
        return "Read-Only / Full";
    }
    if (info.read_only) {
        return "Read-Only";
    }
    if (info.simulated_full) {
        return "Full";
    }
    return "Inserted";
}

}  // namespace player::presentation
