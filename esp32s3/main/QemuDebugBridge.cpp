#include "QemuDebugBridge.hpp"

#include "FirmwareContext.hpp"

#if PLAYER_BOARD_PROFILE_QEMU
#include <sys/time.h>

#include <algorithm>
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

}  // namespace

bool TryGetQemuLocalTzOffset(int16_t& outOffsetMin) {
    if (!g_qemuHasLocalTzOffset.load(std::memory_order_acquire)) {
        return false;
    }
    outOffsetMin = g_qemuLocalTzOffsetMin.load(std::memory_order_relaxed);
    return true;
}

void InitQemuHostBridge(const char* logTag) {
    uart_config_t ucfg{};
    ucfg.baud_rate = 2000000;
    ucfg.data_bits = UART_DATA_8_BITS;
    ucfg.parity = UART_PARITY_DISABLE;
    ucfg.stop_bits = UART_STOP_BITS_1;
    ucfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    ucfg.source_clk = UART_SCLK_DEFAULT;
    if (uart_param_config(UART_NUM_1, &ucfg) == ESP_OK &&
        uart_driver_install(UART_NUM_1, 256, 8192, 0, nullptr, 0) == ESP_OK) {
        static constexpr char kRdy[] = "RDY1\n";
        uart_write_bytes(UART_NUM_1, kRdy, sizeof(kRdy) - 1U);
        ESP_LOGI(logTag, "QEMU UART1 host bridge ready (clock + PCM)");
    } else {
        ESP_LOGW(logTag, "QEMU UART1 host bridge init failed");
    }
}

void PollQemuHostBridge(FirmwareContext& ctx, const char* logTag) {
    static char s_line[128]{};
    static std::size_t s_len = 0U;
    static bool s_overflow = false;
    uint8_t chunk[64]{};
    const int got = uart_read_bytes(UART_NUM_1, chunk, sizeof(chunk), 0);
    for (int i = 0; i < got; ++i) {
        const char ch = static_cast<char>(chunk[i]);
        if (ch == '\r' || ch == '\n') {
            if (s_overflow) {
                s_overflow = false;
                s_len = 0U;
                ESP_LOGW(logTag, "QEMU_BRIDGE: dropped overlong UART1 line");
                continue;
            }
            if (s_len == 0U) {
                continue;
            }
            s_line[s_len] = '\0';
            s_len = 0U;
            if (std::strncmp(s_line, "TIME=", 5) == 0) {
                const long long epoch = std::strtoll(s_line + 5, nullptr, 10);
                int16_t tzMin = 0;
                bool hasTz = false;
                const char* tzPtr = std::strstr(s_line, "TZ=");
                if (tzPtr != nullptr) {
                    const long rawTz = std::strtol(tzPtr + 3, nullptr, 10);
                    tzMin = static_cast<int16_t>(std::clamp<long>(rawTz, -840L, 840L));
                    hasTz = true;
                }
                if (epoch > 1700000000LL) {
                    struct timeval tv{};
                    tv.tv_sec = static_cast<time_t>(epoch);
                    tv.tv_usec = 0;
                    settimeofday(&tv, nullptr);
                    if (hasTz) {
                        g_qemuLocalTzOffsetMin.store(tzMin, std::memory_order_relaxed);
                        g_qemuHasLocalTzOffset.store(true, std::memory_order_release);
                    }
                    core::events::RawHwEvent clkEv{};
                    clkEv.source = core::events::RawHwSource::ClockSync;
                    clkEv.i64Value = static_cast<int64_t>(epoch);
                    clkEv.aux = static_cast<int32_t>(tzMin);
                    clkEv.timestampMs = ctx.clock.NowMs();
                    ctx.input.PushRawEvent(clkEv);
                    static constexpr char kOkTime[] = "OKT1\n";
                    uart_write_bytes(UART_NUM_1, kOkTime, sizeof(kOkTime) - 1U);
                    ESP_LOGI(logTag, "QEMU_CLOCK: epoch=%lld tzOffsetMin=%d", epoch,
                             static_cast<int>(tzMin));
                }
            } else if (std::strcmp(s_line, "AUD=1") == 0) {
                ctx.audioOutput.SetQemuPcmStreamEnabled(true);
                static constexpr char kOkAud[] = "OKA1\n";
                uart_write_bytes(UART_NUM_1, kOkAud, sizeof(kOkAud) - 1U);
                ESP_LOGI(logTag, "QEMU_AUDIO: stream=1");
            } else if (std::strcmp(s_line, "AUD=0") == 0) {
                ctx.audioOutput.SetQemuPcmStreamEnabled(false);
                static constexpr char kOkAudOff[] = "OKA0\n";
                uart_write_bytes(UART_NUM_1, kOkAudOff, sizeof(kOkAudOff) - 1U);
                ESP_LOGI(logTag, "QEMU_AUDIO: stream=0");
            }
        } else if (s_overflow) {
            continue;
        } else if (s_len + 1U < sizeof(s_line)) {
            s_line[s_len++] = ch;
        } else {
            s_overflow = true;
        }
    }
}

void PollQemuConsoleKeys(FirmwareContext& ctx, const char* logTag) {
    using platform::InputEvent;
    auto pushKey = [&](InputEvent ev) {
        core::events::RawHwEvent raw{};
        raw.source = core::events::RawHwSource::NormalizedInput;
        raw.value = static_cast<int32_t>(ev);
        raw.timestampMs = ctx.clock.NowMs();
        ctx.input.PushRawEvent(raw);
    };
    static bool s_prevWasCr = false;
    static uint8_t s_escState = 0U;  // 0=normal, 1=saw ESC, 2=saw ESC[
    static uint64_t s_escMs = 0ULL;

    auto dispatchByte = [&](uint8_t byte) {
        const char ch = static_cast<char>(byte);
        if (s_escState == 1U) {
            if (ch == '[') {
                s_escState = 2U;
                return;
            }
            s_escState = 0U;
            pushKey(InputEvent::Back);
        } else if (s_escState == 2U) {
            s_escState = 0U;
            if (ch == 'A' || ch == 'D') {
                pushKey(InputEvent::RotateCCW);
                return;
            }
            if (ch == 'B' || ch == 'C') {
                pushKey(InputEvent::RotateCW);
                return;
            }
            return;
        }
        if (ch == '\x1b') {
            s_escState = 1U;
            s_escMs = ctx.clock.NowMs();
            return;
        }
        if (ch == '\n' && s_prevWasCr) {
            s_prevWasCr = false;
            return;
        }
        s_prevWasCr = (ch == '\r');
        const char printable = (ch >= 32 && ch < 127) ? ch : '.';
        ESP_LOGI(logTag, "QEMU key: 0x%02x ('%c')", static_cast<unsigned>(byte), printable);
        switch (ch) {
            case 'j':
            case 's': pushKey(InputEvent::RotateCW); break;
            case 'k':
            case 'w': pushKey(InputEvent::RotateCCW); break;
            case 'e':
            case '\n':
            case '\r': pushKey(InputEvent::Select); break;
            case 'E': pushKey(InputEvent::SelectLong); break;
            case 'b':
            case 'q':
            case '\x08':
            case '\x7f': pushKey(InputEvent::Back); break;
            case 'B': pushKey(InputEvent::BackLong); break;
            case ' ': pushKey(InputEvent::PlayPause); break;
            case '[': pushKey(InputEvent::Prev); break;
            case ']': pushKey(InputEvent::Next); break;
            case '{': pushKey(InputEvent::PrevLong); break;
            case '}': pushKey(InputEvent::NextLong); break;
            case '-': pushKey(InputEvent::VolDown); break;
            case '_': pushKey(InputEvent::VolDownLong); break;
            case '=':
            case '+': pushKey(InputEvent::VolUp); break;
            case 'p': pushKey(InputEvent::PowerShort); break;
            case 'P': pushKey(InputEvent::PowerLong); break;
            case 'd': ctx.toggleSdRequested.store(true, std::memory_order_release); break;
            case 'h': ctx.toggleHpRequested.store(true, std::memory_order_release); break;
            case 'c': ctx.toggleChargeRequested.store(true, std::memory_order_release); break;
            case 'v': ctx.cycleBatteryRequested.store(true, std::memory_order_release); break;
            case 'r': {
                const platform::SystemStats s = ctx.sysStats.Sample();
                ESP_LOGI(logTag,
                         "STAT | Reset=%s | SRAM=%u/%uKB | PSRAM=%u/%uKB | CPU=%u%% | "
                         "Underruns=%u | PumpMax=%uus | StackFree UI=%uB Aud=%uB IO=%uB",
                         s.resetReason,
                         static_cast<unsigned>(s.internalRamUsedBytes / 1024U),
                         static_cast<unsigned>(s.internalRamTotalBytes / 1024U),
                         static_cast<unsigned>(s.psramUsedBytes / 1024U),
                         static_cast<unsigned>(s.psramTotalBytes / 1024U),
                         static_cast<unsigned>(s.cpuUsagePercent),
                         static_cast<unsigned>(s.audioUnderruns),
                         static_cast<unsigned>(s.audioPumpMaxUs),
                         static_cast<unsigned>(s.uiTaskStackFreeBytes),
                         static_cast<unsigned>(s.audioTaskStackFreeBytes),
                         static_cast<unsigned>(s.ioTaskStackFreeBytes));
                break;
            }
            default:
                break;
        }
    };

    int guard = 0;
    while ((REG_READ(UART_STATUS_REG(0)) & UART_RXFIFO_CNT_M) > 0U && guard < 32) {
        ++guard;
        dispatchByte(static_cast<uint8_t>(REG_READ(UART_FIFO_REG(0)) & 0xFFU));
    }
    if (s_escState == 1U && (ctx.clock.NowMs() - s_escMs) >= 25ULL) {
        s_escState = 0U;
        ESP_LOGI(logTag, "QEMU key: 0x1b (Esc)");
        pushKey(InputEvent::Back);
    }
}
#else
bool TryGetQemuLocalTzOffset(int16_t&) { return false; }
void InitQemuHostBridge(const char*) {}
void PollQemuHostBridge(FirmwareContext&, const char*) {}
void PollQemuConsoleKeys(FirmwareContext&, const char*) {}
#endif

}  // namespace player::firmware
