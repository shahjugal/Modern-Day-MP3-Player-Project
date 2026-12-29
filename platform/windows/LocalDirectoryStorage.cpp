#include "LocalDirectoryStorage.hpp"
#include "LocalDirectoryStorageWin32.hpp"

#include <algorithm>
#include <atomic>
#include <fstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace player::platform {

namespace fs = std::filesystem;

namespace {

bool ContainsForbiddenChars(const std::string& path) {
    if (path.find('\0') != std::string::npos) {
        return true;
    }
    return path.find(':') != std::string::npos;
}

void AppendSegment(std::string& out, const std::string& seg) {
    if (seg.empty() || seg == ".") {
        return;
    }
    if (!out.empty()) {
        out.push_back('/');
    }
    out += seg;
}

bool NormalizeRelativeSegments(const std::string& raw, std::string& out_normalized) {
    out_normalized.clear();
    if (raw.empty()) {
        return true;
    }
    if (ContainsForbiddenChars(raw) || raw[0] == '/' || raw[0] == '\\') {
        return false;
    }

    std::size_t pos = 0;
    while (pos <= raw.size()) {
        const std::size_t next = raw.find_first_of("/\\", pos);
        const std::size_t end = (next == std::string::npos) ? raw.size() : next;
        const std::string seg = raw.substr(pos, end - pos);
        if (seg == "..") {
            return false;
        }
        AppendSegment(out_normalized, seg);
        if (next == std::string::npos) {
            break;
        }
        pos = next + 1;
    }
    return true;
}

bool IsStrictlyWithinRoot(const fs::path& candidate, const fs::path& root) {
    std::error_code ec;
    const fs::path norm_cand = fs::weakly_canonical(candidate, ec);
    if (ec) {
        return false;
    }
    const fs::path rel = norm_cand.lexically_relative(root);
    if (rel.empty()) {
        return false;
    }
    auto it = rel.begin();
    return it != rel.end() && *it != "..";
}

bool IsDirectoryNoThrow(const fs::path& path) {
    std::error_code ec;
    return fs::is_directory(path, ec) && !ec;
}

bool IsRegularFileNoThrow(const fs::path& path) {
    std::error_code ec;
    return fs::is_regular_file(path, ec) && !ec;
}

bool IsNonEmptyDirNoThrow(const fs::path& path) {
    std::error_code ec;
    if (!fs::is_directory(path, ec) || ec) {
        return false;
    }
    fs::directory_iterator it(path, fs::directory_options::skip_permission_denied, ec);
    return !ec && it != fs::directory_iterator{};
}

bool IsPopulatedDeviceStorage(const fs::path& storage_dir) {
    if (IsRegularFileNoThrow(storage_dir / "internal" / "app_data" / "settings" / "settings.cfg")) {
        return true;
    }
    return IsNonEmptyDirNoThrow(storage_dir / "sdcard" / "Music");
}

template <typename Predicate>
fs::path FindAncestorMatch(const fs::path& start, Predicate&& predicate) {
    if (start.empty()) {
        return {};
    }
    std::error_code ec;
    fs::path cur = fs::weakly_canonical(start, ec);
    if (ec) {
        cur = start;
    }
    for (int depth = 0; depth < 8; ++depth) {
        if (predicate(cur)) {
            return cur;
        }
        const fs::path parent = cur.parent_path();
        if (parent.empty() || parent == cur) {
            break;
        }
        cur = parent;
    }
    return {};
}

fs::path GetExecutableDir() {
#ifdef _WIN32
    std::vector<wchar_t> buffer(1024, L'\0');
    while (buffer.size() <= 32768U) {
        const DWORD len = GetModuleFileNameW(nullptr, buffer.data(),
                                             static_cast<DWORD>(buffer.size()));
        if (len == 0) {
            break;
        }
        if (len < buffer.size()) {
            return fs::path(std::wstring(buffer.data(), len)).parent_path();
        }
        buffer.resize(buffer.size() * 2U, L'\0');
    }
#endif
    std::error_code ec;
    return fs::current_path(ec);
}

bool IsWorkspaceWithStorage(const fs::path& dir) {
    return IsRegularFileNoThrow(dir / "CMakeLists.txt") &&
           IsDirectoryNoThrow(dir / "device_storage");
}

bool IsWorkspaceRoot(const fs::path& dir) {
    return IsRegularFileNoThrow(dir / "CMakeLists.txt");
}

bool HasPopulatedStorage(const fs::path& dir) {
    return IsPopulatedDeviceStorage(dir / "device_storage");
}

}  // namespace

LocalDirectoryStorage::LocalDirectoryStorage(fs::path root_dir, uint64_t total_capacity_bytes)
    : root_dir_(std::move(root_dir)), total_capacity_bytes_(total_capacity_bytes) {
    std::error_code ec;
    fs::create_directories(root_dir_, ec);
    canonical_root_ = fs::weakly_canonical(root_dir_, ec);
    if (ec) {
        canonical_root_ = root_dir_.lexically_normal();
    }
}

StorageError LocalDirectoryStorage::ResolvePath(const std::string& relative_path, bool allow_empty,
                                                fs::path& out_abs,
                                                std::string& out_norm_rel) const {
    if (relative_path.empty()) {
        if (!allow_empty) {
            return StorageError::InvalidPath;
        }
        out_abs = canonical_root_;
        out_norm_rel.clear();
        return StorageError::Ok;
    }

    if (!NormalizeRelativeSegments(relative_path, out_norm_rel)) {
        return StorageError::InvalidPath;
    }
    if (out_norm_rel.empty()) {
        if (!allow_empty) {
            return StorageError::InvalidPath;
        }
        out_abs = canonical_root_;
        return StorageError::Ok;
    }

    const fs::path candidate = canonical_root_ / fs::u8path(out_norm_rel);
    if (!IsStrictlyWithinRoot(candidate, canonical_root_)) {
        return StorageError::InvalidPath;
    }
    out_abs = candidate.lexically_normal();
    return StorageError::Ok;
}

StorageError LocalDirectoryStorage::CheckWriteAllowed() const {
    if (!mounted_.load(std::memory_order_acquire)) {
        return StorageError::NotPresent;
    }
    if (read_only_.load(std::memory_order_acquire)) {
        return StorageError::ReadOnly;
    }
    if (simulated_full_.load(std::memory_order_acquire)) {
        return StorageError::StorageFull;
    }
    return StorageError::Ok;
}

StorageError LocalDirectoryStorage::ReadFile(const std::string& relative_path,
                                             std::vector<uint8_t>& out_bytes,
                                             std::size_t max_bytes) const {
    out_bytes.clear();
    if (!mounted_.load(std::memory_order_acquire)) {
        return StorageError::NotPresent;
    }

    fs::path abs_path;
    std::string norm_rel;
    const StorageError path_err = ResolvePath(relative_path, false, abs_path, norm_rel);
    if (path_err != StorageError::Ok) {
        return path_err;
    }

    std::error_code ec;
    if (!fs::exists(abs_path, ec) || ec) {
        return ec ? StorageError::IoError : StorageError::NotFound;
    }
    if (!fs::is_regular_file(abs_path, ec) || ec) {
        return StorageError::InvalidPath;
    }

    const uint64_t size = fs::file_size(abs_path, ec);
    if (ec) {
        return StorageError::IoError;
    }
    if (size > max_bytes) {
        return StorageError::TooLarge;
    }

    std::ifstream in(abs_path, std::ios::binary);
    if (!in.is_open()) {
        return StorageError::IoError;
    }
    out_bytes.resize(static_cast<std::size_t>(size));
    if (size > 0) {
        in.read(reinterpret_cast<char*>(out_bytes.data()), static_cast<std::streamsize>(size));
    }
    if (!in.good() && !in.eof()) {
        out_bytes.clear();
        return StorageError::IoError;
    }
    return StorageError::Ok;
}

bool LocalDirectoryStorage::Exists(const std::string& relative_path) const {
    if (!mounted_.load(std::memory_order_acquire)) {
        return false;
    }
    fs::path abs_path;
    std::string norm_rel;
    if (ResolvePath(relative_path, false, abs_path, norm_rel) != StorageError::Ok) {
        return false;
    }
    std::error_code ec;
    return fs::exists(abs_path, ec) && !ec;
}

StorageError LocalDirectoryStorage::RemoveFile(const std::string& relative_path) {
    if (!mounted_.load(std::memory_order_acquire)) {
        return StorageError::NotPresent;
    }
    if (read_only_.load(std::memory_order_acquire)) {
        return StorageError::ReadOnly;
    }

    fs::path abs_path;
    std::string norm_rel;
    const StorageError path_err = ResolvePath(relative_path, false, abs_path, norm_rel);
    if (path_err != StorageError::Ok) {
        return path_err;
    }

    std::error_code ec;
    if (!fs::exists(abs_path, ec)) {
        return ec ? StorageError::IoError : StorageError::NotFound;
    }
    if (!fs::is_regular_file(abs_path, ec)) {
        return StorageError::InvalidPath;
    }
    if (!fs::remove(abs_path, ec) || ec) {
        return StorageError::IoError;
    }
    return StorageError::Ok;
}

StorageError LocalDirectoryStorage::RenameFile(const std::string& from_relative_path,
                                               const std::string& to_relative_path) {
    // Deliberately skip simulated_full_ (matching RemoveFile) so corrupt-file quarantine still works
    // when internal storage is full.
    if (!mounted_.load(std::memory_order_acquire)) {
        return StorageError::NotPresent;
    }
    if (read_only_.load(std::memory_order_acquire)) {
        return StorageError::ReadOnly;
    }
    fs::path from_abs;
    fs::path to_abs;
    std::string from_norm;
    std::string to_norm;
    StorageError path_err = ResolvePath(from_relative_path, false, from_abs, from_norm);
    if (path_err != StorageError::Ok) {
        return path_err;
    }
    path_err = ResolvePath(to_relative_path, false, to_abs, to_norm);
    if (path_err != StorageError::Ok) {
        return path_err;
    }
    std::error_code ec;
    if (!fs::exists(from_abs, ec)) {
        return ec ? StorageError::IoError : StorageError::NotFound;
    }
    if (!fs::is_regular_file(from_abs, ec)) {
        return StorageError::InvalidPath;
    }
    if (from_abs == to_abs) {
        return StorageError::Ok;
    }
    fs::create_directories(to_abs.parent_path(), ec);
    if (ec) {
        return StorageError::IoError;
    }
#ifdef _WIN32
    // Do NOT delete from_abs on failure (unlike ReplaceFileAtomicWin32 which cleans temp files).
    if (!MoveFileExW(from_abs.c_str(), to_abs.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        return TranslateWin32Error(GetLastError());
    }
    return StorageError::Ok;
#else
    fs::rename(from_abs, to_abs, ec);
    return ec ? StorageError::IoError : StorageError::Ok;
#endif
}

StorageError LocalDirectoryStorage::ListDirectory(const std::string& relative_path,
                                                  std::vector<StorageEntry>& out_entries) const {
    out_entries.clear();
    if (!mounted_.load(std::memory_order_acquire)) {
        return StorageError::NotPresent;
    }

    fs::path abs_path;
    std::string norm_rel;
    const StorageError path_err = ResolvePath(relative_path, true, abs_path, norm_rel);
    if (path_err != StorageError::Ok) {
        return path_err;
    }

    std::error_code ec;
    if (!fs::exists(abs_path, ec) || !fs::is_directory(abs_path, ec)) {
        return StorageError::NotFound;
    }

    for (const fs::directory_entry& item : fs::directory_iterator(abs_path, ec)) {
        if (ec) {
            return StorageError::IoError;
        }
        std::error_code entry_ec;
        const bool is_dir = item.is_directory(entry_ec);
        const uint64_t size = is_dir ? 0U : item.file_size(entry_ec);
        const std::string name = item.path().filename().u8string();
        const std::string child_rel = norm_rel.empty() ? name : (norm_rel + "/" + name);
        out_entries.push_back(StorageEntry{name, child_rel, is_dir, entry_ec ? 0U : size});
    }

    std::sort(out_entries.begin(), out_entries.end(),
              [](const StorageEntry& a, const StorageEntry& b) { return a.name < b.name; });
    return StorageError::Ok;
}

StorageError LocalDirectoryStorage::EnsureDirectory(const std::string& relative_path) {
    if (!mounted_.load(std::memory_order_acquire)) {
        return StorageError::NotPresent;
    }
    if (read_only_.load(std::memory_order_acquire)) {
        return StorageError::ReadOnly;
    }

    fs::path abs_path;
    std::string norm_rel;
    const StorageError path_err = ResolvePath(relative_path, true, abs_path, norm_rel);
    if (path_err != StorageError::Ok) {
        return path_err;
    }

    std::error_code ec;
    fs::create_directories(abs_path, ec);
    return ec ? StorageError::IoError : StorageError::Ok;
}

StorageInfo LocalDirectoryStorage::GetInfo() const {
    StorageInfo info;
    const bool isMounted = mounted_.load(std::memory_order_acquire);
    const bool isFull = simulated_full_.load(std::memory_order_acquire);
    info.available = isMounted;
    info.read_only = read_only_.load(std::memory_order_acquire);
    info.simulated_full = isFull;
    info.total_bytes = total_capacity_bytes_;
    if (!isMounted) {
        return info;
    }
    info.used_bytes =
        isFull ? total_capacity_bytes_ : std::min(ComputeUsedBytes(), total_capacity_bytes_);
    return info;
}

uint64_t LocalDirectoryStorage::ComputeUsedBytes() const {
    uint64_t total = 0;
    std::error_code ec;
    const auto opts = fs::directory_options::skip_permission_denied;
    for (const fs::directory_entry& item : fs::recursive_directory_iterator(canonical_root_, opts, ec)) {
        if (ec) {
            break;
        }
        std::error_code entry_ec;
        if (item.is_regular_file(entry_ec) && !entry_ec) {
            total += item.file_size(entry_ec);
        }
    }
    return total;
}

std::filesystem::path LocalDirectoryStorage::ResolveDefaultDeviceStorageRoot() {
    std::error_code ec;
    const fs::path cwd = fs::current_path(ec);
    return ResolveDefaultDeviceStorageRoot(cwd, GetExecutableDir());
}

std::filesystem::path LocalDirectoryStorage::ResolveDefaultDeviceStorageRoot(
    const std::filesystem::path& start_dir, const std::filesystem::path& exe_dir) {
    // 1. Prefer repo workspace containing both CMakeLists.txt and device_storage/.
    const fs::path exe_ws = FindAncestorMatch(exe_dir, IsWorkspaceWithStorage);
    if (!exe_ws.empty()) {
        return exe_ws / "device_storage";
    }
    const fs::path cwd_ws = FindAncestorMatch(start_dir, IsWorkspaceWithStorage);
    if (!cwd_ws.empty()) {
        return cwd_ws / "device_storage";
    }
    // 2. Standalone portable layout: prefer a populated device_storage/ over empty stray dirs.
    if (!start_dir.empty() && IsPopulatedDeviceStorage(start_dir / "device_storage")) {
        return start_dir / "device_storage";
    }
    const fs::path exe_pop = FindAncestorMatch(exe_dir, HasPopulatedStorage);
    if (!exe_pop.empty()) {
        return exe_pop / "device_storage";
    }
    // 3. Fresh checkout with no device_storage/ yet: anchor next to CMakeLists.txt.
    const fs::path fresh_ws = FindAncestorMatch(exe_dir, IsWorkspaceRoot);
    if (!fresh_ws.empty()) {
        return fresh_ws / "device_storage";
    }
    // 4. Final fallback: keep previous relative-to-launch behavior.
    const fs::path base = start_dir.empty() ? exe_dir : start_dir;
    return base / "device_storage";
}

}  // namespace player::platform
