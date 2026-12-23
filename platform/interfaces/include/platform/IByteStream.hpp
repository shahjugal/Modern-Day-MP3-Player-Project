#pragma once

#include <cstddef>
#include <cstdint>

#include "platform/StorageTypes.hpp"

namespace player::platform {

enum class SeekOrigin {
    Set,
    Current,
    End,
};

// Tiny sequential read/seek stream abstraction so decoders read via storage contracts
// without raw FILE* paths (preserving F5 simulated SD removal semantics).
class IByteStream {
public:
    virtual ~IByteStream() = default;

    // Reads up to max_bytes into out. Returns Ok with out_read == 0 on clean EOF.
    virtual StorageError Read(uint8_t* out, std::size_t max_bytes, std::size_t& out_read) = 0;
    virtual StorageError Seek(int64_t offset, SeekOrigin origin, uint64_t& out_pos) = 0;
    virtual uint64_t Tell() const = 0;
    virtual uint64_t Size() const = 0;
};

}  // namespace player::platform
