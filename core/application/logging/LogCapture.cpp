#include "application/logging/LogCapture.hpp"

#include <algorithm>
#include <cstdio>

namespace player::core {

LogCapture::LogCapture(ClockFn clockFn, LogCaptureLevel initialLevel)
    : clockFn_(std::move(clockFn)), captureLevel_(initialLevel) {}

LogCapture::~LogCapture() {
    Flush();
}

void LogCapture::AddSink(ILogSink* sink) {
    if (sink == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (std::find(sinks_.begin(), sinks_.end(), sink) == sinks_.end()) {
        sinks_.push_back(sink);
    }
}

void LogCapture::RemoveSink(ILogSink* sink) {
    std::lock_guard<std::mutex> lock(mutex_);
    sinks_.erase(std::remove(sinks_.begin(), sinks_.end(), sink), sinks_.end());
}

void LogCapture::ClearSinks() {
    std::lock_guard<std::mutex> lock(mutex_);
    sinks_.clear();
}

std::size_t LogCapture::SinkCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return sinks_.size();
}

void LogCapture::SetCaptureLevel(LogCaptureLevel level) {
    captureLevel_.store(level, std::memory_order_release);
}

LogCaptureLevel LogCapture::CaptureLevel() const {
    return captureLevel_.load(std::memory_order_acquire);
}

std::string LogCapture::FormatLine(const LogTimestamp& ts, LogLevel level, const char* source,
                                   const std::string& message) {
    const char* src = (source != nullptr && source[0] != '\0') ? source : "App";
    char prefix[96]{};
    if (ts.hasWallClock) {
        std::snprintf(prefix, sizeof(prefix), "[%04u-%02u-%02u %02u:%02u:%02u] [%s] [%s] ",
                      static_cast<unsigned>(ts.year), static_cast<unsigned>(ts.month),
                      static_cast<unsigned>(ts.day), static_cast<unsigned>(ts.hour),
                      static_cast<unsigned>(ts.minute), static_cast<unsigned>(ts.second),
                      ToString(level), src);
    } else {
        std::snprintf(prefix, sizeof(prefix), "[b%04u %02u:%02u:%02u] [%s] [%s] ",
                      static_cast<unsigned>(ts.bootSession), static_cast<unsigned>(ts.hour),
                      static_cast<unsigned>(ts.minute), static_cast<unsigned>(ts.second),
                      ToString(level), src);
    }
    std::string line(prefix);
    line += message;
    if (line.size() > kMaxLineBytes - 1U) {
        line.resize(kMaxLineBytes - 1U);
    }
    line.push_back('\n');
    return line;
}

void LogCapture::Log(LogLevel level, const char* source, const std::string& message) {
    if (!ShouldLog(CaptureLevel(), level)) {
        return;
    }
    const LogTimestamp ts = clockFn_ ? clockFn_() : LogTimestamp{};
    LogRecord rec;
    rec.timestamp = ts;
    rec.level = level;
    rec.source = (source != nullptr && source[0] != '\0') ? source : "App";
    rec.message = message;
    rec.formattedLine = FormatLine(ts, level, rec.source.c_str(), message);

    // Snapshot sinks under lock so sink callbacks never run while holding mutex_
    // (prevents re-entrant deadlock if a sink logs or queries SinkCount()).
    std::vector<ILogSink*> snapshot;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        snapshot = sinks_;
    }
    for (ILogSink* sink : snapshot) {
        if (sink != nullptr) {
            sink->Write(rec);
        }
    }
}

void LogCapture::Flush() {
    std::vector<ILogSink*> snapshot;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        snapshot = sinks_;
    }
    for (ILogSink* sink : snapshot) {
        if (sink != nullptr) {
            sink->Flush();
        }
    }
}

}  // namespace player::core
