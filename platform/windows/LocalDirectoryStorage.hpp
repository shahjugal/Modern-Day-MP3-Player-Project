#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "platform/IAtomicWriteStream.hpp"
#include "platform/IByteStream.hpp"
#include "platform/StorageTypes.hpp"

namespace player::platform {

// Shared local-filesystem storage backend reused by WindowsInternalStorage and
// WindowsRemovableStorage to enforce uniform path validation, fault simulation,
// bounded reads, and atomic file replacement.
class LocalDirectoryStorage {
public:
    LocalDirectoryStorage(std::filesystem::path root_dir, uint64_t total_capacity_bytes);

    StorageError ReadFile(const std::string& relative_path, std::vector<uint8_t>& out_bytes,
                          std::size_t max_bytes) const;
    StorageError ReadFileRange(const std::string& relative_path, uint64_t offset,
                               std::vector<uint8_t>& out_bytes, std::size_t max_bytes) const;
    StorageError OpenReadStream(const std::string& relative_path,
                                std::unique_ptr<IByteStream>& out_stream) const;
    StorageError WriteFileAtomic(const std::string& relative_path,
                                 const std::vector<uint8_t>& data);
    StorageError OpenAtomicWriteStream(const std::string& relative_path,
                                       std::unique_ptr<IAtomicWriteStream>& out_stream);
    bool Exists(const std::string& relative_path) const;
    StorageError RemoveFile(const std::string& relative_path);
    StorageError RenameFile(const std::string& from_relative_path,
                            const std::string& to_relative_path);
    StorageError ListDirectory(const std::string& relative_path,
                               std::vector<StorageEntry>& out_entries) const;
    StorageError EnsureDirectory(const std::string& relative_path);
    StorageInfo GetInfo() const;

    void SetMounted(bool mounted) { mounted_.store(mounted, std::memory_order_release); }
    void SetReadOnly(bool read_only) { read_only_.store(read_only, std::memory_order_release); }
    void SetSimulatedFull(bool full) { simulated_full_.store(full, std::memory_order_release); }
    bool IsMounted() const { return mounted_.load(std::memory_order_acquire); }
    StorageError CheckWriteAllowed() const;

    const std::filesystem::path& RootDir() const { return root_dir_; }

    // Resolves the default desktop simulator storage root so launching the binary
    // from build/windows-*/simulator/desktop/ still finds workspace device_storage/.
    static std::filesystem::path ResolveDefaultDeviceStorageRoot();
    static std::filesystem::path ResolveDefaultDeviceStorageRoot(
        const std::filesystem::path& start_dir, const std::filesystem::path& exe_dir);

private:
    StorageError ResolvePath(const std::string& relative_path, bool allow_empty,
                             std::filesystem::path& out_abs, std::string& out_norm_rel) const;
    uint64_t ComputeUsedBytes() const;

    std::filesystem::path root_dir_;
    std::filesystem::path canonical_root_;
    uint64_t total_capacity_bytes_ = 0;
    std::atomic<bool> mounted_{true};
    std::atomic<bool> read_only_{false};
    std::atomic<bool> simulated_full_{false};
};

}  // namespace player::platform
