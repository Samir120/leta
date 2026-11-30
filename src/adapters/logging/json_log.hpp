#pragma once

#include <functional>
#include <string>
#include <string_view>

#include <chrono>
#include <cstdint>

#include "application/clock.hpp"
#include "core/timestamp.hpp"

namespace leta::logging {

/// Where finished log lines go, one call per line, newline included. Called from every HTTP worker
/// at once: a sink must be safe for that.
using LogSink = std::function<void(std::string_view line)>;

/// The production sink: stdout (FR-65), one write and one flush per line. stdio locks the stream
/// for each call, so lines from concurrent workers never interleave; the flush is because stdout
/// to a pipe, which is what a container's log driver reads, is block-buffered.
void write_to_stdout(std::string_view line);

enum class LogLevel : std::uint8_t {
    Info,
    Error,
};

/// One finished request, as FR-65 logs it. Views: valid for the call they are passed to.
struct RequestRecord {
    std::string_view request_id;  // FR-73's id: [A-Za-z0-9._-] by construction
    std::string_view method;      // as received; written only if it is a plain method token
    std::string_view route;       // as declared, `/indexes/{uid}/search`; empty when none matched
    int status{};
    std::chrono::microseconds duration{};
};

/// The structured log (FR-65, 03-architecture.md §9): one JSON object per line on its sink. A
/// value type; copies share nothing but the sink they write to.
class JsonLog {
public:
    /// `clock` stamps each line and `sink` receives it; neither may be empty.
    JsonLog(application::Clock clock, LogSink sink);

    void request(const RequestRecord& record) const;

    /// A line that is not one request's outcome: startup, a fatal error, a handler's exception.
    /// `request_id` ties it to a request when there is one.
    void message(LogLevel level, std::string_view text, std::string_view request_id = {}) const;

private:
    application::Clock clock_;
    LogSink sink_;
};

/// The two line formats, apart from any clock or sink, so tests pin them byte for byte:
///   {"time":"…","level":"info","event":"request","requestId":"…","method":"POST",
///    "route":"/indexes/{uid}/search","status":200,"durationMs":0.412}
///   {"time":"…","level":"error","event":"message","requestId":"…","message":"…"}
/// `method` and `route` are null when there is nothing safe to write; `requestId` is left out of a
/// message that belongs to no request.
[[nodiscard]] std::string request_line(core::Timestamp stamped_at, const RequestRecord& record);
[[nodiscard]] std::string message_line(core::Timestamp stamped_at,
                                       LogLevel level,
                                       std::string_view text,
                                       std::string_view request_id);

}  // namespace leta::logging
