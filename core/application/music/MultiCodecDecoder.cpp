#include "application/music/MultiCodecDecoder.hpp"

namespace player::core {

bool MultiCodecDecoder::Open(platform::IByteStream& stream) {
    Close();
    uint64_t pos = 0ULL;
    if (stream.Seek(0, platform::SeekOrigin::Set, pos) != platform::StorageError::Ok) {
        return false;
    }
    uint8_t magic[4]{};
    std::size_t got = 0U;
    const platform::StorageError rErr = stream.Read(magic, sizeof(magic), got);
    stream.Seek(0, platform::SeekOrigin::Set, pos);
    if (rErr != platform::StorageError::Ok) {
        return false;
    }
    const bool isFlac = (got == 4U && magic[0] == 'f' && magic[1] == 'L' &&
                         magic[2] == 'a' && magic[3] == 'C');
    platform::IAudioDecoder& chosen = isFlac ? static_cast<platform::IAudioDecoder&>(flac_)
                                             : static_cast<platform::IAudioDecoder&>(mp3_);
    if (!chosen.Open(stream)) {
        return false;
    }
    active_ = &chosen;
    return true;
}

std::size_t MultiCodecDecoder::ReadPcmFrames(int16_t* out_interleaved_pcm, std::size_t max_frames) {
    return (active_ != nullptr) ? active_->ReadPcmFrames(out_interleaved_pcm, max_frames) : 0U;
}

bool MultiCodecDecoder::SeekToMs(uint64_t position_ms) {
    return (active_ != nullptr) && active_->SeekToMs(position_ms);
}

platform::AudioFormat MultiCodecDecoder::GetFormat() const {
    return (active_ != nullptr) ? active_->GetFormat() : platform::AudioFormat{};
}

uint64_t MultiCodecDecoder::GetPositionMs() const {
    return (active_ != nullptr) ? active_->GetPositionMs() : 0ULL;
}

uint64_t MultiCodecDecoder::GetDurationMs() const {
    return (active_ != nullptr) ? active_->GetDurationMs() : 0ULL;
}

platform::StorageError MultiCodecDecoder::LastStreamError() const {
    return (active_ != nullptr) ? active_->LastStreamError() : platform::StorageError::Ok;
}

void MultiCodecDecoder::Close() {
    if (active_ != nullptr) {
        active_->Close();
        active_ = nullptr;
    }
}

}  // namespace player::core
