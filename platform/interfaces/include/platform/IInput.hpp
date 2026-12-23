#pragma once

namespace player::platform {

enum class InputEvent {
    // Rotary wheel
    RotateCW,
    RotateCCW,

    // Front buttons
    Select,
    SelectLong,
    Back,
    BackLong,
    PlayPause,
    Next,
    NextLong,
    Prev,
    PrevLong,

    // Side edge buttons
    PowerShort,
    PowerLong,
    VolUp,
    VolUpLong,
    VolDown,
    VolDownLong,
};

class IInput {
public:
    virtual ~IInput() = default;

    // Pops the next normalized input event into out. Returns false if none are pending.
    virtual bool PollEvent(InputEvent& out) = 0;
};

}  // namespace player::platform
