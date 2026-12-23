#pragma once

#include <cstdint>
#include <string>

namespace player::core {

enum class LogLevel {
    Info,
    Warn,
    Error,
};

enum class LogCaptureLevel {
    None,
    Error,
    Warn,
    Info,
};

inline const char* ToString(LogLevel level) {
    switch (level) {
        case LogLevel::Info:
            return "INFO";
        case LogLevel::Warn:
            return "WARN";
        case LogLevel::Error:
            return "ERROR";
    }
    return "INFO";
}

inline const char* ToString(LogCaptureLevel level) {
    switch (level) {
        case LogCaptureLevel::None:
            return "None";
        case LogCaptureLevel::Error:
            return "Error";
        case LogCaptureLevel::Warn:
            return "Warn";
        case LogCaptureLevel::Info:
            return "Info";
    }
    return "Info";
}

inline const char* LogCaptureLevelLabel(LogCaptureLevel level) {
    switch (level) {
        case LogCaptureLevel::None:
            return "None";
        case LogCaptureLevel::Error:
            return "Errors";
        case LogCaptureLevel::Warn:
            return "Warn + Err";
        case LogCaptureLevel::Info:
            return "All (Info)";
    }
    return "All (Info)";
}

inline bool ParseLogCaptureLevel(const std::string& raw, LogCaptureLevel& out) {
    if (raw == "None" || raw == "none" || raw == "OFF" || raw == "off") {
        out = LogCaptureLevel::None;
        return true;
    }
    if (raw == "Error" || raw == "error" || raw == "Errors" || raw == "errors") {
        out = LogCaptureLevel::Error;
        return true;
    }
    if (raw == "Warn" || raw == "warn" || raw == "Warning" || raw == "warning") {
        out = LogCaptureLevel::Warn;
        return true;
    }
    if (raw == "Info" || raw == "info" || raw == "All" || raw == "all") {
        out = LogCaptureLevel::Info;
        return true;
    }
    return false;
}

inline bool ShouldLog(LogCaptureLevel captureLevel, LogLevel entryLevel) {
    if (captureLevel == LogCaptureLevel::None) {
        return false;
    }
    if (captureLevel == LogCaptureLevel::Error) {
        return entryLevel == LogLevel::Error;
    }
    if (captureLevel == LogCaptureLevel::Warn) {
        return entryLevel == LogLevel::Warn || entryLevel == LogLevel::Error;
    }
    return true;
}

struct LogTimestamp {
    bool hasWallClock = false;
    uint16_t year = 1970;
    uint8_t month = 1;
    uint8_t day = 1;
    uint8_t hour = 0;
    uint8_t minute = 0;
    uint8_t second = 0;
    uint32_t bootSession = 1;
};

struct LogRecord {
    LogTimestamp timestamp{};
    LogLevel level = LogLevel::Info;
    std::string source;        // e.g. "Logs.Export", "Music.Rescan", or "LVGL"
    std::string message;
    std::string formattedLine; // "[TIMESTAMP] [LEVEL] [Source] message\n"
};

}  // namespace player::core
