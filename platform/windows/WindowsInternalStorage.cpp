#include "WindowsInternalStorage.hpp"

namespace player::platform {

WindowsInternalStorage::WindowsInternalStorage(std::filesystem::path root_dir,
                                               uint64_t capacity_bytes)
    : impl_(std::move(root_dir), capacity_bytes) {
    EnsureDefaultLayout();
}

void WindowsInternalStorage::EnsureDefaultLayout() {
    impl_.EnsureDirectory("app_data/workout");
    impl_.EnsureDirectory("app_data/music");
    impl_.EnsureDirectory("app_data/settings");
    impl_.EnsureDirectory("cache");
}

StorageError WindowsInternalStorage::ReadFile(const std::string& relative_path,
                                              std::vector<uint8_t>& out_bytes,
                                              std::size_t max_bytes) const {
    return impl_.ReadFile(relative_path, out_bytes, max_bytes);
}

StorageError WindowsInternalStorage::ReadFileRange(const std::string& relative_path,
                                                   uint64_t offset,
                                                   std::vector<uint8_t>& out_bytes,
                                                   std::size_t max_bytes) const {
    return impl_.ReadFileRange(relative_path, offset, out_bytes, max_bytes);
}

StorageError WindowsInternalStorage::WriteFileAtomic(const std::string& relative_path,
                                                     const std::vector<uint8_t>& data) {
    return impl_.WriteFileAtomic(relative_path, data);
}

StorageError WindowsInternalStorage::OpenReadStream(
    const std::string& relative_path, std::unique_ptr<IByteStream>& out_stream) const {
    return impl_.OpenReadStream(relative_path, out_stream);
}

StorageError WindowsInternalStorage::OpenAtomicWriteStream(
    const std::string& relative_path, std::unique_ptr<IAtomicWriteStream>& out_stream) {
    return impl_.OpenAtomicWriteStream(relative_path, out_stream);
}

bool WindowsInternalStorage::Exists(const std::string& relative_path) const {
    return impl_.Exists(relative_path);
}

StorageError WindowsInternalStorage::RemoveFile(const std::string& relative_path) {
    return impl_.RemoveFile(relative_path);
}

StorageError WindowsInternalStorage::RenameFile(const std::string& from_relative_path,
                                                const std::string& to_relative_path) {
    return impl_.RenameFile(from_relative_path, to_relative_path);
}

StorageError WindowsInternalStorage::ListDirectory(const std::string& relative_path,
                                                   std::vector<StorageEntry>& out_entries) const {
    return impl_.ListDirectory(relative_path, out_entries);
}

StorageError WindowsInternalStorage::EnsureDirectory(const std::string& relative_path) {
    return impl_.EnsureDirectory(relative_path);
}

StorageInfo WindowsInternalStorage::GetInfo() const {
    return impl_.GetInfo();
}

}  // namespace player::platform
