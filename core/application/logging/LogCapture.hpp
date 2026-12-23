#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "application/logging/ILogSink.hpp"
#include "domain/logging/LogTypes.hpp"

namespace player::core {

// Central log dispatcher supporting:
// - Runtime capture level filtering (None / Error / Warn / Info).
// - Uniform format: "[TIMESTAMP] [INFO|WARN|ERROR] [Class.Method] message".
// - Multiple simultaneous ILogSink implementations (e.g., Console + RotatingFileLogSink).
class LogCapture {
public:
    using ClockFn = std::function<LogTimestamp()>;

    static constexpr std::size_t kMaxLineBytes = 256U;

    explicit LogCapture(ClockFn clockFn, LogCaptureLevel initialLevel = LogCaptureLevel::Info);
    ~LogCapture();

    LogCapture(const LogCapture&) = delete;
    LogCapture& operator=(const LogCapture&) = delete;

    void AddSink(ILogSink* sink);
    void RemoveSink(ILogSink* sink);
    void ClearSinks();
    std::size_t SinkCount() const;

    void SetCaptureLevel(LogCaptureLevel level);
    LogCaptureLevel CaptureLevel() const;

    void Log(LogLevel level, const char* source, const std::string& message);
    void Info(const char* source, const std::string& message) {
        Log(LogLevel::Info, source, message);
    }
    void Warn(const char* source, const std::string& message) {
        Log(LogLevel::Warn, source, message);
    }
    void Error(const char* source, const std::string& message) {
        Log(LogLevel::Error, source, message);
    }

    void Flush();

    static std::string FormatLine(const LogTimestamp& ts, LogLevel level, const char* source,
                                  const std::string& message);

private:
    ClockFn clockFn_;
    std::atomic<LogCaptureLevel> captureLevel_{LogCaptureLevel::Info};
    mutable std::mutex mutex_;
    std::vector<ILogSink*> sinks_;
};

}  // namespace player::core
