#include "application/music/Mp3Decoder.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <vector>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define DR_MP3_NO_STDIO
#ifdef ESP_PLATFORM
#define DRMP3_DATA_CHUNK_SIZE 4096
#else
#define DRMP3_DATA_CHUNK_SIZE 16384
#endif
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace player::core {
namespace {

constexpr std::size_t kDurationProbeBytes = 4096U;
constexpr std::size_t kMonoChunkFrames = 512U;

int LookupMpegBitrateKbps(int version_id, int layer_id, int bitrate_idx) {
    static constexpr std::array<int, 16> kM1L1 = {
        0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448, 0};
    static constexpr std::array<int, 16> kM1L2 = {
        0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 0};
    static constexpr std::array<int, 16> kM1L3 = {
        0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
    static constexpr std::array<int, 16> kM2L1 = {
        0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256, 0};
    static constexpr std::array<int, 16> kM2L23 = {
        0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};

    if (bitrate_idx <= 0 || bitrate_idx >= 15) {
        return 0;
    }
    if (version_id != 3) {
        return (layer_id == 3) ? kM2L1[bitrate_idx] : kM2L23[bitrate_idx];
    }
    if (layer_id == 3) return kM1L1[bitrate_idx];
    if (layer_id == 2) return kM1L2[bitrate_idx];
    return kM1L3[bitrate_idx];
}

uint64_t EstimateDurationMsFromFirstFrame(platform::IByteStream& stream, uint64_t audio_start,
                                           uint64_t stream_len) {
    if (stream_len <= audio_start + 4ULL) {
        return 0ULL;
    }
    const uint64_t saved_pos = stream.Tell();
    uint64_t moved = 0;
    if (stream.Seek(static_cast<int64_t>(audio_start), platform::SeekOrigin::Set, moved) !=
        platform::StorageError::Ok) {
        return 0ULL;
    }

    std::vector<uint8_t> probe(kDurationProbeBytes);
    std::size_t got = 0;
    const platform::StorageError err = stream.Read(probe.data(), probe.size(), got);
    stream.Seek(static_cast<int64_t>(saved_pos), platform::SeekOrigin::Set, moved);
    if (err != platform::StorageError::Ok || got < 4U) {
        return 0ULL;
    }

    const uint64_t audio_bytes = stream_len - audio_start;
    for (std::size_t i = 0; i + 4U <= got; ++i) {
        if (probe[i] != 0xFFU || (probe[i + 1] & 0xE0U) != 0xE0U) {
            continue;
        }
        const int version_id = (probe[i + 1] >> 3U) & 0x03;
        const int layer_id = (probe[i + 1] >> 1U) & 0x03;
        const int bitrate_idx = (probe[i + 2] >> 4U) & 0x0F;
        const int kbps = LookupMpegBitrateKbps(version_id, layer_id, bitrate_idx);
        if (version_id != 1 && layer_id != 0 && kbps > 0) {
            return (audio_bytes * 8000ULL) / (static_cast<uint64_t>(kbps) * 1000ULL);
        }
    }
    return 0ULL;
}

}  // namespace

struct Mp3Decoder::Impl {
    drmp3 mp3{};
    platform::IByteStream* stream = nullptr;
    platform::StorageError last_error = platform::StorageError::Ok;
    uint32_t sample_rate_hz = 0U;
    uint8_t source_channels = 0U;
    uint64_t duration_ms = 0ULL;
    bool initialized = false;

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

    static drmp3_bool32 OnSeek(void* user_data, int offset, drmp3_seek_origin origin) {
        auto* self = static_cast<Impl*>(user_data);
        if (self == nullptr || self->stream == nullptr) {
            return DRMP3_FALSE;
        }
        platform::SeekOrigin mapped = platform::SeekOrigin::Set;
        if (origin == DRMP3_SEEK_CUR) {
            mapped = platform::SeekOrigin::Current;
        } else if (origin == DRMP3_SEEK_END) {
            mapped = platform::SeekOrigin::End;
        }
        uint64_t new_pos = 0ULL;
        const platform::StorageError err =
            self->stream->Seek(static_cast<int64_t>(offset), mapped, new_pos);
        if (err != platform::StorageError::Ok) {
            self->last_error = err;
            return DRMP3_FALSE;
        }
        return DRMP3_TRUE;
    }

    static drmp3_bool32 OnTell(void* user_data, drmp3_int64* cursor) {
        auto* self = static_cast<Impl*>(user_data);
        if (self == nullptr || self->stream == nullptr || cursor == nullptr) {
            return DRMP3_FALSE;
        }
        *cursor = static_cast<drmp3_int64>(self->stream->Tell());
        return DRMP3_TRUE;
    }
};

Mp3Decoder::Mp3Decoder() : impl_(std::make_unique<Impl>()) {}

Mp3Decoder::~Mp3Decoder() {
    Close();
}

bool Mp3Decoder::Open(platform::IByteStream& stream) {
    Close();
    if (stream.Size() == 0ULL) {
        return false;
    }

    impl_->stream = &stream;
    impl_->last_error = platform::StorageError::Ok;
    if (!drmp3_init(&impl_->mp3, &Impl::OnRead, &Impl::OnSeek, &Impl::OnTell, nullptr, impl_.get(),
                    nullptr)) {
        impl_->stream = nullptr;
        return false;
    }

    if (impl_->mp3.sampleRate == 0U || impl_->mp3.channels == 0U || impl_->mp3.channels > 2U) {
        drmp3_uninit(&impl_->mp3);
        impl_->stream = nullptr;
        return false;
    }

    impl_->initialized = true;
    impl_->sample_rate_hz = impl_->mp3.sampleRate;
    impl_->source_channels = static_cast<uint8_t>(impl_->mp3.channels);

    // Avoid drmp3_get_pcm_frame_count() linear full-file scan.
    if (impl_->mp3.totalPCMFrameCount != DRMP3_UINT64_MAX && impl_->mp3.totalPCMFrameCount > 0ULL) {
        impl_->duration_ms = (impl_->mp3.totalPCMFrameCount * 1000ULL) / impl_->sample_rate_hz;
    } else {
        const uint64_t end =
            (impl_->mp3.streamLength > 0ULL && impl_->mp3.streamLength <= stream.Size())
                ? impl_->mp3.streamLength
                : stream.Size();
        impl_->duration_ms =
            EstimateDurationMsFromFirstFrame(stream, impl_->mp3.streamStartOffset, end);
    }

    if (impl_->source_channels == 1U) {
        mono_scratch_.resize(kMonoChunkFrames);
    }
    return true;
}

std::size_t Mp3Decoder::ReadMonoAsStereo(int16_t* out_interleaved_pcm, std::size_t max_frames) {
    std::size_t total_frames = 0U;
    while (total_frames < max_frames) {
        const std::size_t batch = std::min(max_frames - total_frames, mono_scratch_.size());
        const drmp3_uint64 got =
            drmp3_read_pcm_frames_s16(&impl_->mp3, static_cast<drmp3_uint64>(batch),
                                      mono_scratch_.data());
        if (got == 0ULL) {
            break;
        }
        int16_t* dst = out_interleaved_pcm + (total_frames * kOutputChannels);
        for (std::size_t i = 0; i < static_cast<std::size_t>(got); ++i) {
            dst[i * 2U] = mono_scratch_[i];
            dst[i * 2U + 1U] = mono_scratch_[i];
        }
        total_frames += static_cast<std::size_t>(got);
    }
    return total_frames;
}

std::size_t Mp3Decoder::ReadPcmFrames(int16_t* out_interleaved_pcm, std::size_t max_frames) {
    if (!impl_->initialized || out_interleaved_pcm == nullptr || max_frames == 0U ||
        impl_->last_error != platform::StorageError::Ok) {
        return 0U;
    }
    if (impl_->source_channels == 1U) {
        return ReadMonoAsStereo(out_interleaved_pcm, max_frames);
    }
    return static_cast<std::size_t>(drmp3_read_pcm_frames_s16(
        &impl_->mp3, static_cast<drmp3_uint64>(max_frames), out_interleaved_pcm));
}

bool Mp3Decoder::SeekToMs(uint64_t position_ms) {
    if (!impl_->initialized || impl_->sample_rate_hz == 0U) {
        return false;
    }
    const uint64_t clamped_ms =
        (impl_->duration_ms > 0ULL) ? std::min(position_ms, impl_->duration_ms) : position_ms;
    const uint64_t target_frame = (clamped_ms * impl_->sample_rate_hz) / 1000ULL;
    return drmp3_seek_to_pcm_frame(&impl_->mp3, target_frame) == DRMP3_TRUE;
}

platform::AudioFormat Mp3Decoder::GetFormat() const {
    if (!impl_->initialized) {
        return platform::AudioFormat{};
    }
    return platform::AudioFormat{impl_->sample_rate_hz, kOutputChannels};
}

uint64_t Mp3Decoder::GetPositionMs() const {
    if (!impl_->initialized || impl_->sample_rate_hz == 0U) {
        return 0ULL;
    }
    return (impl_->mp3.currentPCMFrame * 1000ULL) / impl_->sample_rate_hz;
}

uint64_t Mp3Decoder::GetDurationMs() const {
    return impl_->duration_ms;
}

platform::StorageError Mp3Decoder::LastStreamError() const {
    return impl_->last_error;
}

void Mp3Decoder::Close() {
    if (impl_->initialized) {
        drmp3_uninit(&impl_->mp3);
        impl_->initialized = false;
    }
    impl_->stream = nullptr;
    impl_->last_error = platform::StorageError::Ok;
    impl_->sample_rate_hz = 0U;
    impl_->source_channels = 0U;
    impl_->duration_ms = 0ULL;
}

}  // namespace player::core
