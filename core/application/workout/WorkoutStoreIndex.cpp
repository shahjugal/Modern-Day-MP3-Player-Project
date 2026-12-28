#include "application/workout/WorkoutStore.hpp"

#include <algorithm>
#include <array>
#include <cstring>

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

void PutLe16(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 8U) & 0xFFU));
}

void PutLe32(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 8U) & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 16U) & 0xFFU));
    buf.push_back(static_cast<uint8_t>((v >> 24U) & 0xFFU));
}

void PutLe64(std::vector<uint8_t>& buf, uint64_t v) {
    for (unsigned s = 0U; s < 64U; s += 8U) {
        buf.push_back(static_cast<uint8_t>((v >> s) & 0xFFU));
    }
}

uint16_t GetLe16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | static_cast<uint16_t>(static_cast<uint16_t>(p[1]) << 8U);
}

uint32_t GetLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8U) |
           (static_cast<uint32_t>(p[2]) << 16U) | (static_cast<uint32_t>(p[3]) << 24U);
}

uint64_t GetLe64(const uint8_t* p) {
    uint64_t v = 0U;
    for (unsigned i = 0U; i < 8U; ++i) {
        v |= static_cast<uint64_t>(p[i]) << (i * 8U);
    }
    return v;
}

bool EndsWithCi(const std::string& name, const char* suffixLower) {
    const std::string low = ToLowerAsciiWorkout(name);
    const std::size_t n = std::strlen(suffixLower);
    return low.size() > n && low.compare(low.size() - n, n, suffixLower) == 0;
}

std::string MakeFileNameOnly(const WorkoutSession& s) {
    const uint64_t stampEpoch = (s.startEpochSec > 0U) ? s.startEpochSec : 1767225600ULL;
    const std::string hash = FormatHex8(Fnv1a32Str(s.id + "|" + s.title));
    return FormatCompactStamp(stampEpoch) + "_" + hash + ".json";
}

}  // namespace

platform::StorageError WorkoutStore::SaveHistoryIndex(
    const std::vector<HistorySummaryEntry>& entries) {
    std::vector<uint8_t> rows;
    rows.reserve(entries.size() * kIndexRowBytes);
    for (const HistorySummaryEntry& e : entries) {
        rows.insert(rows.end(), e.id, e.id + HistorySummaryEntry::kIdCapacity);
        rows.insert(rows.end(), e.title, e.title + HistorySummaryEntry::kTitleCapacity);
        rows.insert(rows.end(), e.fileName, e.fileName + HistorySummaryEntry::kFileCapacity);
        PutLe32(rows, e.titleHash);
        PutLe64(rows, e.startEpochSec);
        PutLe32(rows, e.durationSec);
        PutLe16(rows, e.workingSets);
        PutLe16(rows, e.totalSets);
        PutLe64(rows, e.workingVolumeG);
        rows.push_back(e.prCount);
    }
    const uint32_t checksum = Fnv1a32(rows.data(), rows.size());
    std::vector<uint8_t> buf;
    buf.reserve(kIndexHeaderBytes + rows.size());
    buf.insert(buf.end(), kIndexMagic.begin(), kIndexMagic.end());
    PutLe32(buf, kIndexVersion);
    PutLe32(buf, static_cast<uint32_t>(entries.size()));
    PutLe32(buf, checksum);
    buf.insert(buf.end(), rows.begin(), rows.end());
    return internal_.WriteFileAtomic(kHistoryIndexPath, buf);
}

platform::StorageError WorkoutStore::LoadHistoryIndex(std::vector<HistorySummaryEntry>& out,
                                                      bool& outRebuilt) {
    out.clear();
    outRebuilt = false;
    std::vector<uint8_t> bytes;
    const std::size_t maxIdxBytes = kIndexHeaderBytes + 2048U * kIndexRowBytes;
    const auto err = internal_.ReadFile(kHistoryIndexPath, bytes, maxIdxBytes);
    if (err == platform::StorageError::Ok && bytes.size() >= kIndexHeaderBytes &&
        std::equal(kIndexMagic.begin(), kIndexMagic.end(), bytes.begin())) {
        const uint32_t ver = GetLe32(bytes.data() + 4U);
        const uint32_t count = GetLe32(bytes.data() + 8U);
        const uint32_t savedCsum = GetLe32(bytes.data() + 12U);
        const std::size_t expectSize = kIndexHeaderBytes + static_cast<std::size_t>(count) * kIndexRowBytes;
        if (ver == kIndexVersion && expectSize == bytes.size() &&
            Fnv1a32(bytes.data() + kIndexHeaderBytes, bytes.size() - kIndexHeaderBytes) ==
                savedCsum) {
            out.reserve(count);
            for (uint32_t i = 0; i < count; ++i) {
                const uint8_t* p = bytes.data() + kIndexHeaderBytes +
                                   static_cast<std::size_t>(i) * kIndexRowBytes;
                HistorySummaryEntry e{};
                std::memcpy(e.id, p, HistorySummaryEntry::kIdCapacity);
                e.id[HistorySummaryEntry::kIdCapacity - 1U] = '\0';
                p += HistorySummaryEntry::kIdCapacity;
                std::memcpy(e.title, p, HistorySummaryEntry::kTitleCapacity);
                e.title[HistorySummaryEntry::kTitleCapacity - 1U] = '\0';
                p += HistorySummaryEntry::kTitleCapacity;
                std::memcpy(e.fileName, p, HistorySummaryEntry::kFileCapacity);
                e.fileName[HistorySummaryEntry::kFileCapacity - 1U] = '\0';
                p += HistorySummaryEntry::kFileCapacity;
                e.titleHash = GetLe32(p); p += 4U;
                e.startEpochSec = GetLe64(p); p += 8U;
                e.durationSec = GetLe32(p); p += 4U;
                e.workingSets = GetLe16(p); p += 2U;
                e.totalSets = GetLe16(p); p += 2U;
                e.workingVolumeG = GetLe64(p); p += 8U;
                e.prCount = *p;
                out.push_back(e);
            }
            return platform::StorageError::Ok;
        }
    }
    if (err == platform::StorageError::Ok) {
        QuarantineBestEffort(kHistoryIndexPath);
    }
    std::map<std::string, ExercisePr> unusedPrs;
    outRebuilt = true;
    return RebuildIndexAndPrs(out, unusedPrs);
}

platform::StorageError WorkoutStore::SavePrCache(const std::map<std::string, ExercisePr>& prs) {
    std::string json = "{\"schema_version\":1,\"prs\":[";
    bool first = true;
    for (const auto& [id, pr] : prs) {
        if (!first) json.push_back(',');
        first = false;
        json.push_back('{');
        AppendKvStr(json, "id", id, false);
        AppendKvInt(json, "best_w", pr.bestWeightG, true);
        AppendKvInt(json, "best_1rm", pr.best1RmG, true);
        AppendKvUInt(json, "best_vol", pr.bestSetVolumeG, true);
        AppendKvUInt(json, "best_reps", pr.bestReps, true);
        AppendKvInt(json, "lowest_assist", pr.lowestAssistG, true);
        AppendKvUInt(json, "last_epoch", pr.lastEpochSec, true);
        AppendKvStr(json, "last_date", pr.lastDateIso, true);
        json += ",\"last_sets\":[";
        for (std::size_t i = 0; i < pr.lastSessionSets.size(); ++i) {
            if (i > 0U) json.push_back(',');
            SerializeLoggedSetJson(json, i, pr.lastSessionSets[i]);
        }
        json += "]}";
    }
    json += "]}";
    return WriteStringAtomic(kPrCachePath, json);
}

platform::StorageError WorkoutStore::LoadPrCache(std::map<std::string, ExercisePr>& out,
                                                 bool& outRebuilt,
                                                 const std::vector<HistorySummaryEntry>& index) {
    out.clear();
    outRebuilt = false;
    std::vector<uint8_t> bytes;
    const auto err = internal_.ReadFile(kPrCachePath, bytes, WorkoutLimits::kMaxCatalogFileBytes);
    bool ok = (err == platform::StorageError::Ok);
    if (ok) {
        JsonPullReader r(bytes.data(), bytes.size(), WorkoutLimits::kMaxCatalogFileBytes);
        JsonToken tok = JsonToken::None;
        std::string key;
        bool end = false;
        ok = r.NextValue(tok) && tok == JsonToken::ObjectStart;
        while (ok && r.NextObjectKey(key, end) && !end) {
            if (!r.NextValue(tok)) { ok = false; break; }
            if (key == "prs" && tok == JsonToken::ArrayStart) {
                while (r.NextValue(tok) && tok != JsonToken::ArrayEnd) {
                    if (tok != JsonToken::ObjectStart) { ok = false; break; }
                    ExercisePr pr{};
                    std::string pk;
                    bool pEnd = false;
                    while (r.NextObjectKey(pk, pEnd) && !pEnd) {
                        JsonToken pv = JsonToken::None;
                        if (!r.NextValue(pv)) { ok = false; break; }
                        if (pk == "id" && pv == JsonToken::String) pr.exerciseId = r.StringValue();
                        else if (pk == "best_w" && pv == JsonToken::Number) pr.bestWeightG = static_cast<int32_t>(r.IntValue());
                        else if (pk == "best_1rm" && pv == JsonToken::Number) pr.best1RmG = static_cast<int32_t>(r.IntValue());
                        else if (pk == "best_vol" && pv == JsonToken::Number) pr.bestSetVolumeG = static_cast<uint64_t>(std::max<int64_t>(0, r.IntValue()));
                        else if (pk == "best_reps" && pv == JsonToken::Number) pr.bestReps = static_cast<uint16_t>(std::max<int64_t>(0, r.IntValue()));
                        else if (pk == "lowest_assist" && pv == JsonToken::Number) pr.lowestAssistG = static_cast<int32_t>(r.IntValue());
                        else if (pk == "last_epoch" && pv == JsonToken::Number) pr.lastEpochSec = static_cast<uint64_t>(std::max<int64_t>(0, r.IntValue()));
                        else if (pk == "last_date" && pv == JsonToken::String) pr.lastDateIso = r.StringValue();
                        else if (pk == "last_sets" && pv == JsonToken::ArrayStart) {
                            JsonToken st = JsonToken::None;
                            while (r.NextValue(st) && st != JsonToken::ArrayEnd) {
                                if (st != JsonToken::ObjectStart) { ok = false; break; }
                                LoggedSet s{};
                                if (!ParseLoggedSetObj(r, s)) { ok = false; break; }
                                pr.lastSessionSets.push_back(s);
                            }
                        } else if (!r.SkipValue(pv)) {
                            ok = false;
                        }
                    }
                    if (!pr.exerciseId.empty()) {
                        out[pr.exerciseId] = std::move(pr);
                    }
                }
            } else if (!r.SkipValue(tok)) {
                ok = false;
            }
        }
        ok = ok && (r.Error() == JsonError::Ok);
    }
    if (ok) {
        return platform::StorageError::Ok;
    }
    if (err == platform::StorageError::Ok) {
        QuarantineBestEffort(kPrCachePath);
    }
    outRebuilt = true;
    // Rebuild deterministically oldest-first from indexed session files.
    out.clear();
    std::vector<HistorySummaryEntry> chron = index;
    std::sort(chron.begin(), chron.end(), [](const auto& a, const auto& b) {
        return a.startEpochSec < b.startEpochSec;
    });
    for (const auto& entry : chron) {
        WorkoutSession s{};
        if (LoadSessionByFileName(entry.fileName, s) == platform::StorageError::Ok) {
            ApplySessionToPrMap(s, out);
        }
    }
    SavePrCache(out);
    return platform::StorageError::Ok;
}

platform::StorageError WorkoutStore::RebuildIndexAndPrs(std::vector<HistorySummaryEntry>& outIndex,
                                                        std::map<std::string, ExercisePr>& outPrs) {
    outIndex.clear();
    outPrs.clear();
    std::vector<platform::StorageEntry> entries;
    const auto listErr = internal_.ListDirectory(kSessionsDir, entries);
    if (listErr == platform::StorageError::NotFound) {
        SaveHistoryIndex(outIndex);
        SavePrCache(outPrs);
        return platform::StorageError::Ok;
    }
    if (listErr != platform::StorageError::Ok) {
        return listErr;
    }

    std::vector<std::string> jsonFiles;
    for (const auto& item : entries) {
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

    for (const std::string& fn : jsonFiles) {
        const std::string rel = std::string(kSessionsDir) + "/" + fn;
        std::vector<uint8_t> bytes;
        const auto readErr = internal_.ReadFile(rel, bytes, WorkoutLimits::kMaxSingleSessionBytes);
        if (readErr == platform::StorageError::NotFound) {
            continue;
        }
        if (readErr == platform::StorageError::TooLarge) {
            QuarantineBestEffort(rel);
            continue;
        }
        if (readErr != platform::StorageError::Ok) {
            // Abort rebuild on real I/O errors so healthy sessions are never wiped.
            return readErr;
        }
        WorkoutSession s{};
        JsonPullReader r(bytes.data(), bytes.size(), WorkoutLimits::kMaxSingleSessionBytes);
        JsonToken tok = JsonToken::None;
        std::string key;
        bool end = false;
        bool ok = r.NextValue(tok) && tok == JsonToken::ObjectStart;
        bool saw = false;
        while (ok && r.NextObjectKey(key, end) && !end) {
            if (!r.NextValue(tok)) {
                ok = false;
                break;
            }
            if (key == "workout" && tok == JsonToken::ObjectStart) {
                saw = ParseWorkoutObject(r, s);
                ok = saw;
            } else if (!r.SkipValue(tok)) {
                ok = false;
            }
        }
        if (!ok || !saw || r.Error() != JsonError::Ok) {
            QuarantineBestEffort(rel);
            continue;
        }
        outIndex.push_back(SummarizeSession(s, fn));
        ApplySessionToPrMap(s, outPrs);
    }
    // Newest-first in history_index.bin.
    std::sort(outIndex.begin(), outIndex.end(), [](const auto& a, const auto& b) {
        return a.startEpochSec > b.startEpochSec;
    });
    const auto idxErr = SaveHistoryIndex(outIndex);
    const auto prErr = SavePrCache(outPrs);
    if (idxErr != platform::StorageError::Ok || prErr != platform::StorageError::Ok) {
        // Never leave stale on-disk caches that could resurrect deleted sessions/PRs on reboot.
        InvalidateDerivedCachesBestEffort();
        return (idxErr != platform::StorageError::Ok) ? idxErr : prErr;
    }
    return platform::StorageError::Ok;
}

bool WorkoutStore::IsFlashNearFull(uint64_t& outUsedBytes, uint64_t& outTotalBytes) const {
    const auto info = internal_.GetInfo();
    outUsedBytes = info.used_bytes;
    outTotalBytes = info.total_bytes;
    return info.total_bytes > 0ULL && (info.used_bytes * 100ULL) >= (info.total_bytes * 85ULL);
}

}  // namespace player::core
