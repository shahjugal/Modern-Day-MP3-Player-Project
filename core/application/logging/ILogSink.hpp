#pragma once

#include "domain/logging/LogTypes.hpp"

namespace player::core {

// Pluggable log output sink (e.g., terminal console, rotating internal flash log,
// or future ESP32 UART/BLE transport). Multiple sinks can be attached simultaneously.
class ILogSink {
public:
    virtual ~ILogSink() = default;

    virtual const char* Name() const = 0;
    virtual void Write(const LogRecord& record) = 0;
    virtual void Flush() {}
};

}  // namespace player::core
