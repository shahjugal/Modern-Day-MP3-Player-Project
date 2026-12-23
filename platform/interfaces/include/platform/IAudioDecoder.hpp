#pragma once

#include <cstddef>
#include <cstdint>

#include "platform/IByteStream.hpp"
#include "platform/StorageTypes.hpp"

namespace player::platform {

struct AudioFormat {
    uint32_t sample_rate_hz = 0;
    uint8_t channels = 0;
};

// Codec-agnostic streaming decoder contract (MP3 today; FLAC/AAC/WAV later).
class IAudioDecoder {
public:
    virtual ~IAudioDecoder() = default;

    virtual bool Open(IByteStream& stream) = 0;
    // Reads up to max_frames interleaved int16 PCM frames. Returns 0 on EOF or stream error.
    virtual std::size_t ReadPcmFrames(int16_t* out_interleaved_pcm, std::size_t max_frames) = 0;
    virtual bool SeekToMs(uint64_t position_ms) = 0;
    virtual AudioFormat GetFormat() const = 0;
    virtual uint64_t GetPositionMs() const = 0;
    virtual uint64_t GetDurationMs() const = 0;
    virtual StorageError LastStreamError() const = 0;
    virtual void Close() = 0;
};

}  // namespace player::platform
