#include "WindowsRemovableStorage.hpp"

namespace player::platform {

WindowsRemovableStorage::WindowsRemovableStorage(std::filesystem::path root_dir,
                                                 uint64_t capacity_bytes)
    : impl_(std::move(root_dir), capacity_bytes) {
    EnsureDefaultLayout();
}

void WindowsRemovableStorage::EnsureDefaultLayout() {
    impl_.EnsureDirectory("Music");
    impl_.EnsureDirectory("Workouts/Imports");
    impl_.EnsureDirectory("Workouts/Exports");
    impl_.EnsureDirectory("Playlists");
    impl_.EnsureDirectory("Wallpapers");
}

StorageError WindowsRemovableStorage::ReadFile(const std::string& relative_path,
                                               std::vector<uint8_t>& out_bytes,
                                               std::size_t max_bytes) const {
    return impl_.ReadFile(relative_path, out_bytes, max_bytes);
}

StorageError WindowsRemovableStorage::ReadFileRange(const std::string& relative_path,
                                                    uint64_t offset,
                                                    std::vector<uint8_t>& out_bytes,
                                                    std::size_t max_bytes) const {
    return impl_.ReadFileRange(relative_path, offset, out_bytes, max_bytes);
}

StorageError WindowsRemovableStorage::OpenReadStream(
    const std::string& relative_path, std::unique_ptr<IByteStream>& out_stream) const {
    return impl_.OpenReadStream(relative_path, out_stream);
}

StorageError WindowsRemovableStorage::WriteFileAtomic(const std::string& relative_path,
                                                      const std::vector<uint8_t>& data) {
    return impl_.WriteFileAtomic(relative_path, data);
}

StorageError WindowsRemovableStorage::OpenAtomicWriteStream(
    const std::string& relative_path, std::unique_ptr<IAtomicWriteStream>& out_stream) {
    return impl_.OpenAtomicWriteStream(relative_path, out_stream);
}

bool WindowsRemovableStorage::Exists(const std::string& relative_path) const {
    return impl_.Exists(relative_path);
}

StorageError WindowsRemovableStorage::RemoveFile(const std::string& relative_path) {
    return impl_.RemoveFile(relative_path);
}

StorageError WindowsRemovableStorage::ListDirectory(const std::string& relative_path,
                                                    std::vector<StorageEntry>& out_entries) const {
    return impl_.ListDirectory(relative_path, out_entries);
}

StorageError WindowsRemovableStorage::EnsureDirectory(const std::string& relative_path) {
    return impl_.EnsureDirectory(relative_path);
}

StorageInfo WindowsRemovableStorage::GetInfo() const {
    return impl_.GetInfo();
}

const char* WindowsRemovableStorage::FormatHudStatus(const StorageInfo& info) {
    if (!info.available) {
        return "OUT";
    }
    if (info.read_only && info.simulated_full) {
        return "RO/FULL";
    }
    if (info.read_only) {
        return "RO";
    }
    if (info.simulated_full) {
        return "FULL";
    }
    return "IN";
}

}  // namespace player::platform
