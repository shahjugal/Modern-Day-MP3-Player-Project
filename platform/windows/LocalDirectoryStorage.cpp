#include "LocalDirectoryStorage.hpp"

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

std::atomic<uint64_t> g_temp_counter{0};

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

#ifdef _WIN32
StorageError TranslateWin32Error(DWORD code) {
    if (code == ERROR_DISK_FULL || code == ERROR_HANDLE_DISK_FULL) {
        return StorageError::StorageFull;
    }
    if (code == ERROR_ACCESS_DENIED || code == ERROR_WRITE_PROTECT) {
        return StorageError::ReadOnly;
    }
    if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) {
        return StorageError::NotFound;
    }
    return StorageError::IoError;
}

StorageError WriteAndFlushFileWin32(const fs::path& temp_path, const std::vector<uint8_t>& data) {
    HANDLE file = CreateFileW(temp_path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return TranslateWin32Error(GetLastError());
    }

    std::size_t written_total = 0;
    while (written_total < data.size()) {
        const DWORD chunk = static_cast<DWORD>(
            std::min<std::size_t>(data.size() - written_total, 0x10000000U));
        DWORD written = 0;
        if (!WriteFile(file, data.data() + written_total, chunk, &written, nullptr) ||
            written == 0) {
            const DWORD err = GetLastError();
            CloseHandle(file);
            DeleteFileW(temp_path.c_str());
            return TranslateWin32Error(err);
        }
        written_total += written;
    }

    if (!FlushFileBuffers(file)) {
        const DWORD err = GetLastError();
        CloseHandle(file);
        DeleteFileW(temp_path.c_str());
        return TranslateWin32Error(err);
    }

    CloseHandle(file);
    return StorageError::Ok;
}

StorageError ReplaceFileAtomicWin32(const fs::path& temp_path, const fs::path& dest_path) {
    DWORD err = 0;
    for (int attempt = 0; attempt < 5; ++attempt) {
        if (MoveFileExW(temp_path.c_str(), dest_path.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            return StorageError::Ok;
        }
        err = GetLastError();
        if (err != ERROR_SHARING_VIOLATION && err != ERROR_LOCK_VIOLATION) {
            break;
        }
        Sleep(10);
    }
    DeleteFileW(temp_path.c_str());
    return TranslateWin32Error(err);
}
#endif

fs::path MakeTempPath(const fs::path& dest_path) {
    const uint64_t seq = g_temp_counter.fetch_add(1, std::memory_order_relaxed);
#ifdef _WIN32
    const unsigned long pid = static_cast<unsigned long>(GetCurrentProcessId());
#else
    const unsigned long pid = 0;
#endif
    return dest_path.parent_path() /
           fs::u8path(dest_path.filename().u8string() + "." + std::to_string(pid) + "." +
                      std::to_string(seq) + ".tmp");
}

StorageError WriteAllAndReplace(const fs::path& temp_path, const fs::path& dest_path,
                                const std::vector<uint8_t>& data) {
#ifdef _WIN32
    const StorageError write_err = WriteAndFlushFileWin32(temp_path, data);
    if (write_err != StorageError::Ok) {
        return write_err;
    }
    return ReplaceFileAtomicWin32(temp_path, dest_path);
#else
    std::ofstream out(temp_path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return StorageError::IoError;
    }
    if (!data.empty()) {
        out.write(reinterpret_cast<const char*>(data.data()),
                  static_cast<std::streamsize>(data.size()));
    }
    out.flush();
    if (!out.good()) {
        out.close();
        std::error_code rm_ec;
        fs::remove(temp_path, rm_ec);
        return StorageError::IoError;
    }
    out.close();

    std::error_code ec;
    fs::rename(temp_path, dest_path, ec);
    if (ec) {
        std::error_code rm_ec;
        fs::remove(temp_path, rm_ec);
        return StorageError::IoError;
    }
    return StorageError::Ok;
#endif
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
    if (!mounted_) {
        return StorageError::NotPresent;
    }
    if (read_only_) {
        return StorageError::ReadOnly;
    }
    if (simulated_full_) {
        return StorageError::StorageFull;
    }
    return StorageError::Ok;
}

StorageError LocalDirectoryStorage::ReadFile(const std::string& relative_path,
                                             std::vector<uint8_t>& out_bytes,
                                             std::size_t max_bytes) const {
    out_bytes.clear();
    if (!mounted_) {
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

StorageError LocalDirectoryStorage::ReadFileRange(const std::string& relative_path, uint64_t offset,
                                                  std::vector<uint8_t>& out_bytes,
                                                  std::size_t max_bytes) const {
    out_bytes.clear();
    if (!mounted_) {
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
    if (offset >= size || max_bytes == 0) {
        return StorageError::Ok;
    }

    const std::size_t to_read =
        static_cast<std::size_t>(std::min<uint64_t>(size - offset, max_bytes));
    std::ifstream in(abs_path, std::ios::binary);
    if (!in.is_open()) {
        return StorageError::IoError;
    }
    in.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (!in.good()) {
        return StorageError::IoError;
    }

    out_bytes.resize(to_read);
    in.read(reinterpret_cast<char*>(out_bytes.data()), static_cast<std::streamsize>(to_read));
    const std::streamsize got = in.gcount();
    if (got < 0 || (!in.good() && !in.eof())) {
        out_bytes.clear();
        return StorageError::IoError;
    }
    out_bytes.resize(static_cast<std::size_t>(got));
    return StorageError::Ok;
}

namespace {

// Read-ahead byte stream backed strictly by LocalDirectoryStorage::ReadFileRange.
// Holds zero OS file handles and checks atomic mount state on every Read/Seek so F5
// removal cuts off active audio decoding immediately.
class StorageReadStream final : public IByteStream {
public:
    static constexpr std::size_t kBufferBytes = 16U * 1024U;

    StorageReadStream(const LocalDirectoryStorage& owner, std::string norm_rel, uint64_t file_size)
        : owner_(owner), norm_rel_(std::move(norm_rel)), size_(file_size) {}

    StorageError Read(uint8_t* out, std::size_t max_bytes, std::size_t& out_read) override {
        out_read = 0;
        if (!owner_.IsMounted()) {
            ResetBuffer();
            return StorageError::NotPresent;
        }
        if (out == nullptr || max_bytes == 0U || pos_ >= size_) {
            return StorageError::Ok;
        }

        while (out_read < max_bytes && pos_ < size_) {
            if (!EnsureBuffered()) {
                return owner_.IsMounted() ? StorageError::IoError : StorageError::NotPresent;
            }
            const std::size_t avail = buf_len_ - buf_pos_;
            const std::size_t copy_n = std::min(avail, max_bytes - out_read);
            std::copy_n(buf_.data() + buf_pos_, copy_n, out + out_read);
            buf_pos_ += copy_n;
            pos_ += copy_n;
            out_read += copy_n;
        }
        return StorageError::Ok;
    }

    StorageError Seek(int64_t offset, SeekOrigin origin, uint64_t& out_pos) override {
        if (!owner_.IsMounted()) {
            ResetBuffer();
            return StorageError::NotPresent;
        }
        int64_t base = 0;
        if (origin == SeekOrigin::Current) {
            base = static_cast<int64_t>(pos_);
        } else if (origin == SeekOrigin::End) {
            base = static_cast<int64_t>(size_);
        }
        const int64_t target = base + offset;
        if (target < 0 || static_cast<uint64_t>(target) > size_) {
            return StorageError::InvalidPath;
        }
        pos_ = static_cast<uint64_t>(target);
        out_pos = pos_;
        SyncBufferToPos();
        return StorageError::Ok;
    }

    uint64_t Tell() const override { return pos_; }
    uint64_t Size() const override { return size_; }

private:
    void ResetBuffer() {
        buf_origin_ = 0;
        buf_pos_ = 0;
        buf_len_ = 0;
    }

    void SyncBufferToPos() {
        if (pos_ >= buf_origin_ && pos_ < buf_origin_ + buf_len_) {
            buf_pos_ = static_cast<std::size_t>(pos_ - buf_origin_);
            return;
        }
        ResetBuffer();
    }

    bool EnsureBuffered() {
        if (buf_pos_ < buf_len_ && pos_ >= buf_origin_ && pos_ < buf_origin_ + buf_len_) {
            return true;
        }
        const StorageError err = owner_.ReadFileRange(norm_rel_, pos_, buf_, kBufferBytes);
        if (err != StorageError::Ok || buf_.empty()) {
            ResetBuffer();
            return false;
        }
        buf_origin_ = pos_;
        buf_pos_ = 0;
        buf_len_ = buf_.size();
        return true;
    }

    const LocalDirectoryStorage& owner_;
    std::string norm_rel_;
    uint64_t size_ = 0;
    uint64_t pos_ = 0;
    std::vector<uint8_t> buf_;
    uint64_t buf_origin_ = 0;
    std::size_t buf_pos_ = 0;
    std::size_t buf_len_ = 0;
};

}  // namespace

StorageError LocalDirectoryStorage::OpenReadStream(const std::string& relative_path,
                                                   std::unique_ptr<IByteStream>& out_stream) const {
    out_stream.reset();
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
    out_stream = std::make_unique<StorageReadStream>(*this, std::move(norm_rel), size);
    return StorageError::Ok;
}

StorageError LocalDirectoryStorage::WriteFileAtomic(const std::string& relative_path,
                                                    const std::vector<uint8_t>& data) {
    const StorageError allowed = CheckWriteAllowed();
    if (allowed != StorageError::Ok) {
        return allowed;
    }

    fs::path abs_path;
    std::string norm_rel;
    const StorageError path_err = ResolvePath(relative_path, false, abs_path, norm_rel);
    if (path_err != StorageError::Ok) {
        return path_err;
    }

    std::error_code ec;
    fs::create_directories(abs_path.parent_path(), ec);
    if (ec) {
        return StorageError::IoError;
    }

    const fs::path temp_path = MakeTempPath(abs_path);
    return WriteAllAndReplace(temp_path, abs_path, data);
}

namespace {

class LocalAtomicWriteStream final : public IAtomicWriteStream {
public:
    LocalAtomicWriteStream(const LocalDirectoryStorage& owner, fs::path temp_path,
                           fs::path dest_path)
        : owner_(owner), temp_path_(std::move(temp_path)), dest_path_(std::move(dest_path)) {}

    ~LocalAtomicWriteStream() override {
        if (!closed_) {
            Abort();
        }
    }

    StorageError Open() {
#ifdef _WIN32
        handle_ = CreateFileW(temp_path_.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
        return (handle_ == INVALID_HANDLE_VALUE) ? TranslateWin32Error(GetLastError())
                                                 : StorageError::Ok;
#else
        out_.open(temp_path_, std::ios::binary | std::ios::trunc);
        return out_.is_open() ? StorageError::Ok : StorageError::IoError;
#endif
    }

    StorageError Write(const uint8_t* data, std::size_t size) override {
        if (closed_) {
            return StorageError::IoError;
        }
        const StorageError allowed = owner_.CheckWriteAllowed();
        if (allowed != StorageError::Ok) {
            Abort();
            return allowed;
        }
        if (data == nullptr || size == 0U) {
            return StorageError::Ok;
        }
#ifdef _WIN32
        DWORD written = 0;
        if (!WriteFile(handle_, data, static_cast<DWORD>(size), &written, nullptr) ||
            written != static_cast<DWORD>(size)) {
            const DWORD err = GetLastError();
            Abort();
            return TranslateWin32Error(err);
        }
        return StorageError::Ok;
#else
        out_.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
        if (!out_.good()) {
            Abort();
            return StorageError::IoError;
        }
        return StorageError::Ok;
#endif
    }

    StorageError Commit() override {
        if (closed_) {
            return StorageError::IoError;
        }
        const StorageError allowed = owner_.CheckWriteAllowed();
        if (allowed != StorageError::Ok) {
            Abort();
            return allowed;
        }
        closed_ = true;
#ifdef _WIN32
        const bool flushed = FlushFileBuffers(handle_) != 0;
        const DWORD flushErr = flushed ? 0 : GetLastError();
        CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
        if (!flushed) {
            DeleteFileW(temp_path_.c_str());
            return TranslateWin32Error(flushErr);
        }
        return ReplaceFileAtomicWin32(temp_path_, dest_path_);
#else
        out_.flush();
        const bool ok = out_.good();
        out_.close();
        std::error_code ec;
        if (!ok) {
            fs::remove(temp_path_, ec);
            return StorageError::IoError;
        }
        fs::rename(temp_path_, dest_path_, ec);
        if (ec) {
            std::error_code rm_ec;
            fs::remove(temp_path_, rm_ec);
            return StorageError::IoError;
        }
        return StorageError::Ok;
#endif
    }

    void Abort() override {
        if (closed_) {
            return;
        }
        closed_ = true;
#ifdef _WIN32
        if (handle_ != INVALID_HANDLE_VALUE) {
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
        }
        DeleteFileW(temp_path_.c_str());
#else
        if (out_.is_open()) {
            out_.close();
        }
        std::error_code ec;
        fs::remove(temp_path_, ec);
#endif
    }

private:
    const LocalDirectoryStorage& owner_;
    fs::path temp_path_;
    fs::path dest_path_;
    bool closed_ = false;
#ifdef _WIN32
    HANDLE handle_ = INVALID_HANDLE_VALUE;
#else
    std::ofstream out_;
#endif
};

}  // namespace

StorageError LocalDirectoryStorage::OpenAtomicWriteStream(
    const std::string& relative_path, std::unique_ptr<IAtomicWriteStream>& out_stream) {
    out_stream.reset();
    const StorageError allowed = CheckWriteAllowed();
    if (allowed != StorageError::Ok) {
        return allowed;
    }

    fs::path abs_path;
    std::string norm_rel;
    const StorageError path_err = ResolvePath(relative_path, false, abs_path, norm_rel);
    if (path_err != StorageError::Ok) {
        return path_err;
    }

    std::error_code ec;
    fs::create_directories(abs_path.parent_path(), ec);
    if (ec) {
        return StorageError::IoError;
    }

    auto stream = std::make_unique<LocalAtomicWriteStream>(*this, MakeTempPath(abs_path), abs_path);
    const StorageError open_err = stream->Open();
    if (open_err != StorageError::Ok) {
        return open_err;
    }
    out_stream = std::move(stream);
    return StorageError::Ok;
}

bool LocalDirectoryStorage::Exists(const std::string& relative_path) const {
    if (!mounted_) {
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
    if (!mounted_) {
        return StorageError::NotPresent;
    }
    if (read_only_) {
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
    if (!mounted_) {
        return StorageError::NotPresent;
    }
    if (read_only_) {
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
    if (!mounted_) {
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
    if (!mounted_) {
        return StorageError::NotPresent;
    }
    if (read_only_) {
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
    info.available = mounted_;
    info.read_only = read_only_;
    info.simulated_full = simulated_full_;
    info.total_bytes = total_capacity_bytes_;
    if (!mounted_) {
        return info;
    }
    info.used_bytes =
        simulated_full_ ? total_capacity_bytes_ : std::min(ComputeUsedBytes(), total_capacity_bytes_);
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
