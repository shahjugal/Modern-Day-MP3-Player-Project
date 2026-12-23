#pragma once

#include <cstdio>

#include "application/logging/ILogSink.hpp"

namespace player::core {

// Writes formatted log lines to stdout / terminal console (or UART stdout on ESP32).
class ConsoleLogSink final : public ILogSink {
public:
    const char* Name() const override { return "Console"; }

    void Write(const LogRecord& record) override {
        std::fputs(record.formattedLine.c_str(), stdout);
        std::fflush(stdout);
    }

    void Flush() override { std::fflush(stdout); }
};

}  // namespace player::core
