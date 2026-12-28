#include "application/workout/WorkoutStore.hpp"

#include <algorithm>
#include <array>
#include <cstring>

#include "application/common/BinaryCodec.hpp"
#include "application/workout/WorkoutDefaults.hpp"
#include "application/workout/WorkoutStoreCodecInternal.hpp"
#include "domain/workout/WorkoutUnits.hpp"

namespace player::core {
using namespace workout_codec;
namespace {

constexpr std::array<uint8_t, 4> kIndexMagic = {'W', 'I', 'D', 'X'};
constexpr uint32_t kIndexVersion = 1U;
constexpr std::size_t kIndexHeaderBytes = 16U;
constexpr std::size_t kIndexRowBytes =
    HistorySummaryEntry::kIdCapacity + HistorySummaryEntry::kTitleCapacity +
    HistorySummaryEntry::kFileCapacity + 4U + 8U + 4U + 2U + 2U + 8U + 1U;

bool EndsWithCi(const std::string& name, const char* suffixLower) {
    const std::string lowered = ToLowerAsciiWorkout(name);
    const std::size_t suffixLen = std::strlen(suffixLower);
    return lowered.size() > suffixLen &&
           lowered.compare(lowered.size() - suffixLen, suffixLen, suffixLower) == 0;
}

HistorySummaryEntry DecodeHistoryRow(const uint8_t* rowPtr) {
    HistorySummaryEntry entry{};
    std::memcpy(entry.id, rowPtr, HistorySummaryEntry::kIdCapacity);
    entry.id[HistorySummaryEntry::kIdCapacity - 1U] = '\0';
    rowPtr += HistorySummaryEntry::kIdCapacity;
    std::memcpy(entry.title, rowPtr, HistorySummaryEntry::kTitleCapacity);
    entry.title[HistorySummaryEntry::kTitleCapacity - 1U] = '\0';
    rowPtr += HistorySummaryEntry::kTitleCapacity;
    std::memcpy(entry.fileName, rowPtr, HistorySummaryEntry::kFileCapacity);
    entry.fileName[HistorySummaryEntry::kFileCapacity - 1U] = '\0';
    rowPtr += HistorySummaryEntry::kFileCapacity;
    entry.titleHash = binary_codec::GetLe32(rowPtr);
    rowPtr += 4U;
    entry.startEpochSec = binary_codec::GetLe64(rowPtr);
    rowPtr += 8U;
    entry.durationSec = binary_codec::GetLe32(rowPtr);
    rowPtr += 4U;
    entry.workingSets = binary_codec::GetLe16(rowPtr);
    rowPtr += 2U;
    entry.totalSets = binary_codec::GetLe16(rowPtr);
    rowPtr += 2U;
    entry.workingVolumeG = binary_codec::GetLe64(rowPtr);
    rowPtr += 8U;
    entry.prCount = *rowPtr;
    return entry;
}

bool TryDecodeHistoryIndexBytes(const std::vector<uint8_t>& bytes,
                                std::vector<HistorySummaryEntry>& outEntries) {
    if (bytes.size() < kIndexHeaderBytes ||
        !std::equal(kIndexMagic.begin(), kIndexMagic.end(), bytes.begin())) {
        return false;
    }
    const uint32_t version = binary_codec::GetLe32(bytes.data() + 4U);
    const uint32_t entryCount = binary_codec::GetLe32(bytes.data() + 8U);
    const uint32_t savedChecksum = binary_codec::GetLe32(bytes.data() + 12U);
    const std::size_t expectedSize =
        kIndexHeaderBytes + static_cast<std::size_t>(entryCount) * kIndexRowBytes;
    if (version != kIndexVersion || expectedSize != bytes.size()) {
        return false;
    }
    const uint32_t computedChecksum =
        Fnv1a32(bytes.data() + kIndexHeaderBytes, bytes.size() - kIndexHeaderBytes);
    if (computedChecksum != savedChecksum) {
        return false;
    }
    outEntries.reserve(entryCount);
    for (uint32_t rowIndex = 0U; rowIndex < entryCount; ++rowIndex) {
        const uint8_t* rowPtr = bytes.data() + kIndexHeaderBytes +
                                static_cast<std::size_t>(rowIndex) * kIndexRowBytes;
        outEntries.push_back(DecodeHistoryRow(rowPtr));
    }
    return true;
}

bool ParsePrLastSets(JsonPullReader& reader, std::vector<LoggedSet>& outSets) {
    JsonToken setToken = JsonToken::None;
    while (reader.NextValue(setToken) && setToken != JsonToken::ArrayEnd) {
        if (setToken != JsonToken::ObjectStart) {
            return false;
        }
        LoggedSet parsedSet{};
        if (!ParseLoggedSetObj(reader, parsedSet)) {
            return false;
        }
        outSets.push_back(parsedSet);
    }
    return setToken == JsonToken::ArrayEnd;
}

bool ApplyPrField(JsonPullReader& reader, const std::string& fieldKey, const JsonToken token,
                  ExercisePr& outPr) {
    if (fieldKey == "id" && token == JsonToken::String) {
        outPr.exerciseId = reader.StringValue();
        return true;
    }
    if (fieldKey == "best_w" && token == JsonToken::Number) {
        outPr.bestWeightG = static_cast<int32_t>(reader.IntValue());
        return true;
    }
    if (fieldKey == "best_1rm" && token == JsonToken::Number) {
        outPr.best1RmG = static_cast<int32_t>(reader.IntValue());
        return true;
    }
    if (fieldKey == "best_vol" && token == JsonToken::Number) {
        outPr.bestSetVolumeG = static_cast<uint64_t>(std::max<int64_t>(0, reader.IntValue()));
        return true;
    }
    if (fieldKey == "best_reps" && token == JsonToken::Number) {
        outPr.bestReps = static_cast<uint16_t>(std::max<int64_t>(0, reader.IntValue()));
        return true;
    }
    if (fieldKey == "lowest_assist" && token == JsonToken::Number) {
        outPr.lowestAssistG = static_cast<int32_t>(reader.IntValue());
        return true;
    }
    if (fieldKey == "last_epoch" && token == JsonToken::Number) {
        outPr.lastEpochSec = static_cast<uint64_t>(std::max<int64_t>(0, reader.IntValue()));
        return true;
    }
    if (fieldKey == "last_date" && token == JsonToken::String) {
        outPr.lastDateIso = reader.StringValue();
        return true;
    }
    if (fieldKey == "last_sets" && token == JsonToken::ArrayStart) {
        return ParsePrLastSets(reader, outPr.lastSessionSets);
    }
    return reader.SkipValue(token);
}

bool ParseSinglePrObject(JsonPullReader& reader, ExercisePr& outPr) {
    outPr = ExercisePr{};
    std::string fieldKey;
    bool reachedEnd = false;
    while (reader.NextObjectKey(fieldKey, reachedEnd) && !reachedEnd) {
        JsonToken valueToken = JsonToken::None;
        if (!reader.NextValue(valueToken)) {
            return false;
        }
        if (!ApplyPrField(reader, fieldKey, valueToken, outPr)) {
            return false;
        }
    }
    return reachedEnd;
}

bool ParsePrArray(JsonPullReader& reader, std::map<std::string, ExercisePr>& outPrs) {
    JsonToken elementToken = JsonToken::None;
    while (reader.NextValue(elementToken) && elementToken != JsonToken::ArrayEnd) {
        if (elementToken != JsonToken::ObjectStart) {
            return false;
        }
        ExercisePr parsedPr{};
        if (!ParseSinglePrObject(reader, parsedPr)) {
            return false;
        }
        if (!parsedPr.exerciseId.empty()) {
            outPrs[parsedPr.exerciseId] = std::move(parsedPr);
        }
    }
    return elementToken == JsonToken::ArrayEnd;
}

bool ParsePrCacheBytes(const std::vector<uint8_t>& bytes,
                       std::map<std::string, ExercisePr>& outPrs) {
    JsonPullReader reader(bytes.data(), bytes.size(), WorkoutLimits::kMaxCatalogFileBytes);
    JsonToken token = JsonToken::None;
    if (!reader.NextValue(token) || token != JsonToken::ObjectStart) {
        return false;
    }
    std::string fieldKey;
    bool reachedEnd = false;
    while (reader.NextObjectKey(fieldKey, reachedEnd) && !reachedEnd) {
        if (!reader.NextValue(token)) {
            return false;
        }
        const bool ok = (fieldKey == "prs" && token == JsonToken::ArrayStart)
                            ? ParsePrArray(reader, outPrs)
                            : reader.SkipValue(token);
        if (!ok) {
            return false;
        }
    }
    return reachedEnd && reader.Error() == JsonError::Ok;
}

bool ParseWrappedWorkoutBytes(const std::vector<uint8_t>& bytes, WorkoutSession& outSession) {
    JsonPullReader reader(bytes.data(), bytes.size(), WorkoutLimits::kMaxSingleSessionBytes);
    JsonToken token = JsonToken::None;
    if (!reader.NextValue(token) || token != JsonToken::ObjectStart) {
        return false;
    }
    std::string fieldKey;
    bool reachedEnd = false;
    bool sawWorkout = false;
    while (reader.NextObjectKey(fieldKey, reachedEnd) && !reachedEnd) {
        if (!reader.NextValue(token)) {
            return false;
        }
        if (fieldKey != "workout" || token != JsonToken::ObjectStart) {
            if (!reader.SkipValue(token)) {
                return false;
            }
            continue;
        }
        sawWorkout = WorkoutStore::ParseWorkoutObject(reader, outSession);
        if (!sawWorkout) {
            return false;
        }
    }
    return reachedEnd && sawWorkout && reader.Error() == JsonError::Ok;
}

void AppendPrEntryJson(std::string& outJson, const std::string& exerciseId,
                       const ExercisePr& pr, const bool isFirst) {
    if (!isFirst) {
        outJson.push_back(',');
    }
    outJson.push_back('{');
    AppendKvStr(outJson, "id", exerciseId, false);
    AppendKvInt(outJson, "best_w", pr.bestWeightG, true);
    AppendKvInt(outJson, "best_1rm", pr.best1RmG, true);
    AppendKvUInt(outJson, "best_vol", pr.bestSetVolumeG, true);
    AppendKvUInt(outJson, "best_reps", pr.bestReps, true);
    AppendKvInt(outJson, "lowest_assist", pr.lowestAssistG, true);
    AppendKvUInt(outJson, "last_epoch", pr.lastEpochSec, true);
    AppendKvStr(outJson, "last_date", pr.lastDateIso, true);
    outJson += ",\"last_sets\":[";
    for (std::size_t setIndex = 0U; setIndex < pr.lastSessionSets.size(); ++setIndex) {
        if (setIndex > 0U) {
            outJson.push_back(',');
        }
        SerializeLoggedSetJson(outJson, setIndex, pr.lastSessionSets[setIndex]);
    }
    outJson += "]}";
}

}  // namespace

platform::StorageError WorkoutStore::SaveHistoryIndex(
    const std::vector<HistorySummaryEntry>& entries) {
    std::vector<uint8_t> rows;
    rows.reserve(entries.size() * kIndexRowBytes);
    for (const HistorySummaryEntry& entry : entries) {
        rows.insert(rows.end(), entry.id, entry.id + HistorySummaryEntry::kIdCapacity);
        rows.insert(rows.end(), entry.title, entry.title + HistorySummaryEntry::kTitleCapacity);
        rows.insert(rows.end(), entry.fileName, entry.fileName + HistorySummaryEntry::kFileCapacity);
        binary_codec::AppendLe32(rows, entry.titleHash);
        binary_codec::AppendLe64(rows, entry.startEpochSec);
        binary_codec::AppendLe32(rows, entry.durationSec);
        binary_codec::AppendLe16(rows, entry.workingSets);
        binary_codec::AppendLe16(rows, entry.totalSets);
        binary_codec::AppendLe64(rows, entry.workingVolumeG);
        rows.push_back(entry.prCount);
    }
    const uint32_t checksum = Fnv1a32(rows.data(), rows.size());
    std::vector<uint8_t> buffer;
    buffer.reserve(kIndexHeaderBytes + rows.size());
    buffer.insert(buffer.end(), kIndexMagic.begin(), kIndexMagic.end());
    binary_codec::AppendLe32(buffer, kIndexVersion);
    binary_codec::AppendLe32(buffer, static_cast<uint32_t>(entries.size()));
    binary_codec::AppendLe32(buffer, checksum);
    buffer.insert(buffer.end(), rows.begin(), rows.end());
    return internal_.WriteFileAtomic(kHistoryIndexPath, buffer);
}

platform::StorageError WorkoutStore::LoadHistoryIndex(std::vector<HistorySummaryEntry>& outEntries,
                                                      bool& outRebuilt) {
    outEntries.clear();
    outRebuilt = false;
    std::vector<uint8_t> bytes;
    const std::size_t maxIdxBytes = kIndexHeaderBytes + 2048U * kIndexRowBytes;
    const platform::StorageError readErr =
        internal_.ReadFile(kHistoryIndexPath, bytes, maxIdxBytes);
    if (readErr == platform::StorageError::Ok && TryDecodeHistoryIndexBytes(bytes, outEntries)) {
        return platform::StorageError::Ok;
    }
    if (readErr == platform::StorageError::Ok) {
        QuarantineBestEffort(kHistoryIndexPath);
    }
    std::map<std::string, ExercisePr> unusedPrs;
    outRebuilt = true;
    return RebuildIndexAndPrs(outEntries, unusedPrs);
}

platform::StorageError WorkoutStore::SavePrCache(const std::map<std::string, ExercisePr>& prs) {
    std::string json = "{\"schema_version\":1,\"prs\":[";
    bool isFirst = true;
    for (const auto& [exerciseId, pr] : prs) {
        AppendPrEntryJson(json, exerciseId, pr, isFirst);
        isFirst = false;
    }
    json += "]}";
    return WriteStringAtomic(kPrCachePath, json);
}

platform::StorageError WorkoutStore::LoadPrCache(
    std::map<std::string, ExercisePr>& outPrs, bool& outRebuilt,
    const std::vector<HistorySummaryEntry>& index) {
    outPrs.clear();
    outRebuilt = false;
    std::vector<uint8_t> bytes;
    const platform::StorageError readErr =
        internal_.ReadFile(kPrCachePath, bytes, WorkoutLimits::kMaxCatalogFileBytes);
    if (readErr == platform::StorageError::Ok && ParsePrCacheBytes(bytes, outPrs)) {
        return platform::StorageError::Ok;
    }
    if (readErr == platform::StorageError::Ok) {
        QuarantineBestEffort(kPrCachePath);
    }
    outRebuilt = true;
    // Rebuild deterministically oldest-first from indexed session files.
    outPrs.clear();
    std::vector<HistorySummaryEntry> chronological = index;
    std::sort(chronological.begin(), chronological.end(),
              [](const HistorySummaryEntry& left, const HistorySummaryEntry& right) {
                  return left.startEpochSec < right.startEpochSec;
              });
    for (const HistorySummaryEntry& entry : chronological) {
        WorkoutSession session{};
        if (LoadSessionByFileName(entry.fileName, session) == platform::StorageError::Ok) {
            ApplySessionToPrMap(session, outPrs);
        }
    }
    SavePrCache(outPrs);
    return platform::StorageError::Ok;
}

platform::StorageError WorkoutStore::RebuildIndexAndPrs(
    std::vector<HistorySummaryEntry>& outIndex, std::map<std::string, ExercisePr>& outPrs) {
    outIndex.clear();
    outPrs.clear();
    std::vector<platform::StorageEntry> dirEntries;
    const platform::StorageError listErr = internal_.ListDirectory(kSessionsDir, dirEntries);
    if (listErr == platform::StorageError::NotFound) {
        SaveHistoryIndex(outIndex);
        SavePrCache(outPrs);
        return platform::StorageError::Ok;
    }
    if (listErr != platform::StorageError::Ok) {
        return listErr;
    }

    std::vector<std::string> jsonFiles;
    for (const platform::StorageEntry& item : dirEntries) {
        if (item.is_directory || item.name.empty() || item.name[0] == '.') {
            continue;
        }
        if (EndsWithCi(item.name, ".tmp")) {
            internal_.RemoveFile(std::string(kSessionsDir) + "/" + item.name);
            continue;
        }
        if (EndsWithCi(item.name, ".json")) {
            jsonFiles.push_back(item.name);
        }
    }
    std::sort(jsonFiles.begin(), jsonFiles.end());

    for (const std::string& fileName : jsonFiles) {
        const std::string relPath = std::string(kSessionsDir) + "/" + fileName;
        std::vector<uint8_t> bytes;
        const platform::StorageError readErr =
            internal_.ReadFile(relPath, bytes, WorkoutLimits::kMaxSingleSessionBytes);
        if (readErr == platform::StorageError::NotFound) {
            continue;
        }
        if (readErr == platform::StorageError::TooLarge) {
            QuarantineBestEffort(relPath);
            continue;
        }
        if (readErr != platform::StorageError::Ok) {
            // Abort rebuild on real I/O errors so healthy sessions are never wiped.
            return readErr;
        }
        WorkoutSession session{};
        if (!ParseWrappedWorkoutBytes(bytes, session)) {
            QuarantineBestEffort(relPath);
            continue;
        }
        outIndex.push_back(SummarizeSession(session, fileName));
        ApplySessionToPrMap(session, outPrs);
    }
    // Newest-first in history_index.bin.
    std::sort(outIndex.begin(), outIndex.end(),
              [](const HistorySummaryEntry& left, const HistorySummaryEntry& right) {
                  return left.startEpochSec > right.startEpochSec;
              });
    const platform::StorageError idxErr = SaveHistoryIndex(outIndex);
    const platform::StorageError prErr = SavePrCache(outPrs);
    if (idxErr != platform::StorageError::Ok || prErr != platform::StorageError::Ok) {
        // Never leave stale on-disk caches that could resurrect deleted sessions/PRs on reboot.
        InvalidateDerivedCachesBestEffort();
        return (idxErr != platform::StorageError::Ok) ? idxErr : prErr;
    }
    return platform::StorageError::Ok;
}

bool WorkoutStore::IsFlashNearFull(uint64_t& outUsedBytes, uint64_t& outTotalBytes) const {
    const platform::StorageInfo info = internal_.GetInfo();
    outUsedBytes = info.used_bytes;
    outTotalBytes = info.total_bytes;
    return info.total_bytes > 0ULL && (info.used_bytes * 100ULL) >= (info.total_bytes * 85ULL);
}

}  // namespace player::core
