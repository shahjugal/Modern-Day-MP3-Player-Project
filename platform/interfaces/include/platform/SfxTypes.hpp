#pragma once

#include <cstdint>

namespace player::platform {

enum class SfxKind : uint8_t {
    None = 0,
    KeyClickSubtle = 1,
    KeyClickLoud = 2,
    BeepShort = 3,      // Workout rest tick / countdown (~80 ms, 880 Hz)
    BeepDouble = 4,     // Workout interval transition (2x ~65 ms, 880/1175 Hz)
    ChimeComplete = 5,  // Workout finished / milestone (~280 ms, 660/990 Hz)
};

}  // namespace player::platform
