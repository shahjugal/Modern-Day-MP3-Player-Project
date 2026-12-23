#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "platform/IAudioDecoder.hpp"
#include "platform/IByteStream.hpp"
#include "platform/StorageTypes.hpp"

namespace player::core {

// Streaming MP3 decoder wrapping dr_mp3 behind IAudioDecoder.
// Keeps drmp3 heap-allocated and out of public headers (safe for future FreeRTOS task stacks).
class Mp3Decoder final : public platform::IAudioDecoder {
public:
    static constexpr uint8_t kOutputChannels = 2U;

    Mp3Decoder();
    ~Mp3Decoder() override;

    Mp3Decoder(const Mp3Decoder&) = delete;
    Mp3Decoder& operator=(const Mp3Decoder&) = delete;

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

    std::size_t ReadMonoAsStereo(int16_t* out_interleaved_pcm, std::size_t max_frames);

    std::unique_ptr<Impl> impl_;
    std::vector<int16_t> mono_scratch_;
};

}  // namespace player::core
