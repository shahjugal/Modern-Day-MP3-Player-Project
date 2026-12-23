#pragma once

#include <cstddef>
#include <cstdint>

#include "platform/StorageTypes.hpp"

namespace player::platform {

// Streaming atomic writer so large files (e.g. closed-hour log exports) copy in
// bounded chunks (e.g. 4 KB) without buffering the full file in RAM.
// Implementations stage chunks into a temp file and replace the target on Commit(),
// discarding the temp file on Abort() or destruction if uncommitted.
class IAtomicWriteStream {
public:
    virtual ~IAtomicWriteStream() = default;

    virtual StorageError Write(const uint8_t* data, std::size_t size) = 0;
    virtual StorageError Commit() = 0;
    virtual void Abort() = 0;
};

}  // namespace player::platform
