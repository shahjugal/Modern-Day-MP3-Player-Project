#pragma once

#include <cstdint>
#include <type_traits>

#include "platform/IInput.hpp"

namespace player::core::events {

enum class SystemEventKind : uint8_t {
    Input = 0,
    HeadphonesInserted,
    HeadphonesRemoved,
    ChargingStarted,
    ChargingStopped,
    BatteryChanged,
    LowBattery,
    SdInserted,
    SdRemoving,        // Phase 1: close open FatFs/file streams BEFORE Unmount().
    SdRemoved,         // Phase 2: post-Unmount notification for Library/UI/HUD.
    SdStatusChanged,   // Mounted card read-only / full flags changed.
    ClockSynced,
};

enum class EventPriority : uint8_t {
    Safety = 0,   // Sleep/pocket-lock veto, stream teardown before Unmount.
    Service = 1,  // Playback, MusicLibrary, Power, Settings policies.
    Ui = 2,       // StatusBar, VolumeHud, active screen updates.
};

enum class EventSeverity : uint8_t {
    Info = 0,
    Warning = 1,
    Critical = 2,  // Preempts FIFO queue and evicts non-Critical tail entry when full.
};

inline constexpr uint32_t EventBit(SystemEventKind kind) {
    return 1U << static_cast<uint8_t>(kind);
}

inline constexpr uint32_t kEventMaskAll = 0xFFFFFFFFU;
inline constexpr uint32_t kEventMaskInput = EventBit(SystemEventKind::Input);
inline constexpr uint32_t kEventMaskHeadphones =
    EventBit(SystemEventKind::HeadphonesInserted) | EventBit(SystemEventKind::HeadphonesRemoved);
inline constexpr uint32_t kEventMaskPower =
    EventBit(SystemEventKind::ChargingStarted) | EventBit(SystemEventKind::ChargingStopped) |
    EventBit(SystemEventKind::BatteryChanged) | EventBit(SystemEventKind::LowBattery);
inline constexpr uint32_t kEventMaskSd =
    EventBit(SystemEventKind::SdInserted) | EventBit(SystemEventKind::SdRemoving) |
    EventBit(SystemEventKind::SdRemoved) | EventBit(SystemEventKind::SdStatusChanged);
inline constexpr uint32_t kEventMaskClock = EventBit(SystemEventKind::ClockSynced);

// Retained state snapshot (Zephyr zbus style) so late-mounting screens read truth immediately.
struct SystemStateSnapshot {
    bool sdMounted = false;
    bool sdReadOnly = false;
    bool sdFull = false;
    bool headphonesConnected = false;
    bool charging = false;
    uint8_t batteryPercent = 84U;
    bool displayAwake = true;
    bool hasWallClock = false;
    int16_t localTzOffsetMin = 0;
};

struct InputPayload {
    platform::InputEvent event;
};

struct BatteryPayload {
    uint8_t percent;
};

struct SdStatusPayload {
    bool readOnly;
    bool full;
};

struct ClockSyncPayload {
    int64_t epochSecUtc;
    int16_t tzOffsetMin;
};

union SystemEventPayload {
    InputPayload input;
    BatteryPayload battery;
    SdStatusPayload sdStatus;
    ClockSyncPayload clock;

    constexpr SystemEventPayload() : input{platform::InputEvent::Select} {}
};

struct SystemEvent {
    SystemEventKind kind = SystemEventKind::Input;
    EventSeverity severity = EventSeverity::Info;
    uint64_t timestampMs = 0U;
    SystemEventPayload data{};

    static SystemEvent MakeSimple(SystemEventKind k, EventSeverity sev = EventSeverity::Info,
                                  uint64_t tsMs = 0U) {
        SystemEvent ev{};
        ev.kind = k;
        ev.severity = sev;
        ev.timestampMs = tsMs;
        return ev;
    }

    static SystemEvent MakeInput(platform::InputEvent ie, uint64_t tsMs = 0U) {
        SystemEvent ev{};
        ev.kind = SystemEventKind::Input;
        ev.severity = EventSeverity::Info;
        ev.timestampMs = tsMs;
        ev.data.input = InputPayload{ie};
        return ev;
    }

    static SystemEvent MakeBattery(SystemEventKind k, uint8_t pct,
                                   EventSeverity sev = EventSeverity::Info, uint64_t tsMs = 0U) {
        SystemEvent ev{};
        ev.kind = k;
        ev.severity = sev;
        ev.timestampMs = tsMs;
        ev.data.battery = BatteryPayload{pct};
        return ev;
    }

    static SystemEvent MakeSdStatus(bool readOnly, bool full, uint64_t tsMs = 0U) {
        SystemEvent ev{};
        ev.kind = SystemEventKind::SdStatusChanged;
        ev.severity = (readOnly || full) ? EventSeverity::Warning : EventSeverity::Info;
        ev.timestampMs = tsMs;
        ev.data.sdStatus = SdStatusPayload{readOnly, full};
        return ev;
    }

    static SystemEvent MakeClockSync(int64_t epochSec, int16_t tzMin, uint64_t tsMs = 0U) {
        SystemEvent ev{};
        ev.kind = SystemEventKind::ClockSynced;
        ev.severity = EventSeverity::Info;
        ev.timestampMs = tsMs;
        ev.data.clock = ClockSyncPayload{epochSec, tzMin};
        return ev;
    }
};

static_assert(std::is_trivially_copyable<SystemEvent>::value,
              "SystemEvent must remain trivially copyable for zero-heap rings");

inline const char* ToString(SystemEventKind kind) {
    switch (kind) {
        case SystemEventKind::Input: return "Input";
        case SystemEventKind::HeadphonesInserted: return "HeadphonesInserted";
        case SystemEventKind::HeadphonesRemoved: return "HeadphonesRemoved";
        case SystemEventKind::ChargingStarted: return "ChargingStarted";
        case SystemEventKind::ChargingStopped: return "ChargingStopped";
        case SystemEventKind::BatteryChanged: return "BatteryChanged";
        case SystemEventKind::LowBattery: return "LowBattery";
        case SystemEventKind::SdInserted: return "SdInserted";
        case SystemEventKind::SdRemoving: return "SdRemoving";
        case SystemEventKind::SdRemoved: return "SdRemoved";
        case SystemEventKind::SdStatusChanged: return "SdStatusChanged";
        case SystemEventKind::ClockSynced: return "ClockSynced";
    }
    return "Unknown";
}

inline const char* ToString(EventSeverity sev) {
    switch (sev) {
        case EventSeverity::Info: return "Info";
        case EventSeverity::Warning: return "Warning";
        case EventSeverity::Critical: return "Critical";
    }
    return "Unknown";
}

}  // namespace player::core::events
