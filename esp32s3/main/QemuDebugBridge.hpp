#pragma once

#include <cstdint>

namespace player::firmware {

struct FirmwareContext;

// Virtual UART0 button/key injector and UART1 host clock + PCM audio bridge for QEMU 9.2.2.
// Compiles to zero-cost no-ops when PLAYER_BOARD_PROFILE_QEMU == 0.
void InitQemuHostBridge(const char* logTag);
void PollQemuHostBridge(FirmwareContext& ctx, const char* logTag);
void PollQemuConsoleKeys(FirmwareContext& ctx, const char* logTag);
bool TryGetQemuLocalTzOffset(int16_t& outOffsetMin);

}  // namespace player::firmware
