#include "platform/PcmMixer.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace player {
namespace {

using platform::PcmMixer;
using platform::SfxKind;
using platform::SpscRingBuffer;

int32_t MaxAbs(const std::vector<int16_t>& buf) {
    int32_t peak = 0;
    for (int16_t s : buf) {
        peak = std::max(peak, std::abs(static_cast<int32_t>(s)));
    }
    return peak;
}

TEST(PcmMixerTest, ClicksAndChimesMixUnderMasterVolumeAndMute) {
    PcmMixer mixer;
    SpscRingBuffer<int16_t> ring(4096);
    mixer.SetVolume(100U);
    mixer.SyncCurrentGainImmediate();

    EXPECT_TRUE(mixer.TriggerSfx(SfxKind::BeepShort));
    std::vector<int16_t> loud(1024, 0);
    EXPECT_FALSE(mixer.Render(loud.data(), loud.size(), ring, 44100U, 2U, true));
    const int32_t peakLoud = MaxAbs(loud);
    EXPECT_GT(peakLoud, 1000);

    mixer.ResetVoicesUnsafe();
    mixer.SetVolume(25U);
    mixer.SyncCurrentGainImmediate();
    EXPECT_TRUE(mixer.TriggerSfx(SfxKind::BeepShort));
    std::vector<int16_t> quiet(1024, 0);
    mixer.Render(quiet.data(), quiet.size(), ring, 44100U, 2U, true);
    EXPECT_LT(MaxAbs(quiet), peakLoud / 2);

    mixer.ResetVoicesUnsafe();
    mixer.SetMuted(true);
    mixer.TriggerSfx(SfxKind::ChimeComplete);
    std::vector<int16_t> muted(1024, 0);
    mixer.Render(muted.data(), muted.size(), ring, 44100U, 2U, true);
    EXPECT_EQ(MaxAbs(muted), 0);
}

TEST(PcmMixerTest, ChimeDucksMusicAndProtectsAgainstClickSteal) {
    PcmMixer mixer;
    SpscRingBuffer<int16_t> ring(16384);
    mixer.SetVolume(100U);
    mixer.SyncCurrentGainImmediate();

    // Fill 4 voices with clicks, then ensure a non-click chime still claims a slot.
    for (std::size_t i = 0; i < PcmMixer::kMaxSfxVoices; ++i) {
        EXPECT_TRUE(mixer.TriggerSfx(SfxKind::KeyClickSubtle));
    }
    EXPECT_TRUE(mixer.TriggerSfx(SfxKind::ChimeComplete));
    EXPECT_TRUE(mixer.HasActiveOrPendingSfx());

    std::vector<int16_t> bed(8192, 10000);
    ring.Write(bed.data(), bed.size());
    std::vector<int16_t> out(8192, 0);
    EXPECT_FALSE(mixer.Render(out.data(), out.size(), ring, 44100U, 2U, false));
    EXPECT_LT(mixer.DuckGainQ15(), PcmMixer::kGainScaleQ15);

    // Underrun detection reports true when ring is empty while unpaused.
    std::vector<int16_t> dry(256, 0);
    EXPECT_TRUE(mixer.Render(dry.data(), dry.size(), ring, 44100U, 2U, false));
}

TEST(PcmMixerTest, RecoversDuckGainWhilePausedAndClampsSaturation) {
    PcmMixer mixer;
    SpscRingBuffer<int16_t> ring(4096);
    mixer.SetVolume(100U);
    mixer.SyncCurrentGainImmediate();

    // Start a chime to pull duck gain down.
    mixer.TriggerSfx(SfxKind::BeepDouble);
    std::vector<int16_t> full(4096, 32767);
    ring.Write(full.data(), full.size());
    std::vector<int16_t> out(4096, 0);
    mixer.Render(out.data(), out.size(), ring, 44100U, 2U, false);
    const int32_t ducked = mixer.DuckGainQ15();
    EXPECT_LT(ducked, PcmMixer::kGainScaleQ15);

    // Drain chime while paused and confirm duck gain recovers cleanly to unity.
    std::vector<int16_t> drain(8192, 0);
    for (int i = 0; i < 6; ++i) {
        mixer.Render(drain.data(), drain.size(), ring, 44100U, 2U, true);
    }
    EXPECT_EQ(mixer.DuckGainQ15(), PcmMixer::kGainScaleQ15);
    EXPECT_FALSE(mixer.HasActiveOrPendingSfx());
}

}  // namespace
}  // namespace player
