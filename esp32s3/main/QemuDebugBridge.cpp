#include "QemuDebugBridge.hpp"

#include "FirmwareContext.hpp"

#if PLAYER_BOARD_PROFILE_QEMU
#include <sys/time.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <cstring>

#include "driver/uart.h"
#include "esp_log.h"
#include "soc/uart_reg.h"
#endif

namespace player::firmware {

#if PLAYER_BOARD_PROFILE_QEMU
namespace {

std::atomic<bool> g_qemuHasLocalTzOffset{false};
std::atomic<int16_t> g_qemuLocalTzOffsetMin{0};

void PushNormalizedInput(FirmwareContext& ctx, const platform::InputEvent inputEvent) {
    core::events::RawHwEvent raw{};
    raw.source = core::events::RawHwSource::NormalizedInput;
    raw.value = static_cast<int32_t>(inputEvent);
    raw.timestampMs = ctx.clock.NowMs();
    ctx.input.PushRawEvent(raw);
}

void ApplyTimeSyncLine(FirmwareContext& ctx, const char* line, const char* logTag) {
    const long long epochSec = std::strtoll(line + 5, nullptr, 10);
    if (epochSec <= 1700000000LL) {
        return;
    }
    int16_t tzOffsetMin = 0;
    bool hasTz = false;
    const char* tzPtr = std::strstr(line, "TZ=");
    if (tzPtr != nullptr) {
        const long rawTz = std::strtol(tzPtr + 3, nullptr, 10);
        tzOffsetMin = static_cast<int16_t>(std::clamp<long>(rawTz, -840L, 840L));
        hasTz = true;
    }
    struct timeval tv{};
    tv.tv_sec = static_cast<time_t>(epochSec);
    tv.tv_usec = 0;
    settimeofday(&tv, nullptr);
    if (hasTz) {
        g_qemuLocalTzOffsetMin.store(tzOffsetMin, std::memory_order_relaxed);
        g_qemuHasLocalTzOffset.store(true, std::memory_order_release);
    }
    core::events::RawHwEvent clkEvent{};
    clkEvent.source = core::events::RawHwSource::ClockSync;
    clkEvent.i64Value = static_cast<int64_t>(epochSec);
    clkEvent.aux = static_cast<int32_t>(tzOffsetMin);
    clkEvent.timestampMs = ctx.clock.NowMs();
    ctx.input.PushRawEvent(clkEvent);
    static constexpr char kOkTime[] = "OKT1\n";
    uart_write_bytes(UART_NUM_1, kOkTime, sizeof(kOkTime) - 1U);
    ESP_LOGI(logTag, "QEMU_CLOCK: epoch=%lld tzOffsetMin=%d", epochSec,
             static_cast<int>(tzOffsetMin));
}

void HandleQemuBridgeLine(FirmwareContext& ctx, const char* line, const char* logTag) {
    if (std::strncmp(line, "TIME=", 5) == 0) {
        ApplyTimeSyncLine(ctx, line, logTag);
        return;
    }
    if (std::strcmp(line, "AUD=1") == 0) {
        ctx.audioOutput.SetQemuPcmStreamEnabled(true);
        static constexpr char kOkAud[] = "OKA1\n";
        uart_write_bytes(UART_NUM_1, kOkAud, sizeof(kOkAud) - 1U);
        ESP_LOGI(logTag, "QEMU_AUDIO: stream=1");
        return;
    }
    if (std::strcmp(line, "AUD=0") == 0) {
        ctx.audioOutput.SetQemuPcmStreamEnabled(false);
        static constexpr char kOkAudOff[] = "OKA0\n";
        uart_write_bytes(UART_NUM_1, kOkAudOff, sizeof(kOkAudOff) - 1U);
        ESP_LOGI(logTag, "QEMU_AUDIO: stream=0");
    }
}

void LogQemuStats(FirmwareContext& ctx, const char* logTag) {
    const platform::SystemStats stats = ctx.sysStats.Sample();
    ESP_LOGI(logTag,
             "STAT | Reset=%s | SRAM=%u/%uKB | PSRAM=%u/%uKB | CPU=%u%% | "
             "Underruns=%u | PumpMax=%uus | StackFree UI=%uB Aud=%uB IO=%uB",
             stats.resetReason, static_cast<unsigned>(stats.internalRamUsedBytes / 1024U),
             static_cast<unsigned>(stats.internalRamTotalBytes / 1024U),
             static_cast<unsigned>(stats.psramUsedBytes / 1024U),
             static_cast<unsigned>(stats.psramTotalBytes / 1024U),
             static_cast<unsigned>(stats.cpuUsagePercent),
             static_cast<unsigned>(stats.audioUnderruns),
             static_cast<unsigned>(stats.audioPumpMaxUs),
             static_cast<unsigned>(stats.uiTaskStackFreeBytes),
             static_cast<unsigned>(stats.audioTaskStackFreeBytes),
             static_cast<unsigned>(stats.ioTaskStackFreeBytes));
}

void DispatchQemuKeyChar(FirmwareContext& ctx, const char keyChar, const char* logTag) {
    using platform::InputEvent;
    switch (keyChar) {
        case 'j':
        case 's': PushNormalizedInput(ctx, InputEvent::RotateCW); break;
        case 'k':
        case 'w': PushNormalizedInput(ctx, InputEvent::RotateCCW); break;
        case 'e':
        case '\n':
        case '\r': PushNormalizedInput(ctx, InputEvent::Select); break;
        case 'E': PushNormalizedInput(ctx, InputEvent::SelectLong); break;
        case 'b':
        case 'q':
        case '\x08':
        case '\x7f': PushNormalizedInput(ctx, InputEvent::Back); break;
        case 'B': PushNormalizedInput(ctx, InputEvent::BackLong); break;
        case ' ': PushNormalizedInput(ctx, InputEvent::PlayPause); break;
        case '[': PushNormalizedInput(ctx, InputEvent::Prev); break;
        case ']': PushNormalizedInput(ctx, InputEvent::Next); break;
        case '{': PushNormalizedInput(ctx, InputEvent::PrevLong); break;
        case '}': PushNormalizedInput(ctx, InputEvent::NextLong); break;
        case '-': PushNormalizedInput(ctx, InputEvent::VolDown); break;
        case '_': PushNormalizedInput(ctx, InputEvent::VolDownLong); break;
        case '=':
        case '+': PushNormalizedInput(ctx, InputEvent::VolUp); break;
        case 'p': PushNormalizedInput(ctx, InputEvent::PowerShort); break;
        case 'P': PushNormalizedInput(ctx, InputEvent::PowerLong); break;
        case 'd': ctx.toggleSdRequested.store(true, std::memory_order_release); break;
        case 'h': ctx.toggleHpRequested.store(true, std::memory_order_release); break;
        case 'c': ctx.toggleChargeRequested.store(true, std::memory_order_release); break;
        case 'v': ctx.cycleBatteryRequested.store(true, std::memory_order_release); break;
        case 'r': LogQemuStats(ctx, logTag); break;
        default: break;
    }
}

void HandleCompletedBridgeLine(FirmwareContext& ctx, std::array<char, 128>& lineBuf,
                               std::size_t& lineLen, bool& overflowed, const char* logTag) {
    if (overflowed) {
        overflowed = false;
        lineLen = 0U;
        ESP_LOGW(logTag, "QEMU_BRIDGE: dropped overlong UART1 line");
        return;
    }
    if (lineLen == 0U) {
        return;
    }
    lineBuf[lineLen] = '\0';
    lineLen = 0U;
    HandleQemuBridgeLine(ctx, lineBuf.data(), logTag);
}

bool ConsumeEscapeByte(FirmwareContext& ctx, const char keyChar, uint8_t& escState) {
    using platform::InputEvent;
    if (escState == 1U) {
        if (keyChar == '[') {
            escState = 2U;
            return true;
        }
        escState = 0U;
        PushNormalizedInput(ctx, InputEvent::Back);
        return false;
    }
    if (escState == 2U) {
        escState = 0U;
        if (keyChar == 'A' || keyChar == 'D') {
            PushNormalizedInput(ctx, InputEvent::RotateCCW);
        } else if (keyChar == 'B' || keyChar == 'C') {
            PushNormalizedInput(ctx, InputEvent::RotateCW);
        }
        return true;
    }
    return false;
}

}  // namespace

bool TryGetQemuLocalTzOffset(int16_t& outOffsetMin) {
    if (!g_qemuHasLocalTzOffset.load(std::memory_order_acquire)) {
        return false;
    }
    outOffsetMin = g_qemuLocalTzOffsetMin.load(std::memory_order_relaxed);
    return true;
}

void InitQemuHostBridge(const char* logTag) {
    uart_config_t uartCfg{};
    uartCfg.baud_rate = 2000000;
    uartCfg.data_bits = UART_DATA_8_BITS;
    uartCfg.parity = UART_PARITY_DISABLE;
    uartCfg.stop_bits = UART_STOP_BITS_1;
    uartCfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uartCfg.source_clk = UART_SCLK_DEFAULT;
    if (uart_param_config(UART_NUM_1, &uartCfg) == ESP_OK &&
        uart_driver_install(UART_NUM_1, 256, 8192, 0, nullptr, 0) == ESP_OK) {
        static constexpr char kRdy[] = "RDY1\n";
        uart_write_bytes(UART_NUM_1, kRdy, sizeof(kRdy) - 1U);
        ESP_LOGI(logTag, "QEMU UART1 host bridge ready (clock + PCM)");
    } else {
        ESP_LOGW(logTag, "QEMU UART1 host bridge init failed");
    }
}

void PollQemuHostBridge(FirmwareContext& ctx, const char* logTag) {
    static std::array<char, 128> s_line{};
    static std::size_t s_len = 0U;
    static bool s_overflow = false;
    std::array<uint8_t, 64> chunk{};
    const int bytesRead = uart_read_bytes(UART_NUM_1, chunk.data(), chunk.size(), 0);
    for (int byteIdx = 0; byteIdx < bytesRead; ++byteIdx) {
        const char ch = static_cast<char>(chunk[static_cast<std::size_t>(byteIdx)]);
        if (ch == '\r' || ch == '\n') {
            HandleCompletedBridgeLine(ctx, s_line, s_len, s_overflow, logTag);
        } else if (s_overflow) {
            continue;
        } else if (s_len + 1U < s_line.size()) {
            s_line[s_len++] = ch;
        } else {
            s_overflow = true;
        }
    }
}

void PollQemuConsoleKeys(FirmwareContext& ctx, const char* logTag) {
    static bool s_prevWasCr = false;
    static uint8_t s_escState = 0U;  // 0=normal, 1=saw ESC, 2=saw ESC[
    static uint64_t s_escMs = 0ULL;

    auto dispatchByte = [&](const uint8_t byte) {
        const char keyChar = static_cast<char>(byte);
        if (ConsumeEscapeByte(ctx, keyChar, s_escState)) {
            return;
        }
        if (keyChar == '\x1b') {
            s_escState = 1U;
            s_escMs = ctx.clock.NowMs();
            return;
        }
        if (keyChar == '\n' && s_prevWasCr) {
            s_prevWasCr = false;
            return;
        }
        s_prevWasCr = (keyChar == '\r');
        const char printable = (keyChar >= 32 && keyChar < 127) ? keyChar : '.';
        ESP_LOGI(logTag, "QEMU key: 0x%02x ('%c')", static_cast<unsigned>(byte), printable);
        DispatchQemuKeyChar(ctx, keyChar, logTag);
    };

    int guard = 0;
    while ((REG_READ(UART_STATUS_REG(0)) & UART_RXFIFO_CNT_M) > 0U && guard < 32) {
        ++guard;
        dispatchByte(static_cast<uint8_t>(REG_READ(UART_FIFO_REG(0)) & 0xFFU));
    }
    if (s_escState == 1U && (ctx.clock.NowMs() - s_escMs) >= 25ULL) {
        s_escState = 0U;
        ESP_LOGI(logTag, "QEMU key: 0x1b (Esc)");
        PushNormalizedInput(ctx, platform::InputEvent::Back);
    }
}
#else
bool TryGetQemuLocalTzOffset(int16_t&) { return false; }
void InitQemuHostBridge(const char*) {}
void PollQemuHostBridge(FirmwareContext&, const char*) {}
void PollQemuConsoleKeys(FirmwareContext&, const char*) {}
#endif

}  // namespace player::firmware
