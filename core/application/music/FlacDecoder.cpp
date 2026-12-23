#include "application/music/FlacDecoder.hpp"

#include <algorithm>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define DR_FLAC_NO_STDIO
#define DR_FLAC_IMPLEMENTATION
#include "dr_flac.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace player::core {
namespace {

constexpr std::size_t kScratchFrames = 512U;

}  // namespace

struct FlacDecoder::Impl {
    drflac* flac = nullptr;
    platform::IByteStream* stream = nullptr;
    platform::StorageError last_error = platform::StorageError::Ok;
    uint32_t sample_rate_hz = 0U;
    uint8_t source_channels = 0U;
    uint64_t total_frames = 0ULL;
    uint64_t current_frame = 0ULL;
    uint64_t duration_ms = 0ULL;

    static size_t OnRead(void* user_data, void* buffer_out, size_t bytes_to_read) {
        auto* self = static_cast<Impl*>(user_data);
        if (self == nullptr || self->stream == nullptr || bytes_to_read == 0U) {
            return 0U;
        }
        std::size_t got = 0U;
        const platform::StorageError err =
            self->stream->Read(static_cast<uint8_t*>(buffer_out), bytes_to_read, got);
        if (err != platform::StorageError::Ok) {
            self->last_error = err;
            return 0U;
        }
        return got;
    }

    static drflac_bool32 OnSeek(void* user_data, int offset, drflac_seek_origin origin) {
        auto* self = static_cast<Impl*>(user_data);
        if (self == nullptr || self->stream == nullptr) {
            return DRFLAC_FALSE;
        }
        platform::SeekOrigin mapped = platform::SeekOrigin::Set;
        if (origin == DRFLAC_SEEK_CUR) {
            mapped = platform::SeekOrigin::Current;
        } else if (origin == DRFLAC_SEEK_END) {
            mapped = platform::SeekOrigin::End;
        }
        uint64_t new_pos = 0ULL;
        const platform::StorageError err = self->stream->Seek(offset, mapped, new_pos);
        if (err != platform::StorageError::Ok) {
            self->last_error = err;
            return DRFLAC_FALSE;
        }
        return DRFLAC_TRUE;
    }

    static drflac_bool32 OnTell(void* user_data, drflac_int64* cursor) {
        auto* self = static_cast<Impl*>(user_data);
        if (self == nullptr || self->stream == nullptr || cursor == nullptr) {
            return DRFLAC_FALSE;
        }
        *cursor = static_cast<drflac_int64>(self->stream->Tell());
        return DRFLAC_TRUE;
    }
};

FlacDecoder::FlacDecoder() : impl_(std::make_unique<Impl>()) {}

FlacDecoder::~FlacDecoder() {
    Close();
}

bool FlacDecoder::Open(platform::IByteStream& stream) {
    Close();
    uint64_t pos = 0ULL;
    if (stream.Seek(0, platform::SeekOrigin::Set, pos) != platform::StorageError::Ok) {
        impl_->last_error = platform::StorageError::IoError;
        return false;
    }
    impl_->stream = &stream;
    impl_->last_error = platform::StorageError::Ok;
    impl_->flac = drflac_open(&Impl::OnRead, &Impl::OnSeek, &Impl::OnTell, impl_.get(), nullptr);
    if (impl_->flac == nullptr) {
        impl_->stream = nullptr;
        return false;
    }
    if (impl_->flac->sampleRate == 0U || impl_->flac->channels == 0U) {
        Close();
        return false;
    }
    impl_->sample_rate_hz = impl_->flac->sampleRate;
    impl_->source_channels = static_cast<uint8_t>(std::min<uint32_t>(impl_->flac->channels, 8U));
    impl_->total_frames = impl_->flac->totalPCMFrameCount;
    impl_->current_frame = 0ULL;
    impl_->duration_ms =
        (impl_->total_frames > 0ULL)
            ? ((impl_->total_frames * 1000ULL) / static_cast<uint64_t>(impl_->sample_rate_hz))
            : 0ULL;
    if (impl_->source_channels != kOutputChannels) {
        scratch_.resize(kScratchFrames * impl_->source_channels);
    }
    return true;
}

std::size_t FlacDecoder::ReadPcmFrames(int16_t* out_interleaved_pcm, std::size_t max_frames) {
    if (impl_->flac == nullptr || out_interleaved_pcm == nullptr || max_frames == 0U) {
        return 0U;
    }
    if (impl_->source_channels == kOutputChannels) {
        const drflac_uint64 got =
            drflac_read_pcm_frames_s16(impl_->flac, max_frames, out_interleaved_pcm);
        impl_->current_frame += got;
        return static_cast<std::size_t>(got);
    }
    const std::size_t ch = impl_->source_channels;
    if (scratch_.size() < kScratchFrames * ch) {
        scratch_.resize(kScratchFrames * ch);
    }
    std::size_t produced = 0U;
    while (produced < max_frames) {
        const std::size_t want = std::min(kScratchFrames, max_frames - produced);
        const drflac_uint64 got = drflac_read_pcm_frames_s16(impl_->flac, want, scratch_.data());
        if (got == 0ULL) {
            break;
        }
        int16_t* dst = out_interleaved_pcm + produced * kOutputChannels;
        for (drflac_uint64 i = 0U; i < got; ++i) {
            const int16_t left = scratch_[static_cast<std::size_t>(i) * ch];
            const int16_t right = (ch >= 2U) ? scratch_[static_cast<std::size_t>(i) * ch + 1U] : left;
            dst[i * 2U] = left;
            dst[i * 2U + 1U] = right;
        }
        produced += static_cast<std::size_t>(got);
        impl_->current_frame += got;
        if (got < want) {
            break;
        }
    }
    return produced;
}

bool FlacDecoder::SeekToMs(uint64_t position_ms) {
    if (impl_->flac == nullptr || impl_->sample_rate_hz == 0U) {
        return false;
    }
    uint64_t target_frame = (position_ms * static_cast<uint64_t>(impl_->sample_rate_hz)) / 1000ULL;
    if (impl_->total_frames > 0ULL) {
        target_frame = std::min(target_frame, impl_->total_frames);
    }
    if (!drflac_seek_to_pcm_frame(impl_->flac, target_frame)) {
        return false;
    }
    impl_->current_frame = target_frame;
    return true;
}

platform::AudioFormat FlacDecoder::GetFormat() const {
    if (impl_->flac == nullptr) {
        return platform::AudioFormat{};
    }
    return platform::AudioFormat{impl_->sample_rate_hz, kOutputChannels};
}

uint64_t FlacDecoder::GetPositionMs() const {
    if (impl_->flac == nullptr || impl_->sample_rate_hz == 0U) {
        return 0ULL;
    }
    return (impl_->current_frame * 1000ULL) / static_cast<uint64_t>(impl_->sample_rate_hz);
}

uint64_t FlacDecoder::GetDurationMs() const {
    return impl_->duration_ms;
}

platform::StorageError FlacDecoder::LastStreamError() const {
    return impl_->last_error;
}

void FlacDecoder::Close() {
    if (impl_->flac != nullptr) {
        drflac_close(impl_->flac);
        impl_->flac = nullptr;
    }
    impl_->stream = nullptr;
    impl_->sample_rate_hz = 0U;
    impl_->source_channels = 0U;
    impl_->total_frames = 0ULL;
    impl_->current_frame = 0ULL;
    impl_->duration_ms = 0ULL;
}

}  // namespace player::core
