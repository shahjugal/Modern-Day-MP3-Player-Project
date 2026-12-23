#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "application/workout/WorkoutStore.hpp"
#include "domain/workout/WorkoutTypes.hpp"
#include "platform/IAtomicWriteStream.hpp"
#include "platform/IRemovableStorage.hpp"

namespace player::core {

struct ExportStepResult {
    bool done = false;
    bool ok = true;
    uint8_t percent = 0U;
    platform::StorageError error = platform::StorageError::Ok;
    std::string outputPath;
    std::string errorMessage;
};

// Streaming Hevy-compatible backup/export & 2-pass transactional import via IRemovableStorage.
// Strictly uses "Workouts/Exports" and "Workouts/Imports" (matching WindowsRemovableStorage).
class WorkoutTransferService {
public:
    static constexpr const char* kExportsDir = "Workouts/Exports";
    static constexpr const char* kImportsDir = "Workouts/Imports";

    WorkoutTransferService(WorkoutStore& store, platform::IRemovableStorage& removable);
    ~WorkoutTransferService();

    WorkoutTransferService(const WorkoutTransferService&) = delete;
    WorkoutTransferService& operator=(const WorkoutTransferService&) = delete;

    // Scans Workouts/Imports for *.json files (sorted).
    platform::StorageError ListImportFiles(std::vector<std::string>& outRelPaths) const;

    // Chunked streaming export (call StepExport() once per UI tick while loading overlay renders).
    ExportStepResult BeginExportJson(uint64_t nowEpochUtc,
                                     const std::vector<ExerciseDef>& exercises,
                                     const std::vector<Routine>& routines,
                                     const std::vector<HistorySummaryEntry>& history);
    ExportStepResult BeginExportCsv(uint64_t nowEpochUtc, bool metric,
                                    const std::vector<HistorySummaryEntry>& history);
    ExportStepResult StepExport();
    void AbortExport();
    bool IsExportActive() const { return exportStream_ != nullptr; }

    // Synchronous convenience wrappers for tests/CLI.
    ExportStepResult ExportJsonSync(uint64_t nowEpochUtc,
                                    const std::vector<ExerciseDef>& exercises,
                                    const std::vector<Routine>& routines,
                                    const std::vector<HistorySummaryEntry>& history);
    ExportStepResult ExportCsvSync(uint64_t nowEpochUtc, bool metric,
                                   const std::vector<HistorySummaryEntry>& history);

    // 2-pass zero-DOM transactional import (validates entire file before mutating live data).
    ImportReport ImportFromFile(const std::string& relPath,
                                std::vector<ExerciseDef>& ioExercises,
                                std::vector<Routine>& ioRoutines,
                                std::vector<HistorySummaryEntry>& ioHistory,
                                std::map<std::string, ExercisePr>& ioPrs);

    static std::string FormatStorageFault(platform::StorageError err);

private:
    std::string PickUniqueExportPath(const std::string& baseNoExt, const char* ext) const;
    bool WriteChunk(const std::string& chunk, ExportStepResult& res);

    WorkoutStore& store_;
    platform::IRemovableStorage& removable_;

    enum class ExportKind : uint8_t { None, Json, Csv };
    ExportKind exportKind_ = ExportKind::None;
    bool exportMetric_ = true;
    std::unique_ptr<platform::IAtomicWriteStream> exportStream_;
    std::string exportPath_;
    std::vector<HistorySummaryEntry> exportQueue_;
    std::size_t exportCursor_ = 0U;
    bool exportFirstItem_ = true;
};

}  // namespace player::core
