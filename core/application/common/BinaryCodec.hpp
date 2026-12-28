#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace player::core::binary_codec {

inline void PutLe16(uint8_t* dst, const uint16_t value) {
    dst[0] = static_cast<uint8_t>(value & 0xFFU);
    dst[1] = static_cast<uint8_t>((value >> 8U) & 0xFFU);
}

inline void PutLe32(uint8_t* dst, const uint32_t value) {
    dst[0] = static_cast<uint8_t>(value & 0xFFU);
    dst[1] = static_cast<uint8_t>((value >> 8U) & 0xFFU);
    dst[2] = static_cast<uint8_t>((value >> 16U) & 0xFFU);
    dst[3] = static_cast<uint8_t>((value >> 24U) & 0xFFU);
}

inline void PutLe64(uint8_t* dst, const uint64_t value) {
    for (unsigned byteIndex = 0U; byteIndex < 8U; ++byteIndex) {
        dst[byteIndex] = static_cast<uint8_t>((value >> (byteIndex * 8U)) & 0xFFU);
    }
}

inline void AppendLe16(std::vector<uint8_t>& buffer, const uint16_t value) {
    buffer.push_back(static_cast<uint8_t>(value & 0xFFU));
    buffer.push_back(static_cast<uint8_t>((value >> 8U) & 0xFFU));
}

inline void AppendLe32(std::vector<uint8_t>& buffer, const uint32_t value) {
    buffer.push_back(static_cast<uint8_t>(value & 0xFFU));
    buffer.push_back(static_cast<uint8_t>((value >> 8U) & 0xFFU));
    buffer.push_back(static_cast<uint8_t>((value >> 16U) & 0xFFU));
    buffer.push_back(static_cast<uint8_t>((value >> 24U) & 0xFFU));
}

inline void AppendLe64(std::vector<uint8_t>& buffer, const uint64_t value) {
    for (unsigned shiftBits = 0U; shiftBits < 64U; shiftBits += 8U) {
        buffer.push_back(static_cast<uint8_t>((value >> shiftBits) & 0xFFU));
    }
}

inline uint16_t GetLe16(const uint8_t* src) {
    return static_cast<uint16_t>(src[0]) | static_cast<uint16_t>(static_cast<uint16_t>(src[1]) << 8U);
}

inline uint32_t GetLe32(const uint8_t* src) {
    return static_cast<uint32_t>(src[0]) | (static_cast<uint32_t>(src[1]) << 8U) |
           (static_cast<uint32_t>(src[2]) << 16U) | (static_cast<uint32_t>(src[3]) << 24U);
}

inline uint64_t GetLe64(const uint8_t* src) {
    uint64_t result = 0U;
    for (unsigned byteIndex = 0U; byteIndex < 8U; ++byteIndex) {
        result |= static_cast<uint64_t>(src[byteIndex]) << (byteIndex * 8U);
    }
    return result;
}

inline uint32_t GetBe32(const uint8_t* src) {
    return (static_cast<uint32_t>(src[0]) << 24U) | (static_cast<uint32_t>(src[1]) << 16U) |
           (static_cast<uint32_t>(src[2]) << 8U) | static_cast<uint32_t>(src[3]);
}

}  // namespace player::core::binary_codec
