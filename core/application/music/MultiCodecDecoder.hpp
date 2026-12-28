#pragma once

#include <cstddef>
#include <cstdint>

#include "application/music/FlacDecoder.hpp"
#include "application/music/Mp3Decoder.hpp"
#include "platform/IAudioDecoder.hpp"

namespace player::core {

// Codec router implementing IAudioDecoder: peeks 4 header bytes to dispatch FLAC vs MP3
// without changing PlaybackService or IAudioOutput.
class MultiCodecDecoder final : public platform::IAudioDecoder {
public:
    bool Open(platform::IByteStream& stream) override;
    std::size_t ReadPcmFrames(int16_t* out_interleaved_pcm, std::size_t max_frames) override;
    bool SeekToMs(uint64_t position_ms) override;
    platform::AudioFormat GetFormat() const override;
    uint64_t GetPositionMs() const override;
    uint64_t GetDurationMs() const override;
    platform::StorageError LastStreamError() const override;
    void Close() override;

private:
    Mp3Decoder mp3_;
    FlacDecoder flac_;
    platform::IAudioDecoder* active_ = nullptr;
    platform::StorageError last_error_ = platform::StorageError::Ok;
};

}  // namespace player::core
