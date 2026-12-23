#include "WindowsAudio.hpp"
#include "application/music/Mp3Decoder.hpp"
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

}  // namespace
}  // namespace player
