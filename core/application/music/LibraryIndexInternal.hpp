#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "application/common/BinaryCodec.hpp"
#include "application/music/LibraryIndexStore.hpp"

namespace player::core::lib_idx {

using binary_codec::GetLe16;
using binary_codec::GetLe32;
using binary_codec::GetLe64;
using binary_codec::PutLe16;
using binary_codec::PutLe32;
using binary_codec::PutLe64;

inline constexpr std::array<uint8_t, 4> kMagicV2 = {'M', 'P', 'L', '2'};
inline constexpr std::array<uint8_t, 4> kStampMagic = {'M', 'P', 'S', 'T'};

inline uint32_t Fnv1a(const uint8_t* data, const std::size_t length) {
    uint32_t hash = 2166136261U;
    for (std::size_t byteIndex = 0U; byteIndex < length; ++byteIndex) {
        hash ^= data[byteIndex];
        hash *= 16777619U;
    }
    return hash;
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
