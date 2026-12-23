#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "domain/settings/UserSettings.hpp"
#include "platform/IInternalStorage.hpp"

namespace player::core {

enum class SettingsLoadStatus {
    Loaded,
    NotFoundUsedDefaults,
    CorruptedUsedDefaults,
    IoErrorUsedDefaults,
};

inline const char* ToString(SettingsLoadStatus status) {
    switch (status) {
        case SettingsLoadStatus::Loaded:
            return "Loaded";
        case SettingsLoadStatus::NotFoundUsedDefaults:
            return "Defaults (no saved file)";
        case SettingsLoadStatus::CorruptedUsedDefaults:
            return "Defaults (corrupt file)";
        case SettingsLoadStatus::IoErrorUsedDefaults:
            return "Defaults (storage error)";
    }
    return "Unknown";
}

// Persists UserSettings exclusively on IInternalStorage (least privilege: never touches SD).
class SettingsManager {
public:
    static constexpr const char* kSettingsPath = "app_data/settings/settings.cfg";
    static constexpr std::size_t kMaxFileBytes = 4096;
    static constexpr uint32_t kSchemaVersion = 1;

    explicit SettingsManager(platform::IInternalStorage& storage,
                             std::string relative_path = kSettingsPath);

    SettingsLoadStatus Load();
    platform::StorageError Save() const;
    void ResetToDefaults();

    const UserSettings& Get() const { return settings_; }
    void Update(const UserSettings& next);
    SettingsLoadStatus LastLoadStatus() const { return last_status_; }

private:
    platform::IInternalStorage& storage_;
    std::string relative_path_;
    UserSettings settings_;
    SettingsLoadStatus last_status_ = SettingsLoadStatus::NotFoundUsedDefaults;
};

}  // namespace player::core
