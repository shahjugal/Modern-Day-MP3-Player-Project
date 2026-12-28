#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "application/music/LibraryIndexStore.hpp"

namespace player::core::lib_idx {

inline constexpr std::array<uint8_t, 4> kMagicV2 = {'M', 'P', 'L', '2'};
inline constexpr std::array<uint8_t, 4> kStampMagic = {'M', 'P', 'S', 'T'};

inline void PutLe16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFU);
    p[1] = static_cast<uint8_t>((v >> 8U) & 0xFFU);
}

inline void PutLe32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFU);
    p[1] = static_cast<uint8_t>((v >> 8U) & 0xFFU);
    p[2] = static_cast<uint8_t>((v >> 16U) & 0xFFU);
    p[3] = static_cast<uint8_t>((v >> 24U) & 0xFFU);
}

inline void PutLe64(uint8_t* p, uint64_t v) {
    for (unsigned i = 0; i < 8U; ++i) {
        p[i] = static_cast<uint8_t>((v >> (i * 8U)) & 0xFFU);
    }
}

inline uint16_t GetLe16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8U));
}

inline uint32_t GetLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8U) |
           (static_cast<uint32_t>(p[2]) << 16U) | (static_cast<uint32_t>(p[3]) << 24U);
}

inline uint64_t GetLe64(const uint8_t* p) {
    uint64_t out = 0;
    for (unsigned i = 0; i < 8U; ++i) {
        out |= static_cast<uint64_t>(p[i]) << (i * 8U);
    }
    return out;
}

inline uint32_t Fnv1a(const uint8_t* data, std::size_t len) {
    uint32_t h = 2166136261U;
    for (std::size_t i = 0; i < len; ++i) {
        h ^= data[i];
        h *= 16777619U;
    }
    return h;
}

platform::StorageError BuildSingleSortedIndex(const IndexStorageRef& storage,
                                              platform::IByteStream& recStream,
                                              platform::IByteStream& strStream,
                                              uint32_t trackCount, SortOrder order);

platform::StorageError BuildSingleGroupIndex(const IndexStorageRef& storage,
                                             platform::IByteStream& recStream,
                                             platform::IByteStream& strStream,
                                             uint32_t trackCount, SortOrder order);

}  // namespace player::core::lib_idx
