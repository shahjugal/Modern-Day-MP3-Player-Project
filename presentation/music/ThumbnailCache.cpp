#include "music/ThumbnailCache.hpp"

#include <cstring>

#include "music/CoverArtDecoder.hpp"

namespace player::presentation {

ThumbnailCache::ThumbnailCache() {
    slots_.reserve(kMaxSlots);
}

void ThumbnailCache::Clear() {
    slots_.clear();
    tick_ = 0;
}

std::string ThumbnailCache::CacheKeyFor(const TrackInfo& track) {
    if (!track.coverPath.empty()) {
        return "p:" + track.coverPath;
    }
    return "t:" + std::to_string(track.id);
}

ThumbnailCache::Slot& ThumbnailCache::AllocateSlot(const std::string& key) {
    if (slots_.size() < kMaxSlots) {
        slots_.push_back(Slot{});
        Slot& s = slots_.back();
        s.key = key;
        s.lastUseTick = ++tick_;
        return s;
    }
    std::size_t victim = 0;
    for (std::size_t i = 1; i < slots_.size(); ++i) {
        if (slots_[i].lastUseTick < slots_[victim].lastUseTick) {
            victim = i;
        }
    }
    Slot& s = slots_[victim];
    s.key = key;
    s.lastUseTick = ++tick_;
    s.hasImage = false;
    s.pixels.clear();
    std::memset(&s.dsc, 0, sizeof(s.dsc));
    return s;
}

bool ThumbnailCache::LookupOrDecode(const TrackInfo& track, const MusicPresenter* presenter,
                                    int& decodeBudget, const lv_image_dsc_t*& outDsc) {
    outDsc = nullptr;
    if (presenter == nullptr || (!track.hasEmbeddedArt && track.coverPath.empty())) {
        return false;
    }
    const std::string key = CacheKeyFor(track);
    for (Slot& s : slots_) {
        if (s.key == key) {
            s.lastUseTick = ++tick_;
            if (s.hasImage) {
                outDsc = &s.dsc;
                return true;
            }
            return false;
        }
    }
    if (decodeBudget <= 0) {
        return false;
    }
    --decodeBudget;

    Slot& slot = AllocateSlot(key);
    std::vector<uint8_t> raw;
    std::string sidecarPath;
    if (!presenter->LoadTrackCover(track, raw, sidecarPath) || raw.empty()) {
        return false;
    }
    DecodedCover decoded;
    if (!DecodeCoverAspectFillRgb565(raw.data(), raw.size(), kThumbSizePx, kThumbSizePx, decoded)) {
        return false;
    }
    slot.pixels = std::move(decoded.rgb565_pixels);
    slot.dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    slot.dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    slot.dsc.header.flags = 0;
    slot.dsc.header.w = decoded.width;
    slot.dsc.header.h = decoded.height;
    slot.dsc.header.stride = static_cast<uint32_t>(decoded.width) * 2U;
    slot.dsc.data_size = static_cast<uint32_t>(slot.pixels.size());
    slot.dsc.data = slot.pixels.data();
    slot.hasImage = true;
    outDsc = &slot.dsc;
    return true;
}

}  // namespace player::presentation
