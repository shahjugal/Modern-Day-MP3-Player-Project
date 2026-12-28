#include "common/fs/LvglStorageBridge.hpp"

#include <lvgl.h>

#include <memory>
#include <string>

#include "platform/IByteStream.hpp"

namespace player::presentation {
namespace {

lv_fs_drv_t g_sd_drv{};

std::string NormalizeLvglPath(const char* raw) {
    if (raw == nullptr) {
        return {};
    }
    std::string p(raw);
    while (!p.empty() && (p.front() == '/' || p.front() == '\\')) {
        p.erase(p.begin());
    }
    return p;
}

platform::IRemovableStorage* StorageFromDrv(lv_fs_drv_t* drv) {
    return (drv != nullptr) ? static_cast<platform::IRemovableStorage*>(drv->user_data) : nullptr;
}

lv_fs_res_t MapStorageError(platform::StorageError err) {
    switch (err) {
        case platform::StorageError::Ok:
            return LV_FS_RES_OK;
        case platform::StorageError::NotPresent:
            return LV_FS_RES_NOT_EX;
        case platform::StorageError::NotFound:
            return LV_FS_RES_NOT_EX;
        case platform::StorageError::ReadOnly:
            return LV_FS_RES_DENIED;
        case platform::StorageError::StorageFull:
            return LV_FS_RES_FULL;
        case platform::StorageError::InvalidPath:
            return LV_FS_RES_INV_PARAM;
        case platform::StorageError::TooLarge:
            return LV_FS_RES_OUT_OF_MEM;
        case platform::StorageError::IoError:
            return LV_FS_RES_HW_ERR;
    }
    return LV_FS_RES_UNKNOWN;
}

bool SdReadyCb(lv_fs_drv_t* drv) {
    auto* storage = StorageFromDrv(drv);
    return storage != nullptr && storage->GetInfo().available;
}

void* SdOpenCb(lv_fs_drv_t* drv, const char* path, lv_fs_mode_t mode) {
    auto* storage = StorageFromDrv(drv);
    if (storage == nullptr || (mode & LV_FS_MODE_WR) != 0) {
        return nullptr;
    }
    const std::string rel = NormalizeLvglPath(path);
    if (rel.empty()) {
        return nullptr;
    }
    std::unique_ptr<platform::IByteStream> stream;
    if (storage->OpenReadStream(rel, stream) != platform::StorageError::Ok || !stream) {
        return nullptr;
    }
    return stream.release();
}

lv_fs_res_t SdCloseCb(lv_fs_drv_t*, void* file_p) {
    delete static_cast<platform::IByteStream*>(file_p);
    return LV_FS_RES_OK;
}

lv_fs_res_t SdReadCb(lv_fs_drv_t*, void* file_p, void* buf, uint32_t btr, uint32_t* br) {
    if (br != nullptr) {
        *br = 0U;
    }
    auto* stream = static_cast<platform::IByteStream*>(file_p);
    if (stream == nullptr || buf == nullptr) {
        return LV_FS_RES_INV_PARAM;
    }
    std::size_t got = 0U;
    const platform::StorageError err =
        stream->Read(static_cast<uint8_t*>(buf), static_cast<std::size_t>(btr), got);
    if (br != nullptr) {
        *br = static_cast<uint32_t>(got);
    }
    return MapStorageError(err);
}

lv_fs_res_t SdSeekCb(lv_fs_drv_t*, void* file_p, uint32_t pos, lv_fs_whence_t whence) {
    auto* stream = static_cast<platform::IByteStream*>(file_p);
    if (stream == nullptr) {
        return LV_FS_RES_INV_PARAM;
    }
    platform::SeekOrigin origin = platform::SeekOrigin::Set;
    if (whence == LV_FS_SEEK_CUR) {
        origin = platform::SeekOrigin::Current;
    } else if (whence == LV_FS_SEEK_END) {
        origin = platform::SeekOrigin::End;
    }
    uint64_t new_pos = 0ULL;
    return MapStorageError(stream->Seek(static_cast<int64_t>(pos), origin, new_pos));
}

lv_fs_res_t SdTellCb(lv_fs_drv_t*, void* file_p, uint32_t* pos_p) {
    auto* stream = static_cast<platform::IByteStream*>(file_p);
    if (stream == nullptr || pos_p == nullptr) {
        return LV_FS_RES_INV_PARAM;
    }
    *pos_p = static_cast<uint32_t>(stream->Tell());
    return LV_FS_RES_OK;
}

}  // namespace

LvglStorageBridge::LvglStorageBridge(platform::IRemovableStorage& storage) : storage_(storage) {}

LvglStorageBridge::~LvglStorageBridge() {
    Unregister();
}

void LvglStorageBridge::Register() {
    if (registered_ || !lv_is_initialized()) {
        return;
    }
    lv_fs_drv_init(&g_sd_drv);
    g_sd_drv.letter = kDriveLetter;
#if defined(PLAYER_BOARD_PROFILE_QEMU) && PLAYER_BOARD_PROFILE_QEMU
    g_sd_drv.cache_size = 2048U;
#else
    g_sd_drv.cache_size = 4096U;
#endif
    g_sd_drv.user_data = &storage_;
    g_sd_drv.ready_cb = &SdReadyCb;
    g_sd_drv.open_cb = &SdOpenCb;
    g_sd_drv.close_cb = &SdCloseCb;
    g_sd_drv.read_cb = &SdReadCb;
    g_sd_drv.seek_cb = &SdSeekCb;
    g_sd_drv.tell_cb = &SdTellCb;
    lv_fs_drv_register(&g_sd_drv);
    registered_ = true;
}

void LvglStorageBridge::Unregister() {
    if (!registered_) {
        return;
    }
    if (lv_is_initialized()) {
        lv_fs_remove_drive(kDriveLetter);
    }
    g_sd_drv.user_data = nullptr;
    registered_ = false;
}

}  // namespace player::presentation
