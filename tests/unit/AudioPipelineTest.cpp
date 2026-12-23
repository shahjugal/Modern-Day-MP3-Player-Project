#include "WindowsAudio.hpp"
#include "application/music/FlacDecoder.hpp"
#include "application/music/FlacParser.hpp"
#include "application/music/Mp3Decoder.hpp"
#include "application/music/MultiCodecDecoder.hpp"
#include "platform/IByteStream.hpp"
#include "platform/SpscRingBuffer.hpp"

#include <SDL.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <vector>

namespace player {
namespace {

using platform::SeekOrigin;
using platform::SpscRingBuffer;
using platform::StorageError;

class MemoryByteStream final : public platform::IByteStream {
public:
    explicit MemoryByteStream(std::vector<uint8_t> bytes) : bytes_(std::move(bytes)) {}

    bool fail_unmounted = false;

    StorageError Read(uint8_t* out, std::size_t max_bytes, std::size_t& out_read) override {
        out_read = 0U;
        if (fail_unmounted) {
            return StorageError::NotPresent;
        }
        if (out == nullptr || max_bytes == 0U || pos_ >= bytes_.size()) {
            return StorageError::Ok;
        }
        const std::size_t count =
            static_cast<std::size_t>(std::min<uint64_t>(bytes_.size() - pos_, max_bytes));
        std::copy_n(bytes_.data() + pos_, count, out);
        pos_ += count;
        out_read = count;
        return StorageError::Ok;
    }

    StorageError Seek(int64_t offset, SeekOrigin origin, uint64_t& out_pos) override {
        if (fail_unmounted) {
            return StorageError::NotPresent;
        }
        int64_t base = 0;
        if (origin == SeekOrigin::Current) base = static_cast<int64_t>(pos_);
        if (origin == SeekOrigin::End) base = static_cast<int64_t>(bytes_.size());
        const int64_t target = base + offset;
        if (target < 0 || static_cast<uint64_t>(target) > bytes_.size()) {
            return StorageError::InvalidPath;
        }
        pos_ = static_cast<uint64_t>(target);
        out_pos = pos_;
        return StorageError::Ok;
    }

    uint64_t Tell() const override { return pos_; }
    uint64_t Size() const override { return bytes_.size(); }

private:
    std::vector<uint8_t> bytes_;
    uint64_t pos_ = 0U;
};

std::vector<uint8_t> LoadFixture(const char* filename) {
    const std::string path = std::string(PLAYER_FIXTURES_DIR) + "/" + filename;
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        return {};
    }
    const std::streamsize size = in.tellg();
    if (size <= 0) {
        return {};
    }
    in.seekg(0, std::ios::beg);
    std::vector<uint8_t> buf(static_cast<std::size_t>(size));
    in.read(reinterpret_cast<char*>(buf.data()), size);
    return buf;
}

TEST(AudioPipelineTest, RingBufferHandlesWrapAroundPartialAndReset) {
    SpscRingBuffer<int16_t> ring(8);
    EXPECT_TRUE(ring.Empty());
    EXPECT_EQ(ring.Writable(), 8u);

    const std::vector<int16_t> a{1, 2, 3, 4, 5, 6};
    EXPECT_EQ(ring.Write(a.data(), a.size()), 6u);
    EXPECT_EQ(ring.Readable(), 6u);
    EXPECT_EQ(ring.Writable(), 2u);

    // Partial write hits capacity limit cleanly.
    const std::vector<int16_t> b{7, 8, 9, 10};
    EXPECT_EQ(ring.Write(b.data(), b.size()), 2u);
    EXPECT_EQ(ring.Writable(), 0u);

    // Read 5 elements, freeing space so next write wraps around buffer end.
    std::vector<int16_t> out(5, 0);
    EXPECT_EQ(ring.Read(out.data(), out.size()), 5u);
    EXPECT_EQ(out, (std::vector<int16_t>{1, 2, 3, 4, 5}));

    const std::vector<int16_t> c{11, 12, 13, 14};
    EXPECT_EQ(ring.Write(c.data(), c.size()), 4u);
    EXPECT_EQ(ring.Readable(), 7u);

    std::vector<int16_t> rest(10, 0);
    EXPECT_EQ(ring.Read(rest.data(), rest.size()), 7u);
    rest.resize(7);
    EXPECT_EQ(rest, (std::vector<int16_t>{6, 7, 8, 11, 12, 13, 14}));
    EXPECT_TRUE(ring.Empty());

    ring.Write(a.data(), 4);
    ring.Reset();
    EXPECT_TRUE(ring.Empty());
    EXPECT_EQ(ring.Writable(), 8u);
}

TEST(AudioPipelineTest, Mp3DecoderRejectsEmptyGarbageAndTruncatedStreams) {
    core::Mp3Decoder decoder;

    MemoryByteStream empty({});
    EXPECT_FALSE(decoder.Open(empty));

    MemoryByteStream garbage(std::vector<uint8_t>(256, 0x3C));
    EXPECT_FALSE(decoder.Open(garbage));

    MemoryByteStream truncated(std::vector<uint8_t>{'I', 'D', '3', 3, 0, 0, 0, 0, 0, 20});
    EXPECT_FALSE(decoder.Open(truncated));
    EXPECT_EQ(decoder.GetFormat().sample_rate_hz, 0u);
}

TEST(AudioPipelineTest, Mp3DecoderDecodesFixtureSeeksAndReportsUnmount) {
    const std::vector<uint8_t> mp3_bytes = LoadFixture("test_tone.mp3");
    if (mp3_bytes.empty()) {
        GTEST_SKIP() << "test_tone.mp3 fixture not present";
    }

    MemoryByteStream stream(mp3_bytes);
    core::Mp3Decoder decoder;
    ASSERT_TRUE(decoder.Open(stream));
    EXPECT_EQ(decoder.GetFormat().sample_rate_hz, 44100u);
    EXPECT_EQ(decoder.GetFormat().channels, 2u);
    EXPECT_GT(decoder.GetDurationMs(), 500u);

    std::vector<int16_t> pcm(4096 * 2, 0);
    const std::size_t frames = decoder.ReadPcmFrames(pcm.data(), 4096);
    ASSERT_GT(frames, 0u);

    int32_t peak = 0;
    for (std::size_t i = 0; i < frames * 2U; ++i) {
        peak = std::max(peak, std::abs(static_cast<int32_t>(pcm[i])));
    }
    EXPECT_GT(peak, 100);
    EXPECT_GT(decoder.GetPositionMs(), 0u);

    ASSERT_TRUE(decoder.SeekToMs(500));
    EXPECT_NEAR(static_cast<double>(decoder.GetPositionMs()), 500.0, 120.0);

    // Simulate SD removal mid-stream: once dr_mp3 exhausts its internal read-ahead chunk,
    // streaming fails cleanly with NotPresent rather than returning silent EOF.
    stream.fail_unmounted = true;
    std::size_t after_unmount = 0;
    for (int i = 0; i < 64; ++i) {
        after_unmount = decoder.ReadPcmFrames(pcm.data(), 4096);
        if (after_unmount == 0u) {
            break;
        }
    }
    EXPECT_EQ(after_unmount, 0u);
    EXPECT_EQ(decoder.LastStreamError(), StorageError::NotPresent);
    decoder.Close();
}

TEST(AudioPipelineTest, WindowsAudioVolumeMuteAndDummyDeviceLifecycle) {
#ifdef _WIN32
    _putenv_s("SDL_AUDIODRIVER", "dummy");
#else
    setenv("SDL_AUDIODRIVER", "dummy", 1);
#endif
    platform::WindowsAudio audio(1024);
    audio.SetVolume(150);
    EXPECT_EQ(audio.Volume(), 100u);
    audio.SetVolume(42);
    EXPECT_EQ(audio.Volume(), 42u);
    audio.SetMuted(true);
    EXPECT_TRUE(audio.IsMuted());
    audio.SetMuted(false);
    EXPECT_FALSE(audio.IsMuted());

    EXPECT_FALSE(audio.Configure(0, 2));
    EXPECT_FALSE(audio.Configure(44100, 3));

    ASSERT_TRUE(audio.Configure(44100, 2));
    EXPECT_TRUE(audio.IsOpen());
    std::vector<int16_t> samples(256, 1000);
    EXPECT_EQ(audio.WriteSamples(samples.data(), samples.size()), 256u);
    EXPECT_EQ(audio.GetWritableSamples(), 1024u - 256u);

    audio.Start();
    audio.Pause();
    audio.Resume();
    audio.Stop();
    EXPECT_EQ(audio.GetWritableSamples(), 1024u);
    audio.Close();
    EXPECT_FALSE(audio.IsOpen());
}

TEST(AudioPipelineTest, WindowsAudioKeyClicksOpenDeviceAndSurvivePauseStop) {
#ifdef _WIN32
    _putenv_s("SDL_AUDIODRIVER", "dummy");
#else
    setenv("SDL_AUDIODRIVER", "dummy", 1);
#endif
    platform::WindowsAudio audio(1024);
    EXPECT_FALSE(audio.IsOpen());
    audio.PlayKeyClick(1U);
    EXPECT_TRUE(audio.IsOpen());
    EXPECT_TRUE(audio.IsSfxEnabled());
    EXPECT_EQ(audio.SampleRateHz(), platform::WindowsAudio::kDefaultSfxSampleRateHz);

    audio.Start();
    audio.Pause();
    EXPECT_TRUE(audio.IsOpen());
    audio.Stop();
    EXPECT_TRUE(audio.IsOpen());
    audio.SetSfxEnabled(false);
    EXPECT_FALSE(audio.IsSfxEnabled());
    audio.Close();
    EXPECT_FALSE(audio.IsOpen());
}

TEST(AudioPipelineTest, WindowsAudioKeyClicksObeyMasterVolumeAndMute) {
#ifdef _WIN32
    _putenv_s("SDL_AUDIODRIVER", "dummy");
#else
    setenv("SDL_AUDIODRIVER", "dummy", 1);
#endif
    auto peakFor = [](uint8_t vol, bool muted) -> int32_t {
        platform::WindowsAudio audio(1024);
        audio.SetVolume(vol);
        audio.SetMuted(muted);
        audio.PlayKeyClick(2U);
        std::vector<int16_t> buf(512, 0);
        audio.RenderMixedSamplesForTest(buf.data(), buf.size());
        int32_t peak = 0;
        for (int16_t s : buf) {
            peak = std::max(peak, static_cast<int32_t>(std::abs(static_cast<int>(s))));
        }
        audio.Close();
        return peak;
    };
    EXPECT_EQ(peakFor(0U, false), 0);
    EXPECT_EQ(peakFor(100U, true), 0);
    const int32_t quiet = peakFor(25U, false);
    const int32_t full = peakFor(100U, false);
    EXPECT_GT(quiet, 0);
    EXPECT_GT(full, quiet);
}

TEST(AudioPipelineTest, WindowsAudioFourVoiceSfxMixerDuckingAndStereoMath) {
#ifdef _WIN32
    _putenv_s("SDL_AUDIODRIVER", "dummy");
#else
    setenv("SDL_AUDIODRIVER", "dummy", 1);
#endif
    auto runScenario = [](uint32_t sr, uint8_t ch) {
        platform::WindowsAudio audio(sr * ch);
        audio.SetVolume(100U);
        ASSERT_TRUE(audio.Configure(sr, ch));
        audio.Start();

        // Fill steady DC music bed and warm up volume ramp to unity.
        std::vector<int16_t> bed(sr * ch / 2U, 10000);
        audio.WriteSamples(bed.data(), bed.size());
        std::vector<int16_t> warmup(2048U * ch, 0);
        audio.RenderMixedSamplesForTest(warmup.data(), warmup.size());

        // Trigger None (must not crash or open extra state), then 4 concurrent voices.
        audio.PlaySfx(platform::SfxKind::None);
        audio.PlaySfx(platform::SfxKind::ChimeComplete);
        audio.PlaySfx(platform::SfxKind::BeepDouble);
        audio.PlaySfx(platform::SfxKind::BeepShort);
        audio.PlaySfx(platform::SfxKind::KeyClickSubtle);
        EXPECT_TRUE(audio.IsSfxEnabled());

        // Extra clicks when full must NOT steal the active chime.
        audio.PlaySfx(platform::SfxKind::KeyClickLoud);

        // Render first 50 ms: verify ducking dips music bed and stereo matches left/right.
        const std::size_t chunk_frames = sr / 20U;
        std::vector<int16_t> mixed(chunk_frames * ch, 0);
        audio.RenderMixedSamplesForTest(mixed.data(), mixed.size());
        int64_t avg_abs = 0;
        for (int16_t s : mixed) {
            avg_abs += std::abs(static_cast<int>(s));
        }
        EXPECT_GT(avg_abs, 0);
        if (ch == 2U) {
            // Stereo chime + constant bed keeps L and R equal on every frame.
            for (std::size_t f = 0; f < chunk_frames; ++f) {
                EXPECT_EQ(mixed[f * 2U], mixed[f * 2U + 1U]);
            }
        }

        // Render past chime (320 ms) in realistic 512-frame SDL chunks while music is paused,
        // confirming chime completes cleanly at 280 ms and duck gain recovers back to unity.
        audio.Pause();
        std::vector<int16_t> tail(512U * ch, 0);
        const std::size_t chime_chunks = ((sr * 320U) / 1000U) / 512U + 1U;
        for (std::size_t i = 0; i < chime_chunks; ++i) {
            audio.RenderMixedSamplesForTest(tail.data(), tail.size());
        }
        // Confirm one full post-chime chunk is exact silence.
        audio.RenderMixedSamplesForTest(tail.data(), tail.size());
        int32_t end_peak = 0;
        for (int16_t s : tail) {
            end_peak = std::max(end_peak, static_cast<int32_t>(std::abs(static_cast<int>(s))));
        }
        EXPECT_EQ(end_peak, 0);

        // Allow ~140 ms of paused recovery chunks for duck_gain_q15_ to ramp smoothly to 32767.
        const std::size_t recover_chunks = ((sr * 140U) / 1000U) / 512U + 1U;
        for (std::size_t i = 0; i < recover_chunks; ++i) {
            audio.RenderMixedSamplesForTest(tail.data(), tail.size());
        }

        // Verify pure music bed after recovery reaches exact unity gain (zero stuck ducking).
        std::vector<int16_t> recover_bed(1024U * ch, 10000);
        audio.ClearBuffer();
        audio.WriteSamples(recover_bed.data(), recover_bed.size());
        audio.Start();
        std::vector<int16_t> out_bed(512U * ch, 0);
        audio.RenderMixedSamplesForTest(out_bed.data(), out_bed.size());
        const int32_t unity_sample = (10000 * 32767) >> 15;
        EXPECT_EQ(out_bed.back(), unity_sample);

        // Verify ducking actually attenuated a flat bed during ChimeComplete.
        audio.ClearBuffer();
        std::vector<int16_t> duck_bed((sr / 5U) * ch, 10000);
        audio.WriteSamples(duck_bed.data(), duck_bed.size());
        audio.PlaySfx(platform::SfxKind::ChimeComplete);
        std::vector<int16_t> ducked(2048U * ch, 0);
        audio.RenderMixedSamplesForTest(ducked.data(), ducked.size());
        int64_t sum = 0;
        for (std::size_t f = 1024U; f < 2048U; ++f) {
            sum += ducked[f * ch];
        }
        const double mean = static_cast<double>(sum) / 1024.0;
        EXPECT_LT(mean, 9500.0);  // Triangle chime averages 0; mean reflects ducked ~7000 bed.

        // SetSfxEnabled(false) clears active chime and resets ducking cleanly.
        audio.Pause();
        audio.SetSfxEnabled(false);
        std::vector<int16_t> after_disable(512U * ch, 0);
        audio.RenderMixedSamplesForTest(after_disable.data(), after_disable.size());
        for (int16_t s : after_disable) {
            EXPECT_EQ(s, 0);
        }

        // Mute / 0% outputs exact zero even with active chime.
        audio.SetMuted(true);
        audio.PlaySfx(platform::SfxKind::ChimeComplete);
        std::vector<int16_t> muted_buf(512U * ch, 0);
        audio.RenderMixedSamplesForTest(muted_buf.data(), muted_buf.size());
        for (int16_t s : muted_buf) {
            EXPECT_EQ(s, 0);
        }
        audio.Close();
    };
    runScenario(44100U, 2U);
    runScenario(48000U, 2U);
}

namespace {

void PushBe24(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 16U) & 0xFFU));
    out.push_back(static_cast<uint8_t>((v >> 8U) & 0xFFU));
    out.push_back(static_cast<uint8_t>(v & 0xFFU));
}

void PushBe32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24U) & 0xFFU));
    out.push_back(static_cast<uint8_t>((v >> 16U) & 0xFFU));
    out.push_back(static_cast<uint8_t>((v >> 8U) & 0xFFU));
    out.push_back(static_cast<uint8_t>(v & 0xFFU));
}

void PushLe32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xFFU));
    out.push_back(static_cast<uint8_t>((v >> 8U) & 0xFFU));
    out.push_back(static_cast<uint8_t>((v >> 16U) & 0xFFU));
    out.push_back(static_cast<uint8_t>((v >> 24U) & 0xFFU));
}

void PushBlock(std::vector<uint8_t>& flac, uint8_t type, bool last,
               const std::vector<uint8_t>& body) {
    flac.push_back(static_cast<uint8_t>((last ? 0x80U : 0x00U) | (type & 0x7FU)));
    PushBe24(flac, static_cast<uint32_t>(body.size()));
    flac.insert(flac.end(), body.begin(), body.end());
}

class SingleFileSd final : public platform::IRemovableStorage {
public:
    std::vector<uint8_t> data;
    std::string path;

    StorageError ReadFile(const std::string& p, std::vector<uint8_t>& out,
                          std::size_t maxBytes) const override {
        if (p != path) return StorageError::NotFound;
        if (data.size() > maxBytes) return StorageError::TooLarge;
        out = data;
        return StorageError::Ok;
    }
    StorageError ReadFileRange(const std::string& p, uint64_t off, std::vector<uint8_t>& out,
                               std::size_t maxBytes) const override {
        out.clear();
        if (p != path) return StorageError::NotFound;
        if (off >= data.size()) return StorageError::Ok;
        const std::size_t n = std::min<std::size_t>(maxBytes, data.size() - static_cast<std::size_t>(off));
        out.assign(data.begin() + static_cast<std::ptrdiff_t>(off),
                   data.begin() + static_cast<std::ptrdiff_t>(off + n));
        return StorageError::Ok;
    }
    StorageError OpenReadStream(const std::string&,
                                std::unique_ptr<platform::IByteStream>& out) const override {
        out.reset();
        return StorageError::IoError;
    }
    StorageError WriteFileAtomic(const std::string&, const std::vector<uint8_t>&) override {
        return StorageError::ReadOnly;
    }
    bool Exists(const std::string& p) const override { return p == path; }
    StorageError RemoveFile(const std::string&) override { return StorageError::ReadOnly; }
    StorageError ListDirectory(const std::string&, std::vector<platform::StorageEntry>&) const override {
        return StorageError::NotFound;
    }
    StorageError EnsureDirectory(const std::string&) override { return StorageError::ReadOnly; }
    platform::StorageInfo GetInfo() const override { return {true, true, false, 1024, 0}; }
};

}  // namespace

TEST(AudioPipelineTest, FlacParserExtractsStreamInfoVorbisAndEmbeddedPicture) {
    std::vector<uint8_t> flac{'f', 'L', 'a', 'C'};

    // STREAMINFO: 44100 Hz, 2ch, 16-bit, 88200 samples (2000 ms).
    std::vector<uint8_t> si(34, 0);
    si[10] = static_cast<uint8_t>(44100U >> 12U);
    si[11] = static_cast<uint8_t>((44100U >> 4U) & 0xFFU);
    si[12] = static_cast<uint8_t>(((44100U & 0x0FU) << 4U) | (1U << 1U) | 0U);
    si[13] = static_cast<uint8_t>(15U << 4U);  // 16 bps
    si[15] = static_cast<uint8_t>((88200U >> 16U) & 0xFFU);
    si[16] = static_cast<uint8_t>((88200U >> 8U) & 0xFFU);
    si[17] = static_cast<uint8_t>(88200U & 0xFFU);
    PushBlock(flac, 0U, false, si);

    // VORBIS_COMMENT (LE lengths).
    std::vector<uint8_t> vc;
    const std::string vendor = "libFLAC";
    PushLe32(vc, static_cast<uint32_t>(vendor.size()));
    vc.insert(vc.end(), vendor.begin(), vendor.end());
    const std::vector<std::string> tags{
        "TITLE=Lossless Track", "ARTIST=Glass Animals", "ALBUM=Dreamland",
        "GENRE=Indie",          "TRACKNUMBER=4/16",     "DATE=2020-08-07",
    };
    PushLe32(vc, static_cast<uint32_t>(tags.size()));
    for (const std::string& kv : tags) {
        PushLe32(vc, static_cast<uint32_t>(kv.size()));
        vc.insert(vc.end(), kv.begin(), kv.end());
    }
    PushBlock(flac, 4U, false, vc);

    // PICTURE (type 3 front cover, JPEG payload).
    std::vector<uint8_t> pic;
    PushBe32(pic, 3U);
    const std::string mime = "image/jpeg";
    PushBe32(pic, static_cast<uint32_t>(mime.size()));
    pic.insert(pic.end(), mime.begin(), mime.end());
    PushBe32(pic, 0U);  // empty description
    PushBe32(pic, 300U);
    PushBe32(pic, 300U);
    PushBe32(pic, 24U);
    PushBe32(pic, 0U);
    const std::vector<uint8_t> img{0xFF, 0xD8, 0xFF, 0xE0, 0x01, 0x02};
    PushBe32(pic, static_cast<uint32_t>(img.size()));
    pic.insert(pic.end(), img.begin(), img.end());
    PushBlock(flac, 6U, true, pic);

    SingleFileSd sd;
    sd.path = "Music/lossless.flac";
    sd.data = flac;

    core::ParsedTrackTags parsed;
    ASSERT_TRUE(core::FlacParser::ParseFile(sd, sd.path, sd.data.size(), parsed));
    EXPECT_EQ(parsed.title, "Lossless Track");
    EXPECT_EQ(parsed.artist, "Glass Animals");
    EXPECT_EQ(parsed.album, "Dreamland");
    EXPECT_EQ(parsed.genre, "Indie");
    EXPECT_EQ(parsed.track_number, 4U);
    EXPECT_EQ(parsed.year, 2020U);
    EXPECT_EQ(parsed.duration_ms, 2000U);
    EXPECT_TRUE(parsed.has_embedded_art);
    EXPECT_EQ(parsed.embedded_art_size, img.size());

    std::vector<uint8_t> extracted;
    std::string outMime;
    ASSERT_TRUE(core::FlacParser::ReadEmbeddedArtwork(sd, sd.path, sd.data.size(), 1024U,
                                                      extracted, outMime));
    EXPECT_EQ(outMime, "image/jpeg");
    EXPECT_EQ(extracted, img);
}

TEST(AudioPipelineTest, FlacDecoderRejectsInvalidAndMultiCodecRoutesMp3) {
    core::FlacDecoder flacDec;
    std::vector<uint8_t> garbage{'N', 'O', 'P', 'E', 1, 2, 3, 4};
    MemoryByteStream badStream(garbage);
    EXPECT_FALSE(flacDec.Open(badStream));

    const std::string fixture = std::string(PLAYER_FIXTURES_DIR) + "/test_tone.mp3";
    std::ifstream file(fixture, std::ios::binary);
    ASSERT_TRUE(file.is_open());
    std::vector<uint8_t> mp3Bytes((std::istreambuf_iterator<char>(file)),
                                  std::istreambuf_iterator<char>());
    MemoryByteStream mp3Stream(mp3Bytes);
    core::MultiCodecDecoder router;
    ASSERT_TRUE(router.Open(mp3Stream));
    EXPECT_EQ(router.GetFormat().sample_rate_hz, 44100u);
    EXPECT_EQ(router.GetFormat().channels, 2u);
    std::vector<int16_t> pcm(1024 * 2, 0);
    EXPECT_GT(router.ReadPcmFrames(pcm.data(), 1024), 0u);
    router.Close();
}

}  // namespace
}  // namespace player
