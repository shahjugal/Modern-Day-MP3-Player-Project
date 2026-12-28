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

std::atomic<uint64_t> g_temp_counter{0};

#ifdef _WIN32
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

// Read-ahead byte stream backed strictly by LocalDirectoryStorage::ReadFileRange.
// Holds zero OS file handles and checks atomic mount state on every Read/Seek so F5
// removal cuts off active audio decoding immediately.
class StorageReadStream final : public IByteStream {
public:
    static constexpr std::size_t kBufferBytes = 64U * 1024U;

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

}  // namespace player::platform
