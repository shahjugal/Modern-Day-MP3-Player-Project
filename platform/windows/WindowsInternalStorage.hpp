#pragma once

#include <filesystem>

#include "LocalDirectoryStorage.hpp"
#include "platform/IInternalStorage.hpp"

namespace player::platform {

class WindowsInternalStorage final : public IInternalStorage {
public:
    static constexpr uint64_t kDefaultCapacityBytes = 16ULL * 1024ULL * 1024ULL;

    explicit WindowsInternalStorage(
        std::filesystem::path root_dir = std::filesystem::path("device_storage") / "internal",
        uint64_t capacity_bytes = kDefaultCapacityBytes);

    StorageError ReadFile(const std::string& relative_path, std::vector<uint8_t>& out_bytes,
                          std::size_t max_bytes) const override;
    StorageError ReadFileRange(const std::string& relative_path, uint64_t offset,
                               std::vector<uint8_t>& out_bytes,
                               std::size_t max_bytes) const override;
    StorageError WriteFileAtomic(const std::string& relative_path,
                                 const std::vector<uint8_t>& data) override;
    StorageError OpenReadStream(const std::string& relative_path,
                                std::unique_ptr<IByteStream>& out_stream) const override;
    StorageError OpenAtomicWriteStream(
        const std::string& relative_path,
        std::unique_ptr<IAtomicWriteStream>& out_stream) override;
    bool Exists(const std::string& relative_path) const override;
    StorageError RemoveFile(const std::string& relative_path) override;
    StorageError RenameFile(const std::string& from_relative_path,
                            const std::string& to_relative_path) override;
    StorageError ListDirectory(const std::string& relative_path,
                               std::vector<StorageEntry>& out_entries) const override;
    StorageError EnsureDirectory(const std::string& relative_path) override;
    StorageInfo GetInfo() const override;

    void SetSimulatedFull(bool full) { impl_.SetSimulatedFull(full); }

private:
    void EnsureDefaultLayout();

    LocalDirectoryStorage impl_;
};

}  // namespace player::platform
