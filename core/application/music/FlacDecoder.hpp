#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "platform/IAudioDecoder.hpp"
#include "platform/IByteStream.hpp"
#include "platform/StorageTypes.hpp"

namespace player::core {

// Streaming FLAC decoder wrapping dr_flac behind IAudioDecoder.
// Keeps drflac heap-allocated and out of public headers (safe for future FreeRTOS task stacks).
class FlacDecoder final : public platform::IAudioDecoder {
public:
    static constexpr uint8_t kOutputChannels = 2U;

    FlacDecoder();
    ~FlacDecoder() override;

    FlacDecoder(const FlacDecoder&) = delete;
    FlacDecoder& operator=(const FlacDecoder&) = delete;

    bool Open(platform::IByteStream& stream) override;
    std::size_t ReadPcmFrames(int16_t* out_interleaved_pcm, std::size_t max_frames) override;
    bool SeekToMs(uint64_t position_ms) override;
    platform::AudioFormat GetFormat() const override;
    uint64_t GetPositionMs() const override;
    uint64_t GetDurationMs() const override;
    platform::StorageError LastStreamError() const override;
    void Close() override;

private:
    struct Impl;

    std::unique_ptr<Impl> impl_;
    std::vector<int16_t> scratch_;
};

}  // namespace player::core
