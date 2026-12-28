#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace player::core::id3_helpers {

uint32_t ReadBigEndian32(const uint8_t* p);
bool ReadSynchsafe32(const uint8_t* p, uint32_t& out_value);
std::string TrimAscii(const std::string& raw);
std::string DecodeLatin1(const uint8_t* data, std::size_t size);
std::string DecodeUtf8(const uint8_t* data, std::size_t size);
std::string DecodeUtf16(const uint8_t* data, std::size_t size, bool allow_bom, bool big_endian);
std::string DecodeTextFrame(const std::vector<uint8_t>& payload);
std::vector<uint8_t> RemoveUnsync(const uint8_t* data, std::size_t size);
uint32_t ParseLeadingUint(const std::string& raw, uint32_t max_value);
std::string LookupGenreIndex(uint32_t index);
std::string NormalizeGenre(const std::string& raw);

}  // namespace player::core::id3_helpers
