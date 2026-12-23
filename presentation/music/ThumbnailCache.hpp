#pragma once

#include <lvgl.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "music/MusicPresenter.hpp"
#include "music/MusicViewState.hpp"

namespace player::presentation {

// Fixed-capacity RGB565 thumbnail LRU cache for continuous virtualized song lists.
// Keys by cover sidecar path (or track ID for embedded art) so tracks in the same album
// share one slot. Peak RAM: 16 * 36 * 36 * 2 B = ~41.5 KB even with 100,000 songs.
class ThumbnailCache {
public:
    static constexpr uint16_t kThumbSizePx = 36U;
    static constexpr std::size_t kMaxSlots = 16U;

    ThumbnailCache();

    void Clear();
    std::size_t UsedSlots() const { return slots_.size(); }

    // Returns true and sets outDsc when a valid thumbnail is available in the LRU.
    // On miss, decodes via presenter (through IRemovableStorage) only if decodeBudget > 0,
    // decrementing decodeBudget to keep fast scrolling responsive.
    bool LookupOrDecode(const TrackInfo& track, const MusicPresenter* presenter,
                        int& decodeBudget, const lv_image_dsc_t*& outDsc);

    // Pure cache-key helper exposed for deterministic unit tests.
    static std::string CacheKeyFor(const TrackInfo& track);

private:
    struct Slot {
        std::string key;
        uint64_t lastUseTick = 0;
        bool hasImage = false;
        std::vector<uint8_t> pixels;
        lv_image_dsc_t dsc{};
    };

    Slot& AllocateSlot(const std::string& key);

    std::vector<Slot> slots_;
    uint64_t tick_ = 0;
};

}  // namespace player::presentation
